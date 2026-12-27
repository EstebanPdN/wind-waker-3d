// Does cM_rad2s() still give what fmod() gave? Every float from 0 to 4096 radians would take minutes; this takes each
// float around the first turns and random ones up to where fmod() is used again.
//
//   c++ -std=c++20 -O2 Tools/checks/angles.cpp -o angles && ./angles
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <random>

static double left(float f) { // As in Source/game/src/SSystem/SComponent/c_math.cpp
    const double around = 6.2831854820251465;
    double v = f;
    if (f >= 6.2831854820251465f || f <= -6.2831854820251465f) {
        if (f < 16777216.0f && f > -16777216.0f) v -= int(v / around) * around;
        else v = std::fmod(f, around);
    }
    return v;
}

int main() {
    unsigned long tried = 0, wrong = 0;
    const auto test = [&](float f) {
        for (float x : {f, -f}) {
            ++tried;
            if (left(x) != std::fmod(x, 6.2831854820251465)) ++wrong;
        }
    };
    std::uint32_t from, to;
    const float a = 4.0f, b = 64.0f;
    std::memcpy(&from, &a, 4), std::memcpy(&to, &b, 4);
    for (std::uint32_t i = from; i < to; ++i) { float f; std::memcpy(&f, &i, 4); test(f); }
    std::mt19937 random(1);
    for (int i = 0; i < 20'000'000; ++i) {
        std::uint32_t bits = random() % 0x4B800000u; // Below 16777216
        float f; std::memcpy(&f, &bits, 4);
        test(f);
    }
    for (int q = 1; q < 2'000'000; ++q) { // Whole turns and their neighbours
        const float f = float(q * 6.2831854820251465);
        test(f), test(std::nextafterf(f, 0)), test(std::nextafterf(f, 1e9f));
    }
    std::printf("%lu angles, %lu differ\n", tried, wrong);
    return wrong != 0;
}
