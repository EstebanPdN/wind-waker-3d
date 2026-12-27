#include "port/trail.hpp"

#include "render/hand.hpp"

namespace trail {

void draw(const native::Image* image, const GXColor& color, const cXyz* top, const cXyz* root, int edges, int fresh) {
    using namespace render::hand;
    static constexpr native::Look kLook = look({{keep(Raster), times(Raster, Image0)}});
    static constexpr render::Surface kSurface = surface(kLook, pixels(Over, DepthTested, native::Cull::None, native::alphaWord(native::Compare::Greater, 0)));

    auto* const corners = render::vertices<render::MovingVertex>(2 * edges);
    if (!corners) return;
    render::Surface s = kSurface;
    s.image[0] = image;

    // Half a step ago the blade had come half the way through the edges that are new in this step. In the picture of that
    // moment those beyond lie where the blade was.
    const auto lead = [fresh](const cXyz* edge) {
        const cXyz &a = edge[fresh / 2], &b = edge[(fresh + 1) / 2];
        return cXyz((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f, (a.z + b.z) * 0.5f);
    };
    const float (&o)[3] = render::origin();
    const int part = 0xFF / (edges / 2);
    for (int side = 0; side < 2; ++side) {
        const cXyz* const edge = side ? top : root; // The root first: that cuts the squares as the original does
        const cXyz blade = lead(edge);
        for (int i = 0; i < edges; ++i) {
            const cXyz& at = edge[i];
            render::MovingVertex& v = corners[2 * i + side];
            v.x = at.x - o[0], v.y = at.y - o[1], v.z = at.z - o[2];
            v.way = 2 * i < fresh ? render::movement(2 * (at.x - blade.x), 2 * (at.y - blade.y), 2 * (at.z - blade.z)) : render::Movement{};
            v.s = float((edges - 1 - i) * part) / 256;
            v.t = side ? 0 : 255.f / 256;
            v.color[0] = color.r, v.color[1] = color.g, v.color[2] = color.b, v.color[3] = color.a;
        }
    }
    render::batch(render::keepSurface(s), render::world(), render::Primitive::Strip, corners, 2 * edges);
}

} // namespace trail
