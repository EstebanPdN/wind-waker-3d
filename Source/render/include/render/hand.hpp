// For what the game draws by hand: menus, letters, waves, rain, shadows, fades.
//
// A look is written here as the PICA's own combiner stages, one line for each. A stage joins up to three things by
// one function, for the colour and for the alpha on their own:
//
//     constexpr native::Look kLetters = look({{mix(Start, Fixed, Before), mix(Start, Fixed, Before), C1}}, C0);
//
// What a stage cannot do has no name here, so nothing has to be worked out while the game runs.
#ifndef WW_RENDER_HAND_HPP
#define WW_RENDER_HAND_HPP

#include "render/render.hpp"

#include <array>
#include <initializer_list>

namespace render::hand {

// ---- What a stage takes ----

struct Arg { std::uint8_t source, color, alpha; }; // TEXENV source, colour operand, alpha operand
inline constexpr Arg Raster{0, 0, 0};              // The vertex colour, or the material's, with its light
inline constexpr Arg Image0{3, 0, 0}, Image1{4, 0, 0}, Image2{5, 0, 0};
inline constexpr Arg Start{13, 0, 0};              // The colour the combiner buffer starts with: from the second
                                                   // stage on
inline constexpr Arg Kept = Start;                  // The same buffer after keeping(): what that stage made
inline constexpr Arg Fixed{14, 0, 0};              // The stage's own constant
inline constexpr Arg Before{15, 0, 0};             // What the stage before made

constexpr Arg inverse(Arg a) { return {a.source, std::uint8_t(a.color ^ 1), std::uint8_t(a.alpha ^ 1)}; }
constexpr Arg alphaOf(Arg a) { return {a.source, std::uint8_t(2 | (a.color & 1)), std::uint8_t(a.alpha & 1)}; }
constexpr Arg redOf(Arg a) { return {a.source, std::uint8_t(4 | (a.color & 1)), std::uint8_t(2 | (a.alpha & 1))}; }
constexpr Arg greenOf(Arg a) { return {a.source, std::uint8_t(8 | (a.color & 1)), std::uint8_t(4 | (a.alpha & 1))}; }
constexpr Arg blueOf(Arg a) { return {a.source, std::uint8_t(12 | (a.color & 1)), std::uint8_t(6 | (a.alpha & 1))}; }

// ---- What it does with them ----

struct Half { std::uint8_t function; Arg a, b, c; std::uint8_t scale; };
constexpr Half keep(Arg a) { return {0, a, a, a, 0}; }
constexpr Half times(Arg a, Arg b) { return {1, a, b, b, 0}; }
constexpr Half add(Arg a, Arg b) { return {2, a, b, b, 0}; }
constexpr Half addSigned(Arg a, Arg b) { return {3, a, b, b, 0}; }         // a + b - 1/2
constexpr Half mix(Arg from, Arg to, Arg by) { return {4, to, from, by, 0}; }
constexpr Half subtract(Arg a, Arg b) { return {5, a, b, b, 0}; }
constexpr Half timesAdd(Arg a, Arg b, Arg c) { return {8, a, b, c, 0}; }   // a b + c
constexpr Half addTimes(Arg a, Arg b, Arg c) { return {9, a, b, c, 0}; }   // (a + b) c
constexpr Half doubled(Half h) { return {h.function, h.a, h.b, h.c, 1}; }
constexpr Half fourfold(Half h) { return {h.function, h.a, h.b, h.c, 2}; }

// Four parameters (native_format.h) that make a stage's constant: colours of Surface::colors, or fixed ones.
using Constant = std::array<std::uint8_t, 4>;
constexpr Constant parameters(unsigned first) {
    return {std::uint8_t(first), std::uint8_t(first + 1), std::uint8_t(first + 2), std::uint8_t(first + 3)};
}
inline constexpr Constant Nothing{native::P_Zero, native::P_Zero, native::P_Zero, native::P_Zero};
inline constexpr Constant Full{native::P_One, native::P_One, native::P_One, native::P_One};
inline constexpr Constant C0 = parameters(native::P_Color), C1 = parameters(native::P_Color + 4), C2 = parameters(native::P_Color + 8);
inline constexpr Constant K0 = parameters(native::P_Konst), K1 = parameters(native::P_Konst + 4), K2 = parameters(native::P_Konst + 8), K3 = parameters(native::P_Konst + 12);
inline constexpr Constant FogColor = parameters(native::P_Fog);
constexpr Constant colorAlpha(Constant color, Constant alpha) { return {color[0], color[1], color[2], alpha[3]}; }
constexpr Constant all(std::uint8_t p) { return {p, p, p, p}; }

struct Stage { Half color, alpha; Constant constant = Nothing; };

inline void broken() {}              // A rule of the PICA; in a constexpr look the compiler stops here

constexpr void addStage(native::Look& l, const Stage& s) {
    if (l.stageCount == 6) { broken(); return; }
    native::LookStage& t = l.stage[l.stageCount];
    const Half* half[2]{&s.color, &s.alpha};
    t = {};
    for (unsigned h = 0; h < 2; ++h) {
        const Arg arg[3]{half[h]->a, half[h]->b, half[h]->c};
        unsigned read = 0;           // Values a stage reads from the images and the raster
        for (unsigned i = 0; i < 3; ++i) {
            t.source |= std::uint32_t(arg[i].source) << (16 * h + 4 * i);
            t.operand |= std::uint32_t(h ? arg[i].alpha : arg[i].color) << (12 * h + 4 * i);
            const unsigned unit = arg[i].source - 3u;
            if (unit < 3 && l.unit[unit] == native::U_None) {
                l.unit[unit] = std::uint8_t(native::U_Material + unit);
                l.coordinate[unit] = {native::Generator::Texture0, 0xFF, 0, 0};
            }
            if (unit < 3 || !arg[i].source) ++read;
            if (arg[i].source == Start.source && !l.stageCount) broken(); // The first stage sees an empty buffer
        }
        // A later stage's function of three things reads at most two of them from images and raster.
        const bool three = half[h]->function == 4 || half[h]->function >= 8;
        if (l.stageCount && three && read == 3) broken();
        t.combiner |= std::uint32_t(half[h]->function) << 16 * h;
        t.scale |= std::uint32_t(half[h]->scale) << 16 * h;
    }
    for (unsigned c = 0; c < 4; ++c) t.constant[c] = s.constant[c];
    ++l.stageCount;
}

// The images take the vertex's first coordinates unless from() says otherwise.
constexpr native::Look look(std::initializer_list<Stage> stages, Constant start = Nothing) {
    native::Look l{};
    for (auto& u : l.unit) u = native::U_None;
    for (unsigned c = 0; c < 4; ++c) {
        l.low[c] = native::P_Zero, l.high[c] = native::P_One, l.select[c] = std::uint8_t(c);
        l.bufferColor[c] = start[c];
    }
    for (const Stage& s : stages) addStage(l, s);
    return l;
}
constexpr native::Look from(native::Look l, unsigned unit, native::Generator generator, bool divided = false) {
    l.coordinate[unit] = {generator, 0xFF, divided, 0};
    return l;
}
// Stage n (0 to 3) leaves what it made in the buffer; the stages from n + 2 on find it there.
constexpr native::Look keeping(native::Look l, unsigned n) {
    if (n > 3 || n + 2u >= l.stageCount) broken();
    l.bufferUpdate |= std::uint8_t(0x11u << n);
    return l;
}
// The raster runs from one constant to another as the vertex colour rises, each of the four parts on its own. The same
// one twice: the raster is that constant, one more than a stage has.
constexpr native::Look raster(native::Look l, Constant low, Constant high) {
    for (unsigned c = 0; c < 4; ++c) l.low[c] = low[c], l.high[c] = high[c];
    return l;
}
// The same with fog on top (Surface::fogStart, fogEnd, colors.fog). Takes a unit and a stage.
constexpr native::Look fogged(native::Look l) {
    for (unsigned unit = 0; unit < 3; ++unit) {
        if (l.unit[unit] != native::U_None) continue;
        l.unit[unit] = native::U_FogRamp;
        l.coordinate[unit] = {native::Generator::Fog, 0xFF, 0, 0};
        addStage(l, {mix(Before, Fixed, alphaOf({std::uint8_t(3 + unit), 0, 0})), keep(Before), FogColor});
        return l;
    }
    broken();
    return l;
}

// ---- What becomes of a pixel ----

// The depth buffer holds 1 at the eye and 0 far away.
inline constexpr native::Compare Nearer = native::Compare::Greater, NearerOrSame = native::Compare::GreaterEqual;
inline constexpr native::Compare Farther = native::Compare::Less, FartherOrSame = native::Compare::LessEqual;

struct Depth { native::Compare compare; bool writes; };
inline constexpr Depth NoDepth{native::Compare::Always, false};      // Neither compared nor written
inline constexpr Depth DepthTested{NearerOrSame, false}, DepthWritten{NearerOrSame, true};

struct Blend { native::Factor source, destination; };
inline constexpr Blend Opaque{native::Factor::One, native::Factor::Zero};
inline constexpr Blend Over{native::Factor::SourceAlpha, native::Factor::OneMinusSourceAlpha};
inline constexpr Blend Lighter{native::Factor::SourceAlpha, native::Factor::One};
inline constexpr Blend Added{native::Factor::One, native::Factor::One};
inline constexpr Blend Multiplied{native::Factor::Zero, native::Factor::Source}; // The picture times the colour

// An opaque pixel leaves 0 in the picture's alpha, a blended one writes only its colour (native::kCover).
constexpr native::PixelState pixels(Blend blend, Depth depth, native::Cull cull = native::Cull::None, std::uint32_t alphaTest = native::alphaWord(native::Compare::Always, 0)) {
    const bool opaque = blend.source == native::Factor::One && blend.destination == native::Factor::Zero;
    const std::uint32_t writes = native::kWriteColor | (opaque ? native::kWriteAlpha : 0u) | (depth.writes ? native::kWriteDepth : 0u);
    const std::uint32_t word = depth.compare == native::Compare::Always && !depth.writes ? writes : native::depthWord(depth.compare, writes);
    return {alphaTest, native::kBlending, opaque ? native::kCover : native::blendWord(blend.source, blend.destination), 0, word, std::uint32_t(cull)};
}

// The same for a pass that keeps a value of its own in the picture's alpha: how that changes is told apart.
constexpr native::PixelState pixels(Blend blend, Blend alpha, Depth depth, native::Cull cull = native::Cull::None, std::uint32_t alphaTest = native::alphaWord(native::Compare::Always, 0)) {
    native::PixelState p = pixels(blend, depth, cull, alphaTest);
    p.blend = native::blendWord(blend.source, blend.destination, alpha.source, alpha.destination);
    p.depth |= native::kWriteAlpha;
    return p;
}

// No colour: only depth, or only marks.
constexpr native::PixelState unseen(Depth depth, native::Cull cull = native::Cull::None, std::uint32_t alphaTest = native::alphaWord(native::Compare::Always, 0)) {
    return {alphaTest, native::kBlending, native::kNoBlend, 0, native::depthWord(depth.compare, depth.writes ? native::kWriteDepth : 0u), std::uint32_t(cull)};
}

// A surface to fill in: colours of the vertices, no light, no fog.
constexpr Surface surface(const native::Look& look, const native::PixelState& pixel) {
    Surface s{};
    s.look = &look;
    s.pixel = pixel;
    s.channel[0] = s.channel[1] = native::ChannelVertexMaterial;
    return s;
}
constexpr Surface marked(Surface s, Marks marks, unsigned mark = 0) {
    s.marks = marks;
    s.mark = std::uint8_t(mark);
    return s;
}

} // namespace render::hand

#endif // WW_RENDER_HAND_HPP
