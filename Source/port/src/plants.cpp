#include "port/plants.hpp"

#include "port/hd.hpp"
#include "render/hand.hpp"

namespace plants {
namespace {

using namespace render::hand;

constexpr std::uint32_t moreThan(unsigned alpha) { return native::alphaWord(native::Compare::Greater, alpha); }

// The tint mixes the room's shade (C0) and light (K0).
constexpr native::Look kLeaves = fogged(raster(look({{times(Raster, Image0), times(Image0, Fixed), C2}}), C0, K0));
constexpr native::Look kShade = fogged(look({{keep(Fixed), times(Image0, Fixed), C0}}));

constexpr u8 kShadeAlpha = 0x64;

const render::Surface* kept(render::Surface& s, const dKy_tevstr_c* fog) {
    if (fog) dKy_fog_tevstr_set(&s, fog);
    else dKy_fog_set(&s);
    return render::keepSurface(s);
}

} // namespace

constinit const native::PixelState kCut = pixels(Opaque, DepthWritten, native::Cull::None, moreThan(0));
constinit const native::PixelState kSoft = pixels(Over, DepthWritten, native::Cull::None, moreThan(128));
constinit const native::PixelState kFading = pixels(Over, DepthWritten, native::Cull::None, moreThan(0));

const render::Surface* leaves(const native::PixelState& pixel, const native::Image* image, const dKy_tevstr_c* room, const dKy_tevstr_c* fog, u8 alpha, bool grown) {
    render::Surface s = surface(kLeaves, pixel);
    s.image[0] = image;
    const GXColorS10& shade = room->mColorC0;
    const GXColor& light = room->mColorK0;
    std::int16_t (&c)[3][4] = s.colors.color;
    int dark[3]{shade.r, shade.g, shade.b};
    if (grown) hd::plantShade(dark);     // Chains are drawn the same way
    for (unsigned i = 0; i < 3; ++i) c[0][i] = std::int16_t(dark[i]);
    c[2][3] = alpha;
    s.colors.konst[0][0] = light.r, s.colors.konst[0][1] = light.g, s.colors.konst[0][2] = light.b;
    return kept(s, fog);
}

const render::Surface* shade(const dKy_tevstr_c* fog) {
    if (hd::shadows()) return nullptr;   // Their own shadow falls there
    static const native::Image* const l_image = parts::image("plant_shade_image");
    render::Surface s = surface(kShade, pixels(Over, DepthTested, native::Cull::Back, moreThan(0)));
    s.image[0] = l_image;
    s.colors.color[0][3] = kShadeAlpha;
    return kept(s, fog);
}

void Row::add(const float (*now)[4], const float (*before)[4], const cXyz& place) {
    if (!surface_) return;
    if (!poses_ || poses_->full()) {
        draw();
        poses_.emplace(block_);
    }
    poses_->add(now, before, {place.x, place.y, place.z});
}

void Row::draw() {
    if (poses_) render::copies(surface_, poses_->pose(), shape_);
}

} // namespace plants
