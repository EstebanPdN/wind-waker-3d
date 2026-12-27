#pragma once

namespace port::sea {
// Wave queries used for physics follow a different diagonal from the
// display mesh. Cache only the original plane coefficients, never a height.
// The sea packet invalidates this on table changes, including same-step ones.
template<class Vec>
struct Planes {
    struct Entry {
        Vec normal;
        float base;
        unsigned tag;
    };
    Entry entries[64]{};
    void clear() {
        for (auto& entry : entries) entry.tag = 0;
    }
    template<class Build>
    float sample(unsigned column, unsigned row, bool high, float x, float z, Build build) {
        const unsigned tag = 1 + (row * 64 + column) * 2 + unsigned(high);
        auto& p = entries[(tag * 2654435761u) >> 26];
        if (p.tag != tag) {
            build(&p.normal, &p.base);
            p.tag = tag;
        }
        return -((p.normal.x * x) + (p.normal.z * z) + p.base) / p.normal.y;
    }
};

// All corners of a grid column share X, and all corners of a row share Z.
// Keep the original interpolation order, including the diagonal tie.
struct Axis {
    int cell;
    float fraction;
};

template<int Cells, int Spacing>
inline Axis axis(float world, float start) {
    const float n = (world - start) * (1.0f / Spacing);
    if (!(n >= 0.0f && n < Cells - 1)) return {-1, 0.0f};
    const int cell = int(n);
    return {cell, n - cell};
}

// `h` is the height of the cell both lie in.
template<int Cells>
inline float heightAt(const float* h, const Axis& x, const Axis& z) {
    const float first = h[0], last = h[Cells + 1];
    const bool right = x.fraction >= z.fraction;
    const float side = right ? h[1] : h[Cells];
    const float more = right ? x.fraction : z.fraction;
    const float less = right ? z.fraction : x.fraction;
    return first + more * (side - first) + less * (last - side);
}

template<int Cells>
inline float height(const float* table, const Axis& x, const Axis& z, float outside) {
    if (x.cell < 0 || z.cell < 0) return outside;
    return heightAt<Cells>(table + x.cell + Cells * z.cell, x, z);
}
} // namespace port::sea
