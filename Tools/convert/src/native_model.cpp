#include "native_model.hpp"
#include "look.hpp"
#include "native_image.hpp"
#include "render/native_format.h"
#include "triangles.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <unordered_map>

namespace ww::convert {

void ConvertReport::count(const std::string& what, std::size_t n) {
    const std::lock_guard hold(lock_);
    counts_[what] += n;
}
void ConvertReport::note(const std::string& what, const std::string& where) {
    const std::lock_guard hold(lock_);
    auto& e = notes_[what];
    if (!e.first++ || where < e.second) e.second = where;
}
void ConvertReport::print() const {
    const std::lock_guard hold(lock_);
    for (const auto& [k, n] : counts_) std::printf("%12zu  %s\n", n, k.c_str());
    for (const auto& [k, e] : notes_) std::printf("  note, %zu times: %s   [%s]\n", e.first, k.c_str(), e.second.c_str());
}

namespace {

// A file under construction. The Mac and the console are both little-endian: records go in as they are.
class Writer {
public:
    Bytes out;
    std::uint32_t align(std::size_t to) {
        out.resize((out.size() + to - 1) / to * to);
        return std::uint32_t(out.size());
    }
    template <class T> std::uint32_t put(const T& value) {
        static_assert(std::is_trivially_copyable_v<T>);
        const std::uint32_t at = align(alignof(T));
        append(&value, sizeof(T));
        return at;
    }
    template <class T> std::uint32_t put(const std::vector<T>& values) {
        static_assert(std::is_trivially_copyable_v<T>);
        const std::uint32_t at = align(alignof(T));
        if (values.empty()) return 0;
        append(values.data(), values.size() * sizeof(T));
        return at;
    }
    template <class T> void set(std::uint32_t at, const T& value) { std::memcpy(out.data() + at, &value, sizeof(T)); }
    void append(const void* data, std::size_t size) {
        const auto* p = static_cast<const std::uint8_t*>(data);
        out.insert(out.end(), p, p + size);
    }
};

// The game's name table: big-endian, with a key of each name.
std::uint32_t putNames(Writer& w, const std::vector<std::string>& names) {
    Bytes t;
    const auto two = [&](std::size_t v) { t.push_back(std::uint8_t(v >> 8)); t.push_back(std::uint8_t(v)); };
    two(names.size());
    two(0xFFFF);
    std::size_t at = 4 + 4 * names.size();
    for (const std::string& n : names) {
        std::uint32_t key = 0;
        for (const char c : n) key = key * 3 + std::uint32_t(std::int32_t(static_cast<signed char>(c)));
        two(key & 0xFFFF);
        two(at);
        at += n.size() + 1;
    }
    for (const std::string& n : names) {
        t.insert(t.end(), n.begin(), n.end());
        t.push_back(0);
    }
    w.align(4);
    const auto where = std::uint32_t(w.out.size());
    w.append(t.data(), t.size());
    return where;
}

bool isRampName(const std::string& n) { return n.size() > 1 && n[0] == 'Z' && (n[1] == 'A' || n[1] == 'B'); } // The game puts its shading ramps there

// ---- Materials ----

struct Materials {
    std::uint32_t materials{}, ids{}, names{}, images{}, imageNames{};
    std::vector<std::shared_ptr<const NativeImage>> image; // Pixels to place at the end
    std::uint32_t firstImage{};
};

native::LookCoordinate coordinateOf(const Material& m, std::uint8_t number, const std::string& where, ConvertReport& report) {
    native::LookCoordinate out{native::Generator::None, 0xFF, 0, number};
    if (number >= m.coordinates.size()) {
        report.note("a coordinate the material does not make", where);
        out.generator = native::Generator::Texture0;
        return out;
    }
    const Coordinate& c = m.coordinates[number];
    if (c.matrix != src::IdentityMatrix) {
        const unsigned n = unsigned(c.matrix - src::TextureMatrixFirst) / 3;
        if (n < 8 && m.matrices[n]) out.matrix = std::uint8_t(n);
        else report.note("a coordinate with a matrix the material does not have", where);
    }
    switch (c.type) {
    case src::FromColor: out.generator = native::Generator::Light; return out;
    case src::Matrix3x4: out.projective = 1; break;
    case src::Matrix2x4: break;
    default: report.note("coordinate type " + std::to_string(c.type), where); break;
    }
    switch (c.source) {
    case src::FromPosition: out.generator = native::Generator::Position; break;
    case src::FromNormal: out.generator = native::Generator::Normal; break;
    case src::FromTexture0: out.generator = native::Generator::Texture0; out.projective = 0; break;
    case src::FromTexture0 + 1: out.generator = native::Generator::Texture1; out.projective = 0; break;
    default:
        report.note("coordinate source " + std::to_string(c.source), where);
        out.generator = native::Generator::Texture0;
        break;
    }
    return out;
}

std::uint16_t channelBits(const Channel& c) {
    return std::uint16_t(c.lit | c.materialSource << 1 | c.ambientSource << 2 | c.diffuse << 3 | c.attenuation << 5 | c.lightMask << 8);
}

bool passes(std::uint8_t compare, int alpha, int reference) {
    switch (compare) {
    case 0: return false;
    case 1: return alpha < reference;
    case 2: return alpha == reference;
    case 3: return alpha <= reference;
    case 4: return alpha > reference;
    case 5: return alpha != reference;
    case 6: return alpha >= reference;
    default: return true;
    }
}

// The source joins two comparisons of the alpha, the PICA makes one: the one that lets the same alphas pass.
std::uint32_t alphaTest(const AlphaTest& t, const std::string& where, ConvertReport& report) {
    using native::Compare;
    std::array<bool, 256> wanted{};
    int count = 0;
    for (int a = 0; a < 256; ++a) {
        const bool x = passes(t.compare0, a, t.reference0), y = passes(t.compare1, a, t.reference1);
        wanted[std::size_t(a)] = t.op == 0 ? x && y : t.op == 1 ? x || y : t.op == 2 ? x != y : x == y;
        count += wanted[std::size_t(a)];
    }
    if (count == 256) return native::alphaWord(Compare::Always, 0);
    static constexpr std::pair<Compare, std::uint8_t> kinds[]{{Compare::Never, 0}, {Compare::GreaterEqual, 6}, {Compare::Greater, 4}, {Compare::Less, 1}, {Compare::LessEqual, 3}, {Compare::Equal, 2}, {Compare::NotEqual, 5}};
    std::uint32_t best = 0;
    int least = 257;
    for (const auto& [kind, number] : kinds)
        for (int r = 0; r < 256; ++r) {
            int wrong = 0;
            for (int a = 0; a < 256; ++a) wrong += passes(number, a, r) != wanted[std::size_t(a)];
            if (wrong < least) least = wrong, best = native::alphaWord(kind, unsigned(r));
        }
    if (least) report.note("an alpha test that takes two comparisons (" + std::to_string(least) + " of 256 values differ)", where);
    return best;
}

native::Factor sourceFactor(unsigned number) {
    using native::Factor;
    static constexpr Factor kinds[8]{Factor::Zero, Factor::One, Factor::Destination, Factor::OneMinusDestination, Factor::SourceAlpha, Factor::OneMinusSourceAlpha, Factor::DestinationAlpha, Factor::OneMinusDestinationAlpha};
    return kinds[number & 7];
}

native::Factor destinationFactor(unsigned number) {
    using native::Factor;
    static constexpr Factor kinds[8]{Factor::Zero, Factor::One, Factor::Source, Factor::OneMinusSource, Factor::SourceAlpha, Factor::OneMinusSourceAlpha, Factor::DestinationAlpha, Factor::OneMinusDestinationAlpha};
    return kinds[number & 7];
}

// Nearer is greater in the PICA's depth buffer.
native::Compare depthCompare(unsigned number) {
    using native::Compare;
    static constexpr Compare kinds[8]{Compare::Never, Compare::Greater, Compare::Equal, Compare::GreaterEqual, Compare::Less, Compare::NotEqual, Compare::LessEqual, Compare::Always};
    return kinds[number & 7];
}

void pixelState(const Material& t, native::Material& n, const std::string& where, ConvertReport& report) {
    native::PixelState& s = n.pixel;
    s.alphaTest = alphaTest(t.alphaTest, where, report);
    s.operation = native::kBlending;
    s.logic = 0;
    s.blend = t.blend.mode == 1 ? native::blendWord(sourceFactor(t.blend.source), destinationFactor(t.blend.destination)) : native::kNoBlend;
    if (t.blend.mode > 1) report.note("a logic or subtracting blend", where);
    n.blendState = std::uint8_t(unsigned(sourceFactor(t.blend.source)) | unsigned(destinationFactor(t.blend.destination)) << 4);
    // The picture's alpha belongs to the light volumes, which empty it before they use it. A surface that covers what
    // is behind it writes all four components: the GPU then does not have to read the picture first.
    const std::uint32_t color = native::kWriteColor | (s.blend == native::kNoBlend ? native::kWriteAlpha : 0);
    s.depth = t.depth.test ? native::depthWord(depthCompare(t.depth.compare), color | (t.depth.write ? native::kWriteDepth : 0)) : color;
    n.depthState = std::uint8_t(unsigned(depthCompare(t.depth.compare)) | (t.depth.test ? native::DepthTest : 0) | (t.depth.write ? native::DepthWrite : 0));
    s.cull = std::uint32_t(t.cull == 1 ? native::Cull::Front : t.cull == 2 ? native::Cull::Back : native::Cull::None);
    if (t.depthBeforeTexture && s.alphaTest != 0x10 && t.depth.write && t.depth.test) report.note("depth written also where the alpha test fails", where);
}

struct ImageRole {
    bool used{}, ramp{}, stepped{}, adding{}, other{};
    std::uint8_t beyond{};      // ImageUse::beyond
    std::uint8_t cutout{};
};

float number(View array, const VertexFormat& f, std::size_t index, unsigned component, unsigned stride);
unsigned numberBytes(std::uint32_t number);

// Whether a material shows its image beyond the edge, across (1) or up and down (2). A matrix that does anything is
// there to be animated, or it stretches the image already.
std::uint8_t goesBeyond(const Model& m, const Material& t, std::size_t material, const native::LookCoordinate& c) {
    if (c.generator == native::Generator::Position || c.generator == native::Generator::Normal) return 3;
    if (c.generator != native::Generator::Texture0 && c.generator != native::Generator::Texture1) return 0;
    if (c.matrix < 8 && t.matrices[c.matrix]) {
        const TextureMatrix& x = *t.matrices[c.matrix];
        if (x.rotation) return 3;
        const std::uint8_t moved = std::uint8_t((x.scaleS != 1 || x.translationS != 0 ? 1 : 0) | (x.scaleT != 1 || x.translationT != 0 ? 2 : 0));
        if (moved) return moved;
    }
    const unsigned set = c.generator == native::Generator::Texture1;
    const VertexFormat* f = m.format(src::Texture0 + set);
    const View a = m.arrays[5 + set];
    if (!f || !a.size) return 0;
    constexpr float kLittle = 0.02f;
    const unsigned parts = f->components ? 2 : 1, stride = parts * numberBytes(f->number);
    std::uint8_t out = 0;
    std::size_t now = m.materials.size();
    for (const Node& n : m.nodes) {
        if (n.type == 0x11) now = n.value;
        if (n.type != 0x12 || now != material || n.value >= m.shapes.size()) continue;
        for (const Packet& p : m.shapes[n.value].packets)
            for (const Corner& k : p.corners)
                for (unsigned i = 0; i < parts; ++i) {
                    const std::size_t at = k.index[src::Texture0 + set];
                    if ((at + 1) * stride > a.size) continue;
                    const float v = number(a, *f, at, i, stride);
                    if (v < -kLittle || v > 1 + kLittle) out |= std::uint8_t(1u << i);
                }
    }
    return out;
}

// A layer that adds light from an image with fine lines: a smaller copy would turn the lines into an even grey.
bool hasFineDetail(const Image& t) {
    if (t.levels != 1 || (t.format != src::I4 && t.format != src::I8 && t.format != src::IA4 && t.format != src::IA8)) return false;
    if (t.pixels.size() > 8192 || t.width < 8 || t.height < 8) return false;
    const Pixels p = decode(t);
    double sum = 0;
    for (unsigned y = 0; y + 4 <= p.height; y += 4)
        for (unsigned x = 0; x + 4 <= p.width; x += 4) {
            int mean = 0;
            for (unsigned i = 0; i < 16; ++i) mean += p.at[std::size_t(y + i / 4) * p.width + x + i % 4].r;
            for (unsigned i = 0; i < 16; ++i) sum += std::abs(p.at[std::size_t(y + i / 4) * p.width + x + i % 4].r - mean / 16.0);
        }
    return sum / (p.width * p.height) >= 8;
}

Materials putMaterials(Writer& w, const Model& m, const std::string& path, ConvertReport& report) {
    Materials out;
    // Looks compiled so far. The disc repeats a few hundred programs thousands of times.
    static std::mutex lock;
    static std::map<std::string, std::shared_ptr<const CompiledLook>> known;
    const auto compiled = [&](const Program& p) {
        const std::string key = p.key();
        {
            const std::lock_guard hold(lock);
            if (const auto at = known.find(key); at != known.end()) return at->second;
        }
        auto fresh = std::make_shared<const CompiledLook>(compileLook(p));
        const std::lock_guard hold(lock);
        return known.emplace(key, std::move(fresh)).first->second;
    };

    std::vector<ImageRole> roles(m.images.size());
    std::vector<native::Material> materials;
    std::map<std::string, std::uint32_t> looks; // By content
    std::map<std::pair<std::uint16_t, std::uint16_t>, std::uint16_t> merged;
    std::vector<std::pair<std::uint16_t, std::uint16_t>> mergedImages;

    for (const Material& t : m.materials) {
        const std::string where = path + " " + t.name;
        native::Material n{};
        const Program program = programOf(t);
        const auto add = [&](const Program& p) -> std::uint32_t {
            const auto c = compiled(p);
            if (!c->problem.empty()) report.note("look: " + c->problem, where);
            native::Look look = c->look;
            if (!look.stageCount) return 0;
            for (std::size_t u = 0; u < 3; ++u) {
                if (look.unit[u] >= native::U_Material + 8) continue;
                look.coordinate[u] = coordinateOf(t, look.coordinate[u].source, where, report);
                if (look.coordinate[u].generator == native::Generator::Light) look.flags |= native::LookLit;
            }
            // Unit 0 can divide a coordinate for each pixel: put one there. The other units take it divided at the
            // vertices (two materials of the disc have a second one, on small triangles).
            for (std::uint8_t u = 1; u < 3; ++u)
                if (look.coordinate[u].projective && !look.coordinate[0].projective) {
                    std::swap(look.unit[0], look.unit[u]);
                    std::swap(look.coordinate[0], look.coordinate[u]);
                    for (std::size_t s = 0; s < look.stageCount; ++s)
                        for (const unsigned shift : {0u, 4u, 8u, 16u, 20u, 24u}) {
                            const std::uint32_t code = look.stage[s].source >> shift & 15;
                            const std::uint32_t to = code == 3 ? 3u + u : code == 3u + u ? 3u : code;
                            look.stage[s].source = (look.stage[s].source & ~(15u << shift)) | to << shift;
                        }
                    break;
                }
            const std::string bytes(reinterpret_cast<const char*>(&look), sizeof look);
            const auto at = looks.find(bytes);
            if (at != looks.end()) return at->second;
            return looks[bytes] = w.put(look);
        };
        n.look = add(program);
        if (!t.stages.empty() && t.konstColor.back() == 13) n.shortLook = add(withoutLastStage(program));
        if (!n.look) report.note("no look", where);

        n.mode = t.mode;
        n.hidden = t.cull == 3;
        pixelState(t, n, where, report);
        n.stageCount = std::uint8_t(t.stages.size());
        n.coordinateCount = std::uint8_t(t.coordinates.size());
        n.channelCount = t.channelCount;
        n.hasFog = t.fog.type != 0;
        std::fill(std::begin(n.konstSelect), std::end(n.konstSelect), std::uint8_t(12));
        for (std::size_t i = 0; i < t.konstColor.size() && i < 8; ++i) n.konstSelect[i] = t.konstColor[i];
        const auto color = [](std::uint8_t* to, const Color8& c) { to[0] = c.r, to[1] = c.g, to[2] = c.b, to[3] = c.a; };
        color(n.materialColor, t.materialColor[0]);
        color(n.ambientColor, t.ambientColor[0]);
        for (std::size_t i = 0; i < 4; ++i) {
            n.channel[i] = channelBits(t.channel[i]);
            const Color16& r = t.registers[i];
            n.color[i][0] = r.r, n.color[i][1] = r.g, n.color[i][2] = r.b, n.color[i][3] = r.a;
            color(n.konst[i], t.konst[i]);
        }
        for (std::size_t i = 0; i < 8; ++i) {
            n.image[i] = t.images[i];
            if (!t.matrices[i]) continue;
            const TextureMatrix& x = *t.matrices[i];
            native::TextureMatrix y{};
            y.projection = x.projection;
            y.info = x.info;
            y.center[0] = x.center.x, y.center[1] = x.center.y, y.center[2] = x.center.z;
            y.scaleS = x.scaleS, y.scaleT = x.scaleT;
            y.rotation = x.rotation;
            y.translateS = x.translationS, y.translateT = x.translationT;
            for (std::size_t r = 0; r < 4; ++r)
                for (std::size_t c = 0; c < 4; ++c) y.effect[r][c] = x.effect[r][c];
            n.matrix[i] = w.put(y);
        }
        for (const Program::Merge& e : program.merges) {
            const std::pair pair{t.images[e.color], t.images[e.alpha]};
            if (pair.first >= m.images.size() || pair.second >= m.images.size()) continue;
            const auto [at, fresh] = merged.emplace(pair, std::uint16_t(m.images.size() + mergedImages.size()));
            if (fresh) mergedImages.push_back(pair);
            n.image[e.color] = at->second;
        }
        n.warpImage = 0xFF;
        if (t.indirect.enabled && t.indirect.stages) {
            const auto& o = t.indirect.order[0];
            n.warpImage = o.map;
            n.warpCoordinate = o.coordinate;
            n.warpScaleS = t.indirect.scale[0].s;
            n.warpScaleT = t.indirect.scale[0].t;
            std::array<native::WarpMatrix, 3> x{};
            for (std::size_t i = 0; i < 3; ++i) {
                for (std::size_t c = 0; c < 6; ++c) x[i].value[c / 3][c % 3] = t.indirect.matrix[i].value[c];
                x[i].exponent = t.indirect.matrix[i].exponent;
            }
            n.warpMatrix = w.put(x);
        }
        n.fog.type = t.fog.type;
        n.fog.adjust = t.fog.adjust;
        n.fog.center = t.fog.center;
        n.fog.start = t.fog.start, n.fog.end = t.fog.end, n.fog.nearZ = t.fog.nearZ, n.fog.farZ = t.fog.farZ;
        color(n.fog.color, t.fog.color);
        materials.push_back(n);

        // How the images are used, for their smaller copies.
        if (!n.look) continue;
        native::Look look;
        std::memcpy(&look, w.out.data() + n.look, sizeof look);
        for (std::size_t u = 0; u < 3; ++u) {
            if (look.unit[u] >= native::U_Material + 8) continue;
            const std::uint16_t image = t.images[look.unit[u]];
            if (image >= roles.size()) { // A table without images is for a model that brings them
                if (!m.shapes.empty()) report.note("a look reads an image the material does not have", where);
                continue;
            }
            ImageRole& r = roles[image];
            r.used = true;
            (look.coordinate[u].generator == native::Generator::Light ? r.ramp : r.other) = true;
            r.stepped |= compares(program);
            r.adding |= t.blend.mode == 1 && t.blend.destination == 1;
            r.beyond |= goesBeyond(m, t, std::size_t(&t - m.materials.data()), look.coordinate[u]);
            const AlphaTest& a = t.alphaTest;
            if ((a.compare0 == 6 || a.compare0 == 4) && a.reference0 >= 16) r.cutout = std::max<std::uint8_t>(r.cutout, a.reference0);
        }
    }

    // A model may hold the same image twice: both get the same edge, so that one copy stays enough.
    for (std::size_t i = 0; i < m.images.size(); ++i)
        for (std::size_t k = 0; k < i; ++k)
            if (m.images[i].pixels.size() == m.images[k].pixels.size() && m.images[i].wrapS == m.images[k].wrapS && m.images[i].wrapT == m.images[k].wrapT &&
                m.images[i].pixels == m.images[k].pixels)
                roles[i].beyond = roles[k].beyond = roles[i].beyond | roles[k].beyond;

    // Images. One that no material names is shown by an animation in place of another one.
    std::vector<native::Image> headers;
    const auto addImage = [&](const Image& t, const ImageRole& r, const Image* alphaFrom) {
        ImageUse use;
        use.greyAlone = !alphaFrom && (t.format == src::I4 || t.format == src::I8) && !isRampName(t.name);
        // The expression animation swaps these single-level, linearly filtered images.
        // At 400 x 240 the generated lower levels break up the mouth in the gallery.
        const bool mouth = t.name.starts_with("mouthS3TC.") && t.levels == 1;
        use.levels = !mouth && !r.ramp && !r.stepped && !isRampName(t.name) && !(r.adding && hasFineDetail(t));
        use.cutout = r.cutout;
        use.beyond = std::uint8_t(r.beyond & ((t.wrapS ? 0 : 1) | (t.wrapT ? 0 : 2)));
        if (use.beyond && use.levels && std::min(t.width, t.height) >= 16) report.count("  that go on beyond their edge");
        out.image.push_back(nativeImage(t, use, alphaFrom));
        headers.push_back(out.image.back()->header);
        report.count("images in models");
    };
    for (std::size_t i = 0; i < m.images.size(); ++i) addImage(m.images[i], roles[i], nullptr);
    for (const auto& [c, a] : mergedImages) addImage(m.images[c], roles[c], &m.images[a]);

    out.materials = w.put(materials);
    std::vector<std::uint16_t> ids;
    std::vector<std::string> names, imageNames;
    for (const Material& t : m.materials) ids.push_back(t.source), names.push_back(t.name);
    for (const Image& t : m.images) imageNames.push_back(t.name);
    for (const auto& [c, a] : mergedImages) imageNames.push_back(m.images[c].name + "+" + m.images[a].name);
    out.ids = w.put(ids);
    out.names = putNames(w, names);
    out.images = w.put(headers);
    out.imageNames = putNames(w, imageNames);
    report.count("materials", m.materials.size());
    report.count("looks in files", looks.size());
    return out;
}

// Pixels go to the end of the file. The same pixels are stored once in a file.
void putPixels(Writer& w, const Materials& t) {
    std::map<const NativeImage*, std::uint32_t> placed;
    for (std::size_t i = 0; i < t.image.size(); ++i) {
        const NativeImage* n = t.image[i].get();
        const auto at = placed.find(n);
        std::uint32_t where;
        if (at != placed.end()) where = at->second;
        else {
            where = w.align(native::kGpuAlign);
            w.append(n->pixels.data(), n->pixels.size());
            placed[n] = where;
        }
        const std::uint32_t record = t.images + std::uint32_t(i * sizeof(native::Image));
        w.set(record + std::uint32_t(offsetof(native::Image, data)), std::int32_t(where - record));
    }
}

// ---- Meshes ----

float number(View array, const VertexFormat& f, std::size_t index, unsigned component, unsigned stride) {
    const std::size_t at = index * stride;
    const float unit = 1.f / float(1u << f.fraction);
    switch (f.number) {
    case src::U8: return float(array.u8(at + component)) * unit;
    case src::S8: return float(array.s8(at + component)) * unit;
    case src::U16: return float(array.u16(at + 2 * component)) * unit;
    case src::S16: return float(array.s16(at + 2 * component)) * unit;
    case src::F32: return array.f32(at + 4 * component);
    default: throw FormatError("unknown vertex number type");
    }
}
unsigned numberBytes(std::uint32_t number) { return number == src::F32 ? 4 : number >= src::U16 ? 2 : 1; }

Color8 vertexColor(View array, const VertexFormat& f, std::size_t index) {
    switch (f.number) {
    case src::RGBA8: { const View v = array.sub(index * 4, 4); return {v.u8(0), v.u8(1), v.u8(2), v.u8(3)}; }
    case src::RGB8: { const View v = array.sub(index * 3, 3); return {v.u8(0), v.u8(1), v.u8(2), 255}; }
    case src::RGBX8: { const View v = array.sub(index * 4, 4); return {v.u8(0), v.u8(1), v.u8(2), 255}; }
    case src::RGB565: { const unsigned v = array.u16(index * 2); return {std::uint8_t((v >> 11) * 255 / 31), std::uint8_t((v >> 5 & 63) * 255 / 63), std::uint8_t((v & 31) * 255 / 31), 255}; }
    default: throw FormatError("unknown vertex colour type");
    }
}

struct TextureStep { bool isFloat{}; float step{1}; };

// Texture coordinates become shorts when the step between two of them is far under a texel.
TextureStep textureStep(const Model& m, unsigned set) {
    const VertexFormat* f = m.format(src::Texture0 + set);
    const View a = m.arrays[5 + set];
    if (!f || !a.size) return {};
    if (f->number != src::F32) return {false, 1.f / float(1u << f->fraction)};
    const unsigned parts = f->components ? 2 : 1;
    float largest = 0;
    for (std::size_t i = 0; i + 4 <= a.size; i += 4) {
        const float v = std::fabs(a.f32(i));
        if (v < 1e6f) largest = std::max(largest, v); // The padding behind an array is text
    }
    (void)parts;
    const float step = largest / 32767.f;
    if (step > 1.f / 4096) return {true, 1};
    return {false, std::max(step, 1e-9f)};
}

struct MeshOut {
    std::vector<native::Shape> shapes;
    std::vector<native::Group> groups;
    std::vector<std::uint16_t> matrixTable;
    std::vector<native::Cluster> clusters;
    std::vector<Bytes> vertices;
    std::vector<std::vector<std::uint16_t>> indices;
    std::vector<std::vector<native::SourceIndex>> sources;
};

using Triangle = std::array<std::uint32_t, 3>;

// Cuts triangles in two along the longest side of the box around their middles until every part is small.
// Leaves the parts one after the other in `list`, and their sizes in `parts`.
void splitTriangles(std::vector<Triangle>& list, std::size_t from, std::size_t to, const std::vector<Vec3>& place, std::vector<std::size_t>& parts) {
    if (to - from <= native::kClusterTriangles) {
        parts.push_back(to - from);
        return;
    }
    const auto middle = [&](const Triangle& t, unsigned axis) {
        float s = 0;
        for (const std::uint32_t v : t) s += axis == 0 ? place[v].x : axis == 1 ? place[v].y : place[v].z;
        return s;
    };
    unsigned longest = 0;
    float most = -1;
    for (unsigned axis = 0; axis < 3; ++axis) {
        float lo = 1e30f, hi = -1e30f;
        for (std::size_t i = from; i < to; ++i) lo = std::min(lo, middle(list[i], axis)), hi = std::max(hi, middle(list[i], axis));
        if (hi - lo > most) most = hi - lo, longest = axis;
    }
    const std::size_t half = from + (to - from) / 2;
    std::stable_sort(list.begin() + std::ptrdiff_t(from), list.begin() + std::ptrdiff_t(to), [&](const Triangle& a, const Triangle& b) { return middle(a, longest) < middle(b, longest); });
    splitTriangles(list, from, half, place, parts);
    splitTriangles(list, half, to, place, parts);
}

// Shapes where a triangle seen through another one depends on which came first: these keep the source's order.
std::vector<bool> orderedShapes(const Model& m) {
    std::vector<bool> ordered(m.shapes.size());
    std::size_t material = 0;
    for (const Node& n : m.nodes) {
        if (n.type == 0x11) material = n.value;
        if (n.type != 0x12 || n.value >= m.shapes.size() || material >= m.materials.size()) continue;
        const BlendMode& b = m.materials[material].blend;
        if (b.mode && b.destination != 0 && b.destination != 1) ordered[n.value] = true;
    }
    return ordered;
}

// Shapes whose large triangles have to be divided. The fog of a corner grows with its distance to the side, whichever
// side that is: a sea drawn as a few triangles from horizon to horizon would have the fog of its far corners also in
// front of the eye, where the original works it out for each pixel. Light is worked out at the corners there too, so lit
// shapes stay as they are.
std::vector<bool> foggedShapes(const Model& m) {
    std::vector<bool> fogged(m.shapes.size());
    std::size_t material = 0;
    for (const Node& n : m.nodes) {
        if (n.type == 0x11) material = n.value;
        if (n.type != 0x12 || n.value >= m.shapes.size() || material >= m.materials.size()) continue;
        const Material& t = m.materials[material];
        bool lit = false;
        for (std::size_t c = 0; c < t.channel.size() && c < 2 * std::size_t(t.channelCount); ++c) lit |= t.channel[c].lit != 0;
        fogged[n.value] = t.fog.type && !lit;
    }
    return fogged;
}
constexpr float kFoggedEdge = 8000; // The original's rooms are up to 200,000 units wide, the fog reaches from thousands to 100,000

// The joint above each shape's material in the hierarchy.
std::vector<std::uint16_t> shapeJoints(const Model& m) {
    std::vector<std::uint16_t> joints(m.shapes.size());
    std::uint16_t owner = 0, last = 0; // Of the level: materials and shapes hang on its owner
    std::vector<std::uint16_t> above;
    for (const Node& n : m.nodes) {
        if (n.type == 1) above.push_back(owner), owner = last;
        else if (n.type == 2 && !above.empty()) last = owner, owner = above.back(), above.pop_back();
        else if (n.type == 0x10) last = n.value;
        else if (n.type == 0x12 && n.value < joints.size()) joints[n.value] = owner;
    }
    return joints;
}

MeshOut meshes(const Model& m, const ModelOptions& options, const std::string& path, ConvertReport& report) {
    MeshOut out;
    const std::vector<bool> ordered = orderedShapes(m);
    const std::vector<bool> fogged = foggedShapes(m);
    const std::vector<std::uint16_t> joints = shapeJoints(m);
    const auto poseNumber = [&](std::uint16_t drawMatrix) {
        const DrawMatrix& d = m.drawMatrices.at(drawMatrix);
        return std::uint16_t(d.weighted ? m.joints.size() + d.index : d.index);
    };
    const TextureStep steps[2]{textureStep(m, 0), textureStep(m, 1)};
    const VertexFormat *pf = m.format(src::Position), *nf = m.format(src::Normal), *cf = m.format(src::Color0);
    const VertexFormat* tf[2]{m.format(src::Texture0), m.format(src::Texture0 + 1)};
    if (!pf) throw FormatError("a model without positions");
    for (const Shape& s : m.shapes) {
        native::Shape n{};
        n.matrixKind = s.matrixKind;
        n.joint = joints[std::size_t(&s - m.shapes.data())];
        n.radius = s.radius;
        const Vec3 lo = s.low, hi = s.high;
        n.low[0] = lo.x, n.low[1] = lo.y, n.low[2] = lo.z, n.high[0] = hi.x, n.high[1] = hi.y, n.high[2] = hi.z;
        const bool normal = s.has(src::Normal) && nf && m.arrays[1].size, color = s.has(src::Color0) && cf && m.arrays[3].size;
        const bool texture[2]{s.has(src::Texture0) && tf[0] && m.arrays[5].size, s.has(src::Texture0 + 1) && tf[1] && m.arrays[6].size};
        if (s.has(src::Color1)) report.note("a shape with a second colour", path);
        for (unsigned a = src::Texture0 + 2; a <= src::Texture7; ++a)
            if (s.has(a)) report.note("a shape with a third coordinate", path);
        const bool skin = s.matrixKind == 3;
        n.flags = std::uint16_t((normal ? native::ShapeNormal : 0) | (skin ? native::ShapeSkin : 0) | (color ? native::ShapeColor : 0) |
                                (texture[0] ? native::ShapeTexture0 : 0) | (texture[0] && steps[0].isFloat ? native::ShapeTexture0Float : 0) |
                                (texture[1] ? native::ShapeTexture1 : 0) | (texture[1] && steps[1].isFloat ? native::ShapeTexture1Float : 0));
        n.textureStep[0] = steps[0].step;
        n.textureStep[1] = steps[1].step;
        n.stride = std::uint8_t(12 + (normal || skin ? 8 : 0) + (texture[0] ? (steps[0].isFloat ? 8 : 4) : 0) + (texture[1] ? (steps[1].isFloat ? 8 : 4) : 0) + (color ? 4 : 0));
        n.firstGroup = std::uint16_t(out.groups.size());
        n.firstCluster = std::uint16_t(out.clusters.size());
        const bool keepOrder = options.keepOrder || ordered[std::size_t(&s - m.shapes.data())];

        // A shape with one matrix has its places counted from the middle of its box.
        Vec3 origin{};
        if (s.matrixKind == 0 && !options.keepArrays) {
            Vec3 least{1e30f, 1e30f, 1e30f}, most{-1e30f, -1e30f, -1e30f};
            const unsigned ps = numberBytes(pf->number);
            for (const Packet& p : s.packets)
                for (const Corner& c : p.corners) {
                    const auto at = [&](unsigned k) { return k < 2 || pf->components ? number(m.arrays[0], *pf, c.index[src::Position], k, 3 * ps) : 0.f; };
                    least = {std::min(least.x, at(0)), std::min(least.y, at(1)), std::min(least.z, at(2))};
                    most = {std::max(most.x, at(0)), std::max(most.y, at(1)), std::max(most.z, at(2))};
                }
            if (least.x <= most.x) {
                origin = {(least.x + most.x) / 2, (least.y + most.y) / 2, (least.z + most.z) / 2};
                n.extent[0] = most.x - origin.x, n.extent[1] = most.y - origin.y, n.extent[2] = most.z - origin.z;
            }
        }
        n.origin[0] = origin.x, n.origin[1] = origin.y, n.origin[2] = origin.z;

        Bytes vertices;
        std::vector<std::uint16_t> indices;
        std::vector<native::SourceIndex> sources;
        struct Hash { std::size_t operator()(const std::string& k) const { return std::hash<std::string>{}(k); } };
        std::unordered_map<std::string, std::uint16_t, Hash> known;
        std::vector<std::uint16_t> groupMatrices;
        std::vector<std::uint32_t> groupTriangles;
        // Halves every edge that is too long, whatever triangle it belongs to: neighbours stay joined.
        const auto divide = [&] {
            const auto place = [&](std::uint32_t v) { Vec3 p; std::memcpy(&p, vertices.data() + std::size_t(v) * n.stride, 12); return p; };
            const auto middle = [&](std::uint32_t a, std::uint32_t b) {
                std::string v(n.stride, '\0');
                const std::uint8_t *x = vertices.data() + std::size_t(a) * n.stride, *y = vertices.data() + std::size_t(b) * n.stride;
                std::size_t at = 0;
                const auto half = [&](auto type) {
                    decltype(type) p, q;
                    std::memcpy(&p, x + at, sizeof p), std::memcpy(&q, y + at, sizeof q);
                    if constexpr (std::is_floating_point_v<decltype(type)>) p = (p + q) / 2;
                    else p = decltype(type)((int(p) + int(q)) / 2);
                    std::memcpy(v.data() + at, &p, sizeof p);
                    at += sizeof p;
                };
                for (int k = 0; k < 3; ++k) half(float{});
                if (normal || skin) for (int k = 0; k < 4; ++k) half(std::int16_t{});
                for (unsigned t = 0; t < 2; ++t)
                    if (texture[t]) for (int k = 0; k < 2; ++k) steps[t].isFloat ? half(float{}) : half(std::int16_t{});
                if (color) for (int k = 0; k < 4; ++k) half(std::uint8_t{});
                const auto [found, isNew] = known.emplace(v, std::uint16_t(vertices.size() / n.stride));
                if (isNew) {
                    if (vertices.size() / n.stride >= 65535) throw FormatError("a shape with too many vertices");
                    vertices.insert(vertices.end(), v.begin(), v.end());
                    sources.push_back({});
                }
                return std::uint32_t(found->second);
            };
            const std::vector<std::uint32_t> source = std::move(groupTriangles);
            const std::size_t before = source.size() / 3, most = before + (before <= 64 ? 3000 : 800);
            std::vector<std::uint32_t> out;
            for (float edge = kFoggedEdge;; edge *= 1.25f) { // As fine as the number of triangles allows
                std::vector<std::uint32_t> left(source.rbegin(), source.rend()); // Taken from the end: c, b, a
                const Bytes verticesBefore = vertices;
                const auto knownBefore = known;
                const auto sourcesBefore = sources;
                out.clear();
                while (!left.empty() && out.size() <= 3 * most) {
                    std::uint32_t v[3];
                    for (std::uint32_t& i : v) i = left.back(), left.pop_back();
                    int longest = -1;
                    double length = double(edge) * edge;
                    for (int k = 0; k < 3; ++k) {
                        const Vec3 a = place(v[k]), b = place(v[(k + 1) % 3]);
                        const double x = double(a.x) - b.x, y = double(a.y) - b.y, z = double(a.z) - b.z, d = x * x + y * y + z * z;
                        if (d > length) length = d, longest = k;
                    }
                    if (longest < 0) { out.insert(out.end(), v, v + 3); continue; }
                    const std::uint32_t a = v[longest], b = v[(longest + 1) % 3], c = v[(longest + 2) % 3], h = middle(a, b);
                    left.insert(left.end(), {c, b, h, c, h, a});
                }
                if (out.size() <= 3 * most) break;
                vertices = verticesBefore, known = knownBefore, sources = sourcesBefore;
            }
            if (out.size() > source.size()) {
                report.count("shapes with divided triangles");
                report.count("triangles by division", (out.size() - source.size()) / 3);
                if (std::getenv("WW_DIVIDED")) std::printf("%s shape %zu: %zu triangles became %zu\n", path.c_str(), std::size_t(&s - m.shapes.data()), before, out.size() / 3);
            }
            groupTriangles = std::move(out);
        };
        const auto flush = [&] {
            if (groupTriangles.empty()) { groupMatrices.clear(); known.clear(); return; }
            if (s.matrixKind == 0 && !options.keepArrays && fogged[std::size_t(&s - m.shapes.data())]) divide();
            native::Group g{};
            const auto first = std::uint32_t(indices.size());
            if (s.matrixKind == 0 && groupTriangles.size() > 3 * native::kClusterTriangles) {
                std::vector<Vec3> place(vertices.size() / n.stride);
                for (std::size_t i = 0; i < place.size(); ++i) std::memcpy(&place[i], vertices.data() + i * n.stride, 12);
                std::vector<Triangle> list(groupTriangles.size() / 3);
                std::memcpy(list.data(), groupTriangles.data(), groupTriangles.size() * 4);
                std::vector<std::size_t> parts;
                if (keepOrder)
                    for (std::size_t left = list.size(); left; left -= parts.back()) parts.push_back(std::min<std::size_t>(left, native::kClusterTriangles));
                else splitTriangles(list, 0, list.size(), place, parts);
                std::size_t at = 0;
                groupTriangles.clear();
                for (const std::size_t count : parts) {
                    std::vector<std::uint32_t> run;
                    for (std::size_t i = at; i < at + count; ++i) run.insert(run.end(), list[i].begin(), list[i].end());
                    if (!keepOrder) optimizeTriangles(run);
                    native::Cluster c{};
                    c.firstIndex = first + std::uint32_t(groupTriangles.size());
                    c.indexCount = std::uint32_t(run.size());
                    float least[3]{1e30f, 1e30f, 1e30f}, most[3]{-1e30f, -1e30f, -1e30f};
                    for (const std::uint32_t v : run)
                        for (unsigned k = 0; k < 3; ++k) {
                            const float x = k == 0 ? place[v].x : k == 1 ? place[v].y : place[v].z;
                            least[k] = std::min(least[k], x), most[k] = std::max(most[k], x);
                        }
                    for (unsigned k = 0; k < 3; ++k) c.center[k] = (least[k] + most[k]) / 2, c.extent[k] = most[k] - c.center[k];
                    out.clusters.push_back(c);
                    groupTriangles.insert(groupTriangles.end(), run.begin(), run.end());
                    at += count;
                }
                report.count("clusters", parts.size());
            } else if (!keepOrder) {
                optimizeTriangles(groupTriangles);
            }
            for (const std::uint32_t i : groupTriangles) indices.push_back(std::uint16_t(i));
            g.firstIndex = first;
            g.indexCount = std::uint32_t(groupTriangles.size());
            g.firstMatrix = std::uint16_t(out.matrixTable.size());
            g.matrixCount = std::uint16_t(groupMatrices.size());
            for (const std::uint16_t d : groupMatrices) out.matrixTable.push_back(poseNumber(d));
            out.groups.push_back(g);
            groupTriangles.clear();
            groupMatrices.clear();
            known.clear();
        };
        std::vector<std::uint16_t> slots(10, 0xFFFF); // The original's matrix memory: a packet may keep one of the packet before
        for (const Packet& p : s.packets) {
            for (std::size_t i = 0; i < p.matrices.size() && i < slots.size(); ++i)
                if (p.matrices[i] != 0xFFFF) slots[i] = p.matrices[i];
            std::vector<std::uint16_t> needed;
            for (const Corner& c : p.corners) {
                const std::uint16_t matrix = slots[skin ? c.index[src::PositionMatrix] / 3u % 10 : 0];
                if (matrix == 0xFFFF) throw FormatError("a corner without a matrix");
                if (std::find(needed.begin(), needed.end(), matrix) == needed.end()) needed.push_back(matrix);
            }
            std::size_t fresh = 0;
            for (const auto x : needed) fresh += std::find(groupMatrices.begin(), groupMatrices.end(), x) == groupMatrices.end();
            if (groupMatrices.size() + fresh > (skin ? native::kGroupMatrices : 1u)) flush();
            for (const auto x : needed)
                if (std::find(groupMatrices.begin(), groupMatrices.end(), x) == groupMatrices.end()) groupMatrices.push_back(x);

            std::vector<std::uint32_t> numbers;
            for (const Corner& c : p.corners) {
                std::string v;
                const auto add = [&](const auto& value) { v.append(reinterpret_cast<const char*>(&value), sizeof value); };
                const unsigned ps = numberBytes(pf->number);
                for (unsigned k = 0; k < 3; ++k) add((k < 2 || pf->components ? number(m.arrays[0], *pf, c.index[src::Position], k, 3 * ps) : 0.f) - n.origin[k]);
                if (normal || skin) {
                    for (unsigned k = 0; k < 3; ++k) {
                        const float x = normal ? number(m.arrays[1], *nf, c.index[src::Normal], k, 3 * numberBytes(nf->number)) : 0.f;
                        add(std::int16_t(std::clamp(std::lround(x * float(native::kNormalOne)), -32767l, 32767l)));
                    }
                    const std::uint16_t matrix = slots[skin ? c.index[src::PositionMatrix] / 3u % 10 : 0];
                    add(std::int16_t(3 * (std::find(groupMatrices.begin(), groupMatrices.end(), matrix) - groupMatrices.begin())));
                }
                for (unsigned t = 0; t < 2; ++t) {
                    if (!texture[t]) continue;
                    const unsigned parts = tf[t]->components ? 2 : 1, bytes = numberBytes(tf[t]->number);
                    for (unsigned k = 0; k < 2; ++k) {
                        const float x = k < parts ? number(m.arrays[5 + t], *tf[t], c.index[src::Texture0 + t], k, parts * bytes) : 0.f;
                        if (steps[t].isFloat) add(x);
                        else add(std::int16_t(std::clamp(std::lround(x / steps[t].step), -32768l, 32767l)));
                    }
                }
                if (color) add(vertexColor(m.arrays[3], *cf, c.index[src::Color0]));
                if (options.keepArrays) { // Two corners with equal values may still move apart
                    v.append(reinterpret_cast<const char*>(&c.index[src::Position]), 2);
                    v.append(reinterpret_cast<const char*>(&c.index[src::Normal]), 2);
                }
                const std::size_t count = vertices.size() / n.stride;
                const auto [at, isNew] = known.emplace(v, std::uint16_t(count));
                if (isNew) {
                    if (count >= 65535) throw FormatError("a shape with too many vertices");
                    vertices.insert(vertices.end(), v.begin(), v.begin() + n.stride);
                    sources.push_back({c.index[src::Position], c.index[src::Normal]});
                }
                numbers.push_back(at->second);
            }
            const auto triangle = [&](std::uint32_t a, std::uint32_t b, std::uint32_t c) {
                const std::uint32_t x = numbers[a], y = numbers[b], z = numbers[c];
                if (x == y || y == z || x == z) return;
                groupTriangles.insert(groupTriangles.end(), {x, y, z});
            };
            for (const Primitive& q : p.primitives) {
                const std::uint32_t f = q.first, count = q.count;
                switch (q.kind) {
                case src::Strip:
                    for (std::uint32_t i = 0; i + 2 < count; ++i) (i & 1) ? triangle(f + i + 1, f + i, f + i + 2) : triangle(f + i, f + i + 1, f + i + 2);
                    break;
                case src::Fan:
                    for (std::uint32_t i = 1; i + 1 < count; ++i) triangle(f, f + i, f + i + 1);
                    break;
                case src::Triangles:
                    for (std::uint32_t i = 0; i + 2 < count; i += 3) triangle(f + i, f + i + 1, f + i + 2);
                    break;
                case src::Quads:
                    for (std::uint32_t i = 0; i + 3 < count; i += 4) { triangle(f + i, f + i + 1, f + i + 2); triangle(f + i, f + i + 2, f + i + 3); }
                    break;
                default: report.note("a shape with lines or points", path); break;
                }
            }
        }
        flush();
        // Vertices in the order of their first use: the GPU reads them in runs.
        std::vector<std::uint16_t> place(vertices.size() / n.stride, 0xFFFF);
        Bytes ordered;
        std::vector<native::SourceIndex> orderedSources;
        std::uint16_t next = 0;
        for (std::uint16_t& i : indices) {
            if (place[i] == 0xFFFF) {
                place[i] = next++;
                ordered.insert(ordered.end(), vertices.begin() + std::ptrdiff_t(i) * n.stride, vertices.begin() + std::ptrdiff_t(i + 1) * n.stride);
                orderedSources.push_back(sources[i]);
            }
            i = place[i];
        }
        n.vertexCount = next;
        n.indexCount = std::uint32_t(indices.size());
        n.groupCount = std::uint16_t(out.groups.size() - n.firstGroup);
        if (n.groupCount > 1) { // Too many vertices or matrices for one draw: its groups are its parts
            out.clusters.resize(n.firstCluster);
        }
        n.clusterCount = std::uint16_t(out.clusters.size() - n.firstCluster);
        if (keepOrder) report.count("shapes that keep the source's order of triangles");
        report.count("shapes");
        report.count("groups", n.groupCount);
        report.count("vertices", n.vertexCount);
        report.count("triangles", n.indexCount / 3);
        report.count("vertex bytes", ordered.size());
        out.shapes.push_back(n);
        out.vertices.push_back(std::move(ordered));
        out.indices.push_back(std::move(indices));
        out.sources.push_back(std::move(orderedSources));
    }
    return out;
}

} // namespace

Bytes nativeModel(const Model& m, const ModelOptions& options, const std::string& path, ConvertReport& report) {
    Writer w;
    native::Model h{};
    w.put(h);
    MeshOut mesh = meshes(m, options, path, report);

    h.magic = native::kModelMagic;
    h.version = native::kVersion;
    h.flags = m.flags;
    h.jointCount = std::uint16_t(m.joints.size());
    h.shapeCount = std::uint16_t(m.shapes.size());
    h.materialCount = std::uint16_t(m.materials.size());
    h.drawMatrixCount = std::uint16_t(m.drawMatrices.size());
    h.rigidMatrixCount = std::uint16_t(std::count_if(m.drawMatrices.begin(), m.drawMatrices.end(), [](const DrawMatrix& d) { return !d.weighted; }));
    h.envelopeCount = std::uint16_t(m.envelopes.size());
    h.locked = m.lists;
    for (const Shape& s : m.shapes) h.packetCount += std::uint32_t(s.packets.size());

    std::vector<std::uint16_t> hierarchy; // The game reads it big-endian, as on the disc
    for (const Node& n : m.nodes)
        for (const std::uint16_t v : {n.type, n.value}) hierarchy.push_back(std::uint16_t(v << 8 | v >> 8));
    h.hierarchy = w.put(hierarchy);
    std::vector<native::Joint> joints;
    std::vector<std::string> jointNames;
    for (const Joint& j : m.joints) {
        native::Joint n{};
        n.kind = j.kind;
        n.noParentScale = j.noParentScale;
        n.scale[0] = j.scale.x, n.scale[1] = j.scale.y, n.scale[2] = j.scale.z;
        for (std::size_t i = 0; i < 3; ++i) n.rotation[i] = j.rotation[i];
        n.translation[0] = j.translation.x, n.translation[1] = j.translation.y, n.translation[2] = j.translation.z;
        n.radius = j.radius;
        n.low[0] = j.low.x, n.low[1] = j.low.y, n.low[2] = j.low.z, n.high[0] = j.high.x, n.high[1] = j.high.y, n.high[2] = j.high.z;
        joints.push_back(n);
        jointNames.push_back(j.name);
    }
    h.joints = w.put(joints);
    h.jointNames = putNames(w, jointNames);

    std::vector<std::uint8_t> kinds, sizes;
    std::vector<std::uint16_t> numbers, envelopeJoints;
    std::vector<float> weights;
    for (const DrawMatrix& d : m.drawMatrices) kinds.push_back(d.weighted), numbers.push_back(d.index);
    for (const Envelope& e : m.envelopes) {
        sizes.push_back(std::uint8_t(e.joints.size()));
        envelopeJoints.insert(envelopeJoints.end(), e.joints.begin(), e.joints.end());
        weights.insert(weights.end(), e.weights.begin(), e.weights.end());
    }
    h.drawMatrixKinds = w.put(kinds);
    h.drawMatrixNumbers = w.put(numbers);
    h.envelopeSizes = w.put(sizes);
    h.envelopeJoints = w.put(envelopeJoints);
    h.envelopeWeights = w.put(weights);
    if (!m.envelopes.empty()) {
        std::vector<std::array<float, 12>> inverse = m.inverseBind;
        inverse.resize(m.joints.size());
        h.inverseBind = w.put(inverse);
    }

    const Materials t = putMaterials(w, m, path, report);
    h.materials = t.materials;
    h.materialIds = t.ids;
    h.materialNames = t.names;
    h.images = t.images;
    h.imageNames = t.imageNames;
    h.imageCount = std::uint16_t(t.image.size());

    h.groups = w.put(mesh.groups);
    h.matrixTable = w.put(mesh.matrixTable);
    h.clusters = w.put(mesh.clusters);
    if (options.keepArrays) {
        const auto put = [&](std::size_t array, std::uint32_t attribute, std::uint32_t& count) -> std::uint32_t {
            const VertexFormat* f = m.format(attribute);
            if (!f || !m.arrays[array].size) return 0;
            const unsigned stride = 3 * numberBytes(f->number);
            std::vector<float> v;
            for (std::size_t i = 0; (i + 1) * stride <= m.arrays[array].size; ++i)
                for (unsigned k = 0; k < 3; ++k) v.push_back(number(m.arrays[array], *f, i, k, stride));
            count = std::uint32_t(v.size() / 3);
            return w.put(v);
        };
        h.positions = put(0, src::Position, h.positionCount);
        h.normals = put(1, src::Normal, h.normalCount);
        for (std::size_t i = 0; i < mesh.shapes.size(); ++i) mesh.shapes[i].sources = w.put(mesh.sources[i]);
    }
    h.shapes = w.put(mesh.shapes);
    h.gpuStart = w.align(native::kGpuAlign);
    for (std::size_t i = 0; i < mesh.shapes.size(); ++i) {
        w.align(16);
        mesh.shapes[i].vertices = std::uint32_t(w.out.size());
        w.append(mesh.vertices[i].data(), mesh.vertices[i].size());
        w.align(16);
        mesh.shapes[i].indices = std::uint32_t(w.out.size());
        w.append(mesh.indices[i].data(), mesh.indices[i].size() * 2);
        w.set(h.shapes + std::uint32_t(i * sizeof(native::Shape)), mesh.shapes[i]);
    }
    putPixels(w, t);
    w.align(native::kGpuAlign);
    h.size = std::uint32_t(w.out.size());
    w.set(0, h);
    return std::move(w.out);
}

Bytes nativeTable(const Model& m, const std::string& path, ConvertReport& report) {
    Writer w;
    native::Table h{};
    w.put(h);
    const Materials t = putMaterials(w, m, path, report);
    h.magic = native::kTableMagic;
    h.version = native::kVersion;
    h.materialCount = std::uint16_t(m.materials.size());
    h.imageCount = std::uint16_t(t.image.size());
    h.materials = t.materials;
    h.materialIds = t.ids;
    h.materialNames = t.names;
    h.images = t.images;
    h.imageNames = t.imageNames;
    h.gpuStart = w.align(native::kGpuAlign);
    putPixels(w, t);
    w.align(native::kGpuAlign);
    h.size = std::uint32_t(w.out.size());
    w.set(0, h);
    return std::move(w.out);
}

} // namespace ww::convert
