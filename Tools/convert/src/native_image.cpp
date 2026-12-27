#include "native_image.hpp"
#include "etc1.hpp"
#include <algorithm>
#include <atomic>
#include <bit>
#include <cmath>
#include <future>
#include <map>
#include <mutex>
#include <sstream>

namespace ww::convert {
namespace {

using native::PixelFormat;

struct Canvas { // One level in memory's size: rows from the top, the source in the first columns and rows
    unsigned width{}, height{};
    std::vector<Color8> at;
    Color8& operator()(unsigned x, unsigned y) { return at[std::size_t(y) * width + x]; }
    const Color8& operator()(unsigned x, unsigned y) const { return at[std::size_t(y) * width + x]; }
};

unsigned tableSize(unsigned v) { return std::clamp(std::bit_ceil(v), 8u, 1024u); }

Canvas pad(const Pixels& p, unsigned width, unsigned height) {
    Canvas c{width, height, std::vector<Color8>(std::size_t(width) * height)};
    for (unsigned y = 0; y < height; ++y)
        for (unsigned x = 0; x < width; ++x) c(x, y) = p.at[std::size_t(std::min<unsigned>(y, p.height - 1u)) * p.width + std::min<unsigned>(x, p.width - 1u)];
    return c;
}

// A repeated image of another size than a power of two: the PICA cannot repeat it as it is.
Pixels stretch(const Pixels& p, unsigned width, unsigned height) {
    Pixels out{std::uint16_t(width), std::uint16_t(height), std::vector<Color8>(std::size_t(width) * height)};
    for (unsigned y = 0; y < height; ++y)
        for (unsigned x = 0; x < width; ++x) {
            const double u = (x + 0.5) * p.width / width - 0.5, v = (y + 0.5) * p.height / height - 0.5;
            const int x0 = int(std::floor(u)), y0 = int(std::floor(v));
            const double fx = u - x0, fy = v - y0;
            double s[4]{};
            for (int k = 0; k < 4; ++k) {
                const Color8& c = p.at[std::size_t((y0 + (k >> 1) + p.height) % p.height) * p.width + std::size_t((x0 + (k & 1) + p.width) % p.width)];
                const double w = (k & 1 ? fx : 1 - fx) * (k >> 1 ? fy : 1 - fy);
                s[0] += w * c.r, s[1] += w * c.g, s[2] += w * c.b, s[3] += w * c.a;
            }
            out.at[std::size_t(y) * width + x] = {std::uint8_t(s[0] + 0.5), std::uint8_t(s[1] + 0.5), std::uint8_t(s[2] + 0.5), std::uint8_t(s[3] + 0.5)};
        }
    return out;
}

// Half the size. Colour counts by its alpha, so that a hidden texel's colour does not come out at an edge.
Canvas halve(const Canvas& c, bool byAlpha) {
    Canvas out{c.width / 2, c.height / 2, std::vector<Color8>(std::size_t(c.width / 2) * (c.height / 2))};
    for (unsigned y = 0; y < out.height; ++y)
        for (unsigned x = 0; x < out.width; ++x) {
            unsigned s[4]{}, plain[3]{};
            for (unsigned k = 0; k < 4; ++k) {
                const Color8& p = c(2 * x + (k & 1), 2 * y + (k >> 1));
                const unsigned w = byAlpha ? p.a : 255;
                s[0] += p.r * w, s[1] += p.g * w, s[2] += p.b * w, s[3] += p.a;
                plain[0] += p.r, plain[1] += p.g, plain[2] += p.b;
            }
            const unsigned w = byAlpha ? s[3] : 4 * 255;
            Color8& o = out(x, y);
            if (w) o = {std::uint8_t((s[0] + w / 2) / w), std::uint8_t((s[1] + w / 2) / w), std::uint8_t((s[2] + w / 2) / w), 0};
            else o = {std::uint8_t((plain[0] + 2) / 4), std::uint8_t((plain[1] + 2) / 4), std::uint8_t((plain[2] + 2) / 4), 0};
            o.a = std::uint8_t((s[3] + 2) / 4);
        }
    return out;
}

// The edge of a smaller copy from the edge alone of the one before.
void keepEdge(Canvas& small, const Canvas& c, std::uint8_t beyond, bool byAlpha) {
    const auto mean = [&](unsigned x0, unsigned y0, unsigned x1, unsigned y1) {
        const Canvas two{2, 2, {c(x0, y0), c(x1, y1), c(x0, y0), c(x1, y1)}};
        return halve(two, byAlpha)(0, 0);
    };
    if (beyond & 1)
        for (unsigned y = 0; y < small.height; ++y)
            for (const unsigned side : {0u, 1u}) small(side * (small.width - 1), y) = mean(side * (c.width - 1), 2 * y, side * (c.width - 1), 2 * y + 1);
    if (beyond & 2)
        for (unsigned x = 0; x < small.width; ++x)
            for (const unsigned side : {0u, 1u}) small(x, side * (small.height - 1)) = mean(2 * x, side * (c.height - 1), 2 * x + 1, side * (c.height - 1));
    if (beyond == 3)
        for (const unsigned k : {0u, 1u, 2u, 3u}) small((k & 1) * (small.width - 1), (k >> 1) * (small.height - 1)) = c((k & 1) * (c.width - 1), (k >> 1) * (c.height - 1));
}

// Of the 142 images that use levels of the disc, 126 are at most 12 away from a plain reduction (some a little sharper).
// The other 16 change on purpose with the distance: the sea, ice, waterfalls, sparks.
constexpr double kOwnLevels = 12;

// How far the disc's own smaller levels are from what halving the level before gives: the mean difference of a channel
// in the level that differs most, colours counted as much as they show.
double ownLevels(const std::vector<Canvas>& levels, std::size_t authored) {
    double most = 0;
    for (std::size_t l = 1; l < authored; ++l) {
        const Canvas made = halve(levels[l - 1], true);
        const Canvas& real = levels[l];
        double sum = 0;
        for (std::size_t i = 0; i < real.at.size(); ++i) {
            const Color8 &a = made.at[i], &b = real.at[i];
            const double shows = std::max(a.a, b.a) / 255.;
            sum += (std::abs(a.r - b.r) + std::abs(a.g - b.g) + std::abs(a.b - b.b)) * shows / 3 + std::abs(a.a - b.a);
        }
        most = std::max(most, sum / double(real.at.size()));
    }
    return most;
}

double shown(const Canvas& c, unsigned threshold) {
    std::size_t n = 0;
    for (const Color8& p : c.at) n += p.a >= threshold;
    return double(n) / double(c.at.size());
}

// A cut out image keeps the share of its texels that show, or leaves and fences would thin out with distance.
void keepShown(Canvas& c, unsigned threshold, double share) {
    double low = 0, high = 16;
    for (int i = 0; i < 20; ++i) {
        const double gain = (low + high) / 2;
        Canvas t = c;
        for (Color8& p : t.at) p.a = std::uint8_t(std::min(255.0, p.a * gain + 0.5));
        (shown(t, threshold) < share ? low : high) = gain;
    }
    for (Color8& p : c.at) p.a = std::uint8_t(std::min(255.0, p.a * high + 0.5));
}

// Where every pixel with any alpha shows (a cutout of 1), a texel shows as far as the filter carries it: this is the
// share of an image that comes out.
double reached(const Canvas& c) {
    std::size_t n = 0;
    for (unsigned y = 0; y < c.height; ++y)
        for (unsigned x = 0; x < c.width; ++x) {
            const unsigned x1 = std::min(x + 1, c.width - 1), y1 = std::min(y + 1, c.height - 1);
            n += c(x, y).a || c(x1, y).a || c(x, y1).a || c(x1, y1).a;
        }
    return double(n) / double(c.at.size());
}
// Halving would let such an image grow with each level, since its larger texels carry further. The texels with the least
// alpha go, until the share is as close as it gets to the first level's; the others are whole.
Canvas keepReach(const Canvas& c, double share) {
    Canvas best;
    double off = 2;
    for (unsigned least = 1; least < 256; ++least) {
        Canvas t = c;
        bool any = false;
        for (Color8& p : t.at) any |= p.a = p.a >= least ? 255 : 0;
        if (!any) break;
        const double d = std::fabs(reached(t) - share);
        if (d < off) off = d, best = std::move(t);
    }
    return best.at.empty() ? c : best;
}

struct Content {
    bool grey = true, sameAlpha = true, opaque = true, oneBit = true;
    bool fourBitGrey = true, fourBitAlpha = true;
};

Content look(const std::vector<Canvas>& levels) {
    Content c;
    for (const Canvas& l : levels)
        for (const Color8& p : l.at) {
            c.grey &= p.r == p.g && p.g == p.b;
            c.sameAlpha &= p.a == p.r;
            c.opaque &= p.a == 255;
            c.oneBit &= p.a == 0 || p.a == 255;
            c.fourBitGrey &= p.r % 17 == 0;
            c.fourBitAlpha &= p.a % 17 == 0;
        }
    return c;
}

unsigned quantize(unsigned v, unsigned bits) { const unsigned top = (1u << bits) - 1; return (v * top + 127) / 255; }

// One level in the PICA's order: tiles of 8x8, from the bottom row up, texels interleaved inside a tile.
std::atomic<bool> gSkip{false};

void encode(const Canvas& c, PixelFormat format, Bytes& out) {
    if (gSkip) {
        out.resize(out.size() + std::size_t(c.width) * c.height * native::bitsPerPixel(format) / 8);
        return;
    }
    const std::size_t start = out.size(), bits = native::bitsPerPixel(format);
    out.resize(start + std::size_t(c.width) * c.height * bits / 8);
    std::uint8_t* to = out.data() + start;
    const auto texel = [&](unsigned x, unsigned row) -> const Color8& { return c(x, c.height - 1 - row); };
    std::size_t n = 0;
    for (unsigned ty = 0; ty < c.height; ty += 8)
        for (unsigned tx = 0; tx < c.width; tx += 8) {
            if (format == PixelFormat::ETC1 || format == PixelFormat::ETC1A4) {
                for (unsigned part = 0; part < 4; ++part) {
                    Color8 block[16];
                    std::uint8_t weight[16];
                    std::uint64_t alpha = 0;
                    bool any = false;
                    for (unsigned i = 0; i < 16; ++i) {
                        const unsigned x = i & 3, y = i >> 2;
                        block[i] = texel(tx + 4 * (part & 1) + x, ty + 4 * (part >> 1) + y);
                        weight[i] = format == PixelFormat::ETC1 || block[i].a ? 1 : 0;
                        any |= weight[i];
                        alpha |= std::uint64_t(quantize(block[i].a, 4)) << (4 * (4 * x + y));
                    }
                    if (!any) std::fill(std::begin(weight), std::end(weight), std::uint8_t(1));
                    const auto put = [&](std::uint64_t v) { for (int b = 0; b < 8; ++b) to[n++] = std::uint8_t(v >> (8 * b)); };
                    if (format == PixelFormat::ETC1A4) put(alpha);
                    put(encodeEtc1(block, weight));
                }
                continue;
            }
            for (unsigned i = 0; i < 64; ++i) {
                const unsigned x = (i & 1) | (i >> 1 & 2) | (i >> 2 & 4), y = (i >> 1 & 1) | (i >> 2 & 2) | (i >> 3 & 4);
                const Color8& p = texel(tx + x, ty + y);
                const auto two = [&](unsigned v) { to[n++] = std::uint8_t(v); to[n++] = std::uint8_t(v >> 8); };
                switch (format) {
                case PixelFormat::RGBA8: to[n++] = p.a; to[n++] = p.b; to[n++] = p.g; to[n++] = p.r; break;
                case PixelFormat::RGB565: two(quantize(p.r, 5) << 11 | quantize(p.g, 6) << 5 | quantize(p.b, 5)); break;
                case PixelFormat::RGBA5551: two(quantize(p.r, 5) << 11 | quantize(p.g, 5) << 6 | quantize(p.b, 5) << 1 | (p.a >= 128)); break;
                case PixelFormat::RGBA4: two(quantize(p.r, 4) << 12 | quantize(p.g, 4) << 8 | quantize(p.b, 4) << 4 | quantize(p.a, 4)); break;
                case PixelFormat::LA8: to[n++] = p.a; to[n++] = p.r; break;
                case PixelFormat::L8: to[n++] = p.r; break;
                case PixelFormat::A8: to[n++] = p.a; break;
                case PixelFormat::LA4: to[n++] = std::uint8_t(quantize(p.r, 4) << 4 | quantize(p.a, 4)); break;
                case PixelFormat::L4:
                    if (i & 1) to[n++] |= std::uint8_t(quantize(p.r, 4) << 4);
                    else to[n] = std::uint8_t(quantize(p.r, 4));
                    break;
                default: throw FormatError("no encoder for this pixel format");
                }
            }
        }
}

// Colour error of an ETC1 level, over the texels that show.
double etc1Error(const Canvas& c, const std::uint8_t* from, bool withAlpha) {
    double sum = 0;
    std::size_t count = 0;
    for (unsigned ty = 0; ty < c.height; ty += 8)
        for (unsigned tx = 0; tx < c.width; tx += 8)
            for (unsigned part = 0; part < 4; ++part) {
                if (withAlpha) from += 8;
                std::uint64_t v = 0;
                for (int b = 0; b < 8; ++b) v |= std::uint64_t(*from++) << (8 * b);
                Color8 block[16];
                decodeEtc1(v, block);
                for (unsigned i = 0; i < 16; ++i) {
                    const Color8& p = c(tx + 4 * (part & 1) + (i & 3), c.height - 1 - (ty + 4 * (part >> 1) + (i >> 2)));
                    if (withAlpha && p.a < 16) continue;
                    const double r = p.r - block[i].r, g = p.g - block[i].g, b = p.b - block[i].b;
                    sum += (r * r + g * g + b * b) / 3;
                    ++count;
                }
            }
    return count ? std::sqrt(sum / double(count)) : 0;
}

// Errors above this are seen on the console's screen as wrong colours along edges.
constexpr double kEtc1Limit = 7.0;

unsigned wrapped(unsigned x, unsigned size, std::uint8_t wrap) {
    if (wrap == 0) return std::min(x, size - 1);
    const unsigned n = x % size;
    return wrap == 2 && (x / size & 1) ? size - 1 - n : n;
}

std::shared_ptr<const NativeImage> make(const Image& t, const ImageUse& use, const Image* alphaFrom) {
    auto out = std::make_shared<NativeImage>();
    const bool repeatS = t.wrapS != 0, repeatT = t.wrapT != 0;
    unsigned width = tableSize(t.width), height = tableSize(t.height);
    std::vector<Canvas> levels;
    for (unsigned l = 0; l < t.levels; ++l) {
        const unsigned w = width >> l, h = height >> l;
        if (l && (w < 8 || h < 8)) break;
        Pixels p = decode(t, l);
        if (alphaFrom && l < alphaFrom->levels) {
            Pixels a = decode(*alphaFrom, l);
            if (a.width != p.width || a.height != p.height) a = stretch(a, p.width, p.height);
            for (std::size_t i = 0; i < p.at.size(); ++i) p.at[i].a = a.at[i].a;
        }
        const unsigned sw = repeatS && !std::has_single_bit(unsigned(p.width)) ? w : p.width;
        const unsigned sh = repeatT && !std::has_single_bit(unsigned(p.height)) ? h : p.height;
        if (sw != p.width) out->header.flags |= native::ImageWholeS;
        if (sh != p.height) out->header.flags |= native::ImageWholeT;
        if (sw != p.width || sh != p.height) p = stretch(p, sw, sh);
        // An image under 8 texels: repeat it whole, so that its own repetition stays right.
        if ((repeatS && p.width < w) || (repeatT && p.height < h)) {
            Canvas c{w, h, std::vector<Color8>(std::size_t(w) * h)};
            for (unsigned y = 0; y < h; ++y)
                for (unsigned x = 0; x < w; ++x)
                    c(x, y) = p.at[std::size_t(wrapped(y, p.height, t.wrapT)) * p.width + wrapped(x, p.width, t.wrapS)];
            levels.push_back(std::move(c));
        } else levels.push_back(pad(p, w, h));
    }
    // Without a filter for them the GameCube never looks at the smaller levels.
    if (t.minFilter < 2) levels.resize(1);
    const std::size_t authored = levels.size();
    if (ownLevels(levels, authored) > kOwnLevels) out->header.flags |= native::ImageBlended;
    if (use.levels) {
        const double share = use.cutout == 1 ? reached(levels[0]) : use.cutout ? shown(levels[0], use.cutout) : 0;
        Canvas exact = levels.back(); // Before its alpha is changed for the sake of the share
        while (levels.back().width >= 16 && levels.back().height >= 16) {
            const Content c = look({exact});
            const bool byAlpha = !c.opaque && !(c.grey && c.sameAlpha);
            Canvas next = halve(exact, byAlpha);
            if (use.beyond) keepEdge(next, exact, use.beyond, byAlpha);
            exact = next;
            if (use.cutout == 1) next = keepReach(next, share);
            else if (use.cutout) keepShown(next, use.cutout, share);
            levels.push_back(std::move(next));
        }
    }
    if (use.halved) {
        levels.erase(levels.begin());
        width /= 2, height /= 2;
        out->header.halved = 1;
    }

    const Content c = look(levels);
    PixelFormat format;
    if (c.grey && c.sameAlpha && !c.opaque) {
        if (use.greyAlone) format = c.fourBitGrey ? PixelFormat::L4 : PixelFormat::L8;
        else format = c.fourBitGrey ? PixelFormat::LA4 : PixelFormat::LA8;
        if (use.greyAlone && t.format == src::I4) format = PixelFormat::L4;
        if (!use.greyAlone && t.format == src::I4) format = PixelFormat::LA4;
    } else if (c.grey) {
        const bool four = (c.fourBitGrey && c.fourBitAlpha) || t.format == src::IA4;
        if (c.opaque) format = c.fourBitGrey ? PixelFormat::L4 : PixelFormat::L8;
        else format = four ? PixelFormat::LA4 : PixelFormat::LA8;
    } else {
        format = c.opaque ? PixelFormat::ETC1 : PixelFormat::ETC1A4;
        // Too small for compression to matter: exact colours.
        if (use.exact || width * height <= 32 * 32) format = c.opaque ? PixelFormat::RGB565 : c.oneBit ? PixelFormat::RGBA5551 : c.fourBitAlpha ? PixelFormat::RGBA4 : PixelFormat::RGBA8;
    }
    for (const Canvas& l : levels) encode(l, format, out->pixels);
    if (!gSkip && (format == PixelFormat::ETC1 || format == PixelFormat::ETC1A4)) {
        out->error = etc1Error(levels[0], out->pixels.data(), format == PixelFormat::ETC1A4);
        if (out->error > kEtc1Limit) {
            format = c.opaque ? PixelFormat::RGB565 : c.oneBit ? PixelFormat::RGBA5551 : PixelFormat::RGBA8;
            out->pixels.clear();
            for (const Canvas& l : levels) encode(l, format, out->pixels);
            out->error = 0;
        }
    }

    native::Image& h = out->header;
    h.format = format;
    h.alpha = c.opaque || (c.grey && c.sameAlpha && use.greyAlone && t.alphaKind == 0) ? 0 : c.oneBit ? 1 : 2;
    h.width = t.width;
    h.height = t.height;
    h.wrapS = t.wrapS;
    h.wrapT = t.wrapT;
    h.widthLog2 = std::uint8_t(std::countr_zero(width));
    h.heightLog2 = std::uint8_t(std::countr_zero(height));
    h.dataSize = std::uint32_t(out->pixels.size());
    h.minFilter = levels.size() > 1 ? std::uint8_t(authored > 1 ? std::max<int>(t.minFilter, 2) : t.minFilter ? 5 : 4) : std::uint8_t(t.minFilter & 1);
    h.magFilter = t.magFilter;
    h.minLevel = authored > 1 ? std::uint8_t(std::clamp(t.minLod * 8, 0.f, 80.f)) : std::uint8_t(0);
    h.maxLevel = std::uint8_t((levels.size() - 1) * 8);
    h.levels = std::uint8_t(levels.size());
    h.levelBias = authored > 1 ? std::int16_t(std::lround(t.lodBias * 100)) : std::int16_t(0);
    return out;
}

struct Key {
    std::uint64_t pixels, palette, alpha;
    std::uint32_t shape, sampler;
    ImageUse use;
    auto operator<=>(const Key&) const = default;
};
std::uint64_t hash(const Bytes& b) {
    std::uint64_t h = 1469598103934665603ull;
    for (const auto v : b) h = (h ^ v) * 1099511628211ull;
    return h;
}

struct Entry { std::shared_future<std::shared_ptr<const NativeImage>> image; std::string name; std::size_t source{}; };
std::mutex gLock;
std::map<Key, Entry> gImages;

} // namespace

std::shared_ptr<const NativeImage> nativeImage(const Image& t, const ImageUse& use, const Image* alphaFrom) {
    const Key key{hash(t.pixels), hash(t.palette), alphaFrom ? hash(alphaFrom->pixels) : 0,
                  std::uint32_t(t.format) << 28 | std::uint32_t(t.paletteFormat) << 26 | std::uint32_t(t.width) << 12 | t.height,
                  std::uint32_t(t.wrapS) << 24 | std::uint32_t(t.wrapT) << 16 | std::uint32_t(t.levels) << 12 | std::uint32_t(t.minFilter) << 8 | t.magFilter, use};
    std::promise<std::shared_ptr<const NativeImage>> mine;
    std::shared_future<std::shared_ptr<const NativeImage>> result;
    bool first = false;
    {
        const std::lock_guard hold(gLock);
        const auto at = gImages.find(key);
        if (at != gImages.end()) result = at->second.image;
        else {
            result = mine.get_future().share();
            gImages.emplace(key, Entry{result, t.name, t.pixels.size()});
            first = true;
        }
    }
    if (first) {
        try {
            auto made = make(t, use, alphaFrom);
            if (use.beyond) {        // Most images have the same edge at all sizes: one copy of them is enough
                ImageUse plain = use;
                plain.beyond = 0;
                if (auto same = nativeImage(t, plain, alphaFrom); same->pixels == made->pixels) made = std::const_pointer_cast<NativeImage>(same);
            }
            mine.set_value(std::move(made));
        } catch (...) {
            mine.set_exception(std::current_exception());
        }
    }
    return result.get();
}

void skipPixels() { gSkip = true; }

ImageTotals imageTotals() {
    const std::lock_guard hold(gLock);
    ImageTotals t;
    struct Row { std::size_t images{}, bytes{}, source{}; };
    std::map<int, Row> formats;
    std::vector<std::pair<double, std::string>> worst;
    for (const auto& [k, e] : gImages) {
        const NativeImage& n = *e.image.get();
        Row& r = formats[int(n.header.format)];
        ++r.images;
        r.bytes += n.pixels.size();
        r.source += e.source;
        ++t.images;
        t.bytes += n.pixels.size();
        t.sourceBytes += e.source;
        if (n.error > 0) worst.push_back({n.error, e.name + " " + std::to_string(n.header.width) + "x" + std::to_string(n.header.height)});
    }
    static const char* const name[]{"RGBA8", "RGB8", "RGBA5551", "RGB565", "RGBA4", "LA8", "HILO8", "L8", "A8", "LA4", "L4", "A4", "ETC1", "ETC1A4"};
    std::ostringstream o;
    for (const auto& [f, r] : formats) o << "  " << name[f] << ": " << r.images << " images, " << r.bytes << " bytes (source " << r.source << ")\n";
    std::sort(worst.rbegin(), worst.rend());
    double sum = 0;
    for (const auto& w : worst) sum += w.first;
    if (!worst.empty()) o << "  compressed colour error: mean " << sum / double(worst.size()) << ", worst " << worst[0].first << " (" << worst[0].second << ")\n";
    t.text = o.str();
    return t;
}

} // namespace ww::convert
