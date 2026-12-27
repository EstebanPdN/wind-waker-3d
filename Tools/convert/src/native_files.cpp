#include "native_files.hpp"
#include "archive.hpp"
#include "native_image.hpp"
#include <cmath>
#include <algorithm>
#include <cctype>
#include <cstring>
#include <map>
#include <regex>

namespace ww::convert {
namespace {

constexpr std::size_t kAlign = native::kGpuAlign;
std::size_t up(std::size_t v, std::size_t to = kAlign) { return (v + to - 1) / to * to; }
void put16(Bytes& b, std::size_t at, unsigned v) { b.at(at) = std::uint8_t(v >> 8), b.at(at + 1) = std::uint8_t(v); }
void put32(Bytes& b, std::size_t at, std::size_t v) { put16(b, at, unsigned(v >> 16) & 0xFFFF), put16(b, at + 2, unsigned(v) & 0xFFFF); }
void fill(Bytes& b, std::size_t to) { b.resize(up(b.size(), to)); }

// A record at `at` of the file, its pixels at the end.
void place(Bytes& b, std::size_t at, const NativeImage& n) {
    fill(b, kAlign);
    native::Image h = n.header;
    h.data = std::int32_t(b.size() - at);
    std::memcpy(&b.at(at), &h, sizeof h);
    b.insert(b.end(), n.pixels.begin(), n.pixels.end());
    fill(b, 0x20);
}

NativeImage drawnByHand(const Image& t, bool exact, std::uint8_t beyond = 0) {
    ImageUse use;
    use.levels = true;
    use.beyond = std::uint8_t(beyond & ((t.wrapS ? 0 : 1) | (t.wrapT ? 0 : 2)));
    use.exact = exact;
    use.halved = t.levels == 1 && std::max(t.width, t.height) > 512 && std::min(t.width, t.height) > 8;
    NativeImage n = *nativeImage(t, use);
    n.header.alpha = t.alphaKind;    // The game asks whether an image counts as transparent
    return n;
}
Bytes alone(const NativeImage& n) {
    Bytes b(sizeof(native::Image));
    place(b, 0, n);
    return b;
}

// ---- The pictures that small maps are put together from ----

Bytes mapTiles(const Image& t) {
    const Pixels p = decode(t);
    if (p.width != 128) throw FormatError("a map's tiles are 128 texels wide");
    const unsigned rows = (p.height + 7u) / 8;
    NativeImage n;
    n.header.width = t.width, n.header.height = t.height;
    n.header.format = native::PixelFormat::RGBA8;
    n.header.alpha = t.alphaKind;
    n.header.flags = native::ImageTiles;
    n.header.levels = 1;
    n.pixels.resize(std::size_t(rows) * 16 * 64);
    for (unsigned tile = 0; tile < rows * 16; ++tile)
        for (unsigned y = 0; y < 4; ++y)
            for (unsigned x = 0; x < 4; ++x) {
                unsigned sum[4]{};
                for (unsigned k = 0; k < 4; ++k) {
                    const unsigned sx = tile % 16 * 8 + 2 * x + (k & 1), sy = std::min<unsigned>(tile / 16 * 8 + 2 * y + (k >> 1), p.height - 1u);
                    const Color8& c = p.at[std::size_t(sy) * p.width + sx];
                    sum[0] += c.r * c.a, sum[1] += c.g * c.a, sum[2] += c.b * c.a, sum[3] += c.a;
                }
                std::uint8_t* to = &n.pixels[std::size_t(tile) * 64 + native::texelIndex(x, 3 - y, 8) * 4];
                to[0] = std::uint8_t((sum[3] + 2) / 4);
                for (unsigned k = 0; k < 3; ++k) to[3 - k] = std::uint8_t((sum[k] + 510) / 1020);
            }
    n.header.dataSize = std::uint32_t(n.pixels.size());
    return alone(n);
}

// The floors of a dungeon's chart: the palette's colour names the room.
Bytes mapNumbers(const Image& t) {
    static constexpr std::uint16_t kColor[16]{0x0000, 0x8218, 0x821F, 0x83E8, 0x83F0, 0x83FF, 0xC3E0, 0xC3F0, 0xC3FF, 0xFC00, 0xFE10, 0xFE18, 0xFE1F, 0xFFE0, 0xFFF0, 0xFFFF};
    if (t.format != src::C4) throw FormatError("a chart's floor has a palette of sixteen colours");
    const View palette(t.palette), v(t.pixels);
    NativeImage n;
    n.header.width = t.width, n.header.height = t.height;
    n.header.format = native::PixelFormat::L8;
    n.header.flags = native::ImageNumbers;
    n.header.levels = 1;
    n.pixels.resize(std::size_t(t.width) * t.height);
    const unsigned across = (t.width + 7u) / 8;
    for (unsigned y = 0; y < t.height; ++y)
        for (unsigned x = 0; x < t.width; ++x) {
            const std::uint8_t two = v.u8((std::size_t(y / 8) * across + x / 8) * 32 + (y & 7) * 4 + (x & 7) / 2);
            const unsigned color = palette.u16((x & 1 ? two & 15 : two >> 4) * 2u);
            const auto* at = std::find(std::begin(kColor), std::end(kColor), color);
            n.pixels[std::size_t(y) * t.width + x] = std::uint8_t(at == std::end(kColor) ? 0 : at - kColor);
        }
    n.header.dataSize = std::uint32_t(n.pixels.size());
    return alone(n);
}

Bytes imageFile(const std::string& name, View v, ConvertReport& report) {
    static const std::regex kTiles("m[0-9]+\\.bti", std::regex::icase), kNumbers("dmap[0-9]+\\.bti", std::regex::icase);
    const Image t = readImage(v, 0, name);
    if (std::regex_match(name, kTiles)) return report.count("  map tiles"), mapTiles(t);
    if (std::regex_match(name, kNumbers)) return report.count("  chart floors"), mapNumbers(t);
    // The ramps of the toon shading are read as numbers: compressed again their first row and column would change.
    const bool ramp = name == "clothtoon.bti" || name == "toonex.bti";
    report.count("  images on their own");
    return alone(drawnByHand(t, ramp || t.format != src::CMPR));
}

// Images without a record of their own, by the size that the game's code knows.
Bytes rawImage(const std::string& name, View v) {
    Image t;
    t.name = name;
    t.format = name.ends_with(".i4") ? src::I4 : src::I8;
    t.width = t.height = name.ends_with(".i4") ? 128 : 64;
    t.alphaKind = 1, t.minFilter = t.magFilter = 1, t.levels = 1;
    const std::size_t size = levelBytes(t.format, t.width, t.height);
    const View p = v.sub(0, size);
    t.pixels.assign(p.data, p.data + p.size);
    return alone(drawnByHand(t, true));
}

// ---- Particles ----

// Whether an emitter's particles show their image beyond its edge: laid out more than once, or moved, stretched or
// turned (JPABaseShapeData). Bits as in ImageUse::beyond.
std::uint8_t goesBeyond(View shape) {
    std::uint8_t out = 0;
    for (unsigned i = 0; i < 2; ++i) {
        const auto value = [&](unsigned at) { return shape.f32(at + 4 * i); };
        bool moved = value(0x28) > 1.02f;
        if (shape.u32(0) >> 24 & 1) moved |= value(0x30) != 0 || std::fabs(value(0x38) - 1) > 0.02f || value(0x40) != 0 || value(0x48) != 0 || shape.f32(0x50) != 0;
        out |= std::uint8_t(moved ? 1u << i : 0u);
    }
    return out;
}

Bytes particleFile(View v, ConvertReport& report) {
    const unsigned emitters = v.u16(8), textures = v.u16(10);
    std::size_t at = 0x20;
    std::vector<std::uint8_t> beyond(textures);
    for (unsigned i = 0; i < emitters; ++i) {
        if (!v.from(at).starts("JEFFjpa1")) throw FormatError("no particle emitter where one belongs");
        const std::uint32_t blocks = v.u32(at + 0x0C);
        at += 0x20;
        std::uint8_t these = 0;
        for (std::uint32_t k = 0; k < blocks; ++k) {
            if (v.from(at).starts("BSP1")) these = goesBeyond(v.from(at + 0x0C));
            // The images an emitter can show, by their numbers in this file.
            if (v.from(at).starts("TDB1"))
                for (std::size_t n = at + 0x0C; n + 2 <= at + v.u32(at + 4); n += 2)
                    if (const unsigned image = v.u16(n); image < textures) beyond[image] |= these;
            at += v.u32(at + 4);
        }
    }
    Bytes b(v.data, v.data + at);
    for (unsigned i = 0; i < textures; ++i) {
        if (!v.from(at).starts("TEX1")) throw FormatError("no particle image where one belongs");
        const std::uint32_t size = v.u32(at + 4);
        const View block = v.sub(at, size);
        std::string name = View(Bytes(block.data + 0x0C, block.data + 0x20)).size ? std::string(reinterpret_cast<const char*>(block.data + 0x0C), 0x14) : "";
        name.resize(std::strlen(name.c_str()));
        const NativeImage n = drawnByHand(readImage(block, 0x20, name), true, beyond[i]);
        if (beyond[i]) report.count("  that go on beyond their edge");
        // The next block has to start where this one ends, and its pixels at a multiple of 128 from the file's start.
        const std::size_t start = b.size();
        b.insert(b.end(), block.data, block.data + 0x40);
        place(b, start + 0x20, n);
        put32(b, start + 4, b.size() - start);
        report.count("  particle images");
        at += size;
    }
    return b;
}

} // namespace

// ---- Letters ----

Bytes nativeFont(View v, const std::string& path) {
    const std::uint32_t blocks = v.u32(0x0C);
    Bytes b(v.data, v.data + 0x20);
    std::size_t at = 0x20;
    for (std::uint32_t i = 0; i < blocks; ++i) {
        const std::uint32_t size = v.u32(at + 4);
        const View block = v.sub(at, size);
        const std::size_t start = b.size();
        at += size;
        if (!block.starts("GLY1")) {
            b.insert(b.end(), block.data, block.data + size);
            fill(b, 0x20);
            put32(b, start + 4, b.size() - start);
            continue;
        }
        const unsigned first = block.u16(8), last = block.u16(10), letters = unsigned(block.u16(0x16)) * block.u16(0x18);
        if (last < first || !letters) throw FormatError("an empty block of letters");
        const unsigned pages = (last - first + letters) / letters;
        const std::uint32_t pageBytes = block.u32(0x10);
        b.insert(b.end(), block.data, block.data + 0x20);
        b.resize(b.size() + std::size_t(pages) * sizeof(native::Image));
        for (unsigned page = 0; page < pages; ++page) {
            Image t;
            t.name = path + " " + std::to_string(page);
            t.format = std::uint8_t(block.u16(0x14));
            t.width = block.u16(0x1A), t.height = block.u16(0x1C);
            t.alphaKind = 2, t.minFilter = t.magFilter = 1, t.levels = 1;
            const std::size_t size1 = levelBytes(t.format, t.width, t.height);
            const std::size_t from = 0x20 + std::size_t(page) * pageBytes;
            // The last page may end early.
            t.pixels.assign(size1, 0);
            if (from < size) std::memcpy(t.pixels.data(), block.data + from, std::min<std::size_t>(size1, size - from));
            place(b, start + 0x20 + page * sizeof(native::Image), drawnByHand(t, true));
        }
        put32(b, start + 4, b.size() - start);
    }
    put32(b, 8, b.size());
    return b;
}

namespace {

// ---- Archives ----

Bytes one(const std::string& path, const std::string& archive, const std::string& folder, const std::string& name, View v, ConvertReport& report);

Bytes archiveFile(const std::string& path, Bytes source, ConvertReport& report) {
    // The record of a save on the memory card is made from this one's own bytes.
    if (path.ends_with("cardicon.arc")) return source;
    const View v(source);
    const std::size_t info = v.u32(0x08), files = info + v.u32(0x0C), entries = v.u32(info + 0x08), table = info + v.u32(info + 0x0C);
    const std::size_t names = info + v.u32(info + 0x14), nameBytes = v.u32(info + 0x10);
    std::map<std::size_t, std::string> folderOf;
    for (std::uint32_t d = 0; d < v.u32(info); ++d) {
        const std::size_t f = info + v.u32(info + 4) + d * 16;
        for (std::uint32_t i = 0; i < v.u16(f + 10); ++i) folderOf[v.u32(f + 12) + i] = v.text(names + v.u32(f + 4));
    }
    Bytes b(v.data, v.data + std::max(names + nameBytes, table + entries * 20));
    fill(b, kAlign);
    const std::size_t start = b.size();
    put32(b, 0x0C, start - info);
    // The files keep the order they lie in: first those for the main memory, then those for the ARAM, then those that
    // are read from the disc.
    struct Entry { std::size_t at; std::uint32_t offset, length; unsigned kind; };
    std::vector<Entry> order;
    for (std::size_t i = 0; i < entries; ++i) {
        const std::size_t e = table + i * 20;
        const std::uint32_t word = v.u32(e + 4);
        if (word >> 24 & 1) order.push_back({i, v.u32(e + 8), v.u32(e + 12), word >> 24 & 0x70});
    }
    std::stable_sort(order.begin(), order.end(), [](const Entry& a, const Entry& c) { return a.kind != c.kind ? a.kind < c.kind : a.offset < c.offset; });
    std::size_t part[3]{};
    std::map<std::uint32_t, std::pair<std::size_t, std::size_t>> placed; // One file can have two names
    for (const Entry& f : order) {
        const std::size_t e = table + f.at * 20;
        const std::uint32_t word = v.u32(e + 4);
        const auto known = placed.find(f.offset);
        std::size_t from, length;
        if (known != placed.end() && f.length) std::tie(from, length) = known->second;
        else {
            const std::string name = v.text(names + (word & 0xFFFFFF));
            const Bytes made = one(path + ":" + folderOf[f.at] + "/" + name, path, folderOf[f.at], name, v.sub(files + f.offset, f.length), report);
            fill(b, kAlign);
            from = b.size() - start, length = made.size();
            b.insert(b.end(), made.begin(), made.end());
            placed[f.offset] = {from, length};
        }
        put32(b, e + 4, word & ~0x84000000u); // Not compressed
        put32(b, e + 8, from), put32(b, e + 12, length);
        const unsigned which = f.kind & 0x10 ? 0 : f.kind & 0x20 ? 1 : 2;
        fill(b, kAlign);
        part[which] += b.size() - start - (part[0] + part[1] + part[2]);
    }
    put32(b, 4, b.size());
    put32(b, 0x10, b.size() - start);
    for (unsigned i = 0; i < 3; ++i) put32(b, 0x14 + 4 * i, part[i]);
    report.count("archives");
    return b;
}

std::string lower(std::string s) {
    for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

Bytes one(const std::string& path, const std::string& archive, const std::string& folder, const std::string& name, View v, ConvertReport& report) {
    if (isYaz0(v)) {
        const Bytes b = yaz0Decode(v);
        return one(path, archive, folder, name, b, report);
    }
    try {
        if (isArchive(v)) return archiveFile(path, Bytes(v.data, v.data + v.size), report);
        const std::string n = lower(name), a = lower(archive);
        if (isModel(v)) {
            ModelOptions o;
            o.keepArrays = a.ends_with("/sk2.arc") || a.ends_with("/de.arc"); // Bent by the game (dBgWDeform)
            report.count("models");
            return nativeModel(readModel(v), o, path, report);
        }
        if (isMaterialTable(v)) return report.count("material tables"), nativeTable(readTable(v), path, report);
        if (v.starts("JPAC1-00")) return report.count("particle files"), particleFile(v, report);
        if (v.starts("FONTbfn1")) return report.count("fonts"), nativeFont(v, path);
        if (folder == "timg" || n.ends_with(".bti")) return imageFile(n, v, report);
        if (n == "ball128b.i4" || n == "tx_snow01.i8") return rawImage(n, v);
        report.count("files as they are");
        return Bytes(v.data, v.data + v.size);
    } catch (const std::exception& e) {
        throw FormatError(path + ": " + e.what());
    }
}

} // namespace

Bytes nativeFile(const std::string& path, Bytes data, ConvertReport& report) {
    return one(path, "", "", path.substr(path.rfind('/') + 1), data, report);
}

} // namespace ww::convert
