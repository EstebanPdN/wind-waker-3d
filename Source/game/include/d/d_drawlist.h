#ifndef D_D_DRAWLIST_H
#define D_D_DRAWLIST_H

#include "JSystem/J3DGraphBase/J3DDrawBuffer.h"
#include "JSystem/J2DGraph/J2DPicture.h"
#include "SSystem/SComponent/c_bg_s_shdw_draw.h"
#include "f_op/f_op_view.h"
#include "m_Do/m_Do_ext.h"
#include "SSystem/SComponent/c_rnd.h"
#include "global.h"

struct ResTIMG;
class cM3dGPla;

class dDlst_base_c {
public:
    dDlst_base_c() {}
    virtual ~dDlst_base_c() {}
    virtual void draw() {}
};

class dDlst_2D_c : public dDlst_base_c {
public:
    dDlst_2D_c(ResTIMG * pTIMG, s16 w, s16 h, u8 alpha);
    virtual void draw();

    J2DPicture * getPicture() { return &mPicture; }
    void setAlpha(u8 alpha) { mAlpha = alpha; }

protected:
    /* 0x004 */ J2DPicture mPicture;
    /* 0x128 */ s16 mX;
    /* 0x12A */ s16 mY;
    /* 0x12C */ u8 mAlpha;
    /* 0x12D */ u8 field_0x12e[3];
};

class dDlst_2DT2_c : public dDlst_base_c {
public:
    void init(ResTIMG* pTimg, f32, f32, f32, f32, u8, u8, u8, f32, f32);
    virtual void draw();

    f32 getScaleX() { return mScrollS; }
    f32* getScaleX_p() { return &mScrollS; }
    void setScaleX(f32 scale) { mScrollS = scale; }
    void setScaleY(f32 scale) { mScrollT = scale; }

public:
    /* 0x04 */ const ResTIMG* mpImage;
    /* 0x24 */ f32 mX;
    /* 0x28 */ f32 mY;
    /* 0x2C */ f32 mW;
    /* 0x30 */ f32 mH;
    /* 0x34 */ f32 mScrollS;
    /* 0x38 */ f32 mScrollT;
    /* 0x3C */ GXColor mColor;
    /* 0x40 */ u8 mMirrorS;
    /* 0x41 */ u8 mMirrorT;
    /* 0x42 */ u8 mAlpha;
};  // Size: 0x44

class dDlst_2Dm_c : public dDlst_base_c {
public:
    void init(ResTIMG*, ResTIMG*, f32, f32);
    void setPos(s16, s16, s16, s16);
    void setScale(f32, f32);
    void setScroll(int, s16, s16);
    virtual void draw();

    void setAlpha(u8 i_alpha) { mBlack.a = i_alpha; }
    void setBlackColor(GXColor& i_color) { mBlack = i_color; }
    void setWhiteColor(GXColor& i_color) { mWhite = i_color; }
    // some calls to these functions define i_color inline which is illegal in C++ for a non-const
    // reference parameter - we add these overloads to enable standard compiler compatibility
#if !__MWERKS__
    void setBlackColor(const GXColor& i_color) { mBlack = const_cast<GXColor&>(i_color); }
    void setWhiteColor(const GXColor& i_color) { mWhite = const_cast<GXColor&>(i_color); }
#endif

public:
    struct TexEntry {
        /* 0x00 */ const ResTIMG* mpImage;
        /* 0x2C */ s16 mScrollX;
        /* 0x2E */ s16 mScrollY;
    };

    /* 0x04 */ s16 mX0;
    /* 0x06 */ s16 mY0;
    /* 0x08 */ s16 mX1;
    /* 0x0A */ s16 mY1;
    /* 0x0C */ f32 mScaleX;
    /* 0x10 */ f32 mScaleY;
    /* 0x14 */ GXColor mBlack;
    /* 0x18 */ GXColor mWhite;
    /* 0x1C */ TexEntry mTex[2];
};

class dDlst_effectLine_c : public dDlst_base_c {
public:
    void update(cXyz&, GXColor&, u16, u16, u16, u16, f32, f32, f32, f32);
    virtual void draw();

    f32 getRndFX(f32 param_0) { return mRnd.getFX(param_0); }
    f32 getRndValue(f32 param_0, f32 param_1) { return mRnd.getValue(param_0, param_1); }

    void initRnd(int r0, int r1, int r2) {
        mRnd.init(r0, r1, r2);
    }

public:
    /* 0x04 */ cM_rnd_c mRnd;
    /* 0x10 */ cXyz mPos;
    /* 0x1C */ GXColor mColor;
    /* 0x20 */ u16 field_0x20;
    /* 0x22 */ u16 field_0x22;
    /* 0x24 */ u16 field_0x24;
    /* 0x26 */ u16 field_0x26;
    /* 0x28 */ f32 field_0x28;
    /* 0x2C */ f32 field_0x2C;
    /* 0x30 */ f32 field_0x30;
    /* 0x34 */ f32 field_0x34;
};

class dDlst_snapShot_c : public dDlst_base_c {
public:
    ~dDlst_snapShot_c() {};
    void draw();
};

class dDlst_window_c {
public:
    dDlst_window_c() {}
    ~dDlst_window_c() {}
    void setViewPort(f32, f32, f32, f32, f32, f32);
    void setScissor(f32, f32, f32, f32);

    view_port_class* getViewPort() { return &mViewport; }
    scissor_class* getScissor() { return &mViewport.mScissor; }
    int getCameraID() { return mCameraID; }
    void setCameraID(int id) { mCameraID = id; }
    void setMode(int mode) { mMode = mode; }

private:
    /* 0x00 */ view_port_class mViewport;
    /* 0x28 */ s8 mCameraID;
    /* 0x29 */ s8 mMode;
};

STATIC_ASSERT(sizeof(dDlst_window_c) == 0x2C);

// How far away the picture is at some places. The renderer knows it two or three steps after the question; until then,
// and in the steps in which a place is not asked for again, the value stays what it was.
class dDlst_peekZ_c {
public:
    struct dDlst_peekZ_entry {
        /* 0x0 */ s16 x;
        /* 0x2 */ s16 y;
        /* 0x4 */ u32* dst;
    };

    dDlst_peekZ_c() {
        mCount = 0;
        for (int i = 0; i < STEPS; i++) mAskedNum[i] = 0;
        mStep = 0;
    }
    int newData(s16, s16, u32*);
    void askData();                  // While the picture is drawn, where the original read it
    void peekData();

private:
    enum { MOST = 64, STEPS = 4 };
    struct Asked {
        u32* dst;
        u32 question;
    };

    /* 0x0 */ u8 mCount;
    /* 0x4 */ dDlst_peekZ_entry mEntries[MOST];
    u8 mAskedNum[STEPS];
    u8 mStep;                        // Where the newest questions are
    Asked mAsked[STEPS][MOST];
};

namespace decal {
class Pieces;
}

// A round or square patch of shadow that lies on the floor.
class dDlst_shadowSimple_c {
public:
    void set(cXyz*, f32, f32, cXyz*, s16, f32, const ResTIMG*);
    bool isOut(Mtx);                 // Of the view
    bool isUneven(const dDlst_shadowSimple_c&) const; // The two overlap and one is darker
    void add(decal::Pieces*, const cXyz& way) const;
    dDlst_shadowSimple_c() {}
    ~dDlst_shadowSimple_c() {}

    /* 0x00 */ u8 mAlpha;
    /* 0x04 */ const ResTIMG* mpImage; // None: the whole square
    const void* mpKey;               // The caster's position
    cXyz mPlace;                     // On the floor
    cXyz mCorner[4];
    cXyz mNormal;
    f32 mRadius;
    f32 mAbove;                      // The floor is not everywhere where the collision has it: what lies this far
    f32 mBelow;                      // over and under the patch is darkened
};

struct cBgD_Vtx_t;

class dDlst_shadowTri_c {
public:
    ~dDlst_shadowTri_c() {}
    dDlst_shadowTri_c() {}

    /* 0x0 */ cXyz mPos[3];
};

class dDlst_shadowPoly_c {
public:
    dDlst_shadowPoly_c() { reset(); }
    virtual ~dDlst_shadowPoly_c() {}

    virtual dDlst_shadowTri_c* getTri() = 0;
    virtual s32 getTriMax() = 0;

    void reset() { mCount = 0; }

    int set(cBgD_Vtx_t*, u16, u16, u16, cM3dGPla*);
    int set(cXyz&, cXyz&, cXyz&);

    /* 0x4 */ u16 mCount;
    /* 0x6 */ u8 field_0x6[2];
};

class dDlst_shadowRealPoly_c : public dDlst_shadowPoly_c {
public:
    virtual ~dDlst_shadowRealPoly_c() {}

    virtual dDlst_shadowTri_c* getTri() { return mShadowTri; }
    virtual s32 getTriMax() { return ARRAY_SIZE(mShadowTri); }

    /* 0x8 */ dDlst_shadowTri_c mShadowTri[256];
};

class J3DShapePacket;
class dKy_tevstr_c;

// What a caster shows at the moment it is set: its shapes may be hidden for the next object with the same model.
struct dDlst_shadowCaster_c {
    J3DShapePacket* mpPacket;
    dDlst_shadowCaster_c* mpNext;
};

// The outline of a model, seen from the light, on the floor and the walls behind it.
class dDlst_shadowReal_c {
public:
    void reset();
    void imageDraw(int number, const render::Surface*);
    void gather();                   // Finds the pieces of ground it falls on
    void mark(int number, decal::Pieces*);
    void aside(int n, f32 (&o_way)[3]) const;
    u32 set(u32, s8, J3DModel*, cXyz*, f32, f32, dKy_tevstr_c*);
    u32 set2(u32, s8, J3DModel*, cXyz*, f32, f32, dKy_tevstr_c*);
    bool add(J3DModel*);
    ~dDlst_shadowReal_c() {}
    dDlst_shadowReal_c() { mState = 0; }

    bool isNoUse() { return mState == 0; }
    bool isUse() { return mState != 0; }
    bool isDrawn() const { return mState == 1 && getAlpha() != 0; }
    bool checkKey(u32 i_key) { return mKey == i_key; }
    u8 getAlpha() const { return (mAlpha >> 2) & ~3; }

    static const int MODEL_MAX = 0x1A;

private:
    bool start(u32, s8, cXyz*, f32, f32, f32, dKy_tevstr_c*);
    void fit();                      // Brings the image as near to the models as they allow

    /* 0x0000 */ u8 mState;          // 1 set in this step, 2 in the one before
    /* 0x0001 */ s8 field_0x1;
    /* 0x0002 */ u8 mAlpha;
    /* 0x0003 */ u8 mModelNum;
    /* 0x0004 */ u32 mKey;
    /* 0x0008 */ Mtx mViewMtx;
    /* 0x0038 */ Mtx44 mRenderProjMtx;
    /* 0x0078 */ Mtx mReceiverProjMtx;
    /* 0x00AC */ dDlst_shadowRealPoly_c mShadowRealPoly;
    dDlst_shadowCaster_c* mpCasters;
    cXyz mPlace;                     // Of the caster
    cXyz mWay;                       // How far it went in this step
    cXyz mRay;                       // The light's direction
    f32 mRadius;
    f32 mFit;                        // Half as wide as what the image shows
    /* 0x24DC */ J3DModel* mpModels[MODEL_MAX];
};

class dDlst_shadowControl_c {
public:
    dDlst_shadowControl_c() {
        mRealNum = 0;
        mSimpleNum = 0;
        mNextID = 0;
        mLastNum = 0;
        mCasterNum = 0;
    }
    void reset();
    void imageDraw();
    void draw(Mtx);
    int setReal(u32, s8, J3DModel*, cXyz*, f32, f32, dKy_tevstr_c*);
    int setReal2(u32, s8, J3DModel*, cXyz*, f32, f32, dKy_tevstr_c*);
    bool addReal(u32, J3DModel*);
    int setSimple(cXyz*, f32, f32, cXyz*, s16, f32, const ResTIMG*);
    dDlst_shadowCaster_c* newCaster(J3DShapePacket*, dDlst_shadowCaster_c* next);

    static void setSimpleTex(const ResTIMG* image) { mpSimpleTex = image; }
    static const ResTIMG* getSimpleTex() { return mpSimpleTex; }
    static const ResTIMG* mpSimpleTex;

private:
    void drawReal();
    void drawSun();
    void drawSimple(Mtx);
    cXyz getWay(int) const;

    /* 0x00000 */ u8 mRealNum;
    /* 0x00001 */ u8 mSimpleNum;
    /* 0x00004 */ dDlst_shadowSimple_c mSimple[128];
    /* 0x03404 */ int mNextID;
    /* 0x03408 */ dDlst_shadowReal_c mReal[8];
    struct Last {                    // Where the patches were one step ago
        const void* mpKey;
        cXyz mPlace;
    } mLast[128];
    u8 mLastNum;
    u16 mCasterNum;
    dDlst_shadowCaster_c mCasters[512]; // For all shadows of a step
};

class ShdwDrawPoly_c : public cBgS_ShdwDraw {
public:
    virtual ~ShdwDrawPoly_c() {}

    void setCenter(cXyz* center) { mCenter = center; }
    cXyz* getCenter() { return mCenter; }
    void setLightVec(cXyz* lightVec) { mLightVec = lightVec; }
    cXyz* getLightVec() { return mLightVec; }
    void setPoly(dDlst_shadowPoly_c* poly) { mPoly = poly; }
    dDlst_shadowPoly_c* getPoly() { return mPoly; }

    /* 0x34 */ cXyz* mCenter;
    /* 0x38 */ cXyz* mLightVec;
    /* 0x3C */ dDlst_shadowPoly_c* mPoly;
};  // Size: 0x40

// The light that the mirror shield throws on a wall.
class dDlst_mirrorPacket : public J3DPacket {
public:
    void init(ResTIMG*);
    void update(Mtx, u8, f32);
    virtual void draw();

    /* 0x0080 */ Mtx mTexMtx;
    /* 0x00B0 */ dDlst_shadowRealPoly_c mShadowPoly;
    /* 0x24B8 */ const ResTIMG* mpImage;
    cXyz mRay;
    /* 0x24D8 */ u8 mAlpha;
};

struct view_port_class;
struct view_class;
class camera_process_class;

namespace glow {
class Bodies;
}

struct dDlst_alphaModelData_c {
public:
    dDlst_alphaModelData_c();
    ~dDlst_alphaModelData_c();
    void set(u8, Mtx, u8);
    void draw(glow::Bodies*, const GXColor&, u32 times = 1) const;

public:
    /* 0x00 */ u8 mType;
    /* 0x01 */ u8 mAlpha;
    /* 0x04 */ MtxP mpMtx;
};

struct dDlst_alphaModel_c {
public:
    enum Type {
        TYPE_SPHERE = 0,
        TYPE_TWO_SPHERES = 1,
        TYPE_SEARCHLIGHT = 2,
        TYPE_CUBE = 3,
        TYPE_SMALL_SPHERE = 4,
        TYPE_THREE_SPHERES = 5,
    };

    dDlst_alphaModel_c();
    ~dDlst_alphaModel_c() {}
    static dDlst_alphaModel_c * create(int);
    BOOL set(u8 type, Mtx mtx, u8 alpha);
    BOOL draw();                     // Lights the picture in this list's colour
    BOOL drawAlpha();                // Adds twice the light to the picture's alpha
    s32 getNum() { return mNum; }
    void setColor(GXColor& color) { mColor = color; }
    GXColor & getColor() { return mColor; }
    void reset() { mNum = 0; }

public:
    /* 0x00 */ GXColor mColor;
    /* 0x04 */ s16 mCapacity;
    /* 0x06 */ s16 mNum;
    /* 0x08 */ dDlst_alphaModelData_c* mpData;
};  // Size: 0xC

class dDlst_list_c {
public:
    dDlst_list_c();
    ~dDlst_list_c();

    bool init();
    void reset();
    void entryZSortXluDrawList(J3DDrawBuffer*, J3DPacket*, cXyz&);
    bool set(dDlst_base_c**&, dDlst_base_c**&, dDlst_base_c*);
    void draw(dDlst_base_c**, dDlst_base_c**);
    static void wipeIn(f32, GXColor&);
    static void wipeIn(f32);
    static void wipeOut(f32 rate) { wipeIn(-rate); }
    static void wipeOut(f32 rate, GXColor& color) { wipeIn(-rate, color); }
    static void calcWipe();

    J3DDrawBuffer* getOpaListP1() { return mpOpaListP1; }
    J3DDrawBuffer* getOpaListSky() { return mpOpaListSky; }
    J3DDrawBuffer* getOpaListFilter() { return mpOpaListFilter; }
    J3DDrawBuffer* getOpaList2D() { return mpOpaList2D; }
    J3DDrawBuffer* getXluList() { return mpXluList; }
    J3DDrawBuffer* getXluListP1() { return mpXluListP1; }

    void setXluDrawList(J3DDrawBuffer* buffer) { j3dSys.setDrawBuffer(buffer, J3DSysDrawBuf_Xlu); }
    void setOpaDrawList(J3DDrawBuffer* buffer) { j3dSys.setDrawBuffer(buffer, J3DSysDrawBuf_Opa); }
    void setOpaList() { setOpaDrawList(mpOpaList); }
    void setXluList() { setXluDrawList(mpXluList); }
    void setOpaListInvisible() { setOpaDrawList(mpOpaListInvisible); }
    void setXluListInvisible() { setXluDrawList(mpXluListInvisible); }
    void setOpaListMaskOff() { setOpaDrawList(mpOpaListMaskOff); }
    void setXluListMaskOff() { setXluDrawList(mpXluListMaskOff); }
    void setOpaListSky() { setOpaDrawList(mpOpaListSky); }
    void setXluListSky() { setXluDrawList(mpXluListSky); }
    void setOpaListP0() { setOpaDrawList(mpOpaListP0); }
    void setXluListP0() { setXluDrawList(mpOpaListP0); }
    void setOpaListP1() { setOpaDrawList(mpOpaListP1); }
    void setXluListP1() { setXluDrawList(mpXluListP1); }
    void setOpaListBG() { setOpaDrawList(mpOpaListBG); }
    void setXluListBG() { setXluDrawList(mpXluListBG); }
    void setOpaListFilter() { setOpaDrawList(mpOpaListFilter); }
    void setXluListFilter() { setXluDrawList(mpOpaListFilter); }
    void setOpaList2D() { setOpaDrawList(mpOpaList2D); }
    void setXluList2D() { setXluDrawList(mpOpaList2D); }

    void entryZSortXluList(J3DPacket* i_packet, cXyz& pos) {
        entryZSortXluDrawList(mpXluList, i_packet, pos);
    }

    void entryZSortXluListMaskOff(J3DPacket* i_packet, cXyz& pos) {
        entryZSortXluDrawList(mpXluListMaskOff, i_packet, pos);
    }

    void set2DOpaTop(dDlst_base_c* pItem) { set(mp2DOpaTop, mp2DOpaTopEnd, pItem); }
    void set2DOpa(dDlst_base_c* pItem) { set(mp2DOpa, mp2DOpaEnd, pItem); }
    void set2DXlu(dDlst_base_c* pItem) { set(mp2DXlu, mp2DXluEnd, pItem); }
    void draw2DOpaTop() { draw(mp2DOpaTopArr, mp2DOpaTop); }
    void draw2DOpa() { draw(mp2DOpaArr, mp2DOpa); }
    void draw2DXlu() { draw(mp2DXluArr, mp2DXlu); }

    void drawOpaDrawList(J3DDrawBuffer * drawBuffer) { drawBuffer->draw(); }
    void drawTailOpaDrawList(J3DDrawBuffer * drawBuffer) { drawBuffer->drawTail(); }
    void drawXluDrawList(J3DDrawBuffer * drawBuffer) { drawBuffer->draw(); }
    void drawOpaListSky() { drawOpaDrawList(mpOpaListSky); }
    void drawXluListSky() { drawXluDrawList(mpXluListSky); }
    void drawOpaListP0() { drawTailOpaDrawList(mpOpaListP0); }
    void drawOpaListP1() { drawOpaDrawList(mpOpaListP1); }
    void drawXluListP1() { drawOpaDrawList(mpXluListP1); }
    void drawOpaListBG() { drawOpaDrawList(mpOpaListBG); }
    void drawXluListBG() { drawXluDrawList(mpXluListBG); }
    void drawOpaList() { drawOpaDrawList(mpOpaList); }
    void drawXluList() { drawXluDrawList(mpXluList); }
    void drawOpaListFilter() { drawOpaDrawList(mpOpaListFilter); }
    void drawOpaListMaskOff() { drawOpaDrawList(mpOpaListMaskOff); }
    void drawXluListMaskOff() { drawXluDrawList(mpXluListMaskOff); }
    void drawOpaListInvisible() { drawOpaDrawList(mpOpaListInvisible); }
    void drawXluListInvisible() { drawXluDrawList(mpXluListInvisible); }
    void drawOpaList2D() { drawOpaDrawList(mpOpaList2D); }

    int setSimpleShadow(cXyz* i_pos, f32 groundY, f32 scaleXZ, cXyz* floor_nrm, s16 i_angle,
                        f32 scaleZ, const ResTIMG* i_tex) {
        return mShadowControl.setSimple(i_pos, groundY, scaleXZ, floor_nrm, i_angle, scaleZ,
                                        i_tex);
    }
    int setRealShadow(u32 id, s8 shouldFade, J3DModel* pModel, cXyz* pPos, f32 casterSize, f32 heightAboveGround,
                      dKy_tevstr_c* pTevStr) {
        return mShadowControl.setReal(id, shouldFade, pModel, pPos, casterSize, heightAboveGround, pTevStr);
    }
    int setRealShadow2(u32 id, s8 shouldFade, J3DModel* pModel, cXyz* pPos, f32 casterSize, f32 heightAboveGround,
                       dKy_tevstr_c* pTevStr) {
        return mShadowControl.setReal2(id, shouldFade, pModel, pPos, casterSize, heightAboveGround, pTevStr);
    }
    bool addRealShadow(u32 id, J3DModel* pModel) {
        return mShadowControl.addReal(id, pModel);
    }

    void drawShadow(Mtx mtx) { mShadowControl.draw(mtx); }
    void imageDrawShadow() { mShadowControl.imageDraw(); }

    void set3DlineMat(mDoExt_3DlineMat_c* mat) {
        m3DLineMatSortPacket[mat->getMaterialID()].setMat(mat);
    }

    void setAlphaModel(u8 type, Mtx mtx, u8 alpha) { mpAlphaModel->set(type, mtx, alpha); }
    void setSpotModel(u8 type, Mtx mtx, u8 alpha) { mpSpotModel->set(type, mtx, alpha); }
    void setLightModel(u8 type, Mtx mtx, u8 alpha) { mpLightModel->set(type, mtx, alpha); }

    void drawAlphaModel() { mpAlphaModel->draw(); }
    void drawSpotModel() {           // Both lists' light, to the picture's alpha
        mpAlphaModel->drawAlpha();
        mpSpotModel->drawAlpha();
    }
    void drawLightModel() { mpLightModel->draw(); }

    s32 getSpotModelNum() { return mpSpotModel->getNum(); }
    s32 getLightModelNum() { return mpLightModel->getNum(); }
    void setAlphaModelColor(GXColor& color) { mpAlphaModel->setColor(color); }
    void setSpotModelColor(GXColor& color) { mpSpotModel->setColor(color); }
    void setLightModelColor(GXColor& color) { mpLightModel->setColor(color); }
    GXColor& getAlphaModelColor() { return mpAlphaModel->getColor(); }
    GXColor& getSpotModelColor() { return mpSpotModel->getColor(); }
    GXColor& getLightModelColor() { return mpLightModel->getColor(); }
    void resetAlphaModel() { mpAlphaModel->reset(); }
    void resetSpotModel() { mpSpotModel->reset(); }
    void resetLightModel() { mpLightModel->reset(); }

    void setWindow(dDlst_window_c* pWindow) { mpWindow = pWindow; }
    void setViewport(view_port_class* pViewPort) { mpViewPort = pViewPort; }
    view_port_class* getViewport() { return mpViewPort; }
    void setView(view_class* view) { mpView = view; }
    view_class* getView() { return mpView; }

    static void offWipe() { mWipe = false; }
    static f32 getWipeRate() { return mWipeRate; }

    void newPeekZdata(s16 x, s16 y, u32 * data) { mPeekZ.newData(x, y, data); }
    void askZdata() { mPeekZ.askData(); }
    void peekZdata() { mPeekZ.peekData(); }

    static ResTIMG* getToonImage() { return mToonImage; }
    static void setToonImage(ResTIMG* image) { mToonImage = image; }
    static ResTIMG* getToonExImage() { return mToonExImage; }
    static void setToonExImage(ResTIMG* image) { mToonExImage = image; }

    static bool mWipe;
    static GXColor mWipeColor;
    static f32 mWipeRate;
    static f32 mWipeSpeed;
    static dDlst_2DT2_c mWipeDlst;
    static ResTIMG * mToonImage;
    static ResTIMG * mToonExImage;

    /* 0x00000 */ J3DDrawBuffer* mpOpaListSky;
    /* 0x00004 */ J3DDrawBuffer* mpXluListSky;
    /* 0x00008 */ J3DDrawBuffer* mpOpaListP0;
    /* 0x0000C */ J3DDrawBuffer* mpOpaListP1;
    /* 0x00010 */ J3DDrawBuffer* mpXluListP1;
    /* 0x00014 */ J3DDrawBuffer* mpOpaListBG;
    /* 0x00018 */ J3DDrawBuffer* mpXluListBG;
    /* 0x0001C */ J3DDrawBuffer* mpOpaList;
    /* 0x00020 */ J3DDrawBuffer* mpXluList;
    /* 0x00024 */ J3DDrawBuffer* mpOpaListFilter;
    /* 0x00028 */ J3DDrawBuffer* mpOpaListMaskOff;
    /* 0x0002C */ J3DDrawBuffer* mpXluListMaskOff;
    /* 0x00030 */ J3DDrawBuffer* mpOpaListInvisible;
    /* 0x00034 */ J3DDrawBuffer* mpXluListInvisible;
    /* 0x00038 */ J3DDrawBuffer* mpOpaList2D;
    /* 0x00054 */ dDlst_base_c* mp2DOpaTopArr[16];
    /* 0x00094 */ dDlst_base_c** mp2DOpaTop;
    /* 0x00098 */ dDlst_base_c** mp2DOpaTopEnd;
    /* 0x0009C */ dDlst_base_c* mp2DOpaArr[64];
    /* 0x0019C */ dDlst_base_c** mp2DOpa;
    /* 0x001A0 */ dDlst_base_c** mp2DOpaEnd;
    /* 0x001A4 */ dDlst_base_c* mp2DXluArr[32];
    /* 0x00224 */ dDlst_base_c** mp2DXlu;
    /* 0x00228 */ dDlst_base_c** mp2DXluEnd;
    /* 0x0022C */ dDlst_window_c* mpWindow;
    /* 0x00230 */ view_port_class* mpViewPort;
    /* 0x00234 */ view_class* mpView;
    /* 0x00238 */ u8 field_0x00238[0x00244 - 0x00238];
    /* 0x00244 */ dDlst_alphaModel_c* mpAlphaModel;
    /* 0x00248 */ dDlst_alphaModel_c* mpSpotModel;
    /* 0x0024C */ dDlst_alphaModel_c* mpLightModel;
    /* 0x00250 */ dDlst_shadowControl_c mShadowControl;
    /* 0x16078 */ mDoExt_3DlineMatSortPacket m3DLineMatSortPacket[2];
    /* 0x160A0 */ dDlst_peekZ_c mPeekZ;
};

void dDlst_texSpecmapST(const cXyz*, const dKy_tevstr_c*, J3DModelData*, f32);

#endif /* D_D_DRAWLIST_H */
