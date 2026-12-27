#ifndef JPAEXTRASHAPE_H
#define JPAEXTRASHAPE_H

#include "JSystem/JParticle/JPAParticle.h"
#include "helpers/endian.h"

struct JPAExtraShapeData {
    /* 0x00 */ BE(u32) mFlags;
    /* 0x04 */ BE(u32) field_0x04;
    /* 0x08 */ BE(f32) mAlphaInTiming;
    /* 0x0C */ BE(f32) mAlphaOutTiming;
    /* 0x10 */ BE(f32) mAlphaInValue;
    /* 0x14 */ BE(f32) mAlphaBaseValue;
    /* 0x18 */ BE(f32) mAlphaOutValue;
    /* 0x1C */ BE(f32) mAlphaWaveParam1;
    /* 0x20 */ BE(f32) mAlphaWaveParam2;
    /* 0x24 */ BE(f32) mAlphaWaveParam3;
    /* 0x28 */ BE(f32) mAlphaWaveRandom;
    /* 0x2C */ BE(f32) mScaleInTiming;
    /* 0x30 */ BE(f32) mScaleOutTiming;
    /* 0x34 */ BE(f32) mScaleInValueX;
    /* 0x38 */ BE(f32) mScaleOutValueX;
    /* 0x3C */ BE(f32) mScaleInValueY;
    /* 0x40 */ BE(f32) mScaleOutValueY;
    /* 0x44 */ BE(f32) mRandomScale;
    /* 0x48 */ BE(s16) mAnmCycleX;
    /* 0x4A */ BE(s16) mAnmCycleY;
    /* 0x4C */ BE(f32) mRotateAngle;
    /* 0x50 */ BE(f32) mRotateSpeed;
    /* 0x54 */ BE(f32) mRotateRandomAngle;
    /* 0x58 */ BE(f32) mRotateRandomSpeed;
    /* 0x5C */ BE(f32) mRotateDirection;
};  // Size: 0x60

class JPAExtraShape {
public:
    JPAExtraShape(const u8*);
    BOOL isEnableScale() { return (mpData->mFlags & 0x100); }
    BOOL isDiffXY() { return (mpData->mFlags & 0x200); }
    BOOL isEnableScaleAnmX() { return (mpData->mFlags & 0x800); }
    BOOL isEnableScaleAnmY() { return (mpData->mFlags & 0x400); }
    BOOL isEnableScaleBySpeedX() { return (mpData->mFlags & 0x2000); }
    BOOL isEnableScaleBySpeedY() { return (mpData->mFlags & 0x1000); }
    f32 getScaleInTiming() { return mpData->mScaleInTiming; }
    f32 getScaleOutTiming() { return mpData->mScaleOutTiming; }
    f32 getScaleInValueX() { return mpData->mScaleInValueX; }
    f32 getScaleInValueY() { return mpData->mScaleInValueY; }
    u8 getAnmTypeX() { return (mpData->mFlags >> 18) & 0x01; }
    u8 getAnmTypeY() { return (mpData->mFlags >> 19) & 0x01; }
    s16 getAnmCycleX() { return mpData->mAnmCycleX; }
    s16 getAnmCycleY() { return mpData->mAnmCycleY; }
    f32 getIncreaseRateX() { return mIncreaseRateX; }
    f32 getIncreaseRateY() { return mIncreaseRateY; }
    f32 getDecreaseRateX() { return mDecreaseRateX; }
    f32 getDecreaseRateY() { return mDecreaseRateY; }
    u8 getPivotX() { return (mpData->mFlags >> 14) & 0x03; }
    u8 getPivotY() { return (mpData->mFlags >> 16) & 0x03; }
    f32 getRandomScale() { return mpData->mRandomScale; }
    BOOL isEnableAlpha() { return (mpData->mFlags & 0x01); }
    BOOL isEnableSinWave() { return (mpData->mFlags & 0x02); }
    f32 getAlphaInTiming() { return mpData->mAlphaInTiming; }
    f32 getAlphaOutTiming() { return mpData->mAlphaOutTiming; }
    f32 getAlphaInValue() { return mpData->mAlphaInValue; }
    f32 getAlphaBaseValue() { return mpData->mAlphaBaseValue; }
    u8 getAlphaWaveType() { return (mpData->mFlags >> 2) & 0x03; }
    f32 getAlphaWaveParam1() { return mpData->mAlphaWaveParam1; }
    f32 getAlphaWaveParam2() { return mpData->mAlphaWaveParam2; }
    f32 getAlphaWaveParam3() { return mpData->mAlphaWaveParam3; }
    f32 getAlphaWaveRandom() { return mpData->mAlphaWaveRandom; }
    f32 getAlphaIncreaseRate() { return mAlphaIncreaseRate; }
    f32 getAlphaDecreaseRate() { return mAlphaDecreaseRate; }
    BOOL isEnableRotate() { return (mpData->mFlags & 0x01000000); }
    f32 getRotateAngle() { return mpData->mRotateAngle; }
    f32 getRotateSpeed() { return mpData->mRotateSpeed; }
    f32 getRotateRandomAngle() { return mpData->mRotateRandomAngle; }
    f32 getRotateRandomSpeed() { return mpData->mRotateRandomSpeed; }
    f32 getRotateDirection() { return mpData->mRotateDirection; }

public:
    /* 0x00 */ const JPAExtraShapeData * mpData;
    /* 0x04 */ f32 mAlphaIncreaseRate;
    /* 0x08 */ f32 mAlphaDecreaseRate;
    /* 0x0C */ f32 mIncreaseRateX;
    /* 0x10 */ f32 mDecreaseRateX;
    /* 0x14 */ f32 mIncreaseRateY;
    /* 0x18 */ f32 mDecreaseRateY;
};

#endif /* JPAEXTRASHAPE_H */
