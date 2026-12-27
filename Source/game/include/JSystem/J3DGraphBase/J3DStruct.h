#ifndef J3DSTRUCT_H
#define J3DSTRUCT_H

// Plain values of a model's materials. What the PICA200 takes as a number of its own (comparisons, blend factors,
// channel switches) is kept as that number: see render/native_format.h.

#include "dolphin/gx/GXStruct.h" // GXColor, GXColorS10: plain colours
#include "dolphin/mtx/mtx.h"
#include "dolphin/mtx/mtx44.h"
#include "dolphin/mtx/vec.h"
#include "global.h"
#include "render/native_format.h"

// A light of the game's own. Its place is in the world.
class J3DLightInfo {
public:
    /* 0x00 */ Vec mLightPosition;
    /* 0x0C */ Vec mLightDirection;
    /* 0x18 */ GXColor mColor;
    /* 0x1C */ Vec mCosAtten;
    /* 0x28 */ Vec mDistAtten;
};  // Size = 0x34

struct J3DTextureSRTInfo {
    /* 0x00 */ f32 mScaleX;
    /* 0x04 */ f32 mScaleY;
    /* 0x08 */ s16 mRotation;
    /* 0x0C */ f32 mTranslationX;
    /* 0x10 */ f32 mTranslationY;
};  // Size: 0x14

enum J3DTexMtxMode {
    J3DTexMtxMode_None,
    J3DTexMtxMode_EnvmapBasic,
    J3DTexMtxMode_ProjmapBasic,
    J3DTexMtxMode_ViewProjmapBasic,
    J3DTexMtxMode_Unknown4,
    J3DTexMtxMode_Unknown5,
    J3DTexMtxMode_EnvmapOld,
    J3DTexMtxMode_Envmap,
    J3DTexMtxMode_Projmap,
    J3DTexMtxMode_ViewProjmap,
    J3DTexMtxMode_EnvmapOldEffectMtx,
    J3DTexMtxMode_EnvmapEffectMtx,
};

// Same layout as native::TextureMatrix.
struct J3DTexMtxInfo {
    void setEffectMtx(const Mtx m) {
        for (int i = 0; i < 3; i++)
            for (int j = 0; j < 4; j++) mEffectMtx[i][j] = m[i][j];
        mEffectMtx[3][0] = mEffectMtx[3][1] = mEffectMtx[3][2] = 0.0f;
        mEffectMtx[3][3] = 1.0f;
    }

    /* 0x00 */ u8 mProjection;
    /* 0x01 */ u8 mInfo; // J3DTexMtxMode, and bit 7: the angle and centre as Maya counts them
    /* 0x02 */ u8 padding[2];
    /* 0x04 */ Vec mCenter;
    /* 0x10 */ J3DTextureSRTInfo mSRT;
    /* 0x24 */ Mtx44 mEffectMtx;
};  // Size: 0x64
STATIC_ASSERT(sizeof(J3DTexMtxInfo) == sizeof(native::TextureMatrix));

// Same layout as native::WarpMatrix.
struct J3DIndTexMtxInfo {
    /* 0x00 */ Mtx23 mOffsetMtx;
    /* 0x18 */ s8 mScaleExp;
};  // Size: 0x1C
STATIC_ASSERT(sizeof(J3DIndTexMtxInfo) == sizeof(native::WarpMatrix));

// Same layout as native::Fog.
struct J3DFogInfo {
    /* 0x00 */ u8 mType;
    /* 0x01 */ u8 mAdjEnable; // The distance counts from the eye's axis too
    /* 0x02 */ u16 mCenter;
    /* 0x04 */ f32 mStartZ;
    /* 0x08 */ f32 mEndZ;
    /* 0x0C */ f32 mNearZ;
    /* 0x10 */ f32 mFarZ;
    /* 0x14 */ GXColor mColor;
    /* 0x18 */ u16 mFogAdjTable[10];
};  // Size: 0x2C
STATIC_ASSERT(sizeof(J3DFogInfo) == sizeof(native::Fog));

struct J3DBlendInfo {
    bool mMix;                       // Off: what is drawn covers what is there
    native::Factor mSrcFactor, mDstFactor;
};

// How depth is compared. In the depth buffer nearer is greater.
constexpr native::Compare J3DNearerOrSame = native::Compare::GreaterEqual;

struct J3DZModeInfo {
    bool mCompareEnable;             // Off: neither compared nor written
    native::Compare mFunc;
    bool mUpdateEnable;
};

#endif /* J3DSTRUCT_H */
