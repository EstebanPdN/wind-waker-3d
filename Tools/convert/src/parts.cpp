// The drawings that the original keeps inside its programs instead of in files, as native models and images.
//
// Each has a line in one of the two tables below: where its arrays lie in main.dol or in an actor's file, and how a
// corner in its list names them (from the tables of vertex parts in the game's source). The lists are read here, on
// the Mac; the console gets triangles.
#include "archive.hpp"
#include "disc.hpp"
#include "regions.hpp"
#include "native_files.hpp"
#include "native_image.hpp"
#include "native_model.hpp"
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>

namespace ww::convert {
namespace {

// main.dol: an address. An actor's file: an offset in its fifth section.
struct Place {
    const char* file = nullptr;
    std::uint32_t at{}, size{};
};
struct Array {
    Place place;
    std::uint32_t number = src::F32;
    std::uint8_t fraction{};
};
struct DrawnPart {
    const char* name;
    Place list;
    std::vector<VertexUse> uses;     // In the order of a corner's numbers
    Array position, normal, color, texture;
    enum Use {
        Once,
        Bent,                        // The game moves its points: it needs to know which is which
        Many                         // The game draws a field of them: the file holds as many as one draw shall take
    } use = Once;
};
struct ImagePart {
    const char* name;
    Place pixels;
    std::uint8_t format;
    std::uint16_t width, height;
    std::uint8_t wrapS{}, wrapT{};
    std::uint8_t levels = 1;
    Place palette{};
    std::uint8_t paletteFormat{};
    std::uint8_t cutout{};           // The game draws no pixel with an alpha under this
};

constexpr const char* kProgram = "main.dol";
const std::vector<VertexUse> kPlaces{{src::Position, src::Index8}};
const std::vector<VertexUse> kPlant{{src::Position, src::Index8}, {src::Color0, src::Index8}, {src::Texture0, src::Index8}};
const std::vector<VertexUse> kFlat{{src::Position, src::Index8}, {src::Texture0, src::Index8}};
const std::vector<VertexUse> kCloth{{src::Position, src::Index8}, {src::Normal, src::Index8}, {src::Texture0, src::Index8}};

// Points that the game moves, with a place on an image. The normals are the game's.
DrawnPart cloth(const char* name, Place list, Place points, Place coordinates) {
    return {name, list, kCloth, {points}, {}, {}, {coordinates}, DrawnPart::Bent};
}

// The arrays that the drawings of one kind of plant share
struct Plant { Place points, colors, coordinates; };
DrawnPart plant(const char* name, std::uint32_t at, std::uint32_t size, const Plant& p) {
    return {name, {kProgram, at, size}, kPlant, {p.points}, {}, {p.colors, src::RGBA8}, {p.coordinates}, DrawnPart::Many};
}
const Plant kGrass{{kProgram, 0x803797c0, 0x144}, {kProgram, 0x80379904, 0x20}, {kProgram, 0x80379924, 0x48}};
const Plant kForestGrass{{kProgram, 0x80378c00, 0x144}, {kProgram, 0x80378d44, 0x14}, {kProgram, 0x80378d58, 0x48}};
const Plant kFlower{{kProgram, 0x80382aa0, 0x240}, {kProgram, 0x803f6260, 0x8}, {kProgram, 0x80382ce0, 0xd0}};
const Plant kTallFlower{{kProgram, 0x803837a0, 0x150}, {kProgram, 0x803838f0, 0x14}, {kProgram, 0x80383904, 0x120}};
const Plant kGardenFlower{{kProgram, 0x80380ea0, 0xb4c}, {kProgram, 0x803f6258, 0x8}, {kProgram, 0x803819ec, 0x178}};
const Plant kTree{{kProgram, 0x8037a4e0, 0x3cc}, {kProgram, 0x8037a8ac, 0x28}, {kProgram, 0x8037a8d4, 0x80}};
const Plant kBush{{kProgram, 0x8037f600, 0x2e8}, {kProgram, 0x8037f8e8, 0x50}, {kProgram, 0x8037f938, 0x50}};

const std::vector<DrawnPart>& drawnParts() {
    static const std::vector<DrawnPart> parts{
        // Balls and beams of light (d_drawlist)
        {"light_ball", {kProgram, 0x8037b9a0, 0xa7}, kPlaces, {{kProgram, 0x8037b78c, 0x1f8}}, {}, {}, {}, DrawnPart::Many},
        {"light_ball_fine", {kProgram, 0x8037c200, 0x2a8}, kPlaces, {{kProgram, 0x8037bdec, 0x408}}, {}, {}, {}, DrawnPart::Many},
        {"light_beam", {kProgram, 0x8037bc40, 0xf8}, kPlaces, {{kProgram, 0x8037ba48, 0x1e0}}, {}, {}, {}, DrawnPart::Many},
        {"light_box", {kProgram, 0x8037bda0, 0x4a}, kPlaces, {{kProgram, 0x8037bd38, 0x60}}, {}, {}, {}, DrawnPart::Many},
        {"shadow_box", {kProgram, 0x8037c8a0, 0x58}, kPlaces, {{kProgram, 0x8037c7dc, 0xa8}}, {}, {}, {}},
        // Lava (d_magma)
        {"lava_ball", {kProgram, 0x80377aa0, 0x60}, kPlaces, {{kProgram, 0x803778f8, 0x18c}}, {}, {}, {}, DrawnPart::Many},
        // Grass (d_grass), flowers (d_flower), trees (d_tree) and bushes (d_wood), and the spot of shade under them. The
        // sizes are those the game calls the lists with.
        plant("grass", 0x80379980, 0xa0, kGrass),
        plant("grass_cut", 0x80379a40, 0x80, kGrass),
        plant("forest_grass", 0x80378da0, 0xa0, kForestGrass),
        plant("forest_grass_cut", 0x80378e60, 0x80, kForestGrass),
        plant("flower", 0x80382dc0, 0x100, kFlower),
        plant("flower_cut", 0x80382ee0, 0xa0, kFlower),
        plant("tall_flower", 0x80383a40, 0x120, kTallFlower),
        plant("tall_flower_cut", 0x80383b80, 0x80, kTallFlower),
        plant("garden_flower", 0x80381c20, 0x660, kGardenFlower),
        plant("garden_flower_cut", 0x80381b80, 0x80, kGardenFlower),
        plant("tree_leaves", 0x8037aae0, 0x160, kTree),
        plant("tree_trunk", 0x8037ac60, 0xc0, kTree),
        plant("tree_felled", 0x8037a9a0, 0xa0, kTree),
        plant("tree_stump", 0x8037aa60, 0x60, kTree),
        plant("bush", 0x8037f9a0, 0x100, kBush),
        plant("bush_stem", 0x8037fac0, 0xc0, kBush),
        {"plant_shade", {kProgram, 0x8037b020, 0x20}, kFlat, {{kProgram, 0x8037b000, 0xc}, src::S8}, {}, {}, {{kProgram, 0x803f6208, 0x8}, src::S8}, DrawnPart::Many},
        // A link of a chain (d_chain; d_a_hookshot has the same once more)
        {"chain_link", {kProgram, 0x80376ce0, 0x60}, kFlat, {{kProgram, 0x80376be0, 0x90}}, {}, {}, {{kProgram, 0x80376c70, 0x60}}, DrawnPart::Many},
        // Flags, sails and capes
        cloth("goal_flag", {"d_a_goal_flag", 0x23e0, 0x104}, {"d_a_goal_flag", 0x2040, 0x21c}, {"d_a_goal_flag", 0x225c, 0x168}),
        cloth("majuu_flag", {"d_a_majuu_flag", 0xa00, 0x98}, {"d_a_majuu_flag", 0x840, 0xfc}, {"d_a_majuu_flag", 0x93c, 0xa8}),
        cloth("pirate_flag", {"d_a_pirate_flag", 0x240, 0xa4}, {"d_a_pirate_flag", 0x30, 0x12c}, {"d_a_pirate_flag", 0x15c, 0xc8}),
        cloth("pirate_sail", {"d_a_sail", 0x6c0, 0x20f}, {"d_a_sail", 0x30, 0x3f0}, {"d_a_sail", 0x420, 0x2a0}),
        cloth("boat_sail", {kProgram, 0x8038b880, 0x233}, {kProgram, 0x8038b1d8, 0x3fc}, {kProgram, 0x8038b5d4, 0x2a8}),
        cloth("buoy_flag", {"d_a_obj_buoyflag", 0x1880, 0xef}, {"d_a_obj_buoyflag", 0x15c0, 0x1a4}, {"d_a_obj_buoyflag", 0x1764, 0x118}),
        cloth("buoy_pole", {"d_a_obj_buoyflag", 0x500, 0xa7}, {"d_a_obj_buoyflag", 0x440, 0x84}, {"d_a_obj_buoyflag", 0x4c4, 0x38}),
        cloth("mantle", {"d_a_mant", 0xa740, 0x1e8}, {"d_a_mant", 0xa0e0, 0x3cc}, {"d_a_mant", 0xa4ac, 0x288}),
    };
    return parts;
}

constexpr std::uint8_t kC4 = 8, kCmpr = 14;

// Sixteen colours behind the pixels
ImagePart mantle(const char* name, std::uint32_t at) {
    return {name, {"d_a_mant", at, 0x2000}, kC4, 128, 128, 0, 0, 1, {"d_a_mant", at + 0x2000, 0x20}, 2};
}

// Leaves: holes in the image, mirrored to both sides
ImagePart leaves(const char* name, std::uint32_t at, std::uint16_t width, std::uint16_t height, std::uint8_t cutout) {
    return {name, {kProgram, at, std::uint32_t(width * height / 2)}, kCmpr, width, height, 2, 2, 1, {}, 0, cutout};
}

const std::vector<ImagePart>& imageParts() {
    static const std::vector<ImagePart> parts{
        // Plants
        leaves("grass_image", 0x80378fc0, 64, 64, 1),
        leaves("forest_grass_image", 0x80377c00, 64, 128, 1),
        leaves("flower_image", 0x803822a0, 64, 64, 1),
        leaves("tall_flower_image", 0x80382fa0, 64, 64, 1),
        leaves("garden_flower_image", 0x8037fea0, 64, 128, 1),
        leaves("tree_image", 0x80379ce0, 64, 64, 1),
        leaves("bush_image", 0x8037ee00, 64, 64, 129),
        {"plant_shade_image", {kProgram, 0x8037ae00, 0x200}, src::I4, 32, 32, 1, 1},
        {"chain_image", {kProgram, 0x803769e0, 0x200}, kCmpr, 32, 32, 2, 2, 1, {}, 0, 1},
        // The sand that Molgera moves in (d_a_bwdg)
        {"sand_image", {"d_a_bwdg", 0x0, 0x10000}, kCmpr, 512, 256, 2, 2, 1, {}, 0, 128},
        // Flags, capes and curtains
        {"majuu_flag_image", {"d_a_majuu_flag", 0x40, 0x800}, kCmpr, 64, 64},
        {"buoy_flag_image_0", {"d_a_obj_buoyflag", 0x5c0, 0x800}, kCmpr, 64, 64},
        {"buoy_flag_image_1", {"d_a_obj_buoyflag", 0xdc0, 0x800}, kCmpr, 64, 64},
        {"buoy_pole_image", {"d_a_obj_buoyflag", 0x40, 0x400}, kCmpr, 32, 64},
        {"tapestry", {"d_a_obj_tapestry", 0x80, 0x2000}, kCmpr, 128, 128, 1, 1},
        mantle("pg_mantle1", 0x40),
        mantle("tn_boro_b1", 0x2060),
        mantle("tn_boro_k1", 0x4080),
        mantle("tn_boro1", 0x60a0),
        mantle("tn_mantle1", 0x80c0),
    };
    return parts;
}

// ---- Where they lie ----

class Programs {
public:
    explicit Programs(const Disc& disc) : disc_(disc) {
        const Bytes head = disc.read(0x420, 4);
        start_ = View(head).u32(0);
        head_ = disc.read(start_, 0x100);
    }
    Bytes read(const Place& p) {
        if (!p.file) return {};
        if (p.file == std::string(kProgram)) {
            const auto address = disc_.id() == "GZLP01" ? europeanAddress(p.at) : p.at;
            if (!address) throw FormatError("missing PAL address for embedded drawing");
            return dol(address, p.size);
        }
        const Bytes& b = actor(p.file);
        const View v(b);
        const std::uint32_t section = v.u32(v.u32(0x10) + 5 * 8) & ~1u;
        const View data = v.sub(section + p.at, p.size);
        return Bytes(data.data, data.data + data.size);
    }

    Bytes dol(std::uint32_t address, std::uint32_t size) const {
        const View h(head_);
        for (std::size_t i = 0; i < 18; ++i) {
            const std::uint32_t offset = h.u32(4 * i), place = h.u32(0x48 + 4 * i), length = h.u32(0x90 + 4 * i);
            if (address >= place && address - place < length && size <= length - (address - place))
                return disc_.read(std::uint64_t(start_) + offset + address - place, size);
        }
        throw FormatError("no part of main.dol holds the wanted address");
    }

private:
    const Bytes& actor(const std::string& name) { // "d_a_sail"
        if (const auto at = actors_.find(name); at != actors_.end()) return at->second;
        const std::string file = name + ".rel";
        if (const DiscFile* f = disc_.find("/rels/" + file)) return actors_[name] = decoded(disc_.read(*f));
        if (packed_.files.empty()) {
            const DiscFile* f = disc_.find("/res/rels.arc");
            if (!f) f = disc_.find("/rels.arc");
            if (!f) throw FormatError("the disc has no archive of actors");
            packed_ = openArchive(decoded(disc_.read(*f)));
        }
        for (const ArchiveFile& f : packed_.files) {
            if (f.name != file) continue;
            const View v = packed_.data(f);
            return actors_[name] = decoded(Bytes(v.data, v.data + v.size));
        }
        throw FormatError("the disc has no " + file);
    }

    const Disc& disc_;
    std::uint32_t start_{};
    Bytes head_;
    std::map<std::string, Bytes> actors_;
    Archive packed_;
};

// The corners of a list. What sets the original's registers is passed over: a material is written anew in the game's
// source, with the PICA's own stages.
Packet cornersOf(View list, const std::vector<VertexUse>& uses) {
    Packet out;
    out.matrices = {0};
    std::size_t at = 0;
    while (at < list.size) {
        const std::uint8_t code = list.u8(at++);
        if (!code) continue;
        if (code == 0x61) { at += 4; continue; }
        if (code == 0x08) { at += 5; continue; }
        if (code == 0x10) { at += 4 + 4 * (std::size_t(list.u16(at)) + 1); continue; }
        if (code < 0x80 || code >= 0xC0) throw FormatError("an unknown word in a list of corners");
        const std::uint32_t count = list.u16(at);
        at += 2;
        out.primitives.push_back({std::uint8_t(code & 0xF8), std::uint32_t(out.corners.size()), count});
        for (std::uint32_t i = 0; i < count; ++i) {
            Corner c;
            for (const VertexUse& u : uses) {
                if (u.kind == src::Index16) c.index[u.attribute] = list.u16(at), at += 2;
                else c.index[u.attribute] = list.u8(at++); // Also a matrix number, which stands in the list itself
            }
            out.corners.push_back(c);
        }
    }
    return out;
}

constexpr unsigned kManyCorners = 2000;

Bytes drawn(const DrawnPart& p, Programs& programs, ConvertReport& report) {
    // The model's views point into these.
    const Bytes list = programs.read(p.list), position = programs.read(p.position.place), normal = programs.read(p.normal.place), color = programs.read(p.color.place), texture = programs.read(p.texture.place);
    Model m;
    const Packet corners = cornersOf(list, p.uses);
    if (corners.corners.empty()) throw FormatError(std::string(p.name) + ": a list without corners");
    // More in one draw is quicker, but the copies take room: a large shape gets fewer.
    const unsigned copies = p.use == DrawnPart::Many ? std::clamp<unsigned>(kManyCorners / unsigned(corners.corners.size()), 1, native::kGroupMatrices) : 1;
    for (unsigned i = 0; i < copies; ++i) {
        m.joints.push_back({"part", 0, 0, {1, 1, 1}, {}, {}, 0, {}, {}});
        m.drawMatrices.push_back({false, std::uint16_t(i)});
    }
    m.nodes = {{0x10, 0}, {1, 0}, {0x12, 0}, {2, 0}, {0, 0}};
    m.arrays[0] = position, m.arrays[1] = normal, m.arrays[3] = color, m.arrays[5] = texture;
    m.formats = {{src::Position, 1, p.position.number, p.position.fraction}, {src::Normal, 0, p.normal.number, p.normal.fraction}, {src::Color0, 1, p.color.number, 0}, {src::Texture0, 1, p.texture.number, p.texture.fraction}};
    Shape s;
    s.uses = p.uses;
    s.packets.push_back(corners);
    if (p.use == DrawnPart::Many) s.matrixKind = 3;
    for (unsigned i = 1; i < copies; ++i) s.packets.push_back(s.packets[0]), s.packets[i].matrices = {std::uint16_t(i)};
    m.shapes.push_back(std::move(s));
    return nativeModel(m, {.keepArrays = p.use == DrawnPart::Bent, .keepOrder = p.use == DrawnPart::Many}, p.name, report);
}

Bytes picture(const ImagePart& p, Programs& programs) {
    Image t;
    t.name = p.name;
    t.format = p.format;
    t.alphaKind = 2;
    t.width = p.width, t.height = p.height;
    t.wrapS = p.wrapS, t.wrapT = p.wrapT;
    t.minFilter = t.magFilter = 1;
    t.levels = p.levels;
    t.pixels = programs.read(p.pixels);
    t.palette = programs.read(p.palette);
    t.paletteFormat = p.paletteFormat;
    t.paletteEntries = std::uint16_t(t.palette.size() / 2);
    const auto n = nativeImage(t, {.greyAlone = false, .levels = true, .cutout = p.cutout});
    native::Image h = n->header;
    h.data = native::kGpuAlign;
    Bytes out(native::kGpuAlign);
    std::memcpy(out.data(), &h, sizeof h);
    out.insert(out.end(), n->pixels.begin(), n->pixels.end());
    return out;
}

} // namespace

Bytes partsFile(const Disc& disc, ConvertReport& report) {
    Programs programs(disc);
    std::vector<std::pair<std::string, Bytes>> all;
    for (const DrawnPart& p : drawnParts()) all.emplace_back(p.name, drawn(p, programs, report));
    for (const ImagePart& p : imageParts()) all.emplace_back(p.name, picture(p, programs));
    // What the program shows when nothing can be read from the disc any more, and the letters of its first moments.
    const auto stored = [&](std::uint32_t at, std::uint32_t size) { return programs.read({kProgram, at, size}); };
    all.emplace_back("system_font", nativeFont(stored(0x8036ca40, 0x4160), "system_font"));
    all.emplace_back("error_font", nativeFont(stored(0x8033c960, 0x12260), "error_font"));
    all.emplace_back("error_text", stored(0x8033c700, 0x260));
    if (disc.id() == "GZLP01") {
        all.emplace_back("error_de", programs.dol(0x803422e0, 0x2a0));
        all.emplace_back("error_fr", programs.dol(0x80342580, 0x260));
        all.emplace_back("error_es", programs.dol(0x803427e0, 0x240));
        all.emplace_back("error_it", programs.dol(0x80342a20, 0x280));
    }
    all.emplace_back("error_black", nativeFile("error_black.bti", stored(0x8033c6c0, 0x40), report));

    const auto aligned = [](std::size_t n) { return (n + native::kGpuAlign - 1) / native::kGpuAlign * native::kGpuAlign; };
    Bytes out(aligned(sizeof(native::Parts) + all.size() * sizeof(native::Part)));
    for (std::size_t i = 0; i < all.size(); ++i) {
        const auto& [name, bytes] = all[i];
        native::Part p{};
        if (name.size() >= sizeof p.name) throw FormatError(name + ": the name is too long");
        std::memcpy(p.name, name.data(), name.size());
        p.offset = std::uint32_t(out.size());
        std::memcpy(out.data() + sizeof(native::Parts) + i * sizeof p, &p, sizeof p);
        out.insert(out.end(), bytes.begin(), bytes.end());
        out.resize(aligned(out.size()));
    }
    const native::Parts h{native::kPartsMagic, native::kVersion, std::uint16_t(all.size()), std::uint32_t(out.size()), 0};
    std::memcpy(out.data(), &h, sizeof h);
    return out;
}

int writeParts(const Disc& disc, const std::string& path) {
    ConvertReport report;
    const Bytes b = partsFile(disc, report);
    std::ofstream file(path, std::ios::binary);
    file.write(reinterpret_cast<const char*>(b.data()), std::streamsize(b.size()));
    if (!file) throw FormatError("cannot write " + path);
    const auto count = reinterpret_cast<const native::Parts*>(b.data())->count;
    const auto* part = reinterpret_cast<const native::Part*>(b.data() + sizeof(native::Parts));
    for (unsigned i = 0; i < count; ++i) {
        const std::uint8_t* at = b.data() + part[i].offset;
        std::uint32_t magic;
        std::memcpy(&magic, at, 4);
        if (magic == native::kModelMagic) {
            const auto* m = reinterpret_cast<const native::Model*>(at);
            const auto* s = reinterpret_cast<const native::Shape*>(at + m->shapes);
            std::printf("%-24s %2u x %4u vertices, %4u triangles, flags %02X, %u bytes a vertex\n", part[i].name, unsigned(m->drawMatrixCount), unsigned(s->vertexCount / m->drawMatrixCount), unsigned(s->indexCount / 3 / m->drawMatrixCount), s->flags, s->stride);
        } else if (std::string_view(part[i].name).starts_with("error_") || std::string_view(part[i].name) == "system_font") {
            std::printf("%-24s\n", part[i].name);
        } else {
            const auto* t = reinterpret_cast<const native::Image*>(at);
            std::printf("%-24s %4u x %u, format %u, %u levels\n", part[i].name, t->width, t->height, unsigned(t->format), t->levels);
        }
    }
    report.print();
    std::printf("%u parts, %zu bytes\n", count, b.size());
    return 0;
}

} // namespace ww::convert
