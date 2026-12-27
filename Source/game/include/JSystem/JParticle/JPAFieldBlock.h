#ifndef JPAFIELDBLOCK_H
#define JPAFIELDBLOCK_H

#include "JSystem/JGeometry.h"
#include "helpers/endian.h"

struct JPAFieldBlockData {
    /* 0x00 */ BE(u32) mFlags;
    /* 0x04 */ BE(f32) mMag;
    /* 0x08 */ BE(f32) mMagRndm;
    /* 0x0C */ BE(f32) mMaxDist;
    /* 0x10 */ JGeometry::TVec3<BE(f32)> mPos;
    /* 0x1C */ JGeometry::TVec3<BE(f32)> mDir;
    /* 0x28 */ BE(f32) mVal1;
    /* 0x2C */ BE(f32) mVal2;
    /* 0x30 */ BE(f32) mVal3;
    /* 0x34 */ BE(f32) mFadeIn;
    /* 0x38 */ BE(f32) mFadeOut;
    /* 0x3C */ BE(f32) mEnTime;
    /* 0x40 */ BE(f32) mDisTime;
    /* 0x44 */ u8 mCycle;
};

class JPAFieldBlock {
public:
    JPAFieldBlock(const u8*);
    u8 getType() { return (mpData->mFlags >> 0) & 0x0F; }
    u32 getVelType() { return (mpData->mFlags >> 8) & 0x03; }
    u32 getSttFlag() { return (mpData->mFlags >> 16) & 0xFFFF; }
    u32 getCycle() { return mpData->mCycle; }
    u32 getID() { return 0; }
#if TARGET_PC
    // The file's vectors are big-endian: converted member by member (TVec3<f32>::set).
    void getPos(JGeometry::TVec3<float>& out) { out.set(mpData->mPos); };
    void getDir(JGeometry::TVec3<float>& out) { out.set(mpData->mDir); };
#else
    void getPos(JGeometry::TVec3<float>& out) { out = mpData->mPos; };
    void getDir(JGeometry::TVec3<float>& out) { out = mpData->mDir; };
#endif
    f32 getMag() { return mpData->mMag; }
    f32 getMagRndm() { return mpData->mMagRndm; }
    f32 getMaxDist() { return mpData->mMaxDist; }
    f32 getVal1() { return mpData->mVal1; }
    f32 getVal2() { return mpData->mVal2; }
    f32 getVal3() { return mpData->mVal3; }
    f32 getFadeIn() { return mpData->mFadeIn; }
    f32 getFadeOut() { return mpData->mFadeOut; }
    f32 getEnTime() { return mpData->mEnTime; }
    f32 getDisTime() { return mpData->mDisTime; }

public:
    /* 0x00 */ const JPAFieldBlockData* mpData;
};

#endif /* JPAFIELDBLOCK_H */
