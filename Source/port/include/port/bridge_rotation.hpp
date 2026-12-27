#pragma once

namespace port::bridge {
// The plank constraints only transform the Z axis. Keep the game's
// quantised sines and cosines and multiply by length after the rotations.
template<class Vec>
inline void segment(Vec& out, float sy, float cy, float sx, float cx, float length) {
    out.x = (sy * cx) * length;
    out.y = -sx * length;
    out.z = (cy * cx) * length;
}

// Translation followed by Y, X, Z. Reuse the same products for both
// directions of the plank without composing three affine matrices.
template<class Vec>
inline void plank(float (*m)[4], const Vec& pos, float sy, float cy, float sx, float cx, float sz, float cz) {
    const float a = sy * sx, b = cy * sx;
    m[0][0] = cy * cz + a * sz;
    m[0][1] = cy * -sz + a * cz;
    m[0][2] = sy * cx;
    m[0][3] = pos.x;
    m[1][0] = cx * sz;
    m[1][1] = cx * cz;
    m[1][2] = -sx;
    m[1][3] = pos.y;
    m[2][0] = -sy * cz + b * sz;
    m[2][1] = -sy * -sz + b * cz;
    m[2][2] = cy * cx;
    m[2][3] = pos.z;
}
} // namespace port::bridge
