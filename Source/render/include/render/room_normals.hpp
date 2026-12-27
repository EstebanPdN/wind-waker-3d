// Surface directions for the shadow lookup on rigid, vertex-painted scenery.
// The original game did not need normals on these unlit triangles.
#pragma once

#include "render/native_format.h"
#include <cmath>
#include <cstring>

namespace render::room {
struct Vector { float x, y, z; };
struct Normal { std::int16_t x, y, z, matrix; };
static_assert(sizeof(Normal) == 8 && sizeof(Vector) == 12);

inline bool needsNormals(const native::Shape& s) {
    return s.groupCount == 1 && !s.matrixKind && s.vertexCount && s.indexCount &&
           s.flags & native::ShapeColor && !(s.flags & (native::ShapeSkin | native::ShapeMovement | native::ShapeNormal));
}

inline bool normals(const std::uint8_t* base, const native::Shape& s, Vector* sums, Normal* out) {
    if (!needsNormals(s) || s.indexCount % 3 || s.stride < sizeof(Vector)) return false;
    std::memset(sums, 0, s.vertexCount * sizeof(Vector));
    const auto position = [&](unsigned index) {
        Vector p;
        std::memcpy(&p, base + s.vertices + index * s.stride, sizeof p);
        return p;
    };
    const auto sub = [](Vector p, Vector q) { return Vector{p.x-q.x, p.y-q.y, p.z-q.z}; };
    for (unsigned i = 0; i < s.indexCount; i += 3) {
        std::uint16_t index[3];
        std::memcpy(index, base + s.indices + 2 * i, sizeof index);
        for (auto v : index) if (v >= s.vertexCount) return false;
        // The port keeps clockwise front faces. The cross product also
        // weights shared vertices by area. A degenerate face contributes zero.
        const auto p = position(index[0]);
        const auto a = sub(position(index[2]), p), b = sub(position(index[1]), p);
        const Vector n{a.y*b.z-a.z*b.y, a.z*b.x-a.x*b.z, a.x*b.y-a.y*b.x};
        for (auto v : index) {
            sums[v].x += n.x;
            sums[v].y += n.y;
            sums[v].z += n.z;
        }
    }
    for (unsigned i = 0; i < s.vertexCount; ++i) {
        const auto& n = sums[i];
        const float square = n.x*n.x + n.y*n.y + n.z*n.z;
        const float scale = square > 1e-16f ? float(native::kNormalOne) / std::sqrt(square) : 0.f;
        out[i] = {std::int16_t(n.x * scale), std::int16_t(n.y * scale), std::int16_t(n.z * scale), 0};
    }
    return true;
}
} // namespace render::room
