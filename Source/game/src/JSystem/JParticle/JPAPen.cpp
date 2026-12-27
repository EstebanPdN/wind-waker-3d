//
// Translation Unit: JPAPen.cpp (written for this port)
//

#include "JSystem/JSystem.h" // IWYU pragma: keep

#include "JSystem/JParticle/JPAPen.h"
#include "JSystem/JParticle/JPABaseShape.h"
#include "port/texels.hpp"
#include "port/particle_grid.hpp"
#include "port/sheet_line.hpp"
#include "render/hand.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

namespace {

using namespace render::hand;

// ---- The looks: six ways to make the colour, times what else there is ----

enum {
    Look_PlainAlpha = 1,
    Look_Second = 2,
    Look_Behind = 4,      // The image is a copy of the picture, seen through the particle
    Look_Kinds = 8,
    Way_ImageFromPrmToWhite = 2,
    Way_ImageFromEnvToPrm = 3,
    Way_ImageOnEnv = 4,
    Way_Prm = 5,
    Way_Count = 6
};

// prm is the colour of the vertices, env the constant C1.
constexpr native::Look lookOf(unsigned way, unsigned kind) {
    const Half alpha = kind & Look_PlainAlpha ? keep(Raster) : times(Image0, Raster);
    native::Look l = look({});
    switch (way) {
    case 0: addStage(l, {keep(Image0), alpha}); break;
    case 1: addStage(l, {times(Image0, Raster), alpha}); break;
    case Way_ImageFromPrmToWhite: addStage(l, {mix(Raster, Fixed, Image0), alpha, Full}); break;
    case Way_ImageFromEnvToPrm: addStage(l, {mix(Fixed, Raster, Image0), alpha, C1}); break;
    case Way_ImageOnEnv: addStage(l, {timesAdd(Image0, Raster, Fixed), alpha, C1}); break;
    default: addStage(l, {keep(Raster), alpha}); break;
    }
    if (kind & Look_Second) {
        addStage(l, {times(Before, Image1), times(Before, Image1)});
        l = from(l, 1, native::Generator::Texture1);
    }
    if (kind & Look_Behind) l = from(l, 0, native::Generator::Screen, true);
    return l;
}
constexpr auto kLooks = [] {
    std::array<native::Look, Way_Count * Look_Kinds> all{};
    for (unsigned way = 0; way < Way_Count; ++way)
        for (unsigned kind = 0; kind < Look_Kinds; ++kind) all[way * Look_Kinds + kind] = lookOf(way, kind);
    return all;
}();

constexpr GXColor kWhite = {0xFF, 0xFF, 0xFF, 0xFF};

// ---- What is set ----

GXColor sPrm = kWhite, sEnv = kWhite;
const ResTIMG* sImage;
const ResTIMG* sSecond;
const native::Look* sOwnLook;
native::PixelState sPixel;
u8 sWay;
bool sPlainAlpha;
bool sDepthOnly, sProjected;
bool sEmptyIsNothing;             // With an alpha of 0 there is nothing to see
bool sScrolls;
f32 sScroll[2][3];
bool sNothing;
JPAPen::Mask* sMask;

const render::Surface* sKept;     // All this for the renderer
GXColor sKeptEnv;                 // The env it was made with
bool sKeptHasEnv;                 // and whether the look shows it
u32 sList;
void (*sAtEnd)();
unsigned sStep;                   // The step it belongs to

// ---- The image that bends another ----

const u32 kMostCells = 8;
struct Bend {
    const ResTIMG* image;         // NULL: nothing is bent
    f32 matrix[2][3];             // With its exponent
    f32 scaleT, moveT;
};
Bend sBend;
struct Grid {                     // How far the points of a quad are moved, in parts of the main image
    f32 corner[4][2];
    u32 columns, rows;            // 0: nothing is known
    f32 offset[(kMostCells + 1) * (kMostCells + 1)][2];
    port::ParticleGridPoint points[(kMostCells + 1) * (kMostCells + 1)];
    u32 patternColumns, patternRows;                 // What `pattern` was made for
    alignas(4) u16 pattern[kMostCells * kMostCells * 6]; // The triangles of all cells
};
static_assert((kMostCells + 1) * (kMostCells + 1) <= render::kMostShared && kMostCells * kMostCells * 6 <= render::kMostPattern);
Grid sGrid;

inline void changed() { sKept = NULL; }

void pixelChanged() {
    changed();
    if (sDepthOnly) sEmptyIsNothing = (sPixel.alphaTest & 1) != 0;
    else {
        sEmptyIsNothing = !(sPixel.depth & native::kWriteDepth) &&
            (sPixel.blend == native::blendWord(native::Factor::SourceAlpha, native::Factor::One) ||
             sPixel.blend == native::blendWord(native::Factor::SourceAlpha, native::Factor::OneMinusSourceAlpha));
    }
}

u32 cells(const f32* a, const f32* b, f32 fineness) {
    const f32 s = std::fabs(a[0] - b[0]), t = std::fabs((a[1] - b[1]) * sBend.scaleT);
    const f32 count = std::ceil((s > t ? s : t) * fineness);
    return count < 1.0f ? 1 : count > fineness ? u32(fineness) : u32(count);
}

// Two triangles for each cell, row after row, cut like any other quad: 0 1 2, 0 2 3.
void findPattern() {
    if (sGrid.patternColumns == sGrid.columns && sGrid.patternRows == sGrid.rows) return;
    sGrid.patternColumns = sGrid.columns, sGrid.patternRows = sGrid.rows;
    const u32 line = sGrid.columns + 1;
    u16* out = sGrid.pattern;
    for (u32 r = 0; r < sGrid.rows; r++) {
        for (u32 c = 0; c < sGrid.columns; c++, out += 6) {
            const u32 at = r * line + c;
            out[0] = out[3] = u16(at);
            out[1] = u16(at + 1);
            out[2] = out[4] = u16(at + line + 1);
            out[5] = u16(at + line);
        }
    }
}

// The GameCube bent an image pixel by pixel; here it bends at the corners of small cells.
void findGrid(const f32 (&corner)[4][2]) {
    if (sGrid.columns != 0 && std::memcmp(sGrid.corner, corner, sizeof(corner)) == 0) return;
    std::memcpy(sGrid.corner, corner, sizeof(corner));
    const f32 fineness = sProjected ? 8.0f : 4.0f;
    sGrid.columns = cells(corner[0], corner[1], fineness);
    sGrid.rows = cells(corner[0], corner[3], fineness);

    const native::Image& bending = *sBend.image;
    const bool readable = texels::readable(bending);
    if (!readable) JUT_WARN(150, "%s", "JPAPen: a bending image that cannot be read");
    const f32 partS = 1.0f / sImage->width, partT = 1.0f / sImage->height;
    f32 (*out)[2] = sGrid.offset;
    for (u32 r = 0; r <= sGrid.rows; r++) {
        const f32 v = f32(r) / sGrid.rows;
        for (u32 c = 0; c <= sGrid.columns; c++, out++) {
            const f32 u = f32(c) / sGrid.columns;
            sGrid.points[r * (sGrid.columns + 1) + c].set(u, v, corner);
            f32 at[2];
            for (u32 i = 0; i < 2; i++) {
                const f32 above = corner[0][i] + (corner[1][i] - corner[0][i]) * u;
                const f32 below = corner[3][i] + (corner[2][i] - corner[3][i]) * u;
                at[i] = above + (below - above) * v;
            }
            const texels::Texel texel = readable ? texels::at(bending, at[0], at[1] * sBend.scaleT + sBend.moveT) : texels::Texel{128.0f, 128.0f};
            const f32 alpha = texel.alpha - 128.0f, grey = texel.grey - 128.0f;
            out[0][0] = (sBend.matrix[0][0] * alpha + (sBend.matrix[0][1] + sBend.matrix[0][2]) * grey) * partS;
            out[0][1] = (sBend.matrix[1][0] * alpha + (sBend.matrix[1][1] + sBend.matrix[1][2]) * grey) * partT;
        }
    }
}

// ---- Vertices ----

inline void scrolled(f32 s, f32 t, f32& outS, f32& outT) {
    if (!sScrolls) {
        outS = s, outT = t;
        return;
    }
    outS = sScroll[0][0] * s + sScroll[0][1] * t + sScroll[0][2];
    outT = sScroll[1][0] * s + sScroll[1][1] * t + sScroll[1][2];
}
inline void put(render::MovingVertex& v, const JPAPen::Place& place, const render::Movement& way, f32 s, f32 t, f32, f32) {
    v.x = place.x, v.y = place.y, v.z = place.z;
    v.way = way;
    v.s = s, v.t = t;
    std::memcpy(v.color, &sPrm, sizeof(v.color));
}
inline void put(render::MovingVertex2& v, const JPAPen::Place& place, const render::Movement& way, f32 s, f32 t, f32 s1, f32 t1) {
    v.x = place.x, v.y = place.y, v.z = place.z;
    v.way = way;
    v.s = s, v.t = t;
    v.s1 = s1, v.t1 = t1;
    std::memcpy(v.color, &sPrm, sizeof(v.color));
}

template <class V> void putQuad(const JPAPen::Quad& q) {
    V* v = JPAPen::quads<V>(1);
    JPAPen::sTally.quads++;
    for (u32 i = 0; i < 4; i++) {
        f32 s = 0.0f, t = 0.0f;   // Seen through the particle: nothing moves what is behind it
        if (!sProjected) scrolled(q.coord[i][0], q.coord[i][1], s, t);
        put(v[i], q.place[i], q.way[i], s, t, q.coord[i][0], q.coord[i][1]);
    }
}

template <class V> void putBent(const JPAPen::Quad& q) {
    findGrid(q.coord);
    const u32 columns = sGrid.columns, rows = sGrid.rows;
    const f32 (*offset)[2] = sGrid.offset;
    const auto* point = sGrid.points;
    findPattern();
    // Each point belongs to up to four cells: it is worked out, written and turned by the GPU once.
    V* out = JPAPen::shared<V>((columns + 1) * (rows + 1), sGrid.pattern, columns * rows * 6);
    JPAPen::sTally.quads++, JPAPen::sTally.cells += columns * rows;
    const bool still = !(q.way[0].x | q.way[0].y | q.way[0].z | q.way[1].x | q.way[1].y | q.way[1].z |
                         q.way[2].x | q.way[2].y | q.way[2].z | q.way[3].x | q.way[3].y | q.way[3].z);
    for (u32 n = (columns + 1) * (rows + 1); n != 0; n--, offset++, point++, out++) {
        const auto& part = point->weight;
        f32 x = 0.0f, y = 0.0f, z = 0.0f, wayX = 0.0f, wayY = 0.0f, wayZ = 0.0f;
        for (u32 i = 0; i < 4; i++) {
            x += part[i] * q.place[i].x, y += part[i] * q.place[i].y, z += part[i] * q.place[i].z;
        }
        if (!still) for (u32 i = 0; i < 4; i++) {
            wayX += part[i] * q.way[i].x, wayY += part[i] * q.way[i].y, wayZ += part[i] * q.way[i].z;
        }
        f32 s = 0.0f, t = 0.0f;
        if (!sProjected) scrolled(point->s, point->t, s, t);
        put(*out, JPAPen::Place(x, y, z), {s16(wayX), s16(wayY), s16(wayZ), 0},
            s + offset[0][0], t + offset[0][1], point->s, point->t);
    }
}

} // namespace

// ---- What an emitter and its lists set ----

void JPAPen::begin(JPABaseShape* shape) {
    sPixel = shape->getPixelState();
    sWay = shape->getColorWay();
    if (sWay >= Way_Count) sWay = 0;
    sPlainAlpha = shape->isPlainAlpha();
    sSecond = NULL;
    sOwnLook = NULL;
    sBend.image = NULL;
    sBend.scaleT = 1.0f, sBend.moveT = 0.0f;
    changed();
}

void JPAPen::beginList(JPABaseShape* shape, bool depthOnly, u8 globalAlpha, bool projected) {
    sList++;
    sDepthOnly = depthOnly;
    if (projected != sProjected) sGrid.columns = 0;
    sProjected = projected;
    sScrolls = false;
    sNothing = false;
    if (depthOnly) {
        sPixel.alphaTest = native::alphaWord(native::Compare::GreaterEqual, globalAlpha);
        if (globalAlpha == 0) sPixel.alphaTest = native::alphaWord(native::Compare::Always, 0);
        sPixel.depth = native::depthWord(NearerOrSame, native::kWriteDepth);
    } else {
        sPixel.alphaTest = shape->getPixelState().alphaTest;
        sPixel.depth = shape->getPixelState().depth;
    }
    pixelChanged();
}

u32 JPAPen::list() { return sList; }
void JPAPen::atEnd(void (*last)()) { sAtEnd = last; }

void JPAPen::endList() {
    if (sAtEnd != NULL) {
        void (*const last)() = sAtEnd;
        sAtEnd = NULL;
        last();
    }
    if (sMask != NULL) {
        sMask->clear();
        sMask = NULL;
        changed();
    }
}

void JPAPen::setBend(const ResTIMG* image, const Mtx23 matrix, s8 exponent) {
    sBend.image = image;
    setBendMatrix(matrix, exponent);
}

void JPAPen::setBendMatrix(const Mtx23 matrix, s8 exponent) {
    const f32 scale = std::ldexp(1.0f, exponent);
    for (u32 r = 0; r < 2; r++)
        for (u32 c = 0; c < 3; c++) sBend.matrix[r][c] = matrix[r][c] * scale;
    sGrid.columns = 0;
}

void JPAPen::setBendPlace(f32 scaleT, f32 moveT) {
    sBend.scaleT = scaleT, sBend.moveT = moveT;
    sGrid.columns = 0;
}

void JPAPen::setScroll(const Mtx23 matrix) {
    sScrolls = matrix != NULL;
    if (sScrolls) std::memcpy(sScroll, matrix, sizeof(sScroll));
}

// ---- What everybody may set ----

const GXColor& JPAPen::getPrm() { return sPrm; }

void JPAPen::setPrm(const GXColor& color) { sPrm = color; }

// Some callbacks set another env for each particle right after the particle's own: surface() looks at what is left.
void JPAPen::setEnv(const GXColor& color) { sEnv = color; }

void JPAPen::setImage(const ResTIMG* image) {
    if (sImage == image) return;
    if (sImage == NULL || image == NULL || sImage->width != image->width || sImage->height != image->height) sGrid.columns = 0;
    sImage = image;
    changed();
}

void JPAPen::setSecondImage(const ResTIMG* image) {
    sSecond = image;
    changed();
}

void JPAPen::setPlainAlpha() {
    sPlainAlpha = true;
    changed();
}

void JPAPen::setBlend(native::Factor source, native::Factor destination) {
    sPixel.blend = native::blendWord(source, destination);
    pixelChanged();
}

void JPAPen::setLook(const native::Look* look) {
    sOwnLook = look;
    changed();
}

void JPAPen::setNoDepth() {
    sPixel.depth &= native::kWriteColor | native::kWriteAlpha;
    pixelChanged();
}

void JPAPen::setNothing() { sNothing = true; }

void JPAPen::setMask(Mask* mask) {
    sMask = mask;
    mask->set();
    changed();
}

const render::Surface* JPAPen::surface() {
    if (sKept != NULL && sStep == render::step() &&
        (!sKeptHasEnv || std::memcmp(&sKeptEnv, &sEnv, sizeof(sEnv)) == 0)) return sKept;
    const native::Look* look = sOwnLook;
    const u8 way = sDepthOnly ? u8(Way_Prm) : sWay;   // Of the colour nothing remains there
    if (look == NULL) look = &kLooks[way * Look_Kinds + (sPlainAlpha ? Look_PlainAlpha : 0) + (sSecond ? Look_Second : 0) + (sProjected ? Look_Behind : 0)];
    render::Surface s = render::hand::surface(*look, sPixel);
    if (sMask != NULL) s.marks = render::Marks::Where;
    if (look->unit[0] != native::U_None) s.image[0] = sImage;
    if (look->unit[1] != native::U_None) s.image[1] = sSecond;
    sKeptHasEnv = sOwnLook != NULL || way == Way_ImageFromEnvToPrm || way == Way_ImageOnEnv;
    sKeptEnv = sEnv;
    if (sKeptHasEnv) {
        s.colors.color[1][0] = sEnv.r;
        s.colors.color[1][1] = sEnv.g;
        s.colors.color[1][2] = sEnv.b;
        s.colors.color[1][3] = sEnv.a;
    }
    sKept = render::keepSurface(s);
    sStep = render::step();
    return sKept;
}

// ---- Drawing ----

JPAPen::Tally JPAPen::sTally;

bool JPAPen::draws() {
    if (sPrm.a == 0 && sEmptyIsNothing) return false;
    if (sNothing || sImage == NULL) return false;
    // Without a copy of the picture there is nothing to see through.
    return !sProjected || (sImage->flags & native::ImageFrame) != 0;
}

void JPAPen::drawQuad(const Quad& q) {
    if (!draws()) return;
    if (sBend.image != NULL) {
        if (sSecond != NULL) putBent<render::MovingVertex2>(q);
        else putBent<render::MovingVertex>(q);
    } else if (sSecond != NULL) putQuad<render::MovingVertex2>(q);
    else putQuad<render::MovingVertex>(q);
}

// ---- A surface of rows ----

namespace {
// The last sheets, as they were handed to the renderer, and all that their vertices were made with.
struct Made {
    const void* whose;            // NULL: not all of it is here
    unsigned step;
    const render::Pose* pose;
    struct With {
        GXColor prm;
        const ResTIMG* image;
        Bend bend;
        f32 scroll[2][3];
        bool second, projected;
    } with;
    struct Part { const void* vertices; const u16* indices; u32 count; } part[16];
    u32 parts;
};
Made sMade[2];
void findWith(Made::With& with) {
    std::memset(&with, 0, sizeof(with));
    with.prm = sPrm;
    with.image = sImage;
    if (sBend.image != NULL) std::memcpy(&with.bend, &sBend, sizeof(sBend));
    if (sScrolls) std::memcpy(with.scroll, sScroll, sizeof(sScroll));
    else with.scroll[0][0] = with.scroll[1][1] = 1.0f;
    with.second = sSecond != NULL;
    with.projected = sProjected;
}
inline void batchOf(const render::Surface* surface, const Made::Part& part) {
    const bool two = sSecond != NULL;
    render::batch(surface, render::world(), two ? render::MovingVertex2::kFlags : render::MovingVertex::kFlags,
        two ? sizeof(render::MovingVertex2) : sizeof(render::MovingVertex), part.vertices, part.indices, part.count);
}
} // namespace

bool JPAPen::Sheet::again(const void* whose, u32 number) {
    const Made& made = sMade[number];
    if (made.whose != whose || made.step != render::step() || made.pose != render::world() || !draws()) return false;
    Made::With with;
    findWith(with);
    if (std::memcmp(&with, &made.with, sizeof(with)) != 0) return false;
    const render::Surface* const look = surface();
    for (u32 i = 0; i < made.parts; i++) batchOf(look, made.part[i]);
    return true;
}

JPAPen::Sheet::Sheet(u32 points, u32 rows, f32 step, const void* whose, u32 number) : mPoints(points), mNumber(number), mRows(0),
    mAlong(1), mPart(1), mDraws(draws()), mBends(false), mSurface(NULL), mVertices(NULL), mIndices(NULL), mLines(0), mIndexCount(0),
    mLast(-1) {
    JUT_ASSERT(400, (points == 2 || points == 3) && number < 2);
    Made& made = sMade[number];
    made.whose = NULL;
    if (!mDraws || rows < 2) return;
    made.whose = whose;
    made.step = render::step();
    made.pose = render::world();
    made.parts = 0;
    findWith(made.with);
    if (sBend.image != NULL) {
        // As fine as findGrid() makes a quad of it.
        const f32 fineness = sProjected ? 8.0f : 4.0f;
        const f32 from[2] = {0.0f, 0.0f}, along[2] = {0.0f, step}, across[2] = {1.0f / (points - 1), 0.0f};
        mAlong = cells(from, along, fineness);
        mPart = cells(from, across, fineness);
        mBends = texels::readable(*sBend.image);
        if (!mBends) JUT_WARN(150, "%s", "JPAPen: a bending image that cannot be read");
    }
    mCells = (points - 1) * mPart;
    const u32 most = (rows - 1) * (mAlong + 1);
    mRoom = most < Most_Lines ? most : u32(Most_Lines);
    const f32 whole = 1.0f / mCells;
    mPartV = 1.0f / mPart;
    for (u32 a = 0; a <= mCells; a++) {
        mS[a] = points == 3 ? a * whole : 1.0f - a * whole;
        mScrolled[a][0] = sProjected ? 0.0f : sScrolls ? sScroll[0][0] * mS[a] : mS[a];
        mScrolled[a][1] = sProjected || !sScrolls ? 0.0f : sScroll[1][0] * mS[a];
        if (mBends) mAcross[a] = texels::across(*sBend.image, mS[a]);
    }
}

void JPAPen::Sheet::flush() {
    if (mIndexCount != 0) {
        const Made::Part part = {mVertices, mIndices, mIndexCount};
        batchOf(mSurface, part);
        Made& made = sMade[mNumber];
        if (made.parts < sizeof(made.part) / sizeof(made.part[0])) made.part[made.parts++] = part;
        else made.whose = NULL;
    }
    mVertices = NULL;
    mLines = mIndexCount = 0;
    mLast = -1;
}

namespace {
inline f32 apart(const JPAPen::Place& a, const JPAPen::Place& b) { return std::fabs(a.x - b.x) + std::fabs(a.y - b.y) + std::fabs(a.z - b.z); }
}

void JPAPen::Sheet::measure(Row& row) const {
    f32 reach = apart(row.place[0], row.place[1]) + 0.5f * apart(row.moved[0], row.moved[1]);
    if (mPoints == 3) reach = std::max(reach, apart(row.place[2], row.place[1]) + 0.5f * apart(row.moved[2], row.moved[1]));
    row.reach = reach;
}

bool JPAPen::Sheet::isUnseen(const Row& a, const Row& b) const {
    // A ball around a point that holds all of both rows now and halfway.
    const Place& m = b.place[1];
    const Place& by = b.moved[1];
    const f32 most = std::max(b.reach, apart(a.place[1], m) + 0.5f * apart(a.moved[1], by) + a.reach);
    const f32 at[3] = {m.x, m.y, m.z}, way[3] = {by.x, by.y, by.z};
    return render::unseen(at, way, most, true);
}

template <class V> void JPAPen::Sheet::write(const Row& last, const Row& now, f32 u, V* out) const {
    const f32 t = u == 1.0f ? now.t : last.t + (now.t - last.t) * u;
    texels::Texel bend[Most_Across];
    f32 bendS[2] = {}, bendT[2] = {};        // For the alpha and the grey of a texel
    const bool bends = mBends;
    if (bends) {
        texels::at(*sBend.image, mAcross, mCells + 1, t * sBend.scaleT + sBend.moveT, bend);
        const f32 partS = 1.0f / sImage->width, partT = 1.0f / sImage->height;
        bendS[0] = sBend.matrix[0][0] * partS, bendS[1] = (sBend.matrix[0][1] + sBend.matrix[0][2]) * partS;
        bendT[0] = sBend.matrix[1][0] * partT, bendT[1] = (sBend.matrix[1][1] + sBend.matrix[1][2]) * partT;
    }
    const f32 lineS = sProjected || !sScrolls ? 0.0f : sScroll[0][1] * t + sScroll[0][2];
    const f32 lineT = sProjected ? 0.0f : sScrolls ? sScroll[1][1] * t + sScroll[1][2] : t;
    port::SheetLine line;
    line.set(last.place, last.way, now.place, now.way, mPoints, u);
    line.walk(mPoints, mPart, mPartV, [&](u32 a, f32 x, f32 y, f32 z, render::Movement way) __attribute__((always_inline)) {
        f32 outS = lineS + mScrolled[a][0], outT = lineT + mScrolled[a][1];
        if (bends) {
            const f32 alpha = bend[a].alpha - 128.0f, grey = bend[a].grey - 128.0f;
            outS += bendS[0] * alpha + bendS[1] * grey;
            outT += bendT[0] * alpha + bendT[1] * grey;
        }
        put(out[a], Place(x, y, z), way, outS, outT, mS[a], t);
    });
}

s32 JPAPen::Sheet::putLine(const Row& last, const Row& now, f32 u) {
    const u32 at = mLines++ * (mCells + 1);
    if (sSecond != NULL) write(last, now, u, reinterpret_cast<render::MovingVertex2*>(mVertices) + at);
    else write(last, now, u, reinterpret_cast<render::MovingVertex*>(mVertices) + at);
    return s32(at);
}

void JPAPen::Sheet::add(const Place* place, const Place* moved, f32 t) {
    if (!mDraws) return;
    Row& now = mRow[mRows & 1];
    const Row& last = mRow[(mRows & 1) ^ 1];
    for (u32 i = 0; i < mPoints; i++) {
        now.place[i].set(place[i]);
        now.moved[i].set(moved[i]);
        now.way[i] = render::movement(moved[i].x, moved[i].y, moved[i].z);
    }
    now.t = t;
    measure(now);
    if (mRows++ == 0) return;
    if (isUnseen(last, now)) {
        sTally.unseen++;
        mLast = -1;
        return;
    }

    if (mVertices != NULL && mLines + mAlong + 1 > mRoom) flush();
    if (mVertices == NULL) {
        const u32 stride = sSecond != NULL ? sizeof(render::MovingVertex2) : sizeof(render::MovingVertex);
        mSurface = surface();
        mVertices = static_cast<u8*>(render::vertexBytes(mRoom * (mCells + 1) * stride));
        mIndices = static_cast<u16*>(render::vertexBytes(mRoom * mCells * 6 * sizeof(u16)));
        if (mVertices == NULL || mIndices == NULL) {
            mDraws = false;                  // The step is full, and has counted it
            sMade[mNumber].whose = NULL;
            mIndexCount = 0;
            return;
        }
    }
    u32 line[9];                             // First vertex of each line from the last row to this one
    line[0] = mLast >= 0 ? u32(mLast) : u32(putLine(last, last, 1.0f));
    for (u32 c = 1; c <= mAlong; c++) line[c] = u32(putLine(last, now, c == mAlong ? 1.0f : f32(c) / mAlong));
    mLast = s32(line[mAlong]);

    // Cell after cell as the quads had them, each cut 0 1 2, 0 2 3.
    u16* out = mIndices + mIndexCount;
    for (u32 a = 0; a < mCells; a++) {
        for (u32 c = 0; c < mAlong; c++, out += 6) {
            out[0] = out[3] = u16(line[c] + a);
            out[1] = u16(line[c + 1] + a);
            out[2] = out[4] = u16(line[c + 1] + a + 1);
            out[5] = u16(line[c] + a + 1);
        }
    }
    mIndexCount += mCells * mAlong * 6;
    sTally.quads += mPoints - 1, sTally.cells += mCells * mAlong;
}
