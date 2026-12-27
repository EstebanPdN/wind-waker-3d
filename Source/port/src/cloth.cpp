#include "port/cloth.hpp"

#include "JSystem/J3DGraphBase/J3DSys.h"
#include "port/moving.hpp"
#include "render/hand.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace cloth {

// ---- The net ----

Net::Net(const native::Model& part) {
    if (!part.shapeCount || !parts::shape(part).sources) return;
    const native::Shape& s = parts::shape(part);
    corners_ = s.vertexCount;
    indices_ = s.indexCount;
    source_ = parts::sources(part);
    index_ = parts::indices(part);
    stride_ = s.stride;
    place_ = reinterpret_cast<const std::uint8_t*>(&part) + s.vertices + 12 + (s.flags & (native::ShapeNormal | native::ShapeSkin) ? 8 : 0);
    floats_ = s.flags & native::ShapeTexture0Float;
    s_ = t_ = s.textureStep[0];
}

Net::Net(unsigned columns, unsigned rows, float across, float down)
    : corners_(columns * rows), indices_((columns - 1) * (rows - 1) * 6), columns_(columns), s_(across / float(columns - 1)), t_(down / float(rows - 1)) {}

void Net::place(unsigned corner, float& s, float& t) const {
    if (columns_) {
        s = float(corner % columns_) * s_;
        t = float(corner / columns_) * t_;
    } else if (floats_) {
        float at[2];
        std::memcpy(at, place_ + corner * stride_, sizeof at);
        s = at[0], t = at[1];
    } else {
        std::int16_t at[2];
        std::memcpy(at, place_ + corner * stride_, sizeof at);
        s = at[0] * s_, t = at[1] * t_;
    }
}

void Net::triangles(std::uint16_t* index) const {
    if (!columns_) {
        std::memcpy(index, index_, indices_ * sizeof *index);
        return;
    }
    // As the original's strips cut each square: they run down between two columns.
    for (unsigned a = 0; a + columns_ < corners_; ++a) {
        if (a % columns_ == columns_ - 1) continue;
        const unsigned b = a + 1, c = a + columns_, d = c + 1;
        for (const unsigned corner : {a, b, c, b, d, c}) *index++ = std::uint16_t(corner);
    }
}

// ---- The corners ----

Sheet sheet(const Net& net, const Points& p, const float (*m)[4], const render::Light* sun, const render::Light* lamp, bool back) {
    const unsigned corners = net.corners(), indices = net.indices(), sides = back ? 2 : 1;
    Sheet out;
    if (!corners) return out;
    out.corner = render::vertices<render::MovingVertex2>(sides * corners);
    auto* index = render::vertices<std::uint16_t>(sides * indices);
    if (!out.corner || !index) return {};
    for (unsigned i = 0; i < corners; ++i) {
        const unsigned n = net.point(i);
        const cXyz& at = p.place[n];
        render::MovingVertex2& v = out.corner[i];
        v.x = at.x, v.y = at.y, v.z = at.z;
        v.way = p.before ? render::movement(at.x - p.before[n].x, at.y - p.before[n].y, at.z - p.before[n].z) : render::Movement{};
        net.place(i, v.s, v.t);

        float light[2][2]{};         // Of the front and the back: the colour's red and green
        if (p.normal) {
            const cXyz& nrm = p.normal[n];
            const float normal[3]{m[0][0] * nrm.x + m[0][1] * nrm.y + m[0][2] * nrm.z, m[1][0] * nrm.x + m[1][1] * nrm.y + m[1][2] * nrm.z, m[2][0] * nrm.x + m[2][1] * nrm.y + m[2][2] * nrm.z};
            const float length = normal[0] * normal[0] + normal[1] * normal[1] + normal[2] * normal[2];
            const float world[3]{m[0][0] * at.x + m[0][1] * at.y + m[0][2] * at.z + m[0][3], m[1][0] * at.x + m[1][1] * at.y + m[1][2] * at.z + m[1][3], m[2][0] * at.x + m[2][1] * at.y + m[2][2] * at.z + m[2][3]};
            for (const render::Light* l : {sun, lamp}) {
                if (!l) continue;
                const float way[3]{l->place[0] - world[0], l->place[1] - world[1], l->place[2] - world[2]};
                const float square = length * (way[0] * way[0] + way[1] * way[1] + way[2] * way[2]);
                if (!(square > 0)) continue;
                const float share = (normal[0] * way[0] + normal[1] * way[1] + normal[2] * way[2]) / std::sqrt(square);
                float* const side = light[share < 0];
                side[0] += std::fabs(share) * l->color[0];
                side[1] += std::fabs(share) * l->color[1];
            }
        }
        const auto lit = [](render::MovingVertex2& to, const float (&by)[2]) {
            to.s1 = std::min(by[0], 1.f), to.t1 = std::min(by[1], 1.f);
            to.color[0] = std::uint8_t(to.s1 * 255), to.color[1] = std::uint8_t(to.t1 * 255), to.color[2] = 0, to.color[3] = 255;
        };
        lit(v, light[0]);
        if (back) {
            render::MovingVertex2& w = out.corner[corners + i];
            w = v;
            lit(w, light[1]);
        }
    }
    net.triangles(index);
    if (back)
        for (unsigned i = 0; i < indices; i += 3) {
            std::uint16_t* const turned = index + indices + i;
            turned[0] = std::uint16_t(index[i] + corners), turned[1] = std::uint16_t(index[i + 2] + corners), turned[2] = std::uint16_t(index[i + 1] + corners);
        }
    out.index = index;
    out.indices = sides * indices;
    return out;
}

// ---- The colours ----

namespace {

using namespace render::hand;

// Image0: the sheet's. Image1: the ramp; its red rises with the light, its green with the lamp's.
constexpr native::Look clothLook(bool lamp, bool fades, bool filled) {
    const Constant shade = colorAlpha(C0, fades ? C0 : Full);
    native::Look l = look({
        {mix(Fixed, Raster, redOf(Image1)), filled ? keep(Fixed) : times(Image0, Fixed), shade},
        {times(Before, Image0), keep(Before)},
    });
    if (lamp) addStage(l, {timesAdd(greenOf(Image1), Fixed, Before), keep(Before), C2});
    return fogged(from(raster(l, C1, C1), 1, native::Generator::Texture1));
}

constexpr auto kLooks = [] {
    std::array<native::Look, 6> all{};
    for (unsigned fades = 0; fades < 2; ++fades) {
        all[3 * fades] = clothLook(false, fades, false);
        all[3 * fades + 1] = clothLook(true, fades, false);
        all[3 * fades + 2] = clothLook(true, fades, true);
    }
    return all;
}();

constexpr std::uint32_t moreThan(unsigned alpha) { return native::alphaWord(native::Compare::Greater, alpha); }

} // namespace

constinit const Kind kCut{pixels(Over, DepthWritten, native::Cull::Back, moreThan(128))};
constinit const Kind kCutLampFills{pixels(Over, DepthWritten, native::Cull::Back, moreThan(128)), false, true};
constinit const Kind kGhostly{pixels(Over, DepthWritten, native::Cull::Back, moreThan(32)), true, true};
constinit const Kind kFading{pixels(Over, DepthWritten, native::Cull::Back), true, true};
constinit const Kind kWhole{pixels(Opaque, DepthWritten, native::Cull::Back), false, true};

void draw(const Kind& kind, const Net& net, const Points& points, const float (*toWorld)[4], const void* key, const dKy_tevstr_c* tevstr, const native::Image* image, const native::Image* ramp, bool back) {
    const bool lamp = tevstr->mColorK1.a != 0;
    render::Surface s = surface(kLooks[3 * kind.fades + (lamp ? 1 + kind.lampFills : 0)], kind.pixel);
    s.image[0] = image;
    s.image[1] = ramp;
    const GXColorS10& shade = tevstr->mColorC0;
    const GXColor &light = tevstr->mColorK0, &lit = tevstr->mColorK1;
    const std::int16_t colors[3][4]{{shade.r, shade.g, shade.b, shade.a}, {light.r, light.g, light.b, light.a}, {lit.r, lit.g, lit.b, lit.a}};
    std::memcpy(s.colors.color, colors, sizeof colors);
    dKy_fog_tevstr_set(&s, tevstr);
    const render::Pose* pose = moving::pose(key, toWorld);
    if (!pose) return;
    sheet(net, points, toWorld, dKy_light_tevstr_keep(tevstr), lamp ? j3dSys.keepSceneLight(1) : nullptr, back).draw(render::keepSurface(s), pose);
}

} // namespace cloth
