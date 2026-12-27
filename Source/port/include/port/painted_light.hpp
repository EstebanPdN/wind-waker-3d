#ifndef WW_PORT_PAINTED_LIGHT_HPP
#define WW_PORT_PAINTED_LIGHT_HPP

#include "render/native_format.h"

namespace hd {
// HDV2 stores the difference from this exact model. Verify all its colours
// before touching any vertices, even for shapes sharing a geometry key.
inline bool matchesLight(const std::uint8_t* base, const native::Shape* shapes,
                         unsigned size, unsigned vertices, const std::uint8_t* patch) {
    std::uint32_t check = 2166136261u;
    for (unsigned i = 0; i < size; ++i) {
        const auto& s = shapes[i];
        if (s.vertexCount > vertices) return false;
        vertices -= s.vertexCount;
        if (!(s.flags & native::ShapeColor)) continue;
        for (unsigned v = 0; v < s.vertexCount; ++v) {
            const auto* color = base + s.vertices + (v + 1) * s.stride - 4;
            for (unsigned c = 0; c < 3; ++c) check = (check ^ color[c]) * 16777619u;
        }
    }
    for (unsigned i = 0; i < 4; ++i)
        if (patch[i] != std::uint8_t(check >> (8 * i))) return false;
    return vertices == 0;
}

inline void toggleLight(std::uint8_t* base, const native::Shape& s, const std::uint8_t* patch, unsigned parts) {
    for (unsigned v = 0; v < s.vertexCount; ++v, patch += parts) {
        auto* color = base + s.vertices + (v + 1) * s.stride - 4;
        for (unsigned c = 0; c < 3; ++c) color[c] ^= patch[parts == 3 ? c : 0];
    }
}

// Painted RGB is the fraction of the light K0 that reaches the vertex. Only this
// mix should start at black. A constant C0 can instead be the colour of an
// entire effect, with the vertices and textures controlling only its opacity.
constexpr bool paintedMix(const native::Look& look, unsigned shapeFlags) {
    if (!(shapeFlags & native::ShapeColor)) return false;
    for (unsigned c = 0; c < 3; ++c) {
        if (look.select[c] >= 3 || look.high[c] != native::P_Konst + c ||
            (look.low[c] != native::P_Color + c && look.low[c] != native::P_Sum + c)) return false;
    }
    return true;
}
} // namespace hd

#endif
