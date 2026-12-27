#ifndef JPADYNAMICSBLOCK_H
#define JPADYNAMICSBLOCK_H

#include "JSystem/JGeometry.h"
#include "helpers/endian.h"

struct JPADynamicsBlockData {
    /* 0x00 */ BE(u32) mFlags;
    /* 0x04 */ BE(f32) mVolumeSweep;
    /* 0x08 */ BE(f32) mVolumeMinRad;
    /* 0x0C */ BE(u16) mVolumeSize;
    /* 0x0E */ BE(u16) mDivNumber;
    /* 0x10 */ BE(f32) mRate;
    /* 0x14 */ BE(f32) mRateRndm;
    /* 0x18 */ u8 mRateStep;
    /* 0x19 */ u8 field_0x19;
    /* 0x1A */ BE(s16) mMaxFrame;
    /* 0x1C */ BE(s16) mStartFrame;
    /* 0x1E */ BE(s16) mLifeTime;
    /* 0x20 */ BE(f32) mLifeTimeRndm;
    /* 0x24 */ BE(f32) mInitVelOmni;
    /* 0x28 */ BE(f32) mInitVelAxis;
    /* 0x2C */ BE(f32) mInitVelRndm;
    /* 0x30 */ BE(f32) mInitVelDir;
    /* 0x34 */ BE(f32) mInitVelRatio;
    /* 0x38 */ BE(f32) mSpread;
    /* 0x3C */ BE(f32) mAirResist;
    /* 0x40 */ BE(f32) mAirResistRndm;
    /* 0x44 */ BE(f32) mMoment;
    /* 0x48 */ BE(f32) mMomentRndm;
    /* 0x4C */ BE(f32) mAccel;
    /* 0x50 */ BE(f32) mAccelRndm;
    /* 0x54 */ JGeometry::TVec3<BE(f32)> mEmitterScl;
    /* 0x60 */ JGeometry::TVec3<BE(f32)> mEmitterTrs;
    /* 0x6C */ JGeometry::TVec3<BE(f32)> mEmitterDir;
    /* 0x78 */ JGeometry::TVec3<BE(s16)> mEmitterRot;
};  // Size: 0x80

enum {
    JPADynFlag_FixedDensity = 0x01,
    JPADynFlag_FixedInterval = 0x02,
    JPADynFlag_InheritScale = 0x04,
    JPADynFlag_FollowEmtr = 0x08,
    JPADynFlag_FollowEmtrChld = 0x10,
};

class JPADynamicsBlock {
public:
    JPADynamicsBlock(const u8*);
    u32 getDataFlag() { return mpData->mFlags; }
    u32 getUseKeyFlag() { return 0; }
    void getEmitterScl(JGeometry::TVec3<f32>& out) { out.set(mpData->mEmitterScl.x, mpData->mEmitterScl.y, mpData->mEmitterScl.z); }
    void getEmitterRot(JGeometry::TVec3<s16>& out) { out.set(mpData->mEmitterRot.x, mpData->mEmitterRot.y, mpData->mEmitterRot.z); }
    void getEmitterTrs(JGeometry::TVec3<f32>& out) { out.set(mpData->mEmitterTrs.x, mpData->mEmitterTrs.y, mpData->mEmitterTrs.z); }
    void getEmitterDir(JGeometry::TVec3<f32>& out) { out.set(mpData->mEmitterDir.x, mpData->mEmitterDir.y, mpData->mEmitterDir.z); }
    u32 getVolumeType() { return (mpData->mFlags >> 8) & 0x07; }
    u32 getVolumeSize() { return mpData->mVolumeSize; }
    f32 getVolumeSweep() { return mpData->mVolumeSweep; }
    f32 getVolumeMinRad() { return mpData->mVolumeMinRad; }
    u32 getDivNumber() { return mpData->mDivNumber; }
    f32 getRate() { return mpData->mRate; }
    f32 getRateRndm() { return mpData->mRateRndm; }
    u32 getRateStep() { return mpData->mRateStep; }
    s16 getMaxFrame() { return mpData->mMaxFrame; }
    u32 getStartFrame() { return mpData->mStartFrame; }
    u32 getLifeTime() { return mpData->mLifeTime; }
    f32 getLifeTimeRndm() { return mpData->mLifeTimeRndm; }
    f32 getInitVelOmni() { return mpData->mInitVelOmni; }
    f32 getInitVelAxis() { return mpData->mInitVelAxis; }
    f32 getInitVelRndm() { return mpData->mInitVelRndm; }
    f32 getInitVelDir() { return mpData->mInitVelDir; }
    f32 getSpread() { return mpData->mSpread; }
    f32 getInitVelRatio() { return mpData->mInitVelRatio; }
    f32 getAccel() { return mpData->mAccel; }
    f32 getAccelRndm() { return mpData->mAccelRndm; }
    f32 getAirResist() { return mpData->mAirResist; }
    f32 getAirResistRndm() { return mpData->mAirResistRndm; }
    f32 getMoment() { return mpData->mMoment; }
    f32 getMomentRndm() { return mpData->mMomentRndm; }

public:
    /* 0x00 */ const JPADynamicsBlockData* mpData;
};

#endif /* JPADynamicsBlock_H */
