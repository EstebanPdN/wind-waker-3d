// port/sea_table.hpp against the loop of the game's daSea_packet_c::execute(), for every place and bit by bit.
// c++ -std=c++20 -O2 -ffp-contract=off -ISource/port/include Tools/checks/sea_table.cpp -o /tmp/sea_table && /tmp/sea_table
#include "port/sea_table.hpp"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <random>
#include <utility>

constexpr int N = 65;
static float gCosine[4096];
static float cosine(std::int16_t a) { return gCosine[std::uint16_t(a) >> 4]; }

static void original(float* table, const port::sea::Waves& w, float base) {
    float fade[N];
    for (float& f : fade) f = 1.0f;
    const float frac = 1.0f / 6;
    for (int i = 0; i < 6; ++i) fade[i] = fade[N - 1 - i] = frac * i;
    std::int16_t theta[4];
    std::memcpy(theta, w.start, sizeof theta);
    for (int z = 1; z < N - 1; ++z) {
        float* p = table + N * z + 1;
        std::int16_t t[4];
        std::memcpy(t, theta, sizeof t);
        for (int x = 1; x < N - 1; ++x, ++p) {
            *p = w.height[0] * cosine(t[0]) + w.height[1] * cosine(t[1]) + w.height[2] * cosine(t[2]) + w.height[3] * cosine(t[3]) + base;
            *p *= fade[z] * fade[x];
            for (int i = 0; i < 4; ++i) t[i] += w.byX[i];
        }
        for (int i = 0; i < 4; ++i) theta[i] += w.byZ[i];
    }
}

int main() {
    for (int i = 0; i < 4096; ++i) gCosine[i] = std::cos(i * 6.2831853f / 4096);
    std::mt19937 random(1);
    static float memory[2][N * N], expected[2][N * N];
    unsigned long seen = 0, wrong = 0;
    for (int run = 0; run < 200; ++run) {
        port::sea::HeightTable<N> now, before;
        now.place(memory[0]), before.place(memory[1]);
        const float base = random() % 3 ? std::uniform_real_distribution<float>(-500, 500)(random) : 1.0f;
        now.still(base), before.still(base);
        for (auto& t : expected) for (float& h : t) h = base;
        int current = 0;
        for (int step = 0; step < 30; ++step) {
            std::swap(now, before), current ^= 1;
            if (random() % 8) {              // Otherwise the sea stands still in this step, as it does indoors
                port::sea::Waves w;
                const bool flat = random() % 5 == 0;
                for (int i = 0; i < 4; ++i) {
                    w.height[i] = flat ? 0.0f : std::uniform_real_distribution<float>(-90, 90)(random);
                    w.start[i] = std::int16_t(random()), w.byX[i] = std::int16_t(random()), w.byZ[i] = std::int16_t(random());
                }
                now.set(w);
                original(expected[current], w, base);
            }
            for (int reads = random() % 3000; reads; --reads) {
                const int x = random() % (N - 1), z = random() % (N - 1);
                const bool old = random() & 1;
                const float* got = (old ? before : now).cell(x, z, cosine);
                const float* want = expected[current ^ old] + x + N * z;
                for (int i : {0, 1, N, N + 1}) ++seen, wrong += std::memcmp(got + i, want + i, 4) != 0;
            }
        }
    }
    std::printf("%lu heights read, %lu wrong\n", seen, wrong);
    return wrong != 0;
}
