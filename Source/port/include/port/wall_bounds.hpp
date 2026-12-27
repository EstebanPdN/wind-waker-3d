#pragma once

namespace port {
// Broad phase of cM3d_Cross_AabCyl. A wall traversal tests many nodes
// against the same cylinder. Recompute immediately after a correction.
struct WallBounds {
    float minX, maxX, minZ, maxZ, minY, maxY;

    template<class Cylinder>
    explicit WallBounds(const Cylinder& cyl) {
        const auto& c = *cyl.GetCP();
        const float r = cyl.GetR();
        minX = c.x - r;
        maxX = c.x + r;
        minZ = c.z - r;
        maxZ = c.z + r;
        minY = c.y;
        maxY = c.y + cyl.GetH();
    }

    template<class Box>
    bool touches(const Box& box) const {
        const auto& lo = *box.GetMinP();
        const auto& hi = *box.GetMaxP();
        return !(lo.x > maxX || hi.x < minX || lo.z > maxZ || hi.z < minZ ||
                 lo.y > maxY || hi.y < minY);
    }
};
} // namespace port
