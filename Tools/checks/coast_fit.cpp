// Host test: c++ -std=c++20 -ISource/port/include Tools/checks/coast_fit.cpp
#include "port/minimap.hpp"
#include <cassert>
#include <cmath>
#include <cstdio>

int main() {
    using namespace minimap;
    unsigned samples = 0;
    for (int x = -1300; x <= 1428; x += 3) {
        for (int y = -1300; y <= 1428; y += 3) {
            const auto view = CoastView::fit(x,y);
            assert(view.size > 0 && view.size <= side);
            assert(view.x >= 0 && view.x + view.size <= side);
            assert(view.y >= 0 && view.y + view.size <= side);
            const float px = view.project(x,view.x), py = view.project(y,view.y);
            assert(px >= 13.99f && py >= 13.99f && px <= 114.01f && py <= 114.01f);
            if (x >= 14 && x <= 114 && y >= 14 && y <= 114)
                assert(view.size == side && px == x && py == y);
            ++samples;
        }
    }

    // Windfall, point 102. Sector 11's PAL 2DMA is 11,722 units square.
    const int x = 64 + std::lround((-25024.f + 566.5f)*128/11722.f);
    const int y = 64 + std::lround((-174975.f + 200051.f)*128/11722.f);
    const auto view = CoastView::fit(x,y);
    assert(view.size >= 40 && view.x > view.size && view.y == 0);
    assert(view.project(x,view.x) < view.x && view.project(y,view.y) > view.size);
    std::printf("%u positions checked. Windfall chart %d px, boat at %.1f, %.1f\n",
                samples,view.size,view.project(x,view.x),view.project(y,view.y));
}
