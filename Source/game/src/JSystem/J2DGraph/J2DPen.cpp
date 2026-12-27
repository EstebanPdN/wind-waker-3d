//
// Translation Unit: J2DPen.cpp (written for this port)
//

#include "JSystem/JSystem.h" // IWYU pragma: keep

#include "JSystem/J2DGraph/J2DPen.h"
#include "render/hand.hpp"
#include <array>
#include <cmath>

namespace {

using namespace render::hand;

enum Way {                // How a picture is put together
    W_Two = 1,            // Of two images
    W_Opaque0 = 2,        // Image 0, or 1, says that it has no alpha: the game takes 1 whatever the image holds
    W_Opaque1 = 4,
    W_Black = 8,          // The colour for the image's 0 is not nothing
    W_White = 16,         // The colour for the image's 1 is not white
    W_Corners = 32,
    W_Count = 64
};

// C0 black, C1 white, K0 the weights of image 1.
constexpr native::Look lookOf(unsigned way) {
    const bool opaque0 = way & W_Opaque0, opaque1 = way & W_Opaque1;
    native::Look l = look({}, C0);
    if (way & W_Two) {
        const Half alpha = opaque0 && opaque1 ? keep(Fixed)
                         : opaque0 ? timesAdd(Image1, Fixed, inverse(Fixed))
                         : opaque1 ? timesAdd(Image0, inverse(Fixed), Fixed)
                         : mix(Image0, Image1, Fixed);
        addStage(l, {mix(Image0, Image1, Fixed), alpha, opaque0 && opaque1 ? colorAlpha(K0, Full) : K0});
    } else if (!(way & (W_Black | W_White))) {
        if (way & W_Corners) addStage(l, {times(Image0, Raster), opaque0 ? keep(Raster) : times(Image0, Raster)});
        else addStage(l, {keep(Image0), opaque0 ? keep(Fixed) : keep(Image0), Full});
        return l;
    } else if (way & W_Black) addStage(l, {keep(Image0), opaque0 ? keep(Fixed) : keep(Image0), Full});
    else addStage(l, {times(Image0, Fixed), opaque0 ? keep(Fixed) : times(Image0, Fixed), C1});

    if (way & W_Black) addStage(l, {mix(Start, Fixed, Before), mix(Start, Fixed, Before), C1});
    else if ((way & W_White) && (way & W_Two)) addStage(l, {times(Before, Fixed), times(Before, Fixed), C1});
    if (way & W_Corners) addStage(l, {times(Before, Raster), times(Before, Raster)});
    return l;
}
constexpr auto kLooks = [] {
    std::array<native::Look, W_Count> all{};
    for (unsigned way = 0; way < W_Count; ++way) all[way] = lookOf(way);
    return all;
}();
constexpr native::Look kPlain = look({{keep(Raster), keep(Raster)}});

constexpr native::PixelState kOver = pixels(Over, NoDepth), kOpaque = pixels(Opaque, NoDepth);

struct Look {             // What was asked for last
    const ResTIMG* image[2];
    u32 black, white;
    u8 weight[2];
    bool corners, blend;
    bool operator==(const Look&) const = default;
};

f32 sMatrix[3][3];        // The columns x, y and place
Look sLook;
render::Surface sSurface; // The same for the renderer
const render::Surface* sKept;
unsigned sStep;           // The step sKept belongs to

const Mtx sUnit = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}};

void change(const Look& l) {
    sLook = l;
    sKept = NULL;
    sSurface = surface(kPlain, l.blend ? kOver : kOpaque);
    if (!l.image[0]) return;
    unsigned way = l.corners ? W_Corners : 0;
    if (l.image[1]) way |= W_Two;
    if (!l.image[0]->alpha) way |= W_Opaque0;
    if (l.image[1] && !l.image[1]->alpha) way |= W_Opaque1;
    if (l.black != 0) way |= W_Black;
    if (l.white != 0xFFFFFFFF) way |= W_White;
    sSurface.look = &kLooks[way];
    sSurface.image[0] = l.image[0];
    sSurface.image[1] = l.image[1];
    for (int i = 0; i < 4; i++) {
        sSurface.colors.color[0][i] = l.black >> (24 - 8 * i) & 0xFF;
        sSurface.colors.color[1][i] = l.white >> (24 - 8 * i) & 0xFF;
        sSurface.colors.konst[0][i] = l.weight[i == 3];
    }
}

render::Vertex* room() {
    if (sKept == NULL || sStep != render::step()) {
        sKept = render::keepSurface(sSurface);
        sStep = render::step();
    }
    return render::quads(sKept, render::world());
}

inline void put(render::Vertex& v, f32 x, f32 y, f32 s, f32 t, const JUtility::TColor& color) {
    v.x = sMatrix[0][0] * x + sMatrix[0][1] * y + sMatrix[0][2];
    v.y = sMatrix[1][0] * x + sMatrix[1][1] * y + sMatrix[1][2];
    v.z = sMatrix[2][0] * x + sMatrix[2][1] * y + sMatrix[2][2];
    v.s = s, v.t = t;
    v.color[0] = color.r, v.color[1] = color.g, v.color[2] = color.b, v.color[3] = color.a;
}

} // namespace

void J2DPen::setMatrix(const Mtx mtx) {
    for (int r = 0; r < 3; r++) {
        sMatrix[r][0] = mtx[r][0];
        sMatrix[r][1] = mtx[r][1];
        sMatrix[r][2] = mtx[r][3];
    }
}

void J2DPen::resetMatrix() {
    setMatrix(sUnit);
}

void J2DPen::setPlain(bool blend) {
    const Look l = {{NULL, NULL}, 0, 0xFFFFFFFF, {0, 0}, true, blend};
    if (!(l == sLook) || sSurface.look == NULL) change(l);
}

void J2DPen::setImage(const ResTIMG* image, JUtility::TColor black, JUtility::TColor white, bool corners, bool blend) {
    setImages(image, NULL, 0, 0, black, white, corners, blend);
}

void J2DPen::setImages(const ResTIMG* first, const ResTIMG* second, u8 colorWeight, u8 alphaWeight,
                       JUtility::TColor black, JUtility::TColor white, bool corners, bool blend) {
    const Look l = {{first, second}, black.toUInt32(), white.toUInt32(), {colorWeight, alphaWeight}, corners, blend};
    // The same icon slot can hold an opaque picture in one step and a
    // transparent label in the next. Re-read its alpha mode on first use.
    if (sStep != render::step() || !(l == sLook) || sSurface.look == NULL) change(l);
}

void J2DPen::drawQuad(f32 left, f32 top, f32 right, f32 bottom, f32 s0, f32 t0, f32 s1, f32 t1, const JUtility::TColor* color) {
    render::Vertex* v = room();
    put(v[0], left, top, s0, t0, color[0]);
    put(v[1], right, top, s1, t0, color[1]);
    put(v[2], right, bottom, s1, t1, color[2]);
    put(v[3], left, bottom, s0, t1, color[3]);
}

void J2DPen::drawQuad(const f32 (*corner)[2], const f32 (*place)[2], const JUtility::TColor* color) {
    render::Vertex* v = room();
    for (int i = 0; i < 4; i++) {
        put(v[i], corner[i][0], corner[i][1], place[i][0], place[i][1], color[i]);
    }
}

// The GameCube widened a line up and down, or to both sides where it is steeper than that. A unit is less than half
// a pixel here in one direction, so no line may be thinner than one pixel.
void J2DPen::line(f32 x0, f32 y0, f32 x1, f32 y1, JUtility::TColor color0, JUtility::TColor color1, u8 width) {
    const f32 half = std::fmax(width / 6.0f, 2.2f) * 0.5f;
    const bool flat = std::fabs(x1 - x0) >= std::fabs(y1 - y0);
    const f32 x = flat ? 0.0f : half, y = flat ? half : 0.0f;
    const f32 corner[4][2] = {{x0 - x, y0 - y}, {x1 - x, y1 - y}, {x1 + x, y1 + y}, {x0 + x, y0 + y}};
    static const f32 place[4][2] = {};
    const JUtility::TColor color[4] = {color0, color1, color1, color0};
    drawQuad(corner, place, color);
}

// The GameCube's point is a square of its picture's pixels, of which there were 640 for 659 units and 480 for 524.
void J2DPen::point(f32 x, f32 y, JUtility::TColor color, u8 size) {
    const f32 half = std::fmax(size / 6.0f, 2.0f) * 0.5f;
    const f32 w = half * 659.0f / 640.0f, h = half * 524.0f / 480.0f;
    const JUtility::TColor corner[4] = {color, color, color, color};
    drawQuad(x - w, y - h, x + w, y + h, 0.0f, 0.0f, 0.0f, 0.0f, corner);
}
