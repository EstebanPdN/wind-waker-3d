#ifndef JPADRAW_H
#define JPADRAW_H

#include "JSystem/JGeometry.h"
#include "JSystem/JParticle/JPADrawVisitor.h"
#include "JSystem/JUtility/JUTTexture.h"
#include "dolphin/gx/GXStruct.h"
#include "dolphin/mtx/mtx.h"
#include "global.h"

// What all particles of a list have in common, and what the calculation of one hands on from part to part.
class JPADrawClipBoard {
public:
    JPADrawClipBoard() {}
    ~JPADrawClipBoard() {}

    /* 0x00 */ f32 mGlobalScaleX;
    /* 0x04 */ f32 mGlobalScaleY;
    /* 0x08 */ f32 mPivotX;
    /* 0x0C */ f32 mPivotY;
    /* 0x10 */ JGeometry::TVec2<f32> mTexCoordPt[4];
    /* 0x30 */ MtxP mDrawMtxPtr;
    // The eye's directions in the world.
    /* 0x34 */ JGeometry::TVec3<f32> mRight;
    /* 0x40 */ JGeometry::TVec3<f32> mUp;
    /* 0x4C */ JGeometry::TVec3<f32> mBack;
    f32 mEyeReach;                                 // The length of the longest of the three; 1 unless the matrix sizes
    // The emitter's own colours, laid over those of its particles.
    /* 0x58 */ GXColor mPrmColor;
    /* 0x5C */ GXColor mEnvColor;
    /* 0x60 */ u8 mType;                           // JPABaseShape::Type
    /* 0x61 */ u8 mDirType;
    /* 0x62 */ u8 mRotType;
    /* 0x63 */ u8 mBasePlaneType;
    /* 0x64 */ bool mIsTurned;
    /* 0x65 */ bool mIsMoving;                     // It was calculated for the step that is drawn
    /* 0x68 */ f32 mScaleAnmTiming;
    /* 0x6C */ s16 mColorAnmFrame;
};

class JPADraw {
public:
    struct JPADrawVisitorDefFlags {
        /* 0x00 */ BOOL mbIsEnableDrawParent;
        /* 0x04 */ BOOL mbHasPrmAnm;
        /* 0x08 */ BOOL mbHasEnvAnm;
        /* 0x0C */ BOOL mbIsStripe;
        /* 0x10 */ BOOL mbIsPointOrLine;
        /* 0x14 */ BOOL mbIsEnableAlpha;
    };

    // Whose colours are set for a list or for a particle.
    enum {
        Color_Prm = 0x01,
        Color_Env = 0x02,
        Color_PrmAlpha = 0x04,                     // The emitter's prm, with the particle's own alpha
    };

    bool initialize(JPABaseEmitter*, JPATextureResource*);
    static void setEye(MtxP);                      // Before the emitters are drawn with this matrix
    // Where a particle of the emitter that is being drawn is, counted from the renderer's origin, and how far it went
    // in this step.
    static void placeOf(const JPABaseParticle*, JGeometry::TVec3<f32>& place, JGeometry::TVec3<f32>& way);
    // Whether nothing of a particle is in either picture of the step. `lengths`: of the directions it is laid along.
    static bool isUnseen(const JPABaseParticle*, f32 lengths);
    void draw(MtxP);
    void calc();
    void calcParticle(JPABaseParticle*);
    void calcChild(JPABaseParticle*);
    void initParticle(JPABaseParticle*);
    void initChild(JPABaseParticle*, JPABaseParticle*);
    const ResTIMG* getTexture(u8);
    void setDrawFlags(const JPADraw::JPADrawVisitorDefFlags&);
    void setDrawCalcVisitors(const JPADraw::JPADrawVisitorDefFlags&);
    void setParticleClipBoard();
    void setChildClipBoard();
    void drawLists();
    void drawParticle();
    void drawChild();
    void drawShape(JPABaseParticle*);
    void drawStripe();

    bool isZDraw() { return field_0xc2 & 1; }
    bool isChildDraw() { return field_0xc2 & 2; }
    MtxP getCamMtxPtr() { return cb.mDrawMtxPtr; }
    void setKeyScl(f32 value) { mScaleOut = value; }

    static JPADrawVisitorContainer vc;
    static JPADrawClipBoard cb;

    /* 0x00 */ JPADrawCalcEmitterVisitor* mpCalcEmtrVis[4];
    /* 0x10 */ JPADrawCalcParticleVisitor* mpCalcPtclVis[10];
    /* 0x38 */ JPADrawCalcParticleVisitor* mpCalcChldVis[2];
    /* 0x40 */ u8 calcEmtrVisNum;
    /* 0x41 */ u8 calcPtclVisNum;
    /* 0x42 */ u8 calcChldVisNum;
    /* 0x43 */ u8 mListColors;                     // Set once for all particles
    /* 0x44 */ u8 mParticleColors;                 // Set for each one
    /* 0x45 */ bool mbParticleImage;               // Each one has its own image
    /* 0x46 */ bool mbParticleShape;               // The parents are drawn, not only their children
    /* 0x47 */ bool mbChildColors;                 // Each child has its own colours
    /* 0x48 */ JPADrawContext dc;
    /* 0x6C */ f32 mScaleOut;
    /* 0x70 */ GXColor mPrmColor;
    /* 0x74 */ GXColor mEnvColor;
    /* 0x78 */ u16 mTexIdx;
    /* 0x7A */ u8 field_0xc2;
};

#endif /* JPADRAW_H */
