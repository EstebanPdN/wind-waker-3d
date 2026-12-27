#include "port/photo.hpp"

#include "dolphin/os/OSCache.h"

namespace photo {
namespace {

constexpr unsigned kWidthLog2 = 8, kHeightLog2 = 7;

constexpr unsigned red(std::uint16_t p) { return p >> 11 << 3 | p >> 13; }
constexpr unsigned green(std::uint16_t p) { return (p >> 5 & 63) << 2 | (p >> 9 & 3); }
constexpr unsigned blue(std::uint16_t p) { return (p & 31) << 3 | (p >> 2 & 7); }
constexpr std::uint16_t pack(unsigned r, unsigned g, unsigned b) { return std::uint16_t(r >> 3 << 11 | g >> 2 << 5 | b >> 3); }

std::uint32_t markOf(const std::uint8_t* stored) {
    std::uint32_t mark = 2166136261u;
    for (unsigned i = 0; i < kStoredBytes; ++i) mark = (mark ^ stored[i]) * 16777619u;
    return mark ? mark : 1;
}

} // namespace

std::uint8_t brightness(std::uint16_t p) {
    return std::uint8_t(16 + (red(p) * 263 + green(p) * 516 + blue(p) * 100 + 512) / 1024);
}

void Print::put(unsigned x, unsigned y, std::uint16_t p) {
    pixels[native::texelIndex(x, (1u << kHeightLog2) - 1 - y, 1u << kWidthLog2)] = p;
}

void Print::finish() {
    image = {};
    image.format = native::PixelFormat::RGB565;
    image.width = kWidth, image.height = kHeight;
    image.widthLog2 = kWidthLog2, image.heightLog2 = kHeightLog2;
    image.dataSize = sizeof pixels;
    image.minFilter = image.magFilter = 1;
    image.levels = 1;
    image.data = std::int32_t(reinterpret_cast<const std::uint8_t*>(pixels) - reinterpret_cast<const std::uint8_t*>(&image));
    DCStoreRange(this, sizeof *this);
}

void Print::take(const std::uint16_t* picture, bool grey) {
    // One column and one row more than the photo has: the filter looks past its edge.
    for (unsigned y = 0; y <= kHeight; ++y) {
        for (unsigned x = 0; x <= kWidth; ++x) {
            std::uint16_t p = pixel(picture, x < kWidth ? x : kWidth - 1, y < kHeight ? y : kHeight - 1);
            if (grey) {
                const unsigned v = brightness(p);
                p = pack(v, v, v);
            }
            put(x, y, p);
        }
    }
    mark_ = 0;
    finish();
}

bool Print::shows(const std::uint8_t* stored) const { return image.levels == 1 && mark_ == markOf(stored); }

void Print::show(const std::uint8_t* stored) {
    // Tiles of 8 x 8 pixels in four blocks of 4 x 4: two colours, then two bits for each pixel.
    const std::uint8_t* block = stored;
    for (unsigned y = 0; y < kHeight; y += 4) {
        for (unsigned x = 0; x < kWidth; x += 4) {
            block = stored + ((y / 8 * (kWidth / 8) + x / 8) * 4 + (y / 4 & 1) * 2 + (x / 4 & 1)) * 8;
            const std::uint16_t a = std::uint16_t(block[0] << 8 | block[1]), b = std::uint16_t(block[2] << 8 | block[3]);
            std::uint16_t color[4]{a, b, 0, 0};
            const unsigned ra = red(a), ga = green(a), ba = blue(a), rb = red(b), gb = green(b), bb = blue(b);
            if (a > b) {
                color[2] = pack((ra * 5 + rb * 3) / 8, (ga * 5 + gb * 3) / 8, (ba * 5 + bb * 3) / 8);
                color[3] = pack((ra * 3 + rb * 5) / 8, (ga * 3 + gb * 5) / 8, (ba * 3 + bb * 5) / 8);
            } else {
                color[2] = color[3] = pack((ra + rb) / 2, (ga + gb) / 2, (ba + bb) / 2);
            }
            for (unsigned r = 0; r < 4; ++r) {
                for (unsigned c = 0; c < 4; ++c) {
                    const std::uint16_t p = color[block[4 + r] >> (6 - 2 * c) & 3];
                    put(x + c, y + r, p);
                    if (x + c == kWidth - 1) put(kWidth, y + r, p);
                    if (y + r == kHeight - 1) put(x + c, kHeight, p);
                }
            }
        }
    }
    mark_ = markOf(stored);
    finish();
}

} // namespace photo
