//
// Translation Unit: m_Do_graphic.cpp
//
// The painter: once in every step of the game it hands the renderer everything that is to be seen, in its order.
//

#include "m_Do/machine.h" // IWYU pragma: keep
#include "pc/pc_aspect.h"
#include "m_Do/m_Do_graphic.h"
#include "SSystem/SComponent/c_lib.h"
#include "d/actor/d_a_sea.h"
#include "d/d_com_inf_game.h"
#include "d/d_drawlist.h"
#include "d/d_meter.h"
#include "d/d_s_play.h"
#include "f_ap/f_ap_game.h"
#include "f_op/f_op_camera.h"
#include "m_Do/m_Do_machine.h"
#include "m_Do/m_Do_main.h"
#include "m_Do/m_Do_mtx.h"
#include "m_Do/m_Do_printf.h"
#include "JSystem/J2DGraph/J2DOrthoGraph.h"
#include "JSystem/J2DGraph/J2DPrint.h"
#include "JSystem/JFramework/JFWDisplay.h"
#include "JSystem/JFramework/JFWSystem.h"
#include "JSystem/JKernel/JKRHeap.h"
#include "JSystem/JKernel/JKRSolidHeap.h"
#include "JSystem/JParticle/JPAEmitterManager.h"
#include "JSystem/JUtility/JUTAssert.h"
#include "JSystem/JUtility/JUTConsole.h"
#include "JSystem/JUtility/JUTDbPrint.h"
#include "JSystem/JUtility/JUTGamePad.h"
#include "JSystem/JUtility/JUTProcBar.h"
#include "JSystem/JUtility/JUTTexture.h"
#include "dolphin/vi.h"
#include "port/frame.hpp"
#include "port/hd.hpp"
#include "port/lcd_effect.hpp"
#include "port/cutscene.hpp"
#include "port/start_key.hpp"
#include "JSystem/J2DGraph/J2DPen.h"
#include "JSystem/JUtility/JUTFont.h"
#include "port/photo.hpp"
#include "port/picture.hpp"
#include "render/hand.hpp"
#include "pc/pc_harness.h"
#include "pc/pc_gpu_opts.h"

#include <algorithm>
#include <cmath>
#include <new>

using namespace render::hand;

JUTFader * mDoGph_gInf_c::mFader;
ResTIMG * mDoGph_gInf_c::mFrameBufferTimg;
Mtx mDoGph_gInf_c::mBlureMtx;
bool mDoGph_gInf_c::mBlureFlag;
u8 mDoGph_gInf_c::mBlureRate;
u8 mDoGph_gInf_c::mFade;
f32 mDoGph_gInf_c::mFadeRate;
f32 mDoGph_gInf_c::mFadeSpeed;
bool mDoGph_gInf_c::mAutoForcus;
u8 mDoGph_gInf_c::mMonotone;
s16 mDoGph_gInf_c::mMonotoneRate;
s16 mDoGph_gInf_c::mMonotoneRateSpeed;

mDoGph_gInf_c g_mDoGph_graphicInfo;

GXColor mDoGph_gInf_c::mBackColor = {};
GXColor mDoGph_gInf_c::mFadeColor = {};

// ---- What covers the whole view ----

// x and y from 0 to 1 over the viewport, from its upper left corner; z is minus the place in the depth buffer.
static constexpr f32 l_whole[4][4] = {{2, 0, 0, -1}, {0, -2, 0, 1}, {0, 0, 1, 0}, {0, 0, 0, 1}};

// The camera of the scene has to be given again afterwards (setSceneCamera).
static void drawWhole(const render::Surface& surface, f32 depth = 0.5f) {
    static const f32 l_corner[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    render::flat(l_whole);
    render::Vertex* vtx = render::quads(render::keepSurface(surface), render::world());
    for (int i = 0; i < 4; i++) {
        const f32* c = l_corner[i];
        vtx[i] = {c[0], c[1], -depth, c[0], c[1], {0xFF, 0xFF, 0xFF, 0xFF}};
    }
}

static f32 l_sceneLeft, l_sceneTop, l_sceneWidth, l_sceneHeight; // What of the picture the scene is drawn to
void mDoGph_sceneScissor() { picture::scissor(l_sceneLeft, l_sceneTop, l_sceneWidth, l_sceneHeight); }

static void setSceneCamera(view_class* view) {
    render::camera(render::Slot::Scene, (const render::Matrix&)view->mViewMtx, view->mProjMtx);
}

static void setColor(render::Surface* o_surface, int reg, const GXColor& color) {
    s16* c = o_surface->colors.color[reg];
    c[0] = color.r;
    c[1] = color.g;
    c[2] = color.b;
    c[3] = color.a;
}

static constexpr native::PixelState alphaOnly(native::PixelState p) {
    p.depth = (p.depth & ~native::kWriteColor) | native::kWriteAlpha;
    if (p.blend == native::kCover) p.blend = native::kNoBlend;
    return p;
}

static constexpr native::Look l_plain = look({{keep(Fixed), keep(Fixed), C0}});

/* 80007BBC-80007DDC       .text create__13mDoGph_gInf_cFv */
void mDoGph_gInf_c::create() {
    JFWDisplay::createManager();
    JUTFader* faderPtr = new JUTFader(
        0, 0,
        mDoMch_render_c::getFbWidth(), mDoMch_render_c::getEfbHeight(),
        JUtility::TColor(0, 0, 0, 0)
    );
    JUT_ASSERT(416, faderPtr != NULL);
    setFader(faderPtr);
    JUTProcBar::getManager()->setVisibleHeapBar(false);
    JUTProcBar::getManager()->setVisible(false);
    JUTDbPrint::getManager()->setVisible(false);

    mFrameBufferTimg = (ResTIMG*)picture::copied(render::Copy::Soft);

    J2DPrint::setBuffer(0x400);
    mBlureFlag = 0;
    mFade = 0;
    mBackColor = g_clearColor;
    mFadeColor = g_clearColor;
    VISetBlack(TRUE);
}

/* 80007F1C-80007F6C       .text fadeOut__13mDoGph_gInf_cFfR8_GXColor */
void mDoGph_gInf_c::fadeOut(f32 speed, GXColor& color) {
    mFade = true;
    mFadeSpeed = speed;
    mFadeColor = color;
    mFadeRate = speed >= 0.0f ? 0.0f : 1.0f;
}

/* 80007F6C-80007F94       .text onBlure__13mDoGph_gInf_cFv */
void mDoGph_gInf_c::onBlure() {
    onBlure(cMtx_getIdentity());
}

/* 80007F94-80007FC4       .text onBlure__13mDoGph_gInf_cFPA4_Cf */
void mDoGph_gInf_c::onBlure(const Mtx mtx) {
    mBlureFlag = true;
    cMtx_copy(mtx, mBlureMtx);
}

/* 80007FC4-80007FE8       .text fadeOut__13mDoGph_gInf_cFf */
void mDoGph_gInf_c::fadeOut(f32 speed) {
    fadeOut(speed, g_clearColor);
}

/* 80007FE8-800082D8       .text calcFade__13mDoGph_gInf_cFv */
void mDoGph_gInf_c::calcFade() {
    if (mFade) {
        mFadeRate += mFadeSpeed;
        if (mFadeRate < 0.0f) {
            mFadeRate = 0.0f;
            mFade = false;
        } else if (mFadeRate > 1.0f) {
            mFadeRate = 1.0f;
        }

        mFadeColor.a = mFadeRate * 255.0f;
    } else {
        if (dComIfG_getBrightness() != 0xFF) {
            mFadeColor.r = 0;
            mFadeColor.g = 0;
            mFadeColor.b = 0;
            mFadeColor.a = 0xFF - dComIfG_getBrightness();
        } else {
            mFadeColor.a = 0;
        }
    }

    if (mFadeColor.a != 0) {
        lcd_effect::fade(mFadeColor.r, mFadeColor.g, mFadeColor.b, mFadeColor.a);
        static constexpr render::Surface l_fade = surface(l_plain, pixels(Over, NoDepth));
        render::Surface fade = l_fade;
        setColor(&fade, 0, mFadeColor);
        drawWhole(fade);
    }
}

/* 800082D8-80008314       .text onMonotone__13mDoGph_gInf_cFv */
void mDoGph_gInf_c::onMonotone() {
    mMonotone = true;
}

/* 80008314-80008354       .text offMonotone__13mDoGph_gInf_cFv */
void mDoGph_gInf_c::offMonotone() {
    mMonotone = false;
}

/* 80008354-800083B8       .text calcMonotone__13mDoGph_gInf_cFv */
void mDoGph_gInf_c::calcMonotone() {
    if (cLib_chaseS(&mMonotoneRate, mMonotoneRateSpeed < 0 ? 400 : -600, abs(mMonotoneRateSpeed)) != 0 && mMonotoneRateSpeed > 0)
        offMonotone();
}

/* 800083B8-800083BC       .text mDoGph_BlankingON__Fv */
void mDoGph_BlankingON() {
}

/* 800083BC-800083C0       .text mDoGph_BlankingOFF__Fv */
void mDoGph_BlankingOFF() {
}

/* 800083C0-800083EC       .text dScnPly_BeforeOfPaint__Fv */
void dScnPly_BeforeOfPaint() {
    dComIfGd_reset();
}

/* 800083EC-80008410       .text mDoGph_BeforeOfDraw__Fv */
bool mDoGph_BeforeOfDraw() {
    dScnPly_BeforeOfPaint();
    return true;
}

/* 80008410-80008600       .text mDoGph_AfterOfDraw__Fv */
bool mDoGph_AfterOfDraw() {
    if (fapGmHIO_isMenu()) {
        JUTProcBar::getManager()->setVisible(false);
        JUTProcBar::getManager()->setVisibleHeapBar(false);
        JUTDbPrint::getManager()->setVisible(true);
    } else {
        BOOL consoleVisible = JFWSystem::getSystemConsole()->isVisible();
        BOOL pad3Connected = JUTGamePad::getPortStatus(JUTGamePad::EPort3).err == 0;
        BOOL procVisible = pad3Connected && fapGmHIO_getMeter() && !consoleVisible;
        BOOL printVisible = pad3Connected && fapGmHIO_isPrint();
        if (mDoMain::developmentMode == 0) {
            procVisible = FALSE;
            printVisible = FALSE;
        }
        JUTProcBar::getManager()->setVisible(procVisible);
        JUTProcBar::getManager()->setVisibleHeapBar(procVisible);
        JUTDbPrint::getManager()->setVisible(printVisible);
    }

    dComIfGd_peekZdata();
    mDoGph_gInf_c::endFrame();
    return true;
}

// ---- Rooms in the dark ----

// The picture's alpha counts the light there: it starts with the room's own, the lamps add theirs, and the picture is
// multiplied by it. The original then doubles the alpha in a pass over the whole screen; here everything that goes into
// it is doubled already.

/* 80008600-80008880       .text clearAlphaBuffer__FP10view_classUc */
static void clearAlphaBuffer(view_class* view, u8 alpha) {
    static constexpr render::Surface l_clear = surface(l_plain, alphaOnly(pixels(Opaque, NoDepth)));
    render::Surface clear = l_clear;
    clear.colors.color[0][3] = cLib_maxLimit<int>(alpha * 2, 0xFF);
    drawWhole(clear);
    setSceneCamera(view);
}

/* 80008B0C-80008F34       .text drawSpot__FP10view_class */
static void drawSpot(view_class* view) {
    static constexpr Blend l_byAlpha = {native::Factor::Zero, native::Factor::DestinationAlpha};
    static constexpr render::Surface l_dark = surface(l_plain, pixels(l_byAlpha, NoDepth));
    drawWhole(l_dark);
    setSceneCamera(view);
}

// ---- Far things out of focus, the grey world ----

// A pixel's depth as the original counts it has three bytes, 0xFFFFFF far away. Only what is further than 0xFF0000 can
// be out of focus; there the middle byte says by how much:
//
//     alpha = 4 (middle byte + shift)        everywhere nearer: 4 shift
//
// The 3DS's buffer counts the other way round. So a view at the depth 1/256 that is drawn only where it hides the scene
// covers the far part, and one that is drawn only where the scene hides it the near part.
static constexpr f32 l_farPart = 1.0f / 256.0f;

static constexpr Arg l_depth = Image0, l_scene = Image1;
static constexpr Half l_beyond = fourfold(subtract(inverse(blueOf(l_depth)), Fixed));   // Shift below 0
static constexpr Half l_closer = fourfold(add(inverse(blueOf(l_depth)), Fixed));        // above it

static constexpr native::Look l_focusLook = look({{keep(l_scene), l_beyond, C0}});

// Grey as the GameCube's copy to an image of brightness makes it: 16 for black, 235 for white.
static constexpr native::Look greyLook(Half alpha) {
    return look({{timesAdd(redOf(l_scene), Fixed, alphaOf(Fixed)), keep(Fixed), K0},
                 {timesAdd(greenOf(l_scene), Fixed, Before), alpha, colorAlpha(K1, C0)},
                 {timesAdd(blueOf(l_scene), Fixed, Before), keep(Before), K2}});
}
static constexpr native::Look l_greyBeyond = greyLook(l_beyond), l_greyCloser = greyLook(l_closer), l_greyNear = greyLook(keep(Fixed));
// The Wii U's old kingdom is not grey but the brown of an old photograph.
static constexpr native::Look sepiaLook(Half alpha) {
    return look({{timesAdd(redOf(l_scene), Fixed, alphaOf(Fixed)), keep(Fixed), K0},
                 {timesAdd(greenOf(l_scene), Fixed, Before), alpha, colorAlpha(K1, C0)},
                 {timesAdd(blueOf(l_scene), Fixed, Before), keep(Before), K2},
                 {times(Before, Fixed), keep(Before), K3}});
}
static constexpr native::Look l_sepiaBeyond = sepiaLook(l_beyond), l_sepiaCloser = sepiaLook(l_closer), l_sepiaNear = sepiaLook(keep(Fixed));

static void drawFar(const native::Look& look, native::Compare compare, render::Copy scene, int alpha) {
    render::Surface s = surface(look, pixels(Over, {compare, false}));
    s.image[0] = picture::copied(render::Copy::Depth);
    s.image[1] = picture::copied(scene);
    s.colors.color[0][3] = cLib_maxLimit(alpha, 0xFF);
    static const u8 l_grey[4][4] = {{66, 66, 66, 16}, {129, 129, 129, 0}, {25, 25, 25, 0}, {244, 255, 170, 0}}; // The last: of the sepia
    memcpy(s.colors.konst, l_grey, sizeof(l_grey));
    drawWhole(s, l_farPart);
}

/* 80008F34-8000990C       .text drawDepth__FP10view_classP15view_port_classi */
static void drawDepth(view_class* view, view_port_class* viewport, int depth) {
    if (mDoGph_gInf_c::isAutoForcus()) {
        cXyz center;
        cMtx_multVec(view->mViewMtx, &view->mLookat.mCenter, &center);
        f32 z = 1.0f - (view->mProjMtx[2][2] * center.z + view->mProjMtx[2][3]) / center.z;

        int temp = z * 0xFFFFFF;
        depth = (0xFF0000 - temp) >> 8;
        depth = cLib_minMaxLimit(depth, -0x400, 0);
    }

    s16 shift;
    if (mDoGph_gInf_c::isMonotone()) {
        mDoGph_gInf_c::calcMonotone();
        shift = mDoGph_gInf_c::getMonotoneRate();
    } else {
        dStage_FileList_dt_c * fili_p = NULL;
        int roomNo = dComIfGp_roomControl_getStayNo();
        if (roomNo >= 0)
            fili_p = dComIfGp_roomControl_getStatusRoomDt(roomNo)->getFileListInfo();

        int photoDepth = fili_p == NULL ? (int)g_envHIO.mOther.field_0x40 : (int)dStage_FileList_dt_PhotoDepth(fili_p);
        if (!mDoGph_gInf_c::isAutoForcus()) {
            shift = depth - photoDepth;
        } else {
            shift = cLib_maxLimit<int>(-photoDepth, depth);
        }
    }

    const bool grey = mDoGph_gInf_c::isMonotone(), sepia = grey && hd::on();
    const auto copy = [viewport](render::Copy what, bool keep = false) {
        picture::copy(what, viewport->mXOrig, viewport->mYOrig, viewport->mWidth, viewport->mHeight, keep);
    };
    // The trail of the blur needs what this picture shows for the next one.
    const bool trail = mDoGph_gInf_c::isBlure();

    if (!grey) copy(render::Copy::Soft, trail);
    if (grey && shift >= 64) {
        // Both sides of the depth threshold are opaque here: even the
        // smallest far alpha is 4 * shift. Use the same colour calculation
        // and RGB-only writes, without a depth copy or a second screen pass.
        copy(render::Copy::Sharp);
        drawFar(sepia ? l_sepiaNear : l_greyNear, native::Compare::Always, render::Copy::Sharp, 255);
    } else if (shift > -0xFF && (grey || pc_dof_enabled())) {
        copy(render::Copy::Depth);
        if (!grey) {
            // A room's own shift is never above 0.
            drawFar(l_focusLook, Nearer, render::Copy::Soft, -shift);
        } else {
            copy(render::Copy::Sharp);
            drawFar(sepia ? shift > 0 ? l_sepiaCloser : l_sepiaBeyond : shift > 0 ? l_greyCloser : l_greyBeyond, Nearer, render::Copy::Sharp, abs(shift));
            if (shift > 0) drawFar(sepia ? l_sepiaNear : l_greyNear, FartherOrSame, render::Copy::Sharp, shift * 4);
        }
    }
    if (grey) copy(render::Copy::Soft, trail);

    // The black above and below the picture of a scene that is told.
    const scissor_class& scissor = viewport->mScissor;
    const s16 top = (s16)scissor.mYOrig;
    if (top != 0) {
        static constexpr f32 l_screen[4][4] = {{2.0f / 640, 0, 0, -1}, {0, -2.0f / 480, 0, 1}, {0, 0, 0, -0.5f}, {0, 0, 0, 1}};
        static constexpr render::Surface l_black = surface(l_plain, pixels(Opaque, NoDepth));
        const s16 bottom = top + scissor.mHeight;
        picture::viewport(0.0f, 0.0f, 640.0f, 480.0f);
        picture::scissor(0.0f, 0.0f, 640.0f, 480.0f);
        render::flat(l_screen);
        render::PlainVertex* vtx = render::quads<render::PlainVertex>(render::keepSurface(l_black), render::world(), 2);
        const f32 bar[2][2] = {{0.0f, (f32)top}, {(f32)bottom, 480.0f}};
        for (int i = 0; i < 2; i++) {
            const f32 corner[4][2] = {{0.0f, bar[i][0]}, {640.0f, bar[i][0]}, {640.0f, bar[i][1]}, {0.0f, bar[i][1]}};
            for (int c = 0; c < 4; c++) *vtx++ = {corner[c][0], corner[c][1], 0.0f, {0, 0, 0, 0xFF}};
        }
        picture::viewport(viewport->mXOrig, viewport->mYOrig, viewport->mWidth, viewport->mHeight);
    }

    picture::scissor(scissor.mXOrig, scissor.mYOrig, scissor.mWidth, scissor.mHeight);
    setSceneCamera(view);
}

// ---- The trail behind fast movement ----

// What of the last picture shines through. The original shows a picture a step; of the two shown here each keeps the
// root of the share and goes half the way, so that the trail is as long as it was.

/* 80009914-80009BBC       .text motionBlure__FP10view_class */
static void motionBlure(view_class* view) {
    static unsigned l_lastStep;          // The step that kept its picture (drawDepth) before this one
    if (!mDoGph_gInf_c::isBlure())
        return;

    const bool kept = l_lastStep + 1 == render::step();
    l_lastStep = render::step();
    if (!kept)
        return;

    static constexpr native::Look l_look = look({{keep(Image0), keep(Fixed), C0}});
    static constexpr render::Surface l_trail = surface(l_look, pixels(Over, NoDepth));
    const bool halves = frame::length() == 2;
    const f32 rate = mDoGph_gInf_c::getBlureRate() / 255.0f;
    render::Surface trail = l_trail;
    trail.image[0] = mDoGph_gInf_c::getFrameBufferTimg();
    trail.colors.color[0][3] = (halves ? std::sqrt(rate) : rate) * 255.0f + 0.5f;

    f32 way[2][3];
    MtxP mtx = mDoGph_gInf_c::getBlureMtx();
    for (int r = 0; r < 2; r++) {
        way[r][0] = mtx[r][0];
        way[r][1] = mtx[r][1];
        way[r][2] = mtx[r][2] + mtx[r][3];
        if (halves) {
            for (int c = 0; c < 3; c++) way[r][c] *= 0.5f;
            way[r][r] += 0.5f;
        }
    }

    // Beyond its edge the picture repeats the last pixels. A copy on the 3DS does not end there, so a trail that turns
    // or shrinks is cut into small pieces whose corners stay inside.
    bool inside = true;
    for (int i = 0; i < 4; i++) {
        for (int r = 0; r < 2; r++) {
            const f32 v = way[r][0] * (i & 1) + way[r][1] * (i >> 1) + way[r][2];
            inside &= v >= 0.0f && v <= 1.0f;
        }
    }
    const int across = inside ? 1 : 12, down = inside ? 1 : 10;
    render::flat(l_whole);
    render::Vertex* vtx = render::quads(render::keepSurface(trail), render::world(), across * down);
    for (int y = 0; y < down; y++) {
        for (int x = 0; x < across; x++) {
            static const int l_corner[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
            for (int i = 0; i < 4; i++) {
                const f32 s = (f32)(x + l_corner[i][0]) / across, t = (f32)(y + l_corner[i][1]) / down;
                *vtx++ = {s, t, -0.5f,
                          cLib_minMaxLimit(way[0][0] * s + way[0][1] * t + way[0][2], 0.0f, 1.0f),
                          cLib_minMaxLimit(way[1][0] * s + way[1][1] * t + way[1][2], 0.0f, 1.0f),
                          {0xFF, 0xFF, 0xFF, 0xFF}};
            }
        }
    }
    setSceneCamera(view);
}

// ---- The picto box ----

// What takes a photo sets the step to 1. 2: the picture is on its way from the GPU. 3: it is there. 4: a thread packs
// it for the save. 5: ready; the player looks at it. 6: no longer needed. -1: there was no memory.
s16 mCaptureStep;
bool mCaptureCansel;
u8 mCaptureDraw = 1;
s16 mCaptureCenterX = 320;
s16 mCaptureCenterY = 180;
u32 mCaptureThreadStackSize = 0x2000;
s32 mCaptureThreadPriority = 30;
OSThread mCaptureThread;
u8* mCaptureThreadStackHead;
static bool mCaptureGrey;
static u16* mCaptureCaptureBuffer;       // The whole picture
static u8* mCaptureTextureBuffer;        // The photo as the save keeps it
static photo::Print* mCapturePrint;      // The photo as the screen shows it
static unsigned mCapturePicture;         // The step that was photographed

/* 80009BE0-80009BE8       .text mDoGph_setCaptureStep__Fs */
void mDoGph_setCaptureStep(s16 step) {
    mCaptureStep = step;
}

/* 80009BE8-80009BF0       .text mDoGph_getCaptureStep__Fv */
s16 mDoGph_getCaptureStep() {
    return mCaptureStep;
}

/* 80009BF0-80009BF8       .text mDoGph_getCaptureTextureBuffer__Fv */
void* mDoGph_getCaptureTextureBuffer() {
    return mCaptureTextureBuffer;
}

/* 80009C00-80009C08       .text mDoGph_setCaptureCaptureFormat__FUc */
void mDoGph_setCaptureGrey(bool grey) {
    mCaptureGrey = grey;
}

/* 80009C08-80009C38       .text mDoGph_CaptureCansel__Fv */
void mDoGph_CaptureCansel() {
    if (mCaptureStep < 0) {
        mCaptureStep = 0;
        mCaptureCansel = false;
    } else if (mCaptureStep != 0) {
        mCaptureCansel = true;
    }
}

#define COLOR_SQUARE_MAG(r0, g0, b0, r1, g1, b1) SQUARE(r0 - r1) + SQUARE(g0 - g1) + SQUARE(b0 - b1)

// The four colours a block can show, weighed as the eye sees them.
static void blockColors(u32 (&color)[4][3], const u32 (&a)[3], const u32 (&b)[3]) {
    static const u32 l_weight[3] = {30, 59, 11};
    for (int i = 0; i < 3; i++) {
        color[0][i] = a[i] * l_weight[i];
        color[1][i] = b[i] * l_weight[i];
        color[2][i] = (color[0][i] * 5 + color[1][i] * 3) / 8;
        color[3][i] = (color[1][i] * 5 + color[0][i] * 3) / 8;
    }
}

static u32 nearestColor(const u32 (&color)[4][3], const u8* pixel, u32* o_mag) {
    u32 least = INT32_MAX;
    u32 nearest = 0;
    for (u32 i = 0; i < 4; i++) {
        const u32 mag = COLOR_SQUARE_MAG(color[i][0], color[i][1], color[i][2], pixel[0] * 30, pixel[1] * 59, pixel[2] * 11);
        if (mag < least) {
            least = mag;
            nearest = i;
        }
    }
    *o_mag = least;
    return nearest;
}

/* 80009C38-8000A180       .text blockenc__FPUc */
// 16 pixels of 4 bytes become 8 bytes behind them: of all pairs of their colours the one that comes closest.
static void blockenc(u8* block) {
    u8 colors[16][3];
    u32 color_num = 0;
    for (u32 i = 0; i < 16; i++) {
        const u8* pixel = &block[i * 4];
        u32 j = 0;
        while (j < color_num && !(colors[j][0] == pixel[0] && colors[j][1] == pixel[1] && colors[j][2] == pixel[2])) {
            j++;
        }
        if (j == color_num) {
            colors[j][0] = pixel[0];
            colors[j][1] = pixel[1];
            colors[j][2] = pixel[2];
            color_num++;
        }
    }

    u32 first = 0;
    u32 second = 0;
    u32 color[4][3];
    u32 mag;
    u32 best = INT32_MAX;
    for (u32 a = 0; a + 1 < color_num; a++) {
        for (u32 b = a + 1; b < color_num; b++) {
            blockColors(color, {colors[a][0], colors[a][1], colors[a][2]}, {colors[b][0], colors[b][1], colors[b][2]});
            u32 sum = 0;
            for (u32 i = 0; i < 16; i++) {
                nearestColor(color, &block[i * 4], &mag);
                sum += mag;
            }
            if (sum < best) {
                best = sum;
                first = a;
                second = b;
            }
        }
    }

    u32 c0 = (colors[first][0] & 0xF8) << 8 | (colors[first][1] & 0xFC) << 3 | (colors[first][2] & 0xF8) >> 3;
    u32 c1 = (colors[second][0] & 0xF8) << 8 | (colors[second][1] & 0xFC) << 3 | (colors[second][2] & 0xF8) >> 3;
    if (c0 < c1) {
        const u32 temp = c0;
        c0 = c1;
        c1 = temp;
    } else if (c0 == c1) {
        c1 = 0;
    }
    block[0x40] = c0 >> 8;
    block[0x41] = c0 & 0xFF;
    block[0x42] = c1 >> 8;
    block[0x43] = c1 & 0xFF;

    blockColors(color, {(c0 >> 8) & 0xF8, (c0 >> 3) & 0xFC, (c0 << 3) & 0xFC}, {(c1 >> 8) & 0xF8, (c1 >> 3) & 0xFC, (c1 << 3) & 0xFC});
    u32 indices = 0;
    for (u32 i = 0; i < 16; i++) {
        indices |= nearestColor(color, &block[i * 4], &mag) << (30 - 2 * i);
    }
    block[0x44] = indices >> 24;
    block[0x45] = indices >> 16;
    block[0x46] = indices >> 8;
    block[0x47] = indices & 0xFF;
}

/* 8000A180-8000A530       .text encode_s3tc__FPUcPUcii9_GXTexFmt */
static u32 encode_s3tc(const u16* picture, u8* texture, bool grey) {
    u8 block[0x40 + 0x8];
    u32 size = 0;
    for (u32 tileY = 0; tileY < photo::kHeight; tileY += 8) {
        for (u32 tileX = 0; tileX < photo::kWidth; tileX += 8) {
            for (u32 quarter = 0; quarter < 4; quarter++) {
                const u32 left = tileX + (quarter & 1) * 4;
                const u32 top = tileY + (quarter >> 1) * 4;
                for (u32 i = 0; i < 16; i++) {
                    const u16 color = photo::pixel(picture, left + (i & 3), top + (i >> 2));
                    u8* pixel = &block[i * 4];
                    if (grey) {
                        const u32 v = (photo::brightness(color) - 16) * 255 / 219;
                        pixel[0] = v & 0xF8;
                        pixel[1] = v & 0xFC;
                        pixel[2] = v & 0xF8;
                    } else {
                        pixel[0] = (color >> 8) & 0xF8;
                        pixel[1] = (color >> 3) & 0xFC;
                        pixel[2] = (color << 3) & 0xF8;
                    }
                    pixel[3] = 0xFF;
                }
                blockenc(block);
                memcpy(&texture[size], &block[0x40], 8);
                size += 8;
            }
        }
    }
    return size;
}

/* 8000A7F0-8000A8B8       .text mDoGph_allocFromAny__FUli */
void* mDoGph_allocFromAny(u32 size, int align) {
    void* mem = JKRAllocFromHeap(mDoExt_getZeldaHeap(), size, align);
    if (mem == NULL)
        mem = JKRAllocFromHeap(mDoExt_getGameHeap(), size, align);
    if (mem == NULL)
        mem = JKRAllocFromHeap(mDoExt_getArchiveHeap(), size, align);
    if (mem == NULL)
        mem = JKRAllocFromSysHeap(size, align);
    return mem;
}

/* 8000A744-8000A7F0       .text drawRectangle__Fiiii */
static void drawRectangle(const render::Surface* surface, int x0, int y0, int x1, int y1) {
    render::Vertex* vtx = render::quads(surface, render::world());
    vtx[0] = {(f32)x0, (f32)y0, 0.0f, 0.0f, 0.0f, {0xFF, 0xFF, 0xFF, 0xFF}};
    vtx[1] = {(f32)x1, (f32)y0, 0.0f, 1.0f, 0.0f, {0xFF, 0xFF, 0xFF, 0xFF}};
    vtx[2] = {(f32)x1, (f32)y1, 0.0f, 1.0f, 1.0f, {0xFF, 0xFF, 0xFF, 0xFF}};
    vtx[3] = {(f32)x0, (f32)y1, 0.0f, 0.0f, 1.0f, {0xFF, 0xFF, 0xFF, 0xFF}};
}

/* 8000A8B8-8000AAC4       .text mDoGph_screenCaptureDraw__Fv */
static void mDoGph_screenCaptureDraw() {
    if (mCapturePrint == NULL)
        return;

    static constexpr native::Look l_look = look({{keep(Image0), keep(Raster)}});
    static constexpr render::Surface l_photo = surface(l_look, pixels(Opaque, NoDepth));
    const s32 sizeW = photo::kWidth;
    const s32 sizeH = photo::kHeight;
    const s32 centerX = mCaptureCenterX;
    const s32 centerY = mCaptureCenterY;

    Mtx44 mtx;
    C_MTXOrtho(mtx, -21.0f, 503.0f, pc_aspect_2d_left(), pc_aspect_2d_right(), -10.0f, 10.0f);
    picture::viewport(0.0f, 0.0f, 640.0f, 480.0f);
    render::flat(mtx);
    render::Surface photo = l_photo;
    photo.image[0] = &mCapturePrint->image;
    const render::Surface* surface = render::keepSurface(photo);

    if (mCaptureDraw == 1) {
        drawRectangle(surface, centerX - sizeW, centerY - sizeH, centerX + sizeW, centerY + sizeH);
    } else if (mCaptureDraw == 2) {
        drawRectangle(surface, centerX - sizeW / 2, centerY - sizeH / 2, centerX + sizeW / 2, centerY + sizeH / 2);
    } else if (mCaptureDraw == 3) {
        drawRectangle(surface, centerX - sizeW * 2, centerY - sizeH * 2, centerX + sizeW * 2, centerY + sizeH * 2);
    } else if (mCaptureDraw == 4) {
        drawRectangle(surface, centerX - sizeW, centerY - sizeH, centerX, centerY);
        drawRectangle(surface, centerX, centerY - sizeH, centerX + sizeW, centerY);
        drawRectangle(surface, centerX - sizeW, centerY, centerX, centerY + sizeH);
        drawRectangle(surface, centerX, centerY, centerX + sizeW, centerY + sizeH);
    }
}

/* 8000AAC4-8000AB1C       .text mCaptureProc__FPv */
static void* mCaptureProc(void*) {
    encode_s3tc(mCaptureCaptureBuffer, mCaptureTextureBuffer, mCaptureGrey);
    return NULL;
}

/* 8000AC3C-8000AEA4       .text mDoGph_screenCapture__Fv */
static bool mDoGph_screenCapture() {
    mCaptureTextureBuffer = (u8*)mDoGph_allocFromAny(photo::kStoredBytes, 0x20);
    mCaptureCaptureBuffer = (u16*)mDoGph_allocFromAny(photo::kPictureBytes, 0x20);
    mCapturePrint = (photo::Print*)mDoGph_allocFromAny(sizeof(photo::Print), native::kGpuAlign);
    if (mCaptureTextureBuffer == NULL || mCaptureCaptureBuffer == NULL || mCapturePrint == NULL) {
        mDoGph_freeToAny(&mCaptureTextureBuffer);
        mDoGph_freeToAny(&mCaptureCaptureBuffer);
        mDoGph_freeToAny(&mCapturePrint);
        mCaptureStep = -1;
        return false;
    }

    render::readPicture(mCaptureCaptureBuffer);
    mCapturePicture = render::step();
    mCaptureStep++;
    return true;
}

// The later steps of a photo, once in every step of the game.
static void mDoGph_captureMove() {
    if (mCaptureStep == 2 && render::drawn(mCapturePicture))
        mCaptureStep++;

    if (mCaptureStep == 3) {
        if (mCaptureCansel) {
            mDoGph_freeToAny(&mCaptureCaptureBuffer);
            mCaptureStep = 6;
        } else {
            mCapturePrint->take(mCaptureCaptureBuffer, mCaptureGrey);
            mCaptureThreadStackHead = (u8*)mDoGph_allocFromAny(mCaptureThreadStackSize, 0x20);
            if (mCaptureThreadStackHead == NULL) {
                mCaptureProc(NULL);
            } else {
                u8* captureThreadStackBase = mCaptureThreadStackHead + mCaptureThreadStackSize;
                OSCreateThread(&mCaptureThread, mCaptureProc, NULL, captureThreadStackBase, mCaptureThreadStackSize, mCaptureThreadPriority, 0);
                OSResumeThread(&mCaptureThread);
            }
            mCaptureStep++;
        }
    }

    // The thread works while the game waits for the screen.
    if (mCaptureStep == 4 && (mCaptureThreadStackHead == NULL || OSIsThreadTerminated(&mCaptureThread))) {
        if (mCaptureThreadStackHead != NULL) {
            OSJoinThread(&mCaptureThread, NULL);
        }
        mDoGph_freeToAny(&mCaptureCaptureBuffer);
        mDoGph_freeToAny(&mCaptureThreadStackHead);
        // From now on as it will be in the album.
        render::finish();
        mCapturePrint->show(mCaptureTextureBuffer);
        mCaptureStep++;
    }

    if ((mCaptureStep == 3 || mCaptureStep == 4 || mCaptureStep == 5) && mCaptureDraw != 0 && !mCaptureCansel) {
        mDoGph_screenCaptureDraw();
    }

    if (mCaptureStep == 5 && mCaptureCansel) {
        mCaptureStep = 6;
    }

    if (mCaptureStep == 6) {
        mDoGph_freeToAny(&mCaptureTextureBuffer);
        mDoGph_freeToAny(&mCapturePrint);
        mCaptureStep = 0;
        mCaptureCansel = false;
    }
}

// ---- The painter ----

/* 8000AEA4-8000AF2C       .text setLight__Fv */
// One white light far to the left behind the eye, for the models in front of the menus.
static void setLight(const Mtx view) {
    static const Vec l_fromEye = {-35000.0f, 0.0f, -30000.0f};
    Mtx toWorld;
    Vec place;
    cMtx_inverse(view, toWorld);
    cMtx_multVec(toWorld, &l_fromEye, &place);
    j3dSys.setSceneLight(0, render::Light{{place.x, place.y, place.z}, {1.0f, 1.0f, 1.0f, 1.0f}});
}

// The scene from the sky to the grey over everything.
static void drawScene(dDlst_window_c* window, int cameraID, camera_process_class* camera) {
    view_class* view = &camera->view;
    {
        // Under the open sky.
        const int type = dStage_stagInfo_GetSTType(dComIfGp_getStage().getStagInfo());
        const bool open = type == dStageType_OUTDOORS_e || type == dStageType_SEA_e;
        const cXyz& sun = g_env_light.mBaseLightInfluence.mPos;
        const f32 place[3] = {sun.x, sun.y, sun.z};
        for (const LIGHT_INFLUENCE* l : g_env_light.mpPLights)
            if (l) hd::lamp(l->mPos.x, l->mPos.y, l->mPos.z, l->mPower, l->mColor.r, l->mColor.g, l->mColor.b);
        // Link, unless the scene looks at somebody else.
        const cXyz& looked = view->mLookat.mCenter;
        const fopAc_ac_c* link = dComIfGp_getPlayer(0);
        if (link != NULL && (link->current.pos - looked).abs() < 500.0f) hd::person(link->current.pos.x, link->current.pos.y + 45.0f, link->current.pos.z);
        else hd::person(looked.x, looked.y, looked.z);
        hd::begin(view->mViewMtx, place, open);
    }
    pc_painting("shadow pictures");
    dComIfGd_imageDrawShadow();

    view_port_class viewport_crop;
    view_port_class* viewport_p = window->getViewPort();
    if (viewport_p->mXOrig != 0.0f || viewport_p->mYOrig != 0.0f) {
        viewport_crop.mXOrig = 0.5f * (viewport_p->mXOrig * 2.0f + viewport_p->mWidth) - 320.0f;
        viewport_crop.mYOrig = 0.5f * (viewport_p->mYOrig * 2.0f + viewport_p->mHeight) - 240.0f;
        viewport_crop.mWidth = 640.0f;
        viewport_crop.mHeight = 480.0f;
        viewport_crop.mNearZ = viewport_p->mNearZ;
        viewport_crop.mFarZ = viewport_p->mFarZ;
        viewport_crop.mScissor = viewport_p->mScissor;
        viewport_p = &viewport_crop;
    }

    picture::viewport(viewport_p->mXOrig, viewport_p->mYOrig, viewport_p->mWidth, viewport_p->mHeight);
    const scissor_class& scissor = viewport_p->mScissor;
    l_sceneLeft = viewport_p->mXOrig, l_sceneWidth = viewport_p->mWidth;
    if (!dMenu_flag() && scissor.mHeight < viewport_p->mHeight) {
        // What the black above and below will cover stays undrawn, but for the rim that soft copies look at.
        l_sceneTop = scissor.mYOrig - 4.0f, l_sceneHeight = scissor.mHeight + 8.0f;
    } else {
        l_sceneTop = viewport_p->mYOrig, l_sceneHeight = viewport_p->mHeight;
    }
    mDoGph_sceneScissor();

    JPADrawInfo jpaDrawInfo(view->mViewMtx, 45.0f, 1.218f);
    jpaDrawInfo.setFovy(view->mFovy);
    jpaDrawInfo.setAspect(view->mAspect);

    BOOL isTower9 = FALSE;
    if (strcmp(dComIfGp_getStartStageName(), "GTower") == 0 && dComIfGp_getStartStageLayer() == 9)
        isTower9 = TRUE;
    dComIfGp_setCurrentWindow(window);
    dComIfGp_setCurrentView(view);
    dComIfGp_setCurrentViewport(viewport_p);
    setSceneCamera(view);
    j3dSys.setViewMtx(view->mViewMtx);
    dKy_setLight();
    pc_painting("sky");
    const f32 skyEnd = viewport_p->mYOrig + daSea_skyEnd(view) * viewport_p->mHeight - l_sceneTop;
    if (skyEnd < l_sceneHeight) picture::scissor(l_sceneLeft, l_sceneTop, l_sceneWidth, std::max(skyEnd, 0.0f));
    dComIfGd_drawOpaListSky();
    hd::horizon(g_env_light.mVrSkyColor.r, g_env_light.mVrSkyColor.g, g_env_light.mVrSkyColor.b);
    dComIfGd_drawXluListSky();
    mDoGph_sceneScissor();

    pc_painting("ship's wake");
    if (!dMenu_flag() && dPa_control_c::isStatus(0x01))
        dComIfGp_particle_drawShipTail(&jpaDrawInfo);

    pc_painting("ground and shadows");
    dComIfGd_drawOpaListBG();
    dComIfGd_drawShadow(view->mViewMtx);
    pc_painting("lights");
    dComIfGd_drawAlphaModel();
    dComIfGd_drawLightModel();

    render::actors(true);
    if (!mDoGph_gInf_c::isMonotone()) {
        dComIfGd_drawOpaListP0();
        dComIfGd_drawOpaListP1();
    }

    pc_painting("solid things and clear ground");
    dComIfGd_drawOpaList();
    render::actors(false);
    dComIfGd_drawXluListBG();

    if (!dMenu_flag() && !dPa_control_c::isStatus(0x01))
        dComIfGp_particle_drawShipTail(&jpaDrawInfo);

    if (!mDoGph_gInf_c::isMonotone())
        dComIfGd_drawXluListP1();

    pc_painting("clear things");
    dComIfGd_drawXluList();

    pc_painting("particles");
    if (!dMenu_flag()) {
        dComIfGp_particle_draw(&jpaDrawInfo);

        if (!mDoGph_gInf_c::isMonotone())
            dComIfGp_particle_drawP1(&jpaDrawInfo);

        MtxP windViewMtx = dPa_control_c::getWindViewMatrix();
        JPADrawInfo windDrawInfo(windViewMtx, 45.0f, 1.218f);
        windDrawInfo.setFovy(view->mFovy);
        windDrawInfo.setAspect(view->mAspect);
        render::camera(render::Slot::Wind, *(const render::Matrix*)windViewMtx, view->mProjMtx);
        dComIfGp_particle_drawWind(&windDrawInfo);
        setSceneCamera(view);

        dComIfGp_particle_drawToon(&jpaDrawInfo);

        if (!mDoGph_gInf_c::isMonotone())
            dComIfGp_particle_drawToonP1(&jpaDrawInfo);
    }

    pc_painting("filters");
    dComIfGd_drawOpaListFilter();

    if (dComIfGd_getSpotModelNum() != 0) {
        hd::end();  // It keeps a value of its own in the picture's alpha
        clearAlphaBuffer(view, dComIfGd_getSpotModelColor().a);
        dComIfGd_drawSpotModel();
        drawSpot(view);
    }

    dComIfGd_drawOpaListMaskOff();
    dComIfGd_drawXluListMaskOff();
    if (dComIfGd_getSpotModelNum() == 0) hd::end();

    pc_painting("the picture's effects");
    if (!dMenu_flag()) {
        motionBlure(view);
        drawDepth(view, viewport_p, dComIfGp_getCameraZoomForcus(cameraID));
        dComIfGp_particle_drawProjection(&jpaDrawInfo);

        dComIfGd_drawOpaListInvisible();
        dComIfGd_drawXluListInvisible();

        if (isTower9)
            dComIfGp_particle_draw(&jpaDrawInfo);

        if (mDoGph_gInf_c::isMonotone()) {
            dComIfGd_drawOpaListP0();
            dComIfGd_drawOpaListP1();
            dComIfGd_drawXluListP1();
            dComIfGp_particle_drawP1(&jpaDrawInfo);
            dComIfGp_particle_drawToonP1(&jpaDrawInfo);
        }
        dComIfGd_askZdata();

        mDoGph_gInf_c::calcFade();
        if (mCaptureStep == 1) {
            if (!mCaptureCansel)
                mDoGph_screenCapture();
            else
                mCaptureStep = 6;
        }
    } else {
        dComIfGd_askZdata();
    }
}

// The movie, prologue and in-game cameras all finish on this layer.
// Keep the action next to the START key, independent of the lower LCD.
extern JUTFont* mDoExt_font0;
static void drawSkipPrompt() {
    using JUtility::TColor;
    const int width = picture::shape() == picture::Shape::Original ? 320 : 400;
    J2DOrthoGraph hud(0, 0, 640, 480, -1, 1);
    hud.setOrtho(0, 0, width, 240, -1, 1);
    hud.setPort();
    const int a = std::min(255, std::min(cutscene::Skip::window + 1 - cutscene::skip.remaining, cutscene::skip.remaining) * 64);
    const char* label = "Skip";
#if VERSION == VERSION_PAL
    const char* const labels[] = {"Skip", "Weiter", "Passer", "Saltar", "Salta"};
    if (dComIfGs_getPalLanguage() < 5) label = labels[dComIfGs_getPalLanguage()];
#endif
    auto* font = mDoExt_font0;
    const bool ready = font && font->isValid();
    const auto advance = [&](const char* s, float size) {
        float n = 0;
        if (ready) for (; *s; ++s) n += font->getWidth(*s);
        return ready ? n * size / font->getCellWidth() : 0.f;
    };
    const int x = width - 13 - int(advance(label, 16) + .5f);
    if (auto* key = render::keepImage(native::PixelFormat::RGBA8, 6, 5)) {
        memcpy(render::pixelsOf(key), cutscene::startKey.data(), sizeof cutscene::startKey);
        key->minFilter = key->magFilter = 0;
        const TColor tint(255,255,255,a), colors[4] = {tint,tint,tint,tint};
        const int left = x - (ready ? 58 : 53);
        J2DPen::setImage(static_cast<const ResTIMG*>(key), TColor(0u), TColor(0xffffffff), true, true);
        J2DPen::drawQuad(left, 7, left+64, 39, 0, 0, 1, 1, colors);
    }
    // START is legible even in a movie without the message font.
    if (!ready) return;
    const TColor old[4] = {font->mColor1,font->mColor2,font->mColor3,font->mColor4};
    font->setPen();
    font->setCharColor(TColor(24, 20, 16, a));
    for (int dy = -1; dy <= 1; ++dy)
        for (int dx = -1; dx <= 1; ++dx)
            if (dx || dy) font->drawString_scale(x+dx, 27+dy, 16, 17, label, true);
    font->setGradColor(TColor(255,255,248,a), TColor(247,230,187,a));
    font->drawString_scale(x, 27, 16, 17, label, true);
    font->mColor1 = old[0]; font->mColor2 = old[1];
    font->mColor3 = old[2]; font->mColor4 = old[3];
}

/* 8000AF2C-8000BC38       .text mDoGph_Painter__Fv */
bool mDoGph_Painter() {
    JFWDisplay::getManager()->setFader(mDoGph_gInf_c::mFader);
    mDoGph_gInf_c::setClearColor(mDoGph_gInf_c::getBackColor());
    mDoGph_gInf_c::beginRender();
    mDoGph_gInf_c::setBackColor(g_clearColor);
    j3dSys.setWrites(J3DSys::WRITES_OWN);

    J2DOrthoGraph graf(0.0f, 0.0f, 640.0f, 480.0f, -1.0f, 1.0f);
    // Widescreen (pc_aspect.h): the 2D screen spans -123..767 at 16:9 (.sdata2 0x803F7D68/6C).
    graf.setOrtho(pc_aspect_2d_left(), -21.0f, pc_aspect_2d_right() - pc_aspect_2d_left(), 524.0f, -1.0f, 1.0f);
    graf.setPort();
    dComIfGp_setCurrentGrafPort(&graf);

    if (dComIfGp_getWindowNum() != 0) {
        dDlst_window_c* window = dComIfGp_getWindow(0);
        s32 cameraID = window->getCameraID();
        camera_process_class* camera = (camera_process_class*)dComIfGp_getCamera(cameraID);

        if (camera != NULL) {
            drawScene(window, cameraID, camera);
        }
    }

    pc_painting("the change of scene");
    mDoGph_captureMove();
    dDlst_list_c::calcWipe();

    graf.setOrtho(pc_aspect_2d_left(), -21.0f, pc_aspect_2d_right() - pc_aspect_2d_left(), 524.0f, 100000.0f, -100000.0f);
    graf.setPort();
    Mtx viewMtx;
    cMtx_trans(viewMtx, 320.0f, 240.0f, 0.0f);
    JPADrawInfo jpaDrawInfo2D(viewMtx, 45.0f, 1.218f);
    jpaDrawInfo2D.setFovy(0.0f);
    jpaDrawInfo2D.setAspect(4.0f/3.0f);
    render::camera(render::Slot::Particles, (const render::Matrix&)viewMtx, graf.mMtx44);
    pc_painting("flat things");
    if (!dMenu_flag())
        dComIfGp_particle_draw2Dback(&jpaDrawInfo2D);
    dComIfGp_particle_draw2DmenuBack(&jpaDrawInfo2D);

    if (dComIfGd_getList2D()->getEntryPacket(0) != NULL) {
        Mtx sceneViewMtx;
        cMtx_copy(j3dSys.getViewMtx(), sceneViewMtx);
        mDoMtx_stack_c::transS(320.0f, 240.0f, 1000.0f);
        mDoMtx_stack_c::ZrotM(-0x8000);
        setLight(mDoMtx_stack_c::get());
        j3dSys.setViewMtx(mDoMtx_stack_c::get());
        render::camera(render::Slot::Preview, *(const render::Matrix*)mDoMtx_stack_c::get(), graf.mMtx44);
        dComIfGd_drawOpaList2D();
        j3dSys.setViewMtx(sceneViewMtx);
    }

    graf.setPort();
    // Panel test 8612 isolates the interface from the scene and particles.
    if (render::gHdTry != 45) {
        dComIfGd_draw2DOpa();
        dComIfGd_draw2DOpaTop();
        dComIfGd_draw2DXlu();
    }

    graf.setPort();
    render::camera(render::Slot::Particles, (const render::Matrix&)viewMtx, graf.mMtx44);
    if (!dMenu_flag())
        dComIfGp_particle_draw2Dfore(&jpaDrawInfo2D);
    dComIfGp_particle_draw2DmenuFore(&jpaDrawInfo2D);

    if (cutscene::skip.remaining) drawSkipPrompt();
    // Cover the final 2D text as well as the 3D scene during the transition.
    if (const auto alpha = cutscene::skip.alpha()) {
        picture::viewport(0, 0, 640, 480);
        picture::scissor(0, 0, 640, 480);
        render::Surface veil = surface(l_plain, pixels(Over, NoDepth));
        setColor(&veil, 0, GXColor{0, 0, 0, alpha});
        drawWhole(veil);
    }
    pc_painting("the end");
    mDoGph_gInf_c::endRender();

    return true;
}

/* 8000BC94-8000BD08       .text mDoGph_Create__Fv */
bool mDoGph_Create() {
    JKRSolidHeap * solidHeap = mDoExt_createSolidHeapToCurrent(0, NULL, 0);
    mDoGph_gInf_c::create();
    dComIfGd_init();
    mDoExt_adjustSolidHeap(solidHeap);
    mDoExt_restoreCurrentHeap();
    return true;
}
