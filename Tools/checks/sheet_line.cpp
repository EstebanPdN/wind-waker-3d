// Compares port/sheet_line.hpp with the weighted corners of the GameCube's quads, point by point, over random rows.
// c++ -std=c++20 -O2 -ffp-contract=off -ISource/port/include -ISource/render/include Tools/checks/sheet_line.cpp -o /tmp/sheet_line && /tmp/sheet_line
#include "port/sheet_line.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>

struct Place { float x, y, z; };

int main() {
    std::mt19937 random(1);
    double farthest = 0;                     // Beside the size of the numbers
    int most = 0;
    unsigned long seen = 0, exact = 0, ends = 0;
    for (int round = 0; round < 2000000; ++round) {
        const float size = std::pow(10.0f, 1 + random() % 5);
        std::uniform_real_distribution<float> where(-size, size), near(-300, 300);
        std::uniform_int_distribution<int> way(-31999, 31999), slow(-300, 300);
        const unsigned points = 2 + random() % 2, cells = 1 + random() % (points == 2 ? 8 : 4), along = 1 + random() % 8;
        const float part = 1.0f / float(cells);
        const float u = (1 + random() % along) / float(along);
        Place row[2][3];
        render::Movement ways[2][3];
        const Place middle{where(random), where(random), where(random)};
        const bool fast = random() % 4 == 0;
        for (auto& r : row) for (auto& p : r) p = {middle.x + near(random), middle.y + near(random), middle.z + near(random)};
        for (auto& r : ways) for (auto& w : r) {
            const auto one = [&] { return std::int16_t(fast ? way(random) : slow(random)); };
            w.x = one(), w.y = one(), w.z = one(), w.zero = 0;
        }
        port::SheetLine line;
        line.set(row[0], ways[0], row[1], ways[1], points, u);
        line.walk(points, cells, part, [&](unsigned a, float x, float y, float z, render::Movement got) {
            const unsigned j = points == 3 && a >= cells ? 1 : 0;
            const float v = float(a - j * cells) * part;
            const double w[4]{(1.0 - u) * (1.0 - v), u * (1.0 - v), double(u) * v, (1.0 - u) * v};
            const auto mix = [&](auto member, const auto* last, const auto* now) {
                return w[0] * last[j].*member + w[1] * now[j].*member + w[2] * now[j + 1].*member + w[3] * last[j + 1].*member;
            };
            const double off = std::max({std::fabs(mix(&Place::x, row[0], row[1]) - x), std::fabs(mix(&Place::y, row[0], row[1]) - y), std::fabs(mix(&Place::z, row[0], row[1]) - z)});
            farthest = std::max(farthest, off / (size + 300));
            const double m[3]{mix(&render::Movement::x, ways[0], ways[1]), mix(&render::Movement::y, ways[0], ways[1]), mix(&render::Movement::z, ways[0], ways[1])};
            const int g[3]{got.x, got.y, got.z};
            for (int i = 0; i < 3; ++i) most = std::max(most, int(std::ceil(std::fabs(m[i] - g[i]) - 0.5)));
            if (u == 1.0f && (v == 0.0f || v == 1.0f)) {
                const Place& p = row[1][j + (v == 1.0f)];
                ++ends, exact += p.x == x && p.y == y && p.z == z;
            }
            ++seen;
        });
    }
    std::printf("%lu points; places off by at most %.2e of their size; movements by at most %d of 1/%d units; %lu of %lu points of a row exact\n",
        seen, farthest, most, native::kMovementOne, exact, ends);
    return farthest > 1e-6 || exact != ends;
}
