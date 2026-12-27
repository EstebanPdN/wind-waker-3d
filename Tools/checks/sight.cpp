// What the renderer calls unseen must be outside both pictures of a step, whatever the two cameras are.
//   c++ -std=c++20 -O2 -I Source/render/include -I Source/render/src Tools/checks/sight.cpp -o /tmp/sight && /tmp/sight
#include "sight.hpp"
#include <cstdio>
#include <cstdlib>
#include <random>

using namespace render;

static std::mt19937 rng(0x5167);
static float any(float from, float to) { return std::uniform_real_distribution<float>(from, to)(rng); }

static Matrix lookFrom(const float (&eye)[3], float turn, float lean, float roll) {
    const float st = std::sin(turn), ct = std::cos(turn), sl = std::sin(lean), cl = std::cos(lean), sr = std::sin(roll), cr = std::cos(roll);
    const float x[3]{ct, 0, -st}, y[3]{st * sl, cl, ct * sl}, z[3]{st * cl, -sl, ct * cl};
    Matrix m;
    for (int i = 0; i < 3; ++i) m.m[0][i] = cr * x[i] + sr * y[i], m.m[1][i] = cr * y[i] - sr * x[i], m.m[2][i] = z[i];
    for (auto& row : m.m) row[3] = -(row[0] * eye[0] + row[1] * eye[1] + row[2] * eye[2]);
    return m;
}
static void perspective(float (&p)[4][4], float fovy, float aspect) {
    const float c = 1 / std::tan(fovy / 2);
    std::memset(p, 0, sizeof p);
    p[0][0] = c / aspect, p[1][1] = c, p[2][2] = -0.0001f, p[2][3] = -1, p[3][2] = -1;
}
static bool shown(const Matrix& view, const float (&p)[4][4], const float* place) {
    float v[3], c[4];
    apply(view, place, v);
    for (int i = 0; i < 4; ++i) c[i] = p[i][0] * v[0] + p[i][1] * v[1] + p[i][2] * v[2] + p[i][3];
    return c[3] + c[0] >= 0 && c[3] - c[0] >= 0 && c[3] + c[1] >= 0 && c[3] - c[1] >= 0;
}

int main() {
    unsigned long balls = 0, hidden = 0, missed = 0, wrong = 0;
    for (int n = 0; n < 4000; ++n) {
        const bool sea = n & 1, still = n % 5 == 0, isFlat = n % 7 == 0, jump = n % 11 == 0;
        const float far = sea ? 200000.f : 6000.f;
        const float before[3]{any(-far, far), any(-500, 4000), any(-far, far)};
        const float reach = still ? 0.f : 100.f;
        const float eye[3]{before[0] + any(-reach, reach), before[1] + any(-reach, reach), before[2] + any(-reach, reach)};
        const float turn = any(-3.1f, 3.1f), lean = any(-1.2f, 1.2f), roll = any(-0.1f, 0.1f), change = still ? 0.f : 0.3f;
        Eye e{};
        float origin[3]{};
        if (isFlat) {
            e.view = e.before = kUnit;
            e.flat = true;
            e.projection[0][0] = 2 / 640.f, e.projection[1][1] = -2 / 480.f, e.projection[2][2] = -0.001f, e.projection[3][3] = 1;
            e.projection[0][3] = -1, e.projection[1][3] = 1;
        } else {
            e.view = lookFrom(eye, turn, lean, roll);
            e.before = lookFrom(before, turn + any(-change, change), lean + any(-change, change), roll);
            const float fovy = any(0.4f, 1.5f);
            perspective(e.projection, fovy, 5 / 3.f);
            perspective(e.projectionBefore, fovy + any(-0.1f, 0.1f), 5 / 3.f);
            e.moves = !jump;
            for (int i = 0; i < 3; ++i) origin[i] = std::nearbyint(eye[i] / 64) * 64;
        }
        Sight sight;
        sight.set(e, origin);
        Matrix half = e.view;
        float between[4][4];
        std::memcpy(between, e.projection, sizeof between);
        if (e.moves) {
            half = halfwayView(e.before, e.view);
            for (int r = 0; r < 4; ++r) for (int c = 0; c < 4; ++c) between[r][c] = (e.projection[r][c] + e.projectionBefore[r][c]) * 0.5f;
        }
        const float part = e.moves || e.flat ? 0.5f : 0.f;
        for (int b = 0; b < 500; ++b) {
            const float radius = std::pow(10.f, any(-1, 3)), width = isFlat ? 900.f : std::pow(10.f, any(1, 4));
            const float place[3]{isFlat ? 320 + any(-width, width) : any(-width, width), isFlat ? 240 + any(-width, width) : any(-width, width), any(-width, width)};
            const float way[3]{any(-300, 300), any(-300, 300), any(-300, 300)};
            const bool mayStay = b % 3 == 0;
            const bool misses = sight.misses(place, way, radius, mayStay);
            ++balls, hidden += misses;
            bool seen = false;
            for (int k = 0; k < 24; ++k) {
                float d[3]{any(-1, 1), any(-1, 1), any(-1, 1)};
                const float l = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]) + 1e-9f;
                float now[3], then[3], stay[3];
                for (int i = 0; i < 3; ++i) {
                    now[i] = origin[i] + place[i] + d[i] / l * radius;
                    then[i] = now[i] - part * way[i], stay[i] = now[i];
                }
                seen |= shown(e.view, e.projection, now) || shown(half, between, then) || (mayStay && shown(half, between, stay));
            }
            wrong += misses && seen;
            missed += !misses && !seen;
        }
    }
    std::printf("%lu balls, %lu called unseen, %lu of them wrongly; %lu more had no sample in the pictures\n", balls, hidden, wrong, missed);
    return wrong || !hidden;
}
