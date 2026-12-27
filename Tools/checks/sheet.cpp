// Does JPAPen::Sheet draw the same triangles as the quads it replaces?
//
// Random bands (the wakes of ships with three points a row, stripes with two) are drawn twice, once as quads between
// each pair of rows and once as a sheet.
// The triangles have to come in the same order with the same corners: places, movements, coordinates, colours.
//
// The command is in Documentation/technical/renderer.md. Needs no console and no emulator.
#include "JSystem/JSystem.h"
#include "JSystem/JParticle/JPAPen.h"
#include "JSystem/JParticle/JPABaseShape.h"
#include "render/hand.hpp"
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <random>
#include <vector>

namespace {
struct Corner { float v[10]; unsigned char color[4]; };   // place, movement, first and second coordinates
std::vector<Corner> gOut;
std::vector<std::unique_ptr<unsigned char[]>> gMemory;
struct Quads { unsigned char* at; unsigned stride, count; };
Quads gQuads;
struct Shared { unsigned char* at; unsigned stride; std::vector<unsigned short> pattern; };
Shared gShared;
bool gHide;                       // Every third pair of rows is said to be out of the picture
unsigned gAsked;

Corner corner(const unsigned char* at, unsigned stride) {
    Corner c{};
    if (stride == sizeof(render::MovingVertex2)) {
        render::MovingVertex2 v; std::memcpy(&v, at, sizeof v);
        c = {{v.x, v.y, v.z, float(v.way.x), float(v.way.y), float(v.way.z), v.s, v.t, v.s1, v.t1}, {v.color[0], v.color[1], v.color[2], v.color[3]}};
    } else {
        render::MovingVertex v; std::memcpy(&v, at, sizeof v);
        c = {{v.x, v.y, v.z, float(v.way.x), float(v.way.y), float(v.way.z), v.s, v.t, 0, 0}, {v.color[0], v.color[1], v.color[2], v.color[3]}};
    }
    return c;
}
unsigned char* room(std::size_t size) { gMemory.emplace_back(new unsigned char[size]()); return gMemory.back().get(); }
void settle() {                   // What has been asked for is written by now
    if (gQuads.at) {
        static const int order[6] = {0, 1, 2, 0, 2, 3};
        for (unsigned q = 0; q < gQuads.count; q++)
            for (int i : order) gOut.push_back(corner(gQuads.at + (q * 4 + i) * gQuads.stride, gQuads.stride));
        gQuads.at = nullptr;
    }
    if (gShared.at) {
        for (unsigned short i : gShared.pattern) gOut.push_back(corner(gShared.at + i * gShared.stride, gShared.stride));
        gShared.at = nullptr;
    }
}
} // namespace

namespace render {
Current current{1, {}, {}, nullptr};
void* vertexBytes(std::size_t size) { return room(size); }
const Surface* keepSurface(const Surface& s) { static Surface kept; kept = s; return &kept; }
void* quads(const Surface*, const Pose*, std::uint16_t, unsigned stride, unsigned count) {
    settle();
    gQuads = {room(stride * 4 * count), stride, count};
    return gQuads.at;
}
void* shared(const Surface*, const Pose*, std::uint16_t, unsigned stride, unsigned count, const std::uint16_t* pattern, unsigned indices) {
    settle();
    gShared = {room(stride * count), stride, {pattern, pattern + indices}};
    return gShared.at;
}
void batch(const Surface*, const Pose*, std::uint16_t, unsigned stride, const void* vertices, const std::uint16_t* indices, unsigned count) {
    settle();
    for (unsigned i = 0; i < count; i++) gOut.push_back(corner(static_cast<const unsigned char*>(vertices) + indices[i] * stride, stride));
}
bool unseen(const float (&)[3], const float (&)[3], float, bool) { return gHide && ++gAsked % 3 == 0; }
} // namespace render

// The warnings of the game; there are none here.
u32 JUTAssertion::getSDevice() { return 0; }
void JUTAssertion::setWarningMessage_f(u32, char*, int, const char*, ...) {}
void JUTAssertion::showAssert(u32, const char*, int, const char* what) { std::printf("%s\n", what); std::abort(); }
extern "C" void OSPanic(const char*, int, const char*, ...) { std::abort(); }

// With a name the quads are also written to a file, to compare two versions of JPAPen (ONLY_QUADS: one without Sheet).
int main(int count, char** words) {
    std::FILE* dump = count > 1 ? std::fopen(words[1], "wb") : nullptr;
    std::mt19937 random(7);
    const auto real = [&](float a, float b) { return std::uniform_real_distribution<float>(a, b)(random); };
    const auto whole = [&](int a, int b) { return std::uniform_int_distribution<int>(a, b)(random); };
    struct Image : ResTIMG {} main{};
    main.width = main.height = 64, main.widthLog2 = main.heightLog2 = 6;
    main.flags = native::ImageFrame;  // Allowed to be a copy of the picture
    struct { ResTIMG head; unsigned char texels[32 * 32 * 2]; } bend{};
    bend.head.width = bend.head.height = 32, bend.head.widthLog2 = bend.head.heightLog2 = 5;
    bend.head.data = int(offsetof(decltype(bend), texels));
    for (unsigned char& t : bend.texels) t = (unsigned char)(whole(0, 255));

    alignas(16) static unsigned char blank[4096], record[256]; // An emitter's block in which nothing is set
    JPABaseShape* shape = reinterpret_cast<JPABaseShape*>(blank);
    shape->pBsd = reinterpret_cast<const JPABaseShapeData*>(record);
    const native::PixelFormat formats[] = {native::PixelFormat::LA8, native::PixelFormat::LA4, native::PixelFormat::L8, native::PixelFormat::L4};
    float worst[4] = {};              // Place, movement, coordinates of the image, of the second
    unsigned long corners = 0, cells = 0;
    unsigned wrong = 0, other = 0, unlike = 0;
    const unsigned bands = 4000;
    for (unsigned b = 0; b < bands; b++) {
        const bool bends = whole(0, 5) != 0, second = whole(0, 2) == 0, projected = whole(0, 3) == 0;
        const unsigned rows = whole(2, 120);
        const unsigned points = whole(2, 3);
        const float step = (points == 2 && whole(0, 1) ? -1.0f : 1.0f) / (rows - 1);
        std::vector<float> tOf(rows);
        if (points == 3) for (unsigned r = 0; r < rows; r++) tOf[r] = r * step;
        else { float t = step < 0 ? 1.0f : 0.0f; for (unsigned r = 0; r < rows; r++, t += step) tOf[r] = t; }
        bend.head.format = formats[whole(0, 3)], bend.head.wrapS = whole(0, 2), bend.head.wrapT = whole(0, 2);
        JPAPen::begin(shape);
        const float part = real(-1, 1), turn = real(-1, 1);
        const f32 matrix[2][3] = {{part, 0, turn}, {-turn, part, 0}}, scroll[2][3] = {{real(.5f, 2), 0, real(-1, 1)}, {0, real(.5f, 2), real(-1, 1)}};
        const int exponent = whole(-3, 3);
        if (bends) JPAPen::setBend(&bend.head, matrix, s8(exponent));
        // What the last digit of a coordinate changes grows with how strongly the image is bent.
        const float mostImage = 0.001f * std::fmax(1.0f, std::ldexp(1.0f, exponent));
        JPAPen::setImage(&main);
        if (second) JPAPen::setSecondImage(&main);
        JPAPen::beginList(shape, false, 255, projected);
        JPAPen::setScroll(whole(0, 1) ? scroll : nullptr);
        JPAPen::setBendPlace(real(.2f, 20), real(-3, 3));
        const GXColor color = {u8(whole(0, 255)), u8(whole(0, 255)), u8(whole(0, 255)), u8(whole(1, 255))};
        JPAPen::setPrm(color);

        std::vector<std::array<JPAPen::Place, 3>> place(rows), moved(rows);
        for (unsigned r = 0; r < rows; r++) for (unsigned i = 0; i < 3; i++) {
            place[r][i].set(real(-200, 200) + 40.0f * r, real(-20, 20), 100.0f * i + real(-20, 20));
            moved[r][i].set(real(-30, 30), real(-5, 5), real(-30, 30));
        }
        const unsigned number = whole(0, 1);
        gHide = whole(0, 2) == 0;

        gOut.clear(), gAsked = 0;
        for (unsigned r = 1; r < rows; r++) {
            if (render::unseen({0, 0, 0}, {0, 0, 0}, 0, true)) continue;
            for (unsigned j = 0; j < points - 1; j++) {
                const unsigned row[4] = {r - 1, r, r, r - 1}, at[4] = {j, j, j + 1, j + 1};
                JPAPen::Quad quad;
                for (unsigned k = 0; k < 4; k++) {
                    const JPAPen::Place& m = moved[row[k]][at[k]];
                    quad.place[k].set(place[row[k]][at[k]]);
                    quad.way[k] = render::movement(m.x, m.y, m.z);
                    quad.coord[k][0] = points == 3 ? 0.5f * at[k] : 1.0f - at[k];
                    quad.coord[k][1] = points == 3 && (k == 0 || k == 3) ? r * step - step : tOf[row[k]];
                }
                JPAPen::drawQuad(quad);
            }
        }
        settle();
        const std::vector<Corner> quads = gOut;

        if (dump) std::fwrite(quads.data(), sizeof(Corner), quads.size(), dump);
#ifndef ONLY_QUADS

        gOut.clear(), gAsked = 0;
        {
            JPAPen::Sheet sheet(points, rows, step, &place, number);
            for (unsigned r = 0; r < rows; r++) {
                const JPAPen::Place p[3] = {place[r][0], place[r][1], place[r][2]}, m[3] = {moved[r][0], moved[r][1], moved[r][2]};
                sheet.add(p, m, tOf[r]);
            }
        }
        settle();

        // The second list of an emitter: the same corners again, unless a colour, an image or the place it bends at
        // is another one.
        const std::vector<Corner> once = gOut;
        gOut.clear();
        if (!JPAPen::Sheet::again(&place, number) || gOut.size() != once.size() || std::memcmp(gOut.data(), once.data(), once.size() * sizeof(Corner)) != 0) unlike++;
        gOut = once;
        GXColor changed = color;
        changed.g ^= 1;
        JPAPen::setPrm(changed);
        if (JPAPen::Sheet::again(&place, number)) unlike++;
        JPAPen::setPrm(color);
        if (JPAPen::Sheet::again(&rows, number)) unlike++;
        if (bends) {
            JPAPen::setBendPlace(0.1f, 0);
            if (JPAPen::Sheet::again(&place, number)) unlike++;
        }
#endif
        JPAPen::endList();
        gMemory.clear();
        if (quads.size() != gOut.size()) {
            if (other++ < 5) std::printf("band %u, %u rows, bent %d: %zu corners as quads, %zu as a sheet\n", b, rows, bends, quads.size(), gOut.size());
            continue;
        }
        bool bad = false;
        for (std::size_t i = 0; i < quads.size(); i++) {
            static const int part[10] = {0, 0, 0, 1, 1, 1, 2, 2, 3, 3};
            const float most[4] = {0.01f, 1.0f, mostImage, 0.0001f};
            for (int k = 0; k < 10; k++) {
                const float d = std::fabs(quads[i].v[k] - gOut[i].v[k]);
                if (d > worst[part[k]]) worst[part[k]] = d;
                if (!(d <= most[part[k]])) bad = true;
            }
            if (std::memcmp(quads[i].color, gOut[i].color, 4) != 0) bad = true;
        }
        if (bad) wrong++;
        corners += quads.size(), cells += quads.size() / 6;
    }
    std::printf("%u bands, %lu cells, %lu corners; bands that differ: %u, with another number of cells: %u\n", bands, cells, corners, wrong, other);
    std::printf("largest differences: place %g, movement %g of %d in a unit, image %g, second image %g\n", worst[0], worst[1], int(native::kMovementOne), worst[2], worst[3]);
    std::printf("sheets that were not repeated as they should be: %u\n", unlike);
    if (dump) std::fclose(dump);
    return wrong || other || unlike;
}
