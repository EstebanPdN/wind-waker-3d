#pragma once

#include "render/native_format.h"
#include <array>

namespace cutscene {
// One 64 x 32 texture, including the shadow. Keep the letters on whole LCD
// pixels while supersampling the curved edges of the silver key.
inline constexpr auto startKey = [] {
    std::array<unsigned, 64 * 32> texels{};
    // Coverage in quarters. The five capitals are 29 x 7 px in total.
    constexpr const char* rows[] = {
        "14441 44444 01410 44441 44444",
        "42013 00400 04240 41014 00400",
        "43000 00400 13031 41014 00400",
        "13431 00400 31013 44441 00400",
        "00034 00400 44444 41240 00400",
        "31024 00400 41014 41033 00400",
        "14441 00400 40004 41004 00400"
    };
    const auto ink = [](int x, int y, const auto& letters) {
        if (x < 18 || x >= 47 || y < 11 || y >= 18) return 0;
        const char c = letters[y-11][x-18];
        return c == ' ' ? 0 : c - '0';
    };
    const auto sq = [](int n) { return n > 0 ? n*n : 0; };
    const auto abs = [](int n) { return n < 0 ? -n : n; };
    for (int y = 0; y < 32; ++y) for (int x = 0; x < 64; ++x) {
        unsigned r = 0, g = 0, b = 0, alpha = 0;
        const int letter = ink(x,y,rows), highlight = ink(x,y-1,rows);
        for (int j = 1; j < 8; j += 2) for (int i = 1; i < 8; i += 2) {
            const int dx = abs(8*x+i-260), dy = 8*y+j-116;
            const int side = sq(dx-100);
            const int d = side + sq(abs(dy)-4);
            int v, a = 255;
            if (d <= 50*50) {
                // Soft vertical sheen with a faint engraved edge below the ink.
                v = 225 - (dy + 12)*3/8 - sq(dx-96)/240;
                v += (255-v)*highlight/6;
                v = (v*(4-letter) + 34*letter)/4;
            } else if (d <= 58*58) {
                v = dy < -24 ? 255 : dy < 20 ? 200 : 146;
            } else if (side + sq(abs(dy-8)-4) <= 58*58) {
                v = 100;
            } else if (side + sq(abs(dy-5)-7) <= 64*64) {
                v = 31;
            } else if (side + sq(abs(dy-16)-5) <= 68*68) {
                v = 9;
                a = 100;
            } else continue;
            const int cool = v < 180 ? 2 : 1;
            r += (v-cool)*a; g += v*a; b += (v == 255 ? 255 : v+2*cool)*a;
            alpha += a;
        }
        if (alpha) texels[native::texelIndex(x,31-y,64)] =
            (r/alpha << 24) | (g/alpha << 16) | (b/alpha << 8) | ((alpha+8)/16);
    }
    return texels;
}();
}
