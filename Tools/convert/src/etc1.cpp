#include "etc1.hpp"
#include <algorithm>
#include <array>
#include <climits>

namespace ww::convert {
namespace {

// A block is two halves of eight texels. A half has one base colour and a table of four steps of brightness.
// The bases are either 5 bits a component with a small difference (-4 to 3) between the halves, or 4 bits each.
constexpr int kSteps[8][4] = {{2, 8, -2, -8}, {5, 17, -5, -17}, {9, 29, -9, -29}, {13, 42, -13, -42},
                              {18, 60, -18, -60}, {24, 80, -24, -80}, {33, 106, -33, -106}, {47, 183, -47, -183}};

struct Rgb { int c[3]; };
struct Half {
    Rgb texel[8];
    int weight[8];
    int total{};
};
struct Fit {
    long error = LONG_MAX;
    int base[3]{};
    int table{};
    std::uint8_t step[8]{};
};

constexpr int widen5(int v) { return v << 3 | v >> 2; }
constexpr int widen4(int v) { return v << 4 | v; }
constexpr int byte(int v) { return v < 0 ? 0 : v > 255 ? 255 : v; }

template <bool Five> int widen(int v) { return Five ? widen5(v) : widen4(v); }
template <bool Five> int narrow(int v) { return Five ? std::clamp((v * 31 + 127) / 255, 0, 31) : std::clamp((v * 15 + 127) / 255, 0, 15); }

template <bool Five> void measure(const Half& h, const int (&base)[3], int table, Fit& best) {
    const int r = widen<Five>(base[0]), g = widen<Five>(base[1]), b = widen<Five>(base[2]);
    Rgb color[4];
    for (int s = 0; s < 4; ++s) color[s] = {{byte(r + kSteps[table][s]), byte(g + kSteps[table][s]), byte(b + kSteps[table][s])}};
    Fit f;
    f.error = 0;
    f.table = table;
    std::copy(std::begin(base), std::end(base), std::begin(f.base));
    for (int i = 0; i < 8; ++i) {
        long least = LONG_MAX;
        for (int s = 0; s < 4; ++s) {
            const int dr = color[s].c[0] - h.texel[i].c[0], dg = color[s].c[1] - h.texel[i].c[1], db = color[s].c[2] - h.texel[i].c[2];
            const long e = 3L * dr * dr + 6L * dg * dg + 1L * db * db; // The eye's weights, roughly
            if (e < least) {
                least = e;
                f.step[i] = std::uint8_t(s);
            }
        }
        f.error += least * h.weight[i];
        if (f.error >= best.error) return;
    }
    best = f;
}

// The best base for one table: from the mean colour, moved by the steps the texels chose, then one step around.
template <bool Five> Fit fit(const Half& h, int table, const int (*low)[3] = nullptr, const int (*high)[3] = nullptr) {
    Fit best;
    const auto allow = [&](int (&base)[3]) {
        constexpr int top = Five ? 31 : 15;
        for (int c = 0; c < 3; ++c) base[c] = std::clamp(base[c], low ? std::max(0, (*low)[c]) : 0, high ? std::min(top, (*high)[c]) : top);
    };
    int base[3];
    for (int c = 0; c < 3; ++c) {
        long sum = 0;
        for (int i = 0; i < 8; ++i) sum += long(h.texel[i].c[c]) * h.weight[i];
        base[c] = narrow<Five>(h.total ? int(sum / h.total) : 0);
    }
    allow(base);
    measure<Five>(h, base, table, best);
    for (int round = 0; round < 3; ++round) {
        for (int c = 0; c < 3; ++c) {
            long sum = 0;
            for (int i = 0; i < 8; ++i) sum += long(h.texel[i].c[c] - kSteps[table][best.step[i]]) * h.weight[i];
            base[c] = narrow<Five>(h.total ? byte(int(sum / h.total)) : 0);
        }
        allow(base);
        const long before = best.error;
        if (std::equal(std::begin(base), std::end(base), std::begin(best.base))) break;
        measure<Five>(h, base, table, best);
        if (best.error == before) break;
    }
    for (int round = 0; round < 4; ++round) {
        const Fit at = best;
        for (int c = 0; c < 3; ++c)
            for (const int d : {-1, 1}) {
                std::copy(std::begin(at.base), std::end(at.base), std::begin(base));
                base[c] += d;
                allow(base);
                measure<Five>(h, base, table, best);
            }
        if (best.error == at.error) break;
    }
    return best;
}

template <bool Five> std::array<Fit, 8> fits(const Half& h, const int (*low)[3] = nullptr, const int (*high)[3] = nullptr) {
    std::array<Fit, 8> all;
    for (int t = 0; t < 8; ++t) all[std::size_t(t)] = fit<Five>(h, t, low, high);
    std::sort(all.begin(), all.end(), [](const Fit& a, const Fit& b) { return a.error < b.error; });
    return all;
}

std::uint64_t pack(const Fit& a, const Fit& b, bool flip, bool five) {
    std::uint64_t v = std::uint64_t(flip) << 32 | std::uint64_t(five) << 33 | std::uint64_t(b.table) << 34 | std::uint64_t(a.table) << 37;
    static constexpr int place[3]{56, 48, 40};
    for (int c = 0; c < 3; ++c) {
        if (five) v |= std::uint64_t((b.base[c] - a.base[c]) & 7) << place[c] | std::uint64_t(a.base[c]) << (place[c] + 3);
        else v |= std::uint64_t(b.base[c]) << place[c] | std::uint64_t(a.base[c]) << (place[c] + 4);
    }
    for (int i = 0; i < 16; ++i) {
        // Texel i of a half: along the half's long side first.
        const int half = i / 8, k = i % 8;
        const int x = flip ? k % 4 : half * 2 + k / 4, y = flip ? half * 2 + k / 4 : k % 4;
        const int bit = 4 * x + y, step = (half ? b : a).step[k];
        v |= std::uint64_t(step & 1) << bit | std::uint64_t(step >> 1) << (16 + bit);
    }
    return v;
}

} // namespace

std::uint64_t encodeEtc1(const Color8 (&texel)[16], const std::uint8_t (&weight)[16]) {
    long least = LONG_MAX;
    std::uint64_t best = 0;
    for (const bool flip : {false, true}) {
        Half half[2];
        for (int i = 0; i < 16; ++i) {
            const int h = i / 8, k = i % 8;
            const int x = flip ? k % 4 : h * 2 + k / 4, y = flip ? h * 2 + k / 4 : k % 4;
            const Color8& p = texel[x + 4 * y];
            half[h].texel[k] = {{p.r, p.g, p.b}};
            half[h].weight[k] = weight[x + 4 * y];
            half[h].total += weight[x + 4 * y];
        }
        const auto five0 = fits<true>(half[0]), five1 = fits<true>(half[1]);
        const auto near = [](const Fit& a, const Fit& b) {
            for (int c = 0; c < 3; ++c)
                if (b.base[c] - a.base[c] < -4 || b.base[c] - a.base[c] > 3) return false;
            return true;
        };
        const auto consider = [&](const Fit& a, const Fit& b, bool five) {
            const long e = a.error + b.error;
            if (e < least) {
                least = e;
                best = pack(a, b, flip, five);
            }
        };
        bool best5 = false; // The two best bases fit one block
        for (std::size_t i = 0; i < 8 && !best5; ++i)
            for (std::size_t j = 0; j < 8; ++j)
                if (near(five0[i], five1[j])) {
                    consider(five0[i], five1[j], true);
                    best5 = i == 0 && j == 0;
                    break;
                }
        if (!best5) {
            for (std::size_t i = 0; i < 2; ++i) { // Hold one half near the other's best
                int low[3], high[3];
                for (int c = 0; c < 3; ++c) low[c] = five0[i].base[c] - 4, high[c] = five0[i].base[c] + 3;
                consider(five0[i], fits<true>(half[1], &low, &high)[0], true);
                for (int c = 0; c < 3; ++c) low[c] = five1[i].base[c] - 3, high[c] = five1[i].base[c] + 4;
                consider(fits<true>(half[0], &low, &high)[0], five1[i], true);
            }
            consider(fits<false>(half[0])[0], fits<false>(half[1])[0], false);
        }
        if (!least) break;
    }
    return best;
}

void decodeEtc1(std::uint64_t v, Color8 (&texel)[16]) {
    const bool flip = v >> 32 & 1, five = v >> 33 & 1;
    int base[2][3];
    static constexpr int place[3]{56, 48, 40};
    for (int c = 0; c < 3; ++c) {
        if (five) {
            const int a = int(v >> (place[c] + 3) & 31), d = int(v >> place[c] & 7);
            base[0][c] = widen5(a);
            base[1][c] = widen5((a + (d > 3 ? d - 8 : d)) & 31);
        } else {
            base[0][c] = widen4(int(v >> (place[c] + 4) & 15));
            base[1][c] = widen4(int(v >> place[c] & 15));
        }
    }
    const int table[2]{int(v >> 37 & 7), int(v >> 34 & 7)};
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 4; ++x) {
            const int bit = 4 * x + y, half = (flip ? y : x) / 2;
            const int step = kSteps[table[half]][(v >> bit & 1) | (v >> (16 + bit) & 1) << 1];
            texel[x + 4 * y] = {std::uint8_t(byte(base[half][0] + step)), std::uint8_t(byte(base[half][1] + step)), std::uint8_t(byte(base[half][2] + step)), 255};
        }
}

} // namespace ww::convert
