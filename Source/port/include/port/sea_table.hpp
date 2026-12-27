// The heights of the waves around the player: four waves for each of 63 x 63 places, whose rim fades to the still water.
// The game worked all of them out in every step. Here a table keeps what the step's waves were made with, and works out
// a tile of eight by eight places when somebody reads one of them: the camera sees about a third. The numbers are the
// game's, bit by bit.
#ifndef WW_PORT_SEA_TABLE_HPP
#define WW_PORT_SEA_TABLE_HPP

#include <cstdint>

namespace port::sea {

struct Waves {
    float height[4];
    std::int16_t start[4];                   // The angle at the second place of the second row
    std::int16_t byX[4], byZ[4];             // What it grows by from one place to the next
};

template <int Cells> class HeightTable {
public:
    static constexpr int kTile = 8, kTiles = (Cells + kTile - 1) / kTile;
    static_assert(kTiles <= 32);

    void place(float* memory) { heights_ = memory; }
    // Still water everywhere, without waves. The rim stays as it is here from then on.
    void still(float base) {
        for (int i = 0; i < Cells * Cells; ++i) heights_[i] = base;
        base_ = base;
        for (auto& row : made_) row = ~0u;
    }
    void set(const Waves& waves) {
        waves_ = waves;
        for (auto& row : made_) row = 0;
    }
    // The height at the place, with those to its right, below it and between them: at[0], at[1], at[Cells], at[Cells + 1].
    template <class Cosine> const float* cell(int x, int z, Cosine cosine) {
        const int left = x / unsigned(kTile), right = (x + 1) / unsigned(kTile), top = z / unsigned(kTile), bottom = (z + 1) / unsigned(kTile);
        const std::uint32_t both = 1u << left | 1u << right;
        if (both & ~(made_[top] & made_[bottom])) [[unlikely]] {
            make(left, top, cosine);
            make(right, top, cosine);
            make(left, bottom, cosine);
            make(right, bottom, cosine);
        }
        return heights_ + x + Cells * z;
    }

private:
    static float fade(int at) {              // Over the six places at the rim
        const int far = at < Cells - 1 - at ? at : Cells - 1 - at;
        constexpr float part = 1.0f / 6;
        return far < 6 ? part * float(far) : 1.0f;
    }

    template <class Cosine> [[gnu::noinline]] void make(int column, int row, Cosine cosine) {
        if (made_[row] >> column & 1) return;
        made_[row] |= 1u << column;
        const int x0 = column ? column * kTile : 1, x1 = (column + 1) * kTile < Cells - 1 ? (column + 1) * kTile : Cells - 1;
        const int z0 = row ? row * kTile : 1, z1 = (row + 1) * kTile < Cells - 1 ? (row + 1) * kTile : Cells - 1;
        const float h0 = waves_.height[0], h1 = waves_.height[1], h2 = waves_.height[2], h3 = waves_.height[3], base = base_;
        const bool flat = h0 == 0 && h1 == 0 && h2 == 0 && h3 == 0;
        float fadeX[kTile];
        for (int x = x0; x < x1; ++x) fadeX[x - x0] = fade(x);
        // Angles are whole numbers that start again after 65536: any sum of steps is the same angle.
        const std::uint32_t d0 = std::uint32_t(waves_.byX[0]), d1 = std::uint32_t(waves_.byX[1]), d2 = std::uint32_t(waves_.byX[2]), d3 = std::uint32_t(waves_.byX[3]);
        for (int z = z0; z < z1; ++z) {
            float* out = heights_ + z * Cells + x0;
            const float fadeZ = fade(z);
            if (flat) {
                for (int x = x0; x < x1; ++x) *out++ = base * (fadeZ * fadeX[x - x0]);
                continue;
            }
            const auto first = [&](int i) { return std::uint32_t(waves_.start[i]) + std::uint32_t(waves_.byX[i]) * std::uint32_t(x0 - 1) + std::uint32_t(waves_.byZ[i]) * std::uint32_t(z - 1); };
            std::uint32_t a0 = first(0), a1 = first(1), a2 = first(2), a3 = first(3);
            for (int x = x0; x < x1; ++x) {
                const float sum = h0 * cosine(std::int16_t(a0)) + h1 * cosine(std::int16_t(a1)) + h2 * cosine(std::int16_t(a2)) + h3 * cosine(std::int16_t(a3)) + base;
                *out++ = sum * (fadeZ * fadeX[x - x0]);
                a0 += d0, a1 += d1, a2 += d2, a3 += d3;
            }
        }
    }

    float* heights_ = nullptr;
    float base_ = 0;
    Waves waves_{};
    std::uint32_t made_[kTiles]{};
};

} // namespace port::sea

#endif // WW_PORT_SEA_TABLE_HPP
