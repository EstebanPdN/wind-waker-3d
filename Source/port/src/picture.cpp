#include "port/picture.hpp"

#include "pc/pc_aspect.h"
#include "pc/game_hooks.h"
#include "render/hand.hpp"

#include <cmath>

float pcAspectStep = PC_ASPECT_WIDE_STEP;

namespace picture {
namespace {

struct Frame { float left, across, down; }; // Of the picture on the screen, in pixels
constexpr Frame kWide{0, 400.f / 640, 240.f / 480}, kOriginal{40, 320.f / 640, 240.f / 480};
Shape gShape = Shape::Wide;

const Frame& frame() { return gShape == Shape::Wide ? kWide : kOriginal; }

// They count as wide as the picture: what bends them, hot air, measures in pixels.
constexpr native::Image copyImage(render::Copy copy) {
    native::Image i{};
    i.width = 400, i.height = 240;
    i.flags = native::ImageFrame;
    i.picture = std::uint8_t(copy);
    i.minFilter = i.magFilter = copy != render::Copy::Depth; // Linear
    i.levels = 1;
    return i;
}
native::Image gCopied[unsigned(render::Copy::Count)]{copyImage(render::Copy::Soft), copyImage(render::Copy::Sharp), copyImage(render::Copy::Depth)};
struct Corner { unsigned a, b; };
struct Size { float across, down; };  // Of the last copies, in their own pixels
Size gSize[unsigned(render::Copy::Count)]{{200, 120}, {400, 240}, {400, 240}};

constexpr native::Look kShown = [] {
    using namespace render::hand;
    return look({{mix(Image0, Fixed, alphaOf(Fixed)), keep(Image0), C0}});
}();

} // namespace

void setShape(Shape s) {
    gShape = s;
    pcAspectStep = s == Shape::Wide ? PC_ASPECT_WIDE_STEP : 0.f;
    dMeter_pcAspectHIO();
    for (native::Image& i : gCopied) i.width = std::uint16_t(640 * frame().across);
}
Shape shape() { return gShape; }

void viewport(float left, float top, float width, float height) {
    const Frame& f = frame();
    render::viewport(f.left + left * f.across, top * f.down, width * f.across, height * f.down);
}

void scissor(float left, float top, float width, float height) {
    const Frame& f = frame();
    const auto edge = [](float v) { return int(std::floor(v + 0.5f)); };
    const int x = edge(f.left + left * f.across), y = edge(top * f.down);
    render::scissor(x, y, edge(f.left + (left + width) * f.across) - x, edge((top + height) * f.down) - y);
}

void copy(render::Copy what, bool keep) { copy(what, 0, 0, 640, 480, keep); }
void copy(render::Copy copy, float left, float top, float width, float height, bool keep) {
    const Frame& f = frame();
    render::copyPicture(copy, f.left + left * f.across, top * f.down, width * f.across, height * f.down, keep);
    const float part = copy == render::Copy::Soft ? 0.5f : 1.f;
    gSize[unsigned(copy)] = {width * f.across * part, height * f.down * part};
}
const native::Image* copied(render::Copy copy) { return &gCopied[unsigned(copy)]; }
void show(render::Copy copy) { show(copy, 0, 0, 640, 480, {0, 0, 0, 0}, 0); }
void show(render::Copy copy, float left, float top, float width, float height, const std::uint8_t (&color)[4], float share) {
    static constexpr float kUnits[4][4]{{2.f / 640, 0, 0, -1}, {0, -2.f / 480, 0, 1}, {0, 0, 0, -0.5f}, {0, 0, 0, 1}};
    viewport(0, 0, 640, 480);
    scissor(0, 0, 640, 480);
    render::flat(kUnits);
    render::Surface s = render::hand::surface(kShown, render::hand::pixels(render::hand::Opaque, render::hand::NoDepth));
    s.image[0] = copied(copy);
    for (unsigned c = 0; c < 3; ++c) s.colors.color[0][c] = color[c];
    s.colors.color[0][3] = std::int16_t(share * 255);
    // The outer half of the copy's outermost pixels shows their colour alone: beside them lies what was no part of it.
    const Size& size = gSize[unsigned(copy)];
    const float u = size.across > 1 ? 0.5f / size.across : 0.5f, v = size.down > 1 ? 0.5f / size.down : 0.5f;
    const float x[4]{0, u, 1 - u, 1}, y[4]{0, v, 1 - v, 1}, s1[4]{u, u, 1 - u, 1 - u}, t1[4]{v, v, 1 - v, 1 - v};
    render::Vertex* q = render::quads(render::keepSurface(s), render::world(), 9);
    for (unsigned j = 0; j < 3; ++j) {
        for (unsigned i = 0; i < 3; ++i) {
            for (const auto [a, b] : {Corner{0, 0}, Corner{1, 0}, Corner{1, 1}, Corner{0, 1}})
                *q++ = {left + width * x[i + a], top + height * y[j + b], 0, s1[i + a], t1[j + b], {255, 255, 255, 255}};
        }
    }
}
unsigned askDepth(float x, float y) {
    const Frame& f = frame();
    return render::askDepth(f.left + x * f.across, y * f.down);
}

float pixelsAcross() { return frame().across; }
float pixelsDown() { return frame().down; }

void border() {
    if (gShape == Shape::Wide) return;
    static constexpr native::Look kColor = render::hand::look({{render::hand::keep(render::hand::Raster), render::hand::keep(render::hand::Raster)}});
    static constexpr float kScreen[4][4]{{2.f / 400, 0, 0, -1}, {0, -2.f / 240, 0, 1}, {0, 0, 0, -0.5f}, {0, 0, 0, 1}};
    render::viewport(0, 0, 400, 240);
    render::scissor(0, 0, 400, 240);
    render::flat(kScreen);
    const render::Surface* s = render::keepSurface(render::hand::surface(kColor, render::hand::pixels(render::hand::Opaque, render::hand::NoDepth)));
    render::Vertex* v = render::quads(s, render::world(), 2);
    for (unsigned side = 0; side < 2; ++side) {
        const float x = side ? 360.f : 0.f;
        const float corner[4][2]{{x, 0}, {x + 40, 0}, {x + 40, 240}, {x, 240}};
        for (const auto& c : corner) *v++ = {c[0], c[1], 0, 0, 0, {0, 0, 0, 255}};
    }
}

} // namespace picture
