#include "port/hd.hpp"
#include "port/painted_light.hpp"

#include "port/settings.hpp"
#include "render/hand.hpp"
#include "render/native_format.h"
#include "render/render.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <utility>

namespace hd {
namespace {

using u8 = std::uint8_t;

// The file, made for this console: little-endian, but the palettes, which the game reads as they lie on the disc.
struct Scene { char name[8]; std::uint16_t palettes, skies; std::uint32_t paletteAt, skyAt, extraAt; };
struct File { char magic[4]; std::uint32_t scenes; Scene scene[1]; };
struct Extra { u8 actor, ground, horizon[3], unused[3]; };
constexpr std::size_t kPalette = 44, kSky = 36;
// Tools/3ds/pack_hd_tints.py. The models by their keys; `vertices` with bit 31: colours, else grey.
struct Tints { char magic[4]; std::uint32_t models; struct { std::uint64_t key; std::uint32_t at, vertices; } model[1]; };
constexpr unsigned kTinted = 1024;
static_assert(sizeof(Scene) == 24 && sizeof(Extra) == 8);
static_assert(sizeof(native::Shape) == 96 && offsetof(native::Shape, vertices) == 32 && offsetof(native::Shape, indices) == 40 && offsetof(native::Shape, sources) == 60);

constexpr float kThreshold = 0.62f, kGlow = 0.9f;
constexpr float kLeaves = 0.24f;       // Leaves keep the air's light from one another: as on the Wii U's islands 2 and 38,
                                       // where the grass goes from 64 to 231 of green
constexpr float kEdge = 0.85f;        // Added to colours, not to light, the full strength would be too much
constexpr float kCorners = 0.8f;       // The shade is multiplied by its square there
constexpr float kLampReach = 2.4f, kLampLight = 0.8f; // Beside the Wii U's pictures of Dragon Roost Cavern
constexpr float kReach = 1200;        // Of the sun's shadows
constexpr float kClose = 130;         // Of the fine ones on and around a person
constexpr float kLowest = 0.45f;      // The sine of the sun's height for them

const u8 *gFile, *gTintFile;
u8* gOldTints[kTinted];              // Only legacy HDV1 packs need a saved copy.
stage_palet_info_class **gPalettes, *gOwnPalettes, *gHdPalettes;
stage_vrbox_info_class **gSkies, *gOwnSkies, *gHdSkies;
const Extra* gExtras;
unsigned gCount;
float gGain, gHorizon[3], gEye[3], gWay[3], gShade[3];
bool gShadows, gOpen, gSky;
struct Fire { render::Hd::Lamp lamp; float away; } gFire[render::Hd::kLamps];
unsigned gFires;
unsigned gRooms;

// The picture has to be there in time. Where the scene alone fills the GPU, as in the blizzard of Ice Ring Isle, the
// effects that are missed least go first and come back when there has been room for two seconds. They fade: a picture
// that changes from one moment to the next is seen as flicker.
struct Shares { float corners = 1, glow = 1; };
Shares spared() {
    static unsigned level, over, under;
    static Shares now;
    const float ms = render::numbers().gpuMs;
    over = ms > 15.7f ? over + 1 : 0;
    under = ms < 12.5f ? under + 1 : 0;
    if (over >= 4 && level < 2) ++level, over = 0;
    if (under >= 60 && level) --level, under = 0;
    const auto towards = [](float& v, bool there) { v = std::clamp(v + (there ? 0.05f : -0.05f), 0.f, 1.f); };
    towards(now.corners, level < 1), towards(now.glow, level < 2);
    return now;
}

} // namespace

void provide(const void* light, const void* tints) {
    gFile = std::memcmp(light, "HDL1", 4) ? nullptr : static_cast<const u8*>(light);
    gTintFile = tints && (!std::memcmp(tints, "HDV2", 4) || !std::memcmp(tints, "HDV1", 4))
        ? static_cast<const u8*>(tints) : nullptr;
}
bool on() { return settings::now.hd && render::hdReady(); }

void scene(const char* name, stage_palet_info_class** palettes, int paletteCount, stage_vrbox_info_class** skies, int skyCount) {
    gPalettes = palettes, gOwnPalettes = *palettes, gHdPalettes = nullptr;
    gSkies = skies, gOwnSkies = *skies, gHdSkies = nullptr;
    gGain = 0;
    if (!gFile) return;
    const File& f = *reinterpret_cast<const File*>(gFile);
    for (unsigned i = 0; i < f.scenes; ++i) {
        const Scene& s = f.scene[i];
        // Fewer than the GameCube's: an index of the game would lead behind them.
        if (std::strncmp(s.name, name, sizeof s.name) || paletteCount <= 0 || skyCount <= 0 || s.palettes < paletteCount || s.skies < skyCount) continue;
        gHdPalettes = reinterpret_cast<stage_palet_info_class*>(const_cast<u8*>(gFile + s.paletteAt));
        gHdSkies = reinterpret_cast<stage_vrbox_info_class*>(const_cast<u8*>(gFile + s.skyAt));
        gExtras = reinterpret_cast<const Extra*>(gFile + s.extraAt);
        gCount = s.palettes;
    }
}

void step() {
    if (!gPalettes) return;
    const bool hd = gHdPalettes && on();
    *gPalettes = hd ? gHdPalettes : gOwnPalettes;
    *gSkies = hd ? gHdSkies : gOwnSkies;
}

void mix(const stage_palet_info_class* a, const stage_palet_info_class* b, float ab,
         const stage_palet_info_class* c, const stage_palet_info_class* d, float cd) {
    gGain = 0;
    std::fill(gHorizon, gHorizon + 3, 0.f);
    std::fill(gShade, gShade + 3, 0.f);
    if (!gHdPalettes || !on()) return;
    const auto extra = [](const stage_palet_info_class* p) -> const Extra& {
        static constexpr Extra none{};
        const std::size_t n = std::size_t(reinterpret_cast<const u8*>(p) - reinterpret_cast<const u8*>(gHdPalettes)) / kPalette;
        return n < gCount ? gExtras[n] : none;
    };
    const Extra* const of[]{&extra(a), &extra(b), &extra(c), &extra(d)};
    const auto mixed = [&](auto value) {
        const float first = value(*of[0]) + ab * (value(*of[1]) - value(*of[0])), second = value(*of[2]) + ab * (value(*of[3]) - value(*of[2]));
        return first + cd * (second - first);
    };
    gGain = std::clamp(mixed([](const Extra& e) { return std::max(e.actor, e.ground) / 255.f; }), 0.f, 1.f);
    for (unsigned i = 0; i < 3; ++i) gHorizon[i] = std::clamp(mixed([i](const Extra& e) { return float(e.horizon[i]); }), 0.f, 255.f);

    // The actors' shadow colour C0 is a palette's first.
    const auto shade = [](const stage_palet_info_class* p, unsigned i) { return float(reinterpret_cast<const u8*>(p)[i]); };
    for (unsigned i = 0; i < 3; ++i) {
        const float first = shade(a, i) + ab * (shade(b, i) - shade(a, i)), second = shade(c, i) + ab * (shade(d, i) - shade(c, i));
        gShade[i] = std::clamp(first + cd * (second - first), 0.f, 255.f);
    }
}

void lamp(float x, float y, float z, float power, int r, int g, int b) {
    if (!on() || !gHdPalettes || power <= 1) return;
    Fire f{{{x, y, z}, kLampReach * power, {}}, 0};
    // The eye of the step before is near enough to choose by.
    f.away = std::sqrt((x - gEye[0]) * (x - gEye[0]) + (y - gEye[1]) * (y - gEye[1]) + (z - gEye[2]) * (z - gEye[2])) - f.lamp.reach;
    const float most = float(std::max({r, g, b, 1}));
    const int colour[3]{r, g, b};
    for (unsigned i = 0; i < 3; ++i) f.lamp.light[i] = u8(255 * kLampLight * std::pow(std::max(colour[i], 0) / most, 1 / 2.2f));
    f.lamp.light[3] = 255;
    if (gFires < std::size(gFire)) { gFire[gFires++] = f; return; }
    Fire& last = *std::max_element(gFire, gFire + gFires, [](const Fire& a, const Fire& b) { return a.away < b.away; });
    if (f.away < last.away) last = f;
}

float gPerson[3];
void person(float x, float y, float z) { gPerson[0] = x, gPerson[1] = y, gPerson[2] = z; }

void begin(const float (&v)[3][4], const float (&sun)[3], bool open) {
    gShadows = false, gOpen = open;
    const unsigned fires = gFires;
    gFires = 0;
    if (!on()) return;
    for (unsigned i = 0; i < 3; ++i) gEye[i] = -(v[0][i] * v[0][3] + v[1][i] * v[1][3] + v[2][i] * v[2][3]);
    render::Hd mode{gGain, kThreshold, kGlow, {1, 1, 1}, 0, {}, {}, {}, 0, {gHorizon[0] / 255, gHorizon[1] / 255, gHorizon[2] / 255}, gRooms, kCorners, true, {}, fires};
    for (unsigned n = 0; n < fires; ++n) mode.lamp[n] = gFire[n].lamp;
    if (gHdPalettes) {
        float length = 0;
        for (unsigned i = 0; i < 3; ++i) {
            // The eye, and from there along the picture's middle.
            mode.center[i] = gEye[i] - v[2][i] * kReach * 0.8f;
            mode.way[i] = gEye[i] - sun[i];
            length += mode.way[i] * mode.way[i];
        }
        length = std::sqrt(length);
        if (length > 1) {
            for (float& w : mode.way) w /= length;
            // A sun at the horizon would only graze the ground, and its shadows would have no end: it stays above this.
            if (mode.way[1] > -kLowest) {
                const float flat = std::sqrt(mode.way[0] * mode.way[0] + mode.way[2] * mode.way[2]);
                const float wider = flat > 0.01f ? std::sqrt(1 - kLowest * kLowest) / flat : 0;
                mode.way[0] *= wider, mode.way[2] *= wider, mode.way[1] = wider ? -kLowest : -1;
            }
            mode.reach = kReach;
            mode.close = kClose;
            std::copy(gPerson, gPerson + 3, mode.person);
            gShadows = true;
            std::copy(mode.way, mode.way + 3, gWay);
        }
    }
    // Full where the sun stands behind a thing, a quarter with the sun behind the eye.
    if (gHdPalettes) {
        const float against = gShadows ? std::clamp(gWay[0] * v[2][0] + gWay[1] * v[2][1] + gWay[2] * v[2][2], 0.f, 1.f) : 0.f;
        const float strength = kEdge * std::pow(2 * (0.25f + 0.75f * against), 1 / 2.2f), most = std::max({gHorizon[0], gHorizon[1], gHorizon[2], 1.f});
        for (unsigned i = 0; i < 3; ++i) {
            mode.edge += strength * gShade[i] / (3 * 255);
            // gShade is the middle between the colour below and the air's, as light (pack_hd_light.py).
            mode.round[i] = std::clamp(gHorizon[i] * gHorizon[i] / std::max(gShade[i] * gShade[i], 1.f) - 1, -1.f, 1.f);
            if (open) mode.tint[i] = std::pow(gHorizon[i] / most, 1.6f); // The sky's own white hides its colour here
        }
    }
    const Shares left = spared();
    mode.corners *= left.corners, mode.glow *= left.glow;
    if (render::gHdTry == 5) mode.reach = 0;
    if (render::gHdTry == 6) mode.corners = 0;
    if (render::gHdTry == 7) mode.glow = 0;
    if (render::gHdTry == 25) mode.edge = 2;
    if (render::gHdTry == 8) mode.corners = mode.glow = mode.reach = 0;
    render::hd(mode);
}
void rooms() { ++gRooms; }
bool shadows() { return gShadows && on(); }
bool sunWay(float (&way)[3]) {
    if (shadows()) std::copy(gWay, gWay + 3, way);
    return shadows();
}
void plantShade(int (&colour)[3]) {
    if (gHdPalettes && on())
        for (int& c : colour) c = int(float(c) * kLeaves);
}
void shaded(const int (&light)[3], u8 (&left)[3]) {
    for (unsigned i = 0; i < 3; ++i) left[i] = u8(std::clamp(255 * gHorizon[i] / float(std::max(light[i], 1)), 0.f, 255.f));
}

// The light of the air over the sky's own colour, both as amounts of light. By how high one looks (the tangent), as
// measured in the Wii U's picture at noon; red gets more of it near the sea, which makes it white there.
void sky() { gSky = true; }
void horizon(unsigned char r, unsigned char g, unsigned char b) {
    if (!std::exchange(gSky, false) || !on() || !gHdPalettes || !gOpen || gHorizon[0] + gHorizon[1] + gHorizon[2] < 1) return;
    using namespace render::hand;
    static constexpr native::Look look_ = look({{keep(Raster), keep(Raster)}});
    static constexpr render::Surface air = surface(look_, pixels(Lighter, NoDepth));
    struct Row { float height, red, other; };
    static constexpr Row row[]{{-0.2f, 3, 1.2f}, {0.05f, 3.5f, 1.2f}, {0.1f, 4.4f, 1.2f}, {0.19f, 2, 1.05f}, {0.29f, 0.8f, 0.86f}, {0.4f, 0.1f, 0.65f}, {1.2f, 0, 0.65f}, {12, 0, 0.65f}};
    constexpr unsigned kRound = 24, kRows = std::size(row) - 1;
    constexpr float kAway = 3000;
    const auto light = [](float v) { return std::pow(v / 255, 2.2f); };
    u8 colour[kRows + 1][3];
    const u8 sky[3]{r, g, b};
    for (unsigned n = 0; n <= kRows; ++n)
        for (unsigned c = 0; c < 3; ++c) {
            const float all = std::min(light(sky[c]) + light(gHorizon[c]) * (c ? row[n].other : row[n].red), 1.f);
            colour[n][c] = u8(std::max(255 * std::pow(all, 1 / 2.2f) - sky[c], 0.f));
        }
    const float (&from)[3] = render::origin(), eye[3]{gEye[0] - from[0], gEye[1] - from[1], gEye[2] - from[2]};
    auto* v = render::quads<render::PlainVertex>(render::keepSurface(air), render::world(), kRound * kRows);
    const auto corner = [&](unsigned n, unsigned way) {
        const float turn = float(way) * (6.2831853f / kRound), away = row[n].height > 3 ? 0.25f * kAway : kAway;
        *v++ = {eye[0] + away * std::cos(turn), eye[1] + away * row[n].height, eye[2] + away * std::sin(turn),
                {colour[n][0], colour[n][1], colour[n][2], 255}};
    };
    for (unsigned n = 0; n < kRows; ++n)
        for (unsigned way = 0; way < kRound; ++way) corner(n, way), corner(n, way + 1), corner(n + 1, way + 1), corner(n + 1, way);
}

void tint(const native::Model& model) {
    if (!gTintFile || !model.shapeCount) return;
    const bool wanted = on();
    u8* const base = reinterpret_cast<u8*>(const_cast<native::Model*>(&model));
    auto* const shapes = reinterpret_cast<native::Shape*>(base + model.shapes);
    // 0: not looked for yet. 1: has none. Else twice its number + 2, and 1 more while the Wii U's light is on it.
    std::uint16_t& mark = shapes->reserved;
    if (mark == 1 || (!mark && !wanted) || (mark && bool(mark & 1) == wanted)) return;
    const Tints& file = *reinterpret_cast<const Tints*>(gTintFile);
    const bool reversible = file.magic[3] == '2';
    if (!mark) {
        std::uint64_t key = 0xCBF29CE484222325;
        const auto* const word = reinterpret_cast<const std::uint32_t*>(shapes);
        for (unsigned i = 0; i < model.shapeCount * 24u; ++i)
            if (i % 24 != 8 && i % 24 != 10 && i % 24 != 15) key = (key ^ word[i]) * 0x100000001B3; // Not the places in the file
        unsigned first = 0, end = std::min<unsigned>(file.models, kTinted);
        while (first < end) {
            const unsigned n = (first + end) / 2;
            if (file.model[n].key < key) first = n + 1;
            else end = n;
        }
        mark = 1;
        for (; first < file.models && first < kTinted && file.model[first].key == key; ++first) {
            const auto& found = file.model[first];
            if (reversible && !matchesLight(base, shapes, model.shapeCount, found.vertices & 0x7FFFFFFF, gTintFile + found.at)) continue;
            mark = std::uint16_t(2 * first + 2);
            break;
        }
        if (mark == 1) return;
    }
    const auto& own = file.model[mark / 2 - 1];
    u8*& old = gOldTints[mark / 2 - 1];
    const unsigned count = own.vertices & 0x7FFFFFFF, parts = own.vertices >> 31 ? 3 : 1;
    // Mode changes can happen while the last picture is still reading the mesh.
    if (render::step() && !render::waitDrawn(render::step() - 1)) return;
    const bool keep = !reversible && !old;
    if (keep && !(old = static_cast<u8*>(std::malloc(3 * count)))) return;
    unsigned n = 0;
    for (unsigned i = 0; i < model.shapeCount; ++i) {
        const native::Shape& s = shapes[i];
        if (n + s.vertexCount > count) break;
        if (s.flags & native::ShapeColor) {
            const u8* light = gTintFile + own.at + n * parts;
            if (reversible) toggleLight(base, s, light + 4, parts);
            else {
                u8 *to = base + s.vertices + s.stride - 4, *was = old + 3 * n;
                for (unsigned v = 0; v < s.vertexCount; ++v, to += s.stride, was += 3, light += parts)
                    for (unsigned c = 0; c < 3; ++c) {
                        if (keep) was[c] = to[c];
                        to[c] = wanted ? light[parts == 3 ? c : 0] : was[c];
                    }
            }
            render::fileChanged(base + s.vertices, s.vertexCount * s.stride);
        }
        n += s.vertexCount;
    }
    mark ^= 1;
}

bool painted(const native::Model& model) {
    tint(model);
    if (!gTintFile || !model.shapeCount) return false;
    const auto* const shapes = reinterpret_cast<const native::Shape*>(reinterpret_cast<const u8*>(&model) + model.shapes);
    return shapes->reserved > 1 && shapes->reserved & 1;
}

void end() { if (on()) render::brighten(true); }

} // namespace hd
