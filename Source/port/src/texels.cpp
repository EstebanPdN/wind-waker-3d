#include "port/texels.hpp"

#include <cmath>
#include <cstdint>

namespace texels {
namespace {

int wrapped(int at, int size, unsigned wrap) {
    switch (wrap) {
    case 0: return at < 0 ? 0 : at >= size ? size - 1 : at;
    case 1: return at & (size - 1);
    default:
        at &= 2 * size - 1;
        return at < size ? at : 2 * size - 1 - at;
    }
}

int below(float v) {                 // std::floor is a call
    const int whole = int(v);
    return whole - (v < float(whole));
}

} // namespace

bool readable(const native::Image& image) {
    using native::PixelFormat;
    return image.data && (image.format == PixelFormat::LA8 || image.format == PixelFormat::LA4 || image.format == PixelFormat::L8 || image.format == PixelFormat::L4);
}

// Four texels: two columns, two rows. See native::texelIndex.
static constexpr std::uint8_t kSpread[8]{0, 1, 4, 5, 16, 17, 20, 21};

Across across(const native::Image& image, float s) {
    const int used = image.flags & native::ImageWholeS ? 1 << image.widthLog2 : image.width;
    const float x = s * float(used) - 0.5f;
    const int left = below(x);
    Across out;
    out.part = x - float(left);
    for (int i = 0; i < 2; ++i) {
        const unsigned column = unsigned(wrapped(left + i, used, image.wrapS));
        out.column[i] = (column >> 3) * 64 + kSpread[column & 7];
    }
    return out;
}

// The sixteen values of a four-bit texel: a load instead of a product and a conversion for each.
static constexpr float kSixteen[16]{0, 17, 34, 51, 68, 85, 102, 119, 136, 153, 170, 187, 204, 221, 238, 255};

// One loop for each format, and sums in registers: a sum in memory waits for the one before it.
template <native::PixelFormat Format>
static void atRow(const std::uint8_t* data, const unsigned (&rows)[2], float partY, const Across* places, unsigned count, Texel* out) {
    using native::PixelFormat;
    const float restY = 1 - partY;
    for (; count; --count, ++places, ++out) {
        const float partX = places->part, restX = 1 - partX;
        const float weights[4]{restX * restY, partX * restY, restX * partY, partX * partY};
        float grey = 0, alpha = 0;
        const auto add = [&](float weight, unsigned place) __attribute__((always_inline)) {
            if constexpr (Format == PixelFormat::LA8) {
                grey += weight * float(int(data[2 * place + 1])), alpha += weight * float(int(data[2 * place]));
            } else if constexpr (Format == PixelFormat::LA4) {
                const unsigned both = data[place];
                grey += weight * kSixteen[both >> 4], alpha += weight * kSixteen[both & 15];
            } else if constexpr (Format == PixelFormat::L4) {
                grey += weight * kSixteen[data[place >> 1] >> 4 * (place & 1) & 15], alpha += weight * 255.0f;
            } else {
                grey += weight * float(int(data[place])), alpha += weight * 255.0f;
            }
        };
        const unsigned left = places->column[0], right = places->column[1];
        add(weights[0], left + rows[0]);
        add(weights[1], right + rows[0]);
        add(weights[2], left + rows[1]);
        add(weights[3], right + rows[1]);
        out->grey = grey, out->alpha = alpha;
    }
}

void at(const native::Image& image, const Across* places, unsigned count, float t, Texel* out) {
    const int width = 1 << image.widthLog2, height = 1 << image.heightLog2;
    const int used = image.flags & native::ImageWholeT ? height : image.height;
    const auto* data = reinterpret_cast<const std::uint8_t*>(&image) + image.data;
    const float y = t * float(used) - 0.5f;
    const int top = below(y);
    const float partY = y - float(top);
    unsigned rows[2];
    for (int i = 0; i < 2; ++i) {
        const unsigned row = unsigned(height - 1 - wrapped(top + i, used, image.wrapT)); // The lowest is first
        rows[i] = (row >> 3) * (unsigned(width) >> 3) * 64 + kSpread[row & 7] * 2u;
    }
    switch (image.format) {
    case native::PixelFormat::LA8: return atRow<native::PixelFormat::LA8>(data, rows, partY, places, count, out);
    case native::PixelFormat::LA4: return atRow<native::PixelFormat::LA4>(data, rows, partY, places, count, out);
    case native::PixelFormat::L4: return atRow<native::PixelFormat::L4>(data, rows, partY, places, count, out);
    default: return atRow<native::PixelFormat::L8>(data, rows, partY, places, count, out);
    }
}

Texel at(const native::Image& image, float s, float t) {
    const Across place = across(image, s);
    Texel out;
    at(image, &place, 1, t, &out);
    return out;
}

} // namespace texels
