// Do both lists that Painter::paintBoth() writes in one walk ask for the same as the two that Painter::paint() writes? Here
// the painter itself runs on the Mac over scenes made up at random; the device is only addresses. The console compares the
// same way over the game's own steps in a build with WW_CHECK_PAIRS.
//
//   c++ -std=c++20 -O1 -fsanitize=address,undefined -fno-sanitize=alignment -DWW_CHECK_PAIRS -ISource/render/include -ISource/render/src -IBuild/3ds/shaders
//       Tools/checks/pairs.cpp Source/render/src/painter.cpp Source/render/src/check_lists.cpp -o Build/tmp/pairs && Build/tmp/pairs [scenes [first [hd|hd-packed|hd-normals]]]
#include "check_lists.hpp"
#include "painter.hpp"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <random>
#include <string_view>

using namespace render;
namespace render::device {
const Target kPicture{0x18000000, 0x18300000, 256, 400}, kOutlines{0x18100000, 0x18300000, 256, 512, 0x40000}, kMistAt{0x18180000, 0x18300000, 64, 128};
const Target kCopyAt[3]{{0x18200000, 0x18300000, 128, 256}, {0x18200000, 0x18300000, 256, 512}, {0x18200000, 0x18300000, 256, 512}};
const Target& screen() { return kPicture; }
const Target& silhouettes() { return kOutlines; }
void* silhouettePlace() { return reinterpret_cast<void*>(std::uintptr_t(kOutlines.color)); }
const Target& sun() {
    static const Target target{0x18400000, kPicture.depth, kSunSize, kSunSize};
    return target;
}
const Target& glow(unsigned n) {
    static const Target targets[kGlows]{
        {0x18500000, kPicture.depth, 128, 256}, {0x18520000, kPicture.depth, 64, 128},
        {0x18528000, kPicture.depth, 64, 128}, {0x18530000, kPicture.depth, 128, 256}};
    return targets[n];
}
const Target& mist() { return kMistAt; }
const Target& copyTarget(unsigned c) { return kCopyAt[c]; }
u32 physical(const void* p) { return 0x20000000 | (u32(std::uintptr_t(p)) & 0x0FFFFFFF); }
} // namespace render::device
namespace render {
void VideoMemory::begin(unsigned) {}
u32 VideoMemory::aside(u32) { return 0; } // No spare video memory in the host fixture
void VideoMemory::give(u32, u32) {}
u32 VideoMemory::image(const void* p, u32, bool) { return device::physical(p); }
u32 VideoMemory::mesh(const void* p, u32) { return device::physical(p); }
}

namespace {
std::mt19937 gRandom;
unsigned pick(unsigned n) { return unsigned(gRandom() % n); }
bool chance(unsigned percent) { return pick(100) < percent; }
float real(float low, float high) { return low + (high - low) * float(gRandom() & 0xFFFFFF) / float(0xFFFFFF); }

// Not the derived ones, which these looks do not make.
std::uint8_t parameter() { const unsigned n = pick(64); return std::uint8_t(n < 52 ? n : n + 12); }

Matrix place(float reach, bool crooked) {
    const float a = real(0, 6.28f), b = real(-1.5f, 1.5f), ca = std::cos(a), sa = std::sin(a), cb = std::cos(b), sb = std::sin(b);
    Matrix m{{{ca, sa * sb, sa * cb, real(-reach, reach)}, {0, cb, -sb, real(-reach, reach)}, {-sa, ca * sb, ca * cb, real(-reach, reach)}}};
    if (crooked) for (auto& r : m.m) r[1] *= 2.5f;
    return m;
}
Matrix near(const Matrix& a) {
    Matrix m = a;
    for (auto& r : m.m) r[3] += real(-60, 60);
    return m;
}

struct Scene {
    alignas(128) std::uint8_t file[65536]{};
    std::vector<std::uint8_t> memory = std::vector<std::uint8_t>(1 << 20);
    Record record;
    native::Look looks[12]{};
    native::Image *images[8]{};
    std::vector<Surface> surfaces = std::vector<Surface>(24);
    std::vector<Pose> poses;
    std::vector<std::vector<Matrix>> matrices;
    std::vector<std::vector<std::uint8_t>> even;
    Matrix textures[6];
    Light lights[4]{};
    native::Model* model{};
    unsigned shapes{};

    template <class T> T* at(std::size_t offset) { return reinterpret_cast<T*>(file + offset); }

    Scene() {
        for (unsigned i = 0; i < 8; ++i) {
            auto* t = images[i] = at<native::Image>(i * 32);
            constexpr native::PixelFormat formats[]{native::PixelFormat::RGBA8, native::PixelFormat::L8, native::PixelFormat::ETC1, native::PixelFormat::LA8, native::PixelFormat::L4};
            t->format = formats[pick(5)];
            t->widthLog2 = std::uint8_t(3 + pick(5)), t->heightLog2 = std::uint8_t(3 + pick(5));
            t->width = std::uint16_t(1 + pick(1u << t->widthLog2)), t->height = std::uint16_t(1 + pick(1u << t->heightLog2));
            t->flags = i == 7 ? native::ImageFrame : std::uint8_t(pick(4) * 2);
            t->picture = std::uint8_t(pick(3));
            t->wrapS = std::uint8_t(pick(3)), t->wrapT = std::uint8_t(pick(3));
            t->levels = std::uint8_t(1 + pick(3)), t->minFilter = std::uint8_t(pick(6)), t->magFilter = 1, t->dataSize = 128;
            t->data = std::int32_t(1024 + 128 * i) - std::int32_t(i * 32);
        }
        for (auto& l : looks) {
            l.stageCount = std::uint8_t(1 + pick(6));
            l.flags = chance(20) ? native::LookFogInPrimary : 0;
            l.bufferUpdate = std::uint8_t(pick(256));
            for (unsigned u = 0; u < 3; ++u) {
                l.unit[u] = chance(40) ? std::uint8_t(native::U_None) : chance(20) ? std::uint8_t(native::U_FogRamp) : std::uint8_t(u);
                constexpr native::Generator from[]{native::Generator::Texture0, native::Generator::Texture1, native::Generator::Position, native::Generator::Normal, native::Generator::Light,
                                                   native::Generator::Constant, native::Generator::Screen};
                l.coordinate[u] = {from[pick(7)], 0, std::uint8_t(pick(2)), 0};
            }
            for (unsigned c = 0; c < 4; ++c) l.low[c] = std::uint8_t(pick(12)), l.high[c] = parameter(), l.select[c] = std::uint8_t(chance(70) ? c : pick(5)), l.bufferColor[c] = parameter();
            for (auto& s : l.stage) s = {std::uint32_t(gRandom() & 0x0FFF0FFF), std::uint32_t(gRandom() & 0x222333), std::uint32_t(gRandom() & 0x70007), pick(3), {parameter(), 0, 1, parameter()}};
        }
        for (auto& m : textures) m = place(1, false);
        for (auto& l : lights) for (unsigned i = 0; i < 4; ++i) l.color[i] = real(0, 1), l.place[i % 3] = real(-900, 900);
        for (auto& s : surfaces) {
            s.look = &looks[pick(12)];
            for (unsigned u = 0; u < 3; ++u) s.image[u] = chance(85) ? images[pick(8)] : nullptr, s.texture[u] = chance(50) ? &textures[pick(6)] : nullptr;
            for (auto& l : s.light) l = chance(70) ? &lights[pick(4)] : nullptr;
            for (auto& r : s.colors.color) for (auto& c : r) c = std::int16_t(int(pick(500)) - 100);
            for (auto& c : s.colors.material) c = std::uint8_t(pick(256));
            for (auto& c : s.colors.ambient) c = std::uint8_t(pick(256));
            s.pixel = {native::alphaWord(native::Compare(pick(8)), pick(256)), native::kBlending, chance(50) ? native::kNoBlend : 0x76760000u, 0,
                       native::depthWord(native::Compare(pick(8)), pick(32) << 8), pick(3)};
            s.fogStart = real(0, 500), s.fogEnd = chance(60) ? s.fogStart + real(1, 900) : s.fogStart;
            for (auto& c : s.channel) c = std::uint16_t(pick(8) | pick(4) << 8);
            s.worldTextures = std::uint8_t(pick(8)), s.fogRound = chance(50);
            s.marks = chance(70) ? Marks::None : Marks(pick(8)), s.mark = std::uint8_t(pick(8));
        }
        // A pose: matrices of the step and perhaps of the one before.
        matrices.reserve(60), even.reserve(30);
        for (unsigned i = 0; i < 30; ++i) {
            const unsigned count = chance(6) ? 900 : 24;
            auto& now = matrices.emplace_back();
            auto& kinds = even.emplace_back();
            for (unsigned n = 0; n < count; ++n) kinds.push_back(std::uint8_t(chance(80))), now.push_back(place(chance(50) ? 400 : 4000, !kinds.back()));
            auto& before = matrices.emplace_back();
            for (const Matrix& m : now) before.push_back(chance(20) ? m : near(m));
        }
        for (unsigned i = 0; i < 30; ++i)
            poses.push_back({matrices[2 * i].data(), chance(60) ? matrices[2 * i + 1].data() : nullptr, chance(70) ? even[i].data() : nullptr, std::uint16_t(matrices[2 * i].size()), chance(20), chance(15), 0, 0});

        model = at<native::Model>(8192);
        model->shapes = 512, model->groups = 4096, model->matrixTable = 6144, model->clusters = 8192, model->drawMatrixCount = std::uint16_t(1 + pick(20));
        shapes = 16;
        auto* shape = reinterpret_cast<native::Shape*>(file + 8192 + 512);
        auto* group = reinterpret_cast<native::Group*>(file + 8192 + 4096);
        auto* table = reinterpret_cast<std::uint16_t*>(file + 8192 + 6144);
        auto* cluster = reinterpret_cast<native::Cluster*>(file + 8192 + 8192);
        for (unsigned i = 0; i < 64; ++i) table[i] = std::uint16_t(pick(24));
        unsigned groups = 0, clusters = 0;
        for (unsigned i = 0; i < shapes; ++i) {
            native::Shape& s = shape[i];
            const bool skin = chance(30);
            s.matrixKind = skin ? 3 : std::uint8_t(pick(3));
            s.stride = 32, s.flags = std::uint16_t(pick(128) & ~2u) | (skin ? 2 : 0);
            s.vertices = 20000 + 128 * i, s.vertexCount = 4, s.indices = 30000 + 256 * i;
            s.firstGroup = std::uint16_t(groups), s.groupCount = chance(70) ? 1 : 3;
            s.textureStep[0] = real(0.001f, 1), s.textureStep[1] = real(0.001f, 1);
            for (unsigned k = 0; k < 3; ++k) s.origin[k] = real(-200, 200), s.extent[k] = skin || chance(10) ? 0 : real(10, 300);
            s.joint = std::uint16_t(pick(24));
            s.firstCluster = std::uint16_t(clusters), s.clusterCount = !skin && chance(50) ? 6 : 0;
            s.indexCount = 6 * 30 * s.groupCount;
            for (unsigned k = 0; k < s.groupCount; ++k) group[groups++] = {k * 180, 180, std::uint16_t(pick(40)), std::uint16_t(skin ? 1 + pick(20) : 1)};
            for (unsigned k = 0; k < s.clusterCount; ++k) {
                auto& c = cluster[clusters++];
                c.firstIndex = 30 * k, c.indexCount = 30;
                for (unsigned n = 0; n < 3; ++n) c.center[n] = real(-200, 200), c.extent[n] = real(5, 60);
            }
        }
        record.place(memory.data(), memory.size());
        fill();
    }
    template <class E> E* add(Kind k) { return record.add<E>(k); }
    void camera(bool flat) {
        auto* eye = static_cast<Eye*>(record.bytes(sizeof(Eye)));
        *eye = {};
        eye->view = flat ? kUnitView : place(300, false);
        eye->before = chance(20) ? eye->view : near(eye->view);
        eye->flat = flat, eye->moves = !flat && chance(80);
        const float w = real(0.8f, 1.6f);
        const float p[4][4]{{w, 0, 0, 0}, {0, w * 5 / 3, 0, 0}, {0, 0, 0.001f, 1}, {0, 0, -1, 0}}, o[4][4]{{0.005f, 0, 0, -1}, {0, 0.008f, 0, -1}, {0, 0, 1, 0}, {0, 0, 0, 1}};
        std::memcpy(eye->projection, flat ? o : p, sizeof p);
        std::memcpy(eye->projectionBefore, eye->projection, sizeof p);
        if (chance(30)) eye->projectionBefore[0][0] *= 1.1f, eye->projectionBefore[1][1] *= 1.1f;
        add<CameraEntry>(Kind::Camera)->eye = eye;
    }
    static constexpr Matrix kUnitView{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}}};
    void things(unsigned count, bool small) {
        for (unsigned i = 0; i < count; ++i) {
            const Surface* s = &surfaces[pick(chance(50) ? 4 : 24)];
            const Pose* p = &poses[pick(30)];
            if (const unsigned what = pick(100); what < 60 || (small && what < 80)) {
                auto* e = add<MeshEntry>(what < 54 ? Kind::Mesh : Kind::Copies);
                e->shape = std::uint16_t(e->kind == Kind::Mesh ? pick(shapes) : 0), e->surface = s, e->pose = p, e->model = model;
            } else if (what < 85) {
                auto* e = add<BatchEntry>(!small && what > 82 ? Kind::Mist : Kind::Batch);
                const bool own = chance(60);
                e->flags = own ? MovingVertex::kFlags : Vertex::kFlags, e->stride = own ? sizeof(MovingVertex) : sizeof(Vertex);
                e->surface = s, e->pose = p, e->vertices = file + 40000 + 32 * pick(100), e->count = 4 * (1 + pick(5000)), e->primitive = Primitive(pick(4));
                e->indices = chance(30) ? reinterpret_cast<std::uint16_t*>(file + 50000 + 32 * pick(100)) : nullptr;
            } else if (small) continue;
            else if (what < 89) camera(chance(40));
            else if (what < 92) {
                auto* e = add<ViewportEntry>(Kind::Viewport);
                *static_cast<ViewportEntry*>(e) = {{e->next, e->kind}, 0, 0, chance(70) ? 400.f : 200.f, chance(70) ? 240.f : 120.f};
            } else if (what < 94) {
                auto* e = add<ScissorEntry>(Kind::Scissor);
                e->x = e->y = 10, e->width = e->height = std::int16_t(chance(50) ? 0 : 100);
            } else if (what < 98) {
                auto* e = add<CopyEntry>(Kind::Copy);
                e->copy = Copy(pick(3)), e->keep = chance(50), e->looked = e->shown = false, e->x = e->y = 0, e->width = 400, e->height = 240;
            } else {
                auto* e = add<ReadEntry>(Kind::Read);
                e->to = file, e->first = 0, e->columns = std::uint16_t(chance(50) ? 8 : 0);
            }
        }
    }
    void fill() {
        camera(chance(20));
        things(pick(40), false);
        if (chance(70)) {
            for (unsigned n = 0, last = 1 + pick(6); n < last; ++n) {
                add<SilhouetteEntry>(Kind::Silhouette)->number = std::uint8_t(n);
                camera(true);
                things(pick(12), true);
            }
            add<SilhouetteEntry>(Kind::Silhouette)->number = kSilhouettes;
            camera(false);
        }
        things(100 + pick(200), false);
    }
};
} // namespace

int main(int count, char** words) {
    const unsigned scenes = count > 1 ? unsigned(std::atoi(words[1])) : 300, first = count > 2 ? unsigned(std::atoi(words[2])) : 0;
    constexpr std::size_t kRoom = 1 << 20;
    std::vector<u32> memory[3]{std::vector<u32>(kRoom), std::vector<u32>(kRoom), std::vector<u32>(kRoom)};
    alignas(128) static std::uint8_t pixels[4096];
    const std::string_view mode = count > 3 ? words[3] : "";
    const bool hd = mode == "hd" || mode == "hd-packed" || mode == "hd-normals";
    if (mode == "hd-packed") render::gHdTry = 48;
    static native::Image fixedImages[17]{};
    for (auto& t : fixedImages) t.widthLog2 = t.heightLog2 = 3, t.width = t.height = 8, t.data = std::int32_t(reinterpret_cast<std::intptr_t>(pixels) - reinterpret_cast<std::intptr_t>(&t));
    Fixed fixed;
    fixed.entry[0] = 0, fixed.entry[1] = 300;
    fixed.silhouettes = &fixedImages[0], fixed.mist = &fixedImages[1], fixed.fogRamp = &fixedImages[2], fixed.white = &fixedImages[3];
    for (unsigned i = 0; i < 3; ++i) fixed.copies[i] = &fixedImages[4 + i], fixed.picture[i] = &fixedImages[7 + i];
    static Vertex quad[4];
    static u16 quads[16];
    fixed.screenQuad = quad, fixed.quads = quads;
    if (hd) {
        fixed.wide = &fixedImages[10];
        fixed.slowRamp = &fixedImages[11];
        fixed.sun = &fixedImages[12];
        for (unsigned i = 0; i < device::kGlows; ++i) fixed.glow[i] = &fixedImages[13 + i];
    }
    auto painter = std::make_unique<Painter>(fixed);
    unsigned long drawings = 0, faults = 0, stretched = 0, parts = 0, full[2]{}, both[2]{};
    double together = 0, apart = 0;
    using Clock = std::chrono::steady_clock;
    const auto since = [](Clock::time_point t) { return std::chrono::duration<double, std::milli>(Clock::now() - t).count(); };
    for (unsigned n = first; n < first + scenes; ++n) {
        const void* streams[16]{};
        gRandom.seed(n);
        const auto scene = std::make_unique<Scene>();
        if (hd) {
            auto& h = scene->record.hd;
            h.gain = 0.4f;
            h.threshold = 0.8f;
            h.glow = 0.3f;
            h.corners = 0.8f;
            h.slowFog = true;
            h.way[1] = -0.8f;
            h.way[2] = 0.6f;
            h.reach = 1200;
            h.close = 130;
            for (float& c : h.tint) c = 1;
            for (auto& s : scene->surfaces) if (s.pixel.blend == native::kNoBlend) s.pixel.blend = native::kCover;
            if (mode == "hd-normals") {
                for (unsigned i = 0; i < 6; ++i) {
                    auto& l = scene->looks[i];
                    l = {};
                    l.stageCount = 1;
                    l.unit[0] = l.unit[1] = l.unit[2] = native::U_None;
                    for (unsigned c = 0; c < 3; ++c) {
                        l.low[c] = native::P_Color + c;
                        l.high[c] = native::P_Konst + c;
                        l.select[c] = c;
                    }
                }
                for (auto& s : scene->surfaces)
                    s.pixel.alphaTest = native::alphaWord(native::Compare::Always, 0);
                const auto* shape = reinterpret_cast<const native::Shape*>(scene->file + 8192 + scene->model->shapes);
                for (unsigned i = 0; i < scene->shapes; ++i)
                    if (!(shape[i].flags & (native::ShapeNormal | native::ShapeSkin))) streams[i] = pixels + i * 128;
                for (auto& pose : scene->poses) pose.still = true, pose.shadowNormals = streams;
            }
            scene->add<BrightenEntry>(Kind::Brighten)->glow = true;
        }
        if (scene->record.lost) { std::printf("scene %u does not fit\n", n); return 1; }
        Words before(memory[2].data(), memory[2].data() + kRoom); // What a copy covers is known from the picture before
        painter->check = Painter::Check::None;
        painter->paint(scene->record, false, true, before);
        for (const bool everything : {true, false}) {
            painter->check = everything ? Painter::Check::Everything : Painter::Check::None;
            Words w[3];
            const auto clean = [&](unsigned i) { w[i] = Words(memory[i].data(), memory[i].data() + kRoom); };
            clean(0), clean(1);
            Count pair[2];
            auto t = Clock::now();
            painter->paintBoth(scene->record, w[0], w[1], pair);
            together += since(t);
            for (unsigned k = 0; k < 2; ++k) {
                clean(2);
                t = Clock::now();
                const Count one = painter->paint(scene->record, !k, !k, w[2]);
                apart += since(t);
                char line[160]{};
                if (one.overflow || pair[k].overflow) { std::printf("scene %u: too long\n", n); return 1; }
                if (everything) {
                    if ((!clearsScreen(w[k].data(), w[k].size(), device::screen().color) ||
                         !clearsScreen(w[2].data(), w[2].size(), device::screen().color)) && faults++ < 20)
                        std::printf("scene %u, list %u: missing or clipped LCD clear\n", n, k);
                    const ListsDiffer d = compareLists(w[k].data(), w[k].size(), w[2].data(), w[2].size(), line, sizeof line);
                    drawings += d.drawings, stretched += d.stretched;
                    if (d.different && faults++ < 20) std::printf("scene %u, list %u: %u differences, %s\n", n, k, d.different, line);
                    if (one.parts != pair[k].parts && faults++ < 20) std::printf("scene %u, list %u: %u parts, not %u\n", n, k, pair[k].parts, one.parts);
                    std::size_t words = 0;
                    for (unsigned p = 0; p < pair[k].parts && p < one.parts; ++p) {
                        const auto &a = pair[k].part[p], &b = one.part[p];
                        ++parts;
                        if ((a.copy != b.copy || a.second != b.second || a.to != b.to || a.columns != b.columns || a.words != w[k].data() + words || a.count % 4 || a.words[a.count - 1] != 0x000F0010) && faults++ < 20)
                            std::printf("scene %u, list %u: part %u is not the same\n", n, k, p);
                        words += a.count;
                    }
                    if (words != w[k].size() && faults++ < 20) std::printf("scene %u, list %u: %zu words in parts of %zu\n", n, k, words, w[k].size());
                } else {
                    full[k] += one.draws, both[k] += pair[k].draws;
                    if (const unsigned missing = missingDrawings(w[2].data(), w[2].size(), w[k].data(), w[k].size()); missing && faults++ < 20)
                        std::printf("scene %u, list %u: %u drawings are missing\n", n, k, missing);
                }
            }
        }
    }
    std::printf("%u scenes, %lu drawings and %lu lists compared, %lu faults; %lu took the exact way for normals.\n", scenes, drawings, parts, faults, stretched);
    std::printf("Left out what is outside: %lu and %lu drawings one by one, %lu together (of a list). %.0f ms together, %.0f one by one.\n", full[0], full[1], both[0], together, apart);
    return faults != 0;
}
