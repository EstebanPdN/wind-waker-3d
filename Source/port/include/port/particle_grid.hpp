#pragma once

namespace port {
// A quad can change position and motion while all four texture corners
// stay unchanged. Keep the original order of each weighted sum.
struct ParticleGridPoint {
    float weight[4];
    float s, t;
    void set(float u, float v, const float (&corner)[4][2]) {
        weight[0] = (1.0f - u) * (1.0f - v);
        weight[1] = u * (1.0f - v);
        weight[2] = u * v;
        weight[3] = (1.0f - u) * v;
        s = t = 0.0f;
        for (unsigned i = 0; i < 4; ++i) {
            s += weight[i] * corner[i][0];
            t += weight[i] * corner[i][1];
        }
    }
};
} // namespace port
