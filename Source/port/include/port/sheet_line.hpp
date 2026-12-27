// A line across a surface of rows (JPAPen::Sheet), between the last row and this one. The GameCube's quads weigh their
// four corners for every point; here the ends of the line are found once and its points lie at equal steps between two of
// them, which is the same place.
#ifndef WW_PORT_SHEET_LINE_HPP
#define WW_PORT_SHEET_LINE_HPP

#include "render/render.hpp"

namespace port {

struct SheetLine {
    enum { Most = 3 };                       // Points of a row
    static constexpr int kBits = 14, kOne = 1 << kBits; // Movements are added up in whole numbers, with this for one
    struct End { float x, y, z; int way[3]; } end[Most];

    // `u` is how far the line is from the last row (0) to this one (1). Place: anything with x, y, z.
    template <class Place> void set(const Place* last, const render::Movement* lastWay, const Place* now, const render::Movement* nowWay, unsigned points, float u) {
        if (u == 1.0f) {
            for (unsigned i = 0; i < points; ++i)
                end[i] = {now[i].x, now[i].y, now[i].z, {nowWay[i].x * kOne, nowWay[i].y * kOne, nowWay[i].z * kOne}};
            return;
        }
        const float before = 1.0f - u;
        const int part = int(u * float(kOne) + 0.5f);
        for (unsigned i = 0; i < points; ++i) {
            const render::Movement &a = lastWay[i], &b = nowWay[i];
            end[i] = {before * last[i].x + u * now[i].x, before * last[i].y + u * now[i].y, before * last[i].z + u * now[i].z,
                {a.x * kOne + (b.x - a.x) * part, a.y * kOne + (b.y - a.y) * part, a.z * kOne + (b.z - a.z) * part}};
        }
    }

    // Calls put(number, x, y, z, movement) for all points: `cells` between two ends, `part` = 1 / cells.
    template <class Put> void walk(unsigned points, unsigned cells, float part, Put&& put) const {
        unsigned number = 0;
        for (unsigned j = 0; j + 1 < points; ++j) {
            const End &a = end[j], &b = end[j + 1];
            const float dx = (b.x - a.x) * part, dy = (b.y - a.y) * part, dz = (b.z - a.z) * part;
            const auto stepOf = [&](int k) { return int(float(b.way[k] - a.way[k]) * part); };
            const int step[3]{stepOf(0), stepOf(1), stepOf(2)};
            int wx = a.way[0] + kOne / 2, wy = a.way[1] + kOne / 2, wz = a.way[2] + kOne / 2;
            float x = a.x, y = a.y, z = a.z;
            for (unsigned i = 0; i < cells; ++i) {
                put(number++, x, y, z, movement(wx, wy, wz));
                x += dx, y += dy, z += dz;
                wx += step[0], wy += step[1], wz += step[2];
            }
        }
        const End& e = end[points - 1];
        put(number, e.x, e.y, e.z, movement(e.way[0] + kOne / 2, e.way[1] + kOne / 2, e.way[2] + kOne / 2));
    }

private:
    static render::Movement movement(int x, int y, int z) {
        using Part = decltype(render::Movement::x);
        return {Part(x >> kBits), Part(y >> kBits), Part(z >> kBits), 0};
    }
};

} // namespace port

#endif // WW_PORT_SHEET_LINE_HPP
