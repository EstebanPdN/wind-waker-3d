#include "hand.hpp"

#include "port/log.hpp"
#include "model.hpp"
#include "port/decal.hpp"
#include "port/film.hpp"
#include "port/glow.hpp"
#include "port/moving.hpp"
#include "port/parts.hpp"
#include "port/photo.hpp"
#include "port/picture.hpp"
#include "render/hand.hpp"

#include <3ds.h>
#include <cstdarg>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iterator>

// What the port's helpers take from the console's services, which are not here.
extern "C" {
void OSReport(const char* format, ...) {
    char line[256];
    va_list args;
    va_start(args, format);
    std::vsnprintf(line, sizeof line, format, args);
    va_end(args);
    port::log("%s", line);
}
void DCStoreRange(void* address, u32 size) { svcFlushProcessDataCache(CUR_PROCESS_HANDLE, u32(address), size); }
}

namespace viewer::hand {
namespace {

using namespace render::hand;
using port::log;
using render::Marks;

constexpr float kScreen[4][4]{{2.f / 400, 0, 0, -1}, {0, -2.f / 240, 0, 1}, {0, 0, 1, 0}, {0, 0, 0, 1}}; // z: -1 near, 0 far
struct Color { u8 r, g, b, a; };
constexpr Color kRed{255, 0, 0, 255}, kGreen{0, 255, 0, 255}, kBlue{0, 0, 255, 255}, kWhite{255, 255, 255, 255}, kGrey{128, 128, 128, 255}, kDark{64, 64, 64, 255}, kYellow{255, 255, 0, 255};

constexpr native::Look kPlain = look({{keep(Raster), keep(Raster)}});
constexpr native::Look kImage = look({{keep(Image0), keep(Raster)}});
constexpr native::Look kImageTimes = look({{times(Image0, Raster), times(Image0, Raster)}});

u16* gPicture;                       // What the GPU gave back of the last step
u32* gMarks;
unsigned gQuestion[3];
unsigned gAnswers[3];
unsigned gStep;
film::Picture* gFilm[2];
struct FilmPart { const u8* data; u32 size; };
FilmPart gFilmPart[8];
unsigned gFilmParts;
film::Decoder* gDecoder;
double gDecodeMs;
unsigned gDecoded;
bool gParts;

void quad(const render::Surface& s, float x, float y, float w, float h, float z, Color c, float s0 = 0, float t0 = 0, float s1 = 1, float t1 = 1) {
    render::Vertex* v = render::quads(render::keepSurface(s), render::world());
    v[0] = {x, y, z, s0, t0, {c.r, c.g, c.b, c.a}};
    v[1] = {x + w, y, z, s1, t0, {c.r, c.g, c.b, c.a}};
    v[2] = {x + w, y + h, z, s1, t1, {c.r, c.g, c.b, c.a}};
    v[3] = {x, y + h, z, s0, t1, {c.r, c.g, c.b, c.a}};
}
void plain(float x, float y, float w, float h, float z, Color c) { quad(surface(kPlain, pixels(Opaque, DepthWritten)), x, y, w, h, z, c); }
void begin() {
    render::viewport(0, 0, 400, 240);
    render::scissor(0, 0, 400, 240);
    render::flat(kScreen);
}
void read() {
    if (!gPicture) gPicture = static_cast<u16*>(linearMemAlign(photo::kPictureBytes, 0x80));
    if (gPicture) render::readPicture(gPicture);
    gStep = render::step();
}

// ---- Expected and found ----

unsigned gChecks, gWrong;
void expect(const char* what, bool right, const char* format, ...) {
    ++gChecks;
    if (right) return;
    ++gWrong;
    char line[160];
    va_list args;
    va_start(args, format);
    std::vsnprintf(line, sizeof line, format, args);
    va_end(args);
    log("  WRONG %s: %s\n", what, line);
}
Color at(unsigned x, unsigned y) {
    const u16 p = gPicture[x * 240 + 239 - y];
    return {u8((p >> 11) * 255 / 31), u8((p >> 5 & 63) * 255 / 63), u8((p & 31) * 255 / 31), 255};
}
void pixel(const char* what, unsigned x, unsigned y, Color c, int most = 10) {
    const Color f = at(x, y);
    const bool right = std::abs(f.r - c.r) <= most && std::abs(f.g - c.g) <= most && std::abs(f.b - c.b) <= most;
    expect(what, right, "at %u, %u: %u %u %u, not %u %u %u", x, y, f.r, f.g, f.b, c.r, c.g, c.b);
}

// ---- Marks, depth, read-back: on the screen's plane, so that every pixel is known ----

void drawMarks() {
    begin();
    plain(0, 0, 400, 240, -0.25f, kGrey);         // Ground: depth 0.25
    plain(200, 0, 200, 200, -0.5f, kDark);        // A wall before it: 0.5
    const auto twice = [](float x, float y, float w, float h, float near, float far, Color c, Marks up, Marks down, unsigned mark) {
        quad(marked(surface(kPlain, unseen({NearerOrSame, false})), up, mark), x, y, w, h, near, c);
        quad(marked(surface(kPlain, pixels(Opaque, {Farther, false})), down, mark), x - 1, y - 1, w + 2, h + 2, far, c);
    };
    // A volume around the ground, one around the wall, one around both, one around nothing.
    twice(150, 10, 100, 20, -0.3f, -0.2f, kRed, Marks::Count, Marks::Uncount, 0);
    twice(150, 40, 100, 20, -0.6f, -0.3f, kGreen, Marks::Count, Marks::Uncount, 0);
    twice(150, 70, 100, 20, -0.6f, -0.2f, kBlue, Marks::Set, Marks::Clear, 5);
    twice(150, 100, 100, 20, -0.4f, -0.3f, kYellow, Marks::Set, Marks::Clear, 7);
    // Two marks over each other: bit 1 is cleared again, bit 2 paints.
    quad(marked(surface(kPlain, unseen({NearerOrSame, false})), Marks::Set, 1), 20, 40, 60, 20, -0.9f, kWhite);
    quad(marked(surface(kPlain, unseen({NearerOrSame, false})), Marks::Set, 2), 50, 40, 60, 20, -0.9f, kWhite);
    quad(marked(surface(kPlain, unseen({NearerOrSame, false})), Marks::Unset, 1), 20, 40, 15, 20, -0.9f, kWhite);
    quad(marked(surface(kPlain, pixels(Opaque, NoDepth)), Marks::Where), 10, 38, 110, 11, -0.9f, kWhite);
    quad(marked(surface(kPlain, pixels(Opaque, NoDepth)), Marks::Clear, 1), 10, 50, 110, 20, -0.9f, kRed);
    quad(marked(surface(kPlain, pixels(Opaque, NoDepth)), Marks::Clear, 1), 10, 38, 110, 11, -0.9f, kRed);
    quad(marked(surface(kPlain, pixels(Opaque, NoDepth)), Marks::Clear, 2), 10, 50, 110, 20, -0.9f, kYellow);
    quad(marked(surface(kPlain, pixels(Opaque, NoDepth)), Marks::Clear, 2), 10, 38, 110, 11, -0.9f, kYellow);
    // Three numbered bodies: one free, one half hidden by it, one behind the wall.
    quad(marked(surface(kPlain, pixels(Opaque, DepthWritten)), Marks::Number, 77), 140, 160, 20, 20, -0.7f, kRed);
    quad(marked(surface(kPlain, pixels(Opaque, DepthWritten)), Marks::Number, 99), 150, 160, 20, 20, -0.65f, kBlue);
    quad(marked(surface(kPlain, pixels(Opaque, DepthWritten)), Marks::Number, 200), 230, 160, 20, 20, -0.4f, kGreen);
    if (!gMarks) gMarks = static_cast<u32*>(linearMemAlign(render::kMarksColumn * 4 * 152, 0x80));
    if (gMarks) render::readMarks(gMarks, 120, 152);
    read();
    for (unsigned i = 0; i < 3; ++i) { // Asked in the step before: the answer may take two or three steps
        u32 depth;
        if (gQuestion[i] && render::depthAnswer(gQuestion[i], depth)) gAnswers[i] = depth;
    }
    static unsigned asked;
    if (render::step() >= asked + 4) {
        asked = render::step();
        gQuestion[0] = render::askDepth(100, 220), gQuestion[1] = render::askDepth(300, 20), gQuestion[2] = render::askDepth(145, 170);
    }
}
void checkMarks() {
    pixel("ground alone", 5, 5, kGrey), pixel("wall alone", 395, 5, kDark);
    pixel("around the ground", 170, 20, kRed), pixel("its wall", 230, 20, kDark);
    pixel("around the wall", 230, 50, kGreen), pixel("its ground", 170, 50, kGrey);
    pixel("around both 1", 170, 80, kBlue), pixel("around both 2", 230, 80, kBlue);
    pixel("around nothing 1", 170, 110, kGrey), pixel("around nothing 2", 230, 110, kDark);
    pixel("beside the volume", 145, 20, kGrey);
    pixel("mark taken back", 25, 55, kGrey);
    pixel("mark 1", 40, 55, kRed), pixel("mark 1 and 2", 60, 55, kYellow), pixel("mark 2", 100, 55, kYellow), pixel("no mark", 115, 55, kGrey);
    pixel("mark 1, upper", 40, 44, kRed), pixel("mark 2, upper", 100, 44, kYellow);
    pixel("numbered 1", 145, 170, kRed), pixel("numbered 2", 165, 170, kBlue), pixel("numbered 3", 240, 170, kDark);
    if (gMarks) {
        unsigned count[256]{};
        for (unsigned x = 0; x < 152; ++x)
            for (unsigned y = 0; y < 240; ++y) ++count[render::markAt(gMarks, x, y)];
        expect("number 77", count[77] == 400, "%u pixels, not 400", count[77]);
        expect("number 99", count[99] == 200, "%u pixels, not 200", count[99]);
        expect("number 200", count[200] == 0, "%u pixels, not 0", count[200]);
        expect("no number", count[0] == 152 * 240 - 600, "%u pixels, not %u", count[0], 152 * 240 - 600);
    } else expect("marks", false, "no memory");
    const float depth[3]{0.75f, 0.5f, 0.3f};
    for (unsigned i = 0; i < 3; ++i) {
        const float found = float(gAnswers[i]) / 0xFFFFFF;
        expect("depth", std::fabs(found - depth[i]) < 0.001f, "question %u: %.4f, not %.4f", i, found, depth[i]);
    }
}

// ---- Copies of the picture, outlines, images made by the CPU ----

void drawCopies() {
    begin();
    plain(0, 0, 400, 240, -0.1f, kGrey);
    // The part that is copied: 100 x 60 at 20, 20. Four colours at four depths.
    plain(20, 20, 50, 30, -0.2f, kRed), plain(70, 20, 50, 30, -0.4f, kGreen);
    plain(20, 50, 50, 30, -0.6f, kBlue), plain(70, 50, 50, 30, -0.8f, kWhite);
    render::copyPicture(render::Copy::Sharp, 20, 20, 100, 60);
    render::copyPicture(render::Copy::Soft, 20, 20, 100, 60);
    render::copyPicture(render::Copy::Depth, 20, 20, 100, 60);
    render::Surface s = surface(kImage, pixels(Opaque, NoDepth));
    s.image[0] = picture::copied(render::Copy::Sharp);
    quad(s, 150, 20, 100, 60, -0.5f, kWhite);
    s.image[0] = picture::copied(render::Copy::Soft);
    quad(s, 270, 20, 100, 60, -0.5f, kWhite);
    s.image[0] = picture::copied(render::Copy::Depth);
    quad(s, 20, 100, 100, 60, -0.5f, kWhite);

    // Two outlines: a half and a quarter of the image.
    const render::Surface body = surface(kPlain, pixels(Opaque, NoDepth));
    static constexpr float kImagePlane[4][4]{{2.f / 128, 0, 0, -1}, {0, -2.f / 128, 0, 1}, {0, 0, 1, 0}, {0, 0, 0, 1}};
    for (unsigned n : {0u, 5u}) {
        render::silhouette(n);
        render::viewport(0, 0, 128, 128);
        render::scissor(0, 0, 128, 128);
        render::flat(kImagePlane);
        quad(body, 0, 0, 64, n ? 64 : 128, -0.5f, kWhite);
    }
    render::picture();
    begin();
    s = surface(kImage, pixels(Opaque, NoDepth));
    s.image[0] = render::silhouettes();
    for (unsigned n : {0u, 5u}) {
        const render::Place a = render::inSilhouette(n, 0, 0), b = render::inSilhouette(n, 1, 1);
        quad(s, n ? 220 : 150, 100, 60, 60, -0.5f, kWhite, a.s, a.t, b.s, b.t);
    }
    // An image made in this step: columns red to black, the upper half with green.
    if (native::Image* image = render::keepImage(native::PixelFormat::RGBA8, 4, 4)) {
        u8* p = static_cast<u8*>(render::pixelsOf(image));
        for (unsigned y = 0; y < 16; ++y)
            for (unsigned x = 0; x < 16; ++x) {
                u8* t = p + 4 * native::texelIndex(x, 15 - y, 16);
                t[0] = 255, t[1] = 0, t[2] = y < 8 ? 255 : 0, t[3] = u8(x * 17);
            }
        image->width = image->height = 16;
        s.image[0] = image;
        quad(s, 300, 100, 64, 64, -0.5f, kWhite);
    }
    // Front to back: the picture's alpha holds how much is still free.
    const auto layer = [](float x, Color c, bool first) {
        const render::Surface f = surface(kPlain, first ? pixels({native::Factor::Zero, native::Factor::OneMinusSourceAlpha}, {native::Factor::One, native::Factor::Zero}, NoDepth)
                                                        : pixels({native::Factor::DestinationAlpha, native::Factor::One}, {native::Factor::Zero, native::Factor::OneMinusSourceAlpha}, NoDepth));
        quad(f, x, 180, 40, 40, -0.5f, c);
    };
    layer(20, {0, 0, 0, 255}, true);     // The place is emptied, all of it is free
    layer(20, {128, 0, 0, 128}, false);  // A half red one before
    layer(20, {0, 255, 0, 255}, false);  // a full green one: half of each
    // The start colour and the kept one: C0 + image, less than one signed.
    {
        static constexpr native::Look kBuffer = keeping(look({{keep(Fixed), keep(Fixed), K0}, {keep(Fixed), keep(Fixed), K1}, {add(Before, Kept), add(Before, Kept)}}), 0);
        static constexpr native::Look kStart = look({{keep(Fixed), keep(Fixed), K0}, {add(Before, Start), keep(Before)}}, K1);
        render::Surface b = surface(kBuffer, pixels(Opaque, NoDepth));
        b.colors.konst[0][0] = 100, b.colors.konst[0][3] = 255, b.colors.konst[1][1] = 200, b.colors.konst[1][3] = 255;
        quad(b, 80, 180, 40, 40, -0.5f, kWhite);
        b.look = &kStart;
        quad(b, 140, 180, 40, 40, -0.5f, kWhite);
    }
    // Shared corners, and a strip.
    {
        static const render::Surface body2 = surface(kPlain, pixels(Opaque, NoDepth));
        if (auto* v = render::vertices<render::PlainVertex>(4)) {
            for (unsigned i = 0; i < 4; ++i) v[i] = {200.f + 40 * float(i & 1), 180.f + 40 * float(i >> 1), -0.5f, {255, 0, 255, 255}};
            static const u16 kIndices[6]{0, 1, 2, 2, 1, 3};
            auto* n = static_cast<u16*>(render::vertexBytes(sizeof kIndices));
            if (n) {
                std::memcpy(n, kIndices, sizeof kIndices);
                render::batch(&body2, render::world(), v, n, 6);
            }
        }
        if (auto* v = render::vertices<render::PlainVertex>(4)) {
            for (unsigned i = 0; i < 4; ++i) v[i] = {260.f + 40 * float(i & 1), 180.f + 40 * float(i >> 1), -0.5f, {0, 255, 255, 255}};
            render::batch(&body2, render::world(), render::Primitive::Strip, v, 4);
        }
    }
    read();
}
void checkCopies() {
    const struct { const char* name; unsigned x; } copy[]{{"the source", 20}, {"sharp copy", 150}, {"soft copy", 270}};
    for (const auto& c : copy) {
        pixel(c.name, c.x + 10, 30, kRed), pixel(c.name, c.x + 90, 30, kGreen), pixel(c.name, c.x + 10, 70, kBlue), pixel(c.name, c.x + 90, 70, kWhite);
        const unsigned edge = c.x == 270 ? 4 : 1; // The soft one mixes four pixels
        pixel(c.name, c.x + 49 - edge, 49 - edge, kRed), pixel(c.name, c.x + 50 + edge, 50 + edge, kWhite);
        pixel(c.name, c.x + edge, 20 + edge, kRed), pixel(c.name, c.x + 99 - edge, 79 - edge, kWhite);
    }
    // Blue: the highest byte of the depth
    const struct { unsigned x, y; float depth; } deep[]{{30, 110, 0.2f}, {110, 110, 0.4f}, {30, 150, 0.6f}, {110, 150, 0.8f}};
    for (const auto& d : deep) {
        const Color f = at(d.x, d.y);
        const unsigned want = unsigned(d.depth * 255);
        const bool blue = std::abs(int(f.b) - int(want)) < 12, green = std::abs(int(f.g) - int(want)) < 12, red = std::abs(int(f.r) - int(want)) < 12;
        expect("depth copy", green, "at %u, %u: %u %u %u; %u stands in red %d green %d blue %d", d.x, d.y, f.r, f.g, f.b, want, red, green, blue);
    }
    pixel("outline 0, left", 165, 130, kWhite), pixel("outline 0, right", 195, 130, {0, 0, 0, 255});
    pixel("outline 0, lower left", 165, 155, kWhite);
    pixel("outline 5, upper left", 235, 110, kWhite), pixel("outline 5, lower left", 235, 150, {0, 0, 0, 255}), pixel("outline 5, upper right", 265, 110, {0, 0, 0, 255});
    pixel("image of the step, upper left", 302, 102, {0, 255, 0, 255}, 20), pixel("image of the step, upper right", 362, 102, {255, 255, 0, 255}, 20);
    pixel("image of the step, lower right", 362, 162, {255, 0, 0, 255}, 20), pixel("image of the step, lower left", 302, 162, {0, 0, 0, 255}, 20);
    pixel("front to back", 40, 200, {128, 127, 0, 255});
    pixel("kept stage", 100, 200, {100, 200, 0, 255}), pixel("start colour", 160, 200, {100, 200, 0, 255});
    pixel("shared corners 1", 205, 185, {255, 0, 255, 255}), pixel("shared corners 2", 235, 215, {255, 0, 255, 255});
    pixel("strip 1", 265, 185, {0, 255, 255, 255}), pixel("strip 2", 295, 215, {0, 255, 255, 255});
}

// ---- A photo: read back, judged, printed ----

void drawPhoto(unsigned step) {
    static photo::Print* print;
    static unsigned first, last;
    if (!first || last + 1 != step) first = step;
    last = step;
    if (!print) {
        print = static_cast<photo::Print*>(linearMemAlign(sizeof(photo::Print), native::kGpuAlign));
        if (print) std::memset(static_cast<void*>(print), 0, sizeof *print);
    }
    begin();
    for (unsigned y = 0; y < 8; ++y)
        for (unsigned x = 0; x < 10; ++x) plain(float(x * 40), float(y * 30), 40, 30, -0.3f, {u8(x * 28), u8(y * 36), u8((x ^ y) & 1 ? 200 : 40), 255});
    if (step == first) read();
    if (print && gPicture && step >= first + 4 && render::drawn(gStep)) {
        if (print->image.levels != 1) print->take(gPicture, false);
        render::Surface s = surface(kImage, pixels(Opaque, NoDepth));
        s.image[0] = &print->image;
        quad(s, 0, 0, 152, 104, -0.5f, kWhite, 0, 0, 152.f / 152, 104.f / 104);
    }
}
void checkPhoto() { // What was read before the print was shown
    for (unsigned y = 0; y < 8; ++y)
        for (unsigned x = 0; x < 10; ++x) pixel("read back", x * 40 + 5, y * 30 + 5, {u8(x * 28), u8(y * 36), u8((x ^ y) & 1 ? 200 : 40), 255});
}

// ---- The world: floor, shadow, lamps, plants ----

void eyeAt(float degrees, float distance, float height, float (&eye)[3]) {
    const float a = degrees * 0.01745329f;
    eye[0] = std::sin(a) * distance, eye[1] = height, eye[2] = std::cos(a) * distance;
    const float target[3]{0, 40, 0};
    float projection[4][4];
    perspective(50, 400.f / 240, 1, 160000, projection);
    render::viewport(0, 0, 400, 240);
    render::scissor(0, 0, 400, 240);
    render::camera(render::Slot::Scene, lookAt(eye, target), projection);
}
void block(const float (&low)[3], const float (&high)[3], Color c) {
    const auto& o = render::origin();
    const render::Surface* s = render::keepSurface(surface(kPlain, pixels(Opaque, DepthWritten, native::Cull::None)));
    const float p[2][3]{{low[0] - o[0], low[1] - o[1], low[2] - o[2]}, {high[0] - o[0], high[1] - o[1], high[2] - o[2]}};
    render::Vertex* v = render::quads(s, render::world(), 6);
    for (unsigned axis = 0; axis < 3; ++axis)
        for (unsigned side = 0; side < 2; ++side) {
            const unsigned u = (axis + 1) % 3, w = (axis + 2) % 3, light = axis == 1 ? 100 : axis ? 75 : 85;
            for (unsigned i = 0; i < 4; ++i) {
                float q[3];
                q[axis] = p[side][axis], q[u] = p[i == 1 || i == 2][u], q[w] = p[i >= 2][w];
                *v++ = {q[0], q[1], q[2], 0, 0, {u8(c.r * light / 100), u8(c.g * light / 100), u8(c.b * light / 100), 255}};
            }
        }
}
Matrix sized(float x, float y, float z, float w, float h, float d) { return {{{w, 0, 0, x}, {0, h, 0, y}, {0, 0, d, z}}}; }

void drawWorld(unsigned step) {
    float eye[3];
    eyeAt(float(step) * 1.5f, 420, 230, eye);
    block({-300, -10, -300}, {300, 0, 300}, {120, 160, 90, 255});
    block({-60, 0, -200}, {60, 30, -60}, {180, 150, 110, 255}); // Two stairs that the shadow climbs
    block({-60, 30, -200}, {60, 60, -120}, {180, 150, 110, 255});
    block({130, 0, -40}, {170, 120, 0}, {200, 120, 100, 255});

    // A round shadow that wanders from the floor over the stairs.
    if (const native::Image* spot = gParts ? parts::image("plant_shade_image") : nullptr) {
        static render::Surface up, down;
        up = marked(surface(kImageTimes, unseen({NearerOrSame, false}, native::Cull::None, native::alphaWord(native::Compare::Greater, 80))), Marks::Count);
        static constexpr native::Look kShadow = look({{keep(Fixed), keep(Fixed), C0}});
        down = marked(surface(kShadow, pixels(Over, {Farther, false})), Marks::Uncount);
        up.image[0] = spot;
        down.colors.color[0][3] = 110;
        const float z = 60 - 200 * (0.5f - 0.5f * std::cos(float(step) * 0.05f)), r = 45;
        decal::Pieces pieces(8);
        for (const float ground : {0.f, 30.f, 60.f}) {
            const decal::Corner corner[4]{{-r, ground, z - r, 0, 0}, {r, ground, z - r, 1, 0}, {r, ground, z + r, 1, 1}, {-r, ground, z + r, 0, 1}};
            pieces.add(corner, 4, {0, 1, 0}, 8, 8, {0, 0, 0}, 255, {0, 0, 0, 255});
        }
        pieces.mark(render::keepSurface(up));
        pieces.paint(render::keepSurface(down));
    }
    if (!gParts) return;
    // Plants on two rows, a chain over the block, four lamps.
    const auto grow = [&](const char* name, const char* image, float x, float z, float size, unsigned count) {
        render::Surface s = surface(kImageTimes, pixels(Opaque, DepthWritten, native::Cull::None, native::alphaWord(native::Compare::Greater, 128)));
        s.image[0] = parts::image(image);
        moving::Poses poses(count);
        for (unsigned i = 0; i < count; ++i) {
            Matrix m = placed(x, 0, z + 45 * float(i), 20 * std::sin(float(step) * 0.1f + float(i)), size);
            poses.add(nullptr, m.m);
        }
        render::copies(render::keepSurface(s), poses.pose(), parts::model(name));
    };
    grow("grass", "grass_image", -220, -120, 1, 7), grow("flower", "flower_image", -170, -120, 1, 7), grow("tall_flower", "tall_flower_image", 220, -120, 1, 7);
    grow("tree_leaves", "tree_image", -110, 180, 1, 2), grow("tree_trunk", "tree_image", -110, 180, 1, 2), grow("bush", "bush_image", 100, 160, 1, 3), grow("bush_stem", "bush_image", 100, 160, 1, 3);
    grow("garden_flower", "garden_flower_image", 0, 200, 1, 2), grow("chain_link", "chain_image", 200, 60, 4, 4);
    static Matrix lamp[4];
    const native::Model& ball = parts::model("light_ball");
    const auto* const corner = reinterpret_cast<const float*>(reinterpret_cast<const u8*>(&ball) + parts::shape(ball).vertices);
    const float unit = std::sqrt(corner[0] * corner[0] + corner[1] * corner[1] + corner[2] * corner[2]);
    glow::Bodies bodies(glow::Bodies::Into::Color);
    for (unsigned i = 0; i < 4; ++i) {
        const float a = float(step) * 0.03f + float(i) * 1.57f, r = 70 / unit;
        lamp[i] = sized(180 * std::cos(a), 40, 180 * std::sin(a), r, r, r);
        bodies.add(ball, &lamp[i], lamp[i].m, {50, 40, 20, 0});
    }
}

// ---- Films ----

void drawFilm(unsigned step) {
    if (!gFilmParts || !gFilm[0]) return;
    film::Picture& p = *gFilm[step & 1];
    static unsigned shown[2];
    while (!render::drawn(shown[step & 1])) svcSleepThread(500'000);
    const FilmPart& part = gFilmPart[step / 15 % gFilmParts];
    const u64 t = svcGetSystemTick();
    if (!gDecoder->decode(part.data, part.size, p)) log("  damaged film picture\n");
    DCStoreRange(&p, sizeof p);
    gDecodeMs += double(svcGetSystemTick() - t) / 268111.856;
    ++gDecoded;
    film::draw(p);
    shown[step & 1] = render::step();
}
// Colours with a known brightness, blue and red, through the look of the films.
void drawFilmColors() {
    static bool made;
    if (!gFilm[0]) return;
    if (!made) {
        made = true;
        for (unsigned y = 0; y < 240; ++y)
            for (unsigned x = 0; x < 320; ++x) {
                const unsigned column = x / 20;
                const u8 v[3]{u8(column * 17), u8(y < 80 ? 128 : y < 160 ? 90 : 200), u8(y < 80 ? 128 : y < 160 ? 180 : 100)};
                for (unsigned k = 0; k < 3; ++k) gFilm[0]->pixels[native::texelIndex(x + 320 * k, 255 - y, 1024)] = v[k];
            }
        DCStoreRange(gFilm[0], sizeof *gFilm[0]);
    }
    film::draw(*gFilm[0]);
    read();
}
void checkFilmColors() {
    int most = 0, sum = 0, n = 0;
    for (unsigned row = 0; row < 3; ++row)
        for (unsigned column = 0; column < 16; ++column) {
            const float y = float(column * 17), b = row == 0 ? 0 : row == 1 ? 90 - 128 : 200 - 128, r = row == 0 ? 0 : row == 1 ? 180 - 128 : 100 - 128;
            const auto held = [](float v) { return v < 0 ? 0.f : v > 255 ? 255.f : v; };
            const float want[3]{held(y + 1.402f * r), held(y - 0.344136f * b - 0.714136f * r), held(y + 1.772f * b)};
            const Color f = at(40 + column * 20 + 10, 40 + row * 80);
            const u8 found[3]{f.r, f.g, f.b};
            for (unsigned k = 0; k < 3; ++k) {
                const int d = int(found[k]) - int(want[k] + 0.5f);
                sum += d, ++n;
                if (std::abs(d) > std::abs(most)) most = d;
                expect("film colour", std::abs(d) <= 10, "row %u column %u part %u: %u, not %.0f", row, column, k, found[k], want[k]);
            }
        }
    log("  film colours: most %d, on average %.1f of 255 (read back with 5 or 6 bits)\n", most, double(sum) / n);
}

struct Kind {
    const char* name;
    void (*draw)(unsigned step);
    void (*check)();
};
const Kind kKinds[]{
    {"marks", [](unsigned) { drawMarks(); }, checkMarks},
    {"copies", [](unsigned) { drawCopies(); }, checkCopies},
    {"photo", drawPhoto, checkPhoto},
    {"world", drawWorld, nullptr},
    {"film", drawFilm, nullptr},
    {"film-colors", [](unsigned) { drawFilmColors(); }, checkFilmColors},
};
const Kind* find(const std::string& name) {
    for (const Kind& k : kKinds)
        if (name == k.name) return &k;
    return nullptr;
}

void* file(const std::string& path, u32& size) {
    std::FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) { log("cannot open %s\n", path.c_str()); return nullptr; }
    std::fseek(f, 0, SEEK_END);
    size = u32(std::ftell(f));
    std::rewind(f);
    void* memory = linearMemAlign(size + 16, native::kGpuAlign);
    if (memory && std::fread(memory, 1, size, f) != size) linearFree(memory), memory = nullptr;
    std::fclose(f);
    if (memory) DCStoreRange(memory, size);
    return memory;
}

} // namespace

void load(const std::string& folder) {
    u32 size;
    if (const void* f = file(folder + "/parts.bin", size)) gParts = parts::use(f, size);
    // film.bin: a number of pictures, each with its size in front
    if (u8* f = static_cast<u8*>(file(folder + "/film.bin", size))) {
        for (u32 at = 0; at + 4 < size && gFilmParts < std::size(gFilmPart);) {
            u32 n;
            std::memcpy(&n, f + at, 4);
            gFilmPart[gFilmParts++] = {f + at + 4, n};
            at += 4 + n;
        }
    }
    for (film::Picture*& p : gFilm) {
        void* memory = linearMemAlign(sizeof(film::Picture), native::kGpuAlign);
        if (!memory) return;
        std::memset(memory, 0, sizeof(film::Picture));
        p = new (memory) film::Picture;
        DCStoreRange(p, sizeof *p);
    }
    gDecoder = new film::Decoder;
}

bool known(const std::string& name) { return find(name); }
void draw(const std::string& name, unsigned step) { find(name)->draw(step); }
bool check(const std::string& name) {
    const Kind* k = find(name);
    if (name == "film" && gDecoded) log("  %u film pictures decoded, %.2f ms each\n", gDecoded, gDecodeMs / gDecoded);
    gChecks = gWrong = 0;
    if (!k->check) return true;
    if (!gPicture) { log("  nothing was read back\n"); return false; }
    k->check();
    log("  %u of %u checks right\n", gChecks - gWrong, gChecks);
    return !gWrong;
}

} // namespace viewer::hand
