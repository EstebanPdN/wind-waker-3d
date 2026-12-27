// Reads random grey images with port/texels.cpp and with the plain sum it stands for, and compares every bit.
// c++ -std=c++20 -O2 -ffp-contract=off -ISource/port/include -ISource/render/include Tools/checks/texels.cpp Source/port/src/texels.cpp -o /tmp/texels && /tmp/texels
#include "port/texels.hpp"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <random>

static int wrapped(int at, int size, unsigned wrap) {
    if (wrap == 0) return at < 0 ? 0 : at >= size ? size - 1 : at;
    if (wrap == 1) return at & (size - 1);
    at &= 2 * size - 1;
    return at < size ? at : 2 * size - 1 - at;
}
static unsigned morton(unsigned x, unsigned y) {
    unsigned r = 0;
    for (int i = 0; i < 3; ++i) r |= (x >> i & 1) << 2 * i | (y >> i & 1) << (2 * i + 1);
    return r;
}
static texels::Texel plain(const native::Image& image, float s, float t) {
    using native::PixelFormat;
    const int width = 1 << image.widthLog2, height = 1 << image.heightLog2;
    const int usedS = image.flags & native::ImageWholeS ? width : image.width, usedT = image.flags & native::ImageWholeT ? height : image.height;
    const auto* data = reinterpret_cast<const unsigned char*>(&image) + image.data;
    const float x = s * float(usedS) - 0.5f, y = t * float(usedT) - 0.5f;
    const int left = int(std::floor(x)), top = int(std::floor(y));
    const float px = x - float(left), py = y - float(top);
    const float weights[4]{(1 - px) * (1 - py), px * (1 - py), (1 - px) * py, px * py};
    texels::Texel out{0, 0};
    for (int i = 0; i < 4; ++i) {
        const unsigned column = unsigned(wrapped(left + (i & 1), usedS, image.wrapS)), row = unsigned(height - 1 - wrapped(top + (i >> 1), usedT, image.wrapT));
        const unsigned place = (row >> 3) * (unsigned(width) >> 3) * 64 + (column >> 3) * 64 + morton(column & 7, row & 7);
        unsigned grey, alpha = 255;
        if (image.format == PixelFormat::LA8) alpha = data[2 * place], grey = data[2 * place + 1];
        else if (image.format == PixelFormat::LA4) alpha = (data[place] & 15) * 17, grey = (data[place] >> 4) * 17;
        else if (image.format == PixelFormat::L4) grey = (data[place >> 1] >> 4 * (place & 1) & 15) * 17;
        else grey = data[place];
        out.grey += weights[i] * float(grey), out.alpha += weights[i] * float(alpha);
    }
    return out;
}

int main() {
    std::mt19937 random(1);
    alignas(16) static unsigned char memory[sizeof(native::Image) + 128 * 128 * 2];
    unsigned long places = 0, wrong = 0;
    for (int round = 0; round < 40000; ++round) {
        native::Image& image = *reinterpret_cast<native::Image*>(memory);
        std::memset(memory, 0, sizeof image);
        const native::PixelFormat formats[]{native::PixelFormat::L4, native::PixelFormat::L8, native::PixelFormat::LA4, native::PixelFormat::LA8};
        image.format = formats[random() % 4];
        image.widthLog2 = 3 + random() % 5, image.heightLog2 = 3 + random() % 5;
        const int width = 1 << image.widthLog2, height = 1 << image.heightLog2;
        image.width = width, image.height = height;
        image.wrapS = decltype(image.wrapS)(random() % 3), image.wrapT = decltype(image.wrapT)(random() % 3);
        if (random() % 4 == 0) image.wrapS = image.wrapT = decltype(image.wrapT)(0), image.width = 1 + random() % width, image.height = 1 + random() % height;
        image.data = sizeof image;
        if (round % 50 == 0) for (unsigned i = sizeof image; i < sizeof memory; ++i) memory[i] = (unsigned char)random();
        texels::Across across[40];
        texels::Texel out[40];
        float s[40];
        const unsigned count = 1 + random() % 40;
        std::uniform_real_distribution<float> where(-3, 3);
        for (unsigned i = 0; i < count; ++i) across[i] = texels::across(image, s[i] = where(random));
        const float t = where(random);
        texels::at(image, across, count, t, out);
        for (unsigned i = 0; i < count; ++i, ++places) {
            const texels::Texel expected = plain(image, s[i], t);
            wrong += std::memcmp(&expected, &out[i], sizeof expected) != 0;
        }
    }
    std::printf("%lu places, %lu wrong\n", places, wrong);
    return wrong != 0;
}
