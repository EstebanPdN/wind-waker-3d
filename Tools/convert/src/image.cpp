#include "image.hpp"

namespace ww::convert {
namespace {

struct Block { unsigned width, height, bytes; };

Block block(std::uint8_t format) {
    switch (format) {
    case src::I4: case src::C4: case src::CMPR: return {8, 8, 32};
    case src::I8: case src::IA4: case src::C8: return {8, 4, 32};
    case src::IA8: case src::RGB565Image: case src::RGB5A3: case src::C14X2: return {4, 4, 32};
    case src::RGBA32: return {4, 4, 64};
    default: throw FormatError("unknown image format " + std::to_string(format));
    }
}

std::uint8_t wide(unsigned value, unsigned bits) { // The hardware repeats the high bits below.
    switch (bits) {
    case 3: return std::uint8_t(value << 5 | value << 2 | value >> 1);
    case 4: return std::uint8_t(value << 4 | value);
    case 5: return std::uint8_t(value << 3 | value >> 2);
    default: return std::uint8_t(value << 2 | value >> 4);
    }
}
Color8 rgb565(std::uint16_t v) { return {wide(v >> 11, 5), wide(v >> 5 & 63, 6), wide(v & 31, 5), 255}; }
Color8 rgb5a3(std::uint16_t v) {
    if (v & 0x8000) return {wide(v >> 10 & 31, 5), wide(v >> 5 & 31, 5), wide(v & 31, 5), 255};
    return {wide(v >> 8 & 15, 4), wide(v >> 4 & 15, 4), wide(v & 15, 4), wide(v >> 12 & 7, 3)};
}
Color8 ia8(std::uint16_t v) { const auto i = std::uint8_t(v & 255); return {i, i, i, std::uint8_t(v >> 8)}; }

Color8 paletteColor(const Image& t, unsigned index) {
    const View p(t.palette);
    if (std::size_t(index) * 2 + 2 > p.size) return {0, 0, 0, 0};
    const std::uint16_t v = p.u16(std::size_t(index) * 2);
    switch (t.paletteFormat) {
    case 0: return ia8(v);
    case 1: return rgb565(v);
    default: return rgb5a3(v);
    }
}

void cmprBlock(View v, Color8 out[16]) {
    const std::uint16_t a = v.u16(0), b = v.u16(2);
    Color8 c[4] = {rgb565(a), rgb565(b), {}, {}};
    // The GameCube mixes 3:5 and halves; it does not use thirds as PC hardware does.
    const auto mix = [](std::uint8_t x, std::uint8_t y) { return std::uint8_t((x * 3 + y * 5) >> 3); };
    if (a > b) {
        c[2] = {mix(c[1].r, c[0].r), mix(c[1].g, c[0].g), mix(c[1].b, c[0].b), 255};
        c[3] = {mix(c[0].r, c[1].r), mix(c[0].g, c[1].g), mix(c[0].b, c[1].b), 255};
    } else {
        c[2] = {std::uint8_t((c[0].r + c[1].r) / 2), std::uint8_t((c[0].g + c[1].g) / 2), std::uint8_t((c[0].b + c[1].b) / 2), 255};
        c[3] = {c[2].r, c[2].g, c[2].b, 0};
    }
    const std::uint32_t bits = v.u32(4);
    for (unsigned i = 0; i < 16; ++i) out[i] = c[bits >> (30 - i * 2) & 3];
}

} // namespace

bool usesPalette(std::uint8_t f) { return f == src::C4 || f == src::C8 || f == src::C14X2; }

std::size_t levelBytes(std::uint8_t format, std::uint16_t width, std::uint16_t height) {
    const Block b = block(format);
    return std::size_t((width + b.width - 1) / b.width) * ((height + b.height - 1) / b.height) * b.bytes;
}

const char* formatName(std::uint8_t format) {
    switch (format) {
    case src::I4: return "I4"; case src::I8: return "I8"; case src::IA4: return "IA4"; case src::IA8: return "IA8";
    case src::RGB565Image: return "RGB565"; case src::RGB5A3: return "RGB5A3"; case src::RGBA32: return "RGBA8";
    case src::C4: return "C4"; case src::C8: return "C8"; case src::C14X2: return "C14X2"; case src::CMPR: return "CMPR";
    default: return "?";
    }
}

Pixels decode(const Image& t, unsigned level) {
    if (level >= t.levels) throw FormatError("image " + t.name + " has no level " + std::to_string(level));
    std::size_t start = 0;
    for (unsigned l = 0; l < level; ++l) start += levelBytes(t.format, levelSize(t.width, l), levelSize(t.height, l));
    Pixels out{levelSize(t.width, level), levelSize(t.height, level), {}};
    out.at.resize(std::size_t(out.width) * out.height);
    const Block b = block(t.format);
    const View all = View(t.pixels).sub(start, levelBytes(t.format, out.width, out.height));
    const auto put = [&](unsigned x, unsigned y, Color8 c) {
        if (x < out.width && y < out.height) out.at[std::size_t(y) * out.width + x] = c;
    };
    std::size_t at = 0;
    for (unsigned by = 0; by < out.height; by += b.height)
        for (unsigned bx = 0; bx < out.width; bx += b.width, at += b.bytes) {
            const View v = all.sub(at, b.bytes);
            if (t.format == src::CMPR) {
                for (unsigned part = 0; part < 4; ++part) {
                    Color8 c[16];
                    cmprBlock(v.sub(part * 8, 8), c);
                    for (unsigned i = 0; i < 16; ++i) put(bx + (part & 1) * 4 + (i & 3), by + (part >> 1) * 4 + (i >> 2), c[i]);
                }
                continue;
            }
            for (unsigned i = 0; i < b.width * b.height; ++i) {
                const unsigned x = bx + i % b.width, y = by + i / b.width;
                Color8 c;
                switch (t.format) {
                case src::I4: { const auto n = wide(v.u8(i / 2) >> (i & 1 ? 0 : 4) & 15, 4); c = {n, n, n, n}; break; }
                case src::I8: { const auto n = v.u8(i); c = {n, n, n, n}; break; }
                case src::IA4: { const auto n = v.u8(i); const auto k = wide(n & 15, 4); c = {k, k, k, wide(n >> 4, 4)}; break; }
                case src::IA8: c = ia8(v.u16(i * 2)); break;
                case src::RGB565Image: c = rgb565(v.u16(i * 2)); break;
                case src::RGB5A3: c = rgb5a3(v.u16(i * 2)); break;
                case src::RGBA32: { const auto ar = v.u16(i * 2), gb = v.u16(32 + i * 2); c = {std::uint8_t(ar), std::uint8_t(gb >> 8), std::uint8_t(gb), std::uint8_t(ar >> 8)}; break; }
                case src::C4: c = paletteColor(t, v.u8(i / 2) >> (i & 1 ? 0 : 4) & 15); break;
                case src::C8: c = paletteColor(t, v.u8(i)); break;
                default: c = paletteColor(t, v.u16(i * 2) & 0x3FFF); break;
                }
                put(x, y, c);
            }
        }
    return out;
}

} // namespace ww::convert
