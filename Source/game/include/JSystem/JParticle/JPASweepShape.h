#ifndef JPASWEEPSHAPE_H
#define JPASWEEPSHAPE_H

#include "JSystem/JParticle/JPAParticle.h"
#include "JSystem/JUtility/TColor.h"
#include "helpers/endian.h"

struct JPASweepShapeData {
    /* 0x00 */ BE(u32) mFlags;
    /* 0x04 */ BE(f32) mPosRndm;
    /* 0x08 */ BE(f32) mBaseVel;
    /* 0x0C */ BE(f32) mBaseVelRndm;
    /* 0x10 */ BE(f32) mVelInfRate;
    /* 0x14 */ BE(f32) mGravity;
    /* 0x18 */ BE(f32) mTiming;
    /* 0x1C */ BE(s16) mLife;
    /* 0x1E */ BE(s16) mRate;
    /* 0x20 */ u8 mStep;
    /* 0x24 */ BE(f32) mScaleX;
    /* 0x28 */ BE(f32) mScaleY;
    /* 0x2C */ BE(f32) mRotateSpeed;
    /* 0x30 */ BE(f32) mInheritScale;
    /* 0x34 */ BE(f32) mInheritAlpha;
    /* 0x38 */ BE(f32) mInheritRGB;
    /* 0x3C */ JUtility::TColor mPrm;
    /* 0x40 */ JUtility::TColor mEnv;
    /* 0x44 */ u8 mTextureIndex;
};  // Size: 0x48

class JPASweepShape {
public:
    JPASweepShape(const u8*);
    u8 getType() { return (mpData->mFlags >> 0) & 0x0F; }
    u8 getDirType() { return (mpData->mFlags >> 4) & 0x07; }
    u8 getRotType() { return (mpData->mFlags >> 7) & 0x07; }
    u8 getBasePlaneType() { return (mpData->mFlags >> 10) & 0x01; }
    s16 getLife() { return mpData->mLife; }
    s16 getRate() { return mpData->mRate; }
    f32 getTiming() { return mpData->mTiming; }
    u32 getStep() { return mpData->mStep; }
    f32 getPosRndm() { return mpData->mPosRndm; }
    f32 getVelInfRate() { return mpData->mVelInfRate; }
    f32 getBaseVel() { return mpData->mBaseVel; }
    f32 getBaseVelRndm() { return mpData->mBaseVelRndm; }
    f32 getGravity() { return mpData->mGravity; }
    BOOL isEnableField() { return (mpData->mFlags & 0x00200000); }
    BOOL isEnableDrawParent() { return (mpData->mFlags & 0x00080000); }
    BOOL isClipOn() { return (mpData->mFlags & 0x00100000); }
    BOOL isEnableScaleOut() { return (mpData->mFlags & 0x00400000); }
    BOOL isEnableAlphaOut() { return (mpData->mFlags & 0x00800000); }
    BOOL isEnableRotate() { return (mpData->mFlags & 0x01000000); }
    BOOL isInheritedScale() { return (mpData->mFlags & 0x00010000); }
    BOOL isInheritedAlpha() { return (mpData->mFlags & 0x00020000); }
    BOOL isInheritedRGB() { return (mpData->mFlags & 0x00040000); }
    u8 getTextureIndex() { return mpData->mTextureIndex; }
    f32 getScaleX() { return mpData->mScaleX; }
    f32 getScaleY() { return mpData->mScaleY; }
    GXColor getPrm() { return mpData->mPrm; }
    GXColor getEnv() { return mpData->mEnv; }
    u8 getPrmAlpha() { return mpData->mPrm.a; }
    u8 getEnvAlpha() { return mpData->mEnv.a; }
    f32 getRotateSpeed() { return mpData->mRotateSpeed; }
    f32 getInheritScale() { return mpData->mInheritScale; }
    f32 getInheritAlpha() { return mpData->mInheritAlpha; }
    f32 getInheritRGB() { return mpData->mInheritRGB; }

public:
    /* 0x00 */ const JPASweepShapeData* mpData;
};

#endif /* JPASWEEPSHAPE_H */
