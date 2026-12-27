#ifndef D_KANKYO_WETHER_H
#define D_KANKYO_WETHER_H

#include "JSystem/J3DGraphBase/J3DPacket.h"
#include "SSystem/SComponent/c_xyz.h"
#include "d/d_com_inf_game.h"
#include "d/d_kankyo.h"
#include "port/moving.hpp"

struct ResTIMG;
class JPABaseEmitter;
struct WIND_INFLUENCE;

class dKankyo_sun_Packet : public J3DPacket {
public:
    dKankyo_sun_Packet() {}

    virtual void draw();
    virtual ~dKankyo_sun_Packet();

    /* 0x10 */ cXyz mPos[2];
    /* 0x28 */ u32 mVizChkData[5];
    /* 0x3C */ u8 field_0x3c;
    /* 0x3D */ bool field_0x3d;
    /* 0x40 */ f32 mVisibility;
    /* 0x44 */ f32 mSunAlpha;
    /* 0x48 */ f32 mMoonAlpha;
    /* 0x50 */ const ResTIMG* mpTextureData[5];
};

class dKankyo_sunlenz_Packet : public J3DPacket {
public:
    dKankyo_sunlenz_Packet() {}

    virtual void draw();
    virtual ~dKankyo_sunlenz_Packet();

    /* 0x14 */ const ResTIMG* mpTexSnow01;
    /* 0x18 */ const ResTIMG* mpTexLensHalf;
    /* 0x1C */ const ResTIMG* mpTexRingHalf;
    /* 0x20 */ cXyz mPositions[8];
    /* 0x80 */ f32 field_0x80;
    /* 0x84 */ f32 field_0x84;
    /* 0x88 */ f32 field_0x88;
    /* 0x8C */ f32 field_0x8c;
    /* 0x90 */ f32 mAngleDeg;
    /* 0x94 */ f32 mDistFalloff;
    /* 0x98 */ s16 field_0x98;
    /* 0x9A */ bool mbDrawLenzInSky;
};

struct RAIN_EFF {
    RAIN_EFF();
    ~RAIN_EFF();

    /* 0x00 */ s8 mStatus;
    /* 0x04 */ cXyz mPos;
    /* 0x10 */ cXyz mBasePos;
    /* 0x1C */ f32 field_0x1c;
    /* 0x20 */ f32 field_0x20;
    /* 0x24 */ f32 field_0x24;
    /* 0x28 */ f32 mAlpha;
    /* 0x2C */ f32 field_0x2c;
    /* 0x30 */ f32 field_0x30;
    /* 0x34 */ s16 mTimer;
};

class dKankyo_rain_Packet : public J3DPacket {
public:
    dKankyo_rain_Packet() {}

    virtual void draw();
    virtual ~dKankyo_rain_Packet();

    /* 0x0010 */ const ResTIMG* mpTxSnow01;
    /* 0x0014 */ const ResTIMG* mpTxRingAHalf;
    /* 0x0018 */ RAIN_EFF mEff[250];
    /* 0x36C8 */ f32 field_0x36c8;
    /* 0x36CC */ f32 field_0x36cc;
    /* 0x36D0 */ s16 mRainCount;
    /* 0x36D2 */ u8 field_0x36D2[0x36D8 - 0x36D2];
    /* 0x36D8 */ cXyz mCamEyePos;
    /* 0x36E4 */ cXyz mCamCenterPos;
    /* 0x36F0 */ cXyz mCenterDelta;
    /* 0x36FC */ f32 mCenterDeltaMul;
    /* 0x3700 */ f32 field_0x3700;
    /* 0x3704 */ f32 mSibukiAlpha;
    /* 0x3708 */ f32 mOverheadFade;
    /* 0x370C */ f32 mFwdFade1;
    /* 0x3710 */ f32 mFwdFade2;
    /* 0x3714 */ u8 mStatus;
    // Where each was drawn in the step before, for the picture between two steps
    moving::Swarm<ARRAY_SIZE(mEff)> mLast;
};

struct SNOW_EFF {
    SNOW_EFF();
    ~SNOW_EFF();

    /* 0x00 */ s8 mStatus;
    /* 0x04 */ cXyz mPos;
    /* 0x10 */ cXyz mBasePos;
    /* 0x1C */ f32 mPosWaveX;
    /* 0x20 */ f32 mPosWaveZ;
    /* 0x24 */ f32 mGravity;
    /* 0x28 */ f32 mWindSpeed;
    /* 0x2C */ f32 mScale;
    /* 0x30 */ u8 field_0x30[0x34 - 0x30];
    /* 0x34 */ s16 mTimer;
};

class dKankyo_snow_Packet : public J3DPacket {
public:
    dKankyo_snow_Packet() {}

    virtual void draw();
    virtual ~dKankyo_snow_Packet();

    /* 0x0010 */ const ResTIMG* mpTexture;
#if TARGET_PC
    // One more than the GameCube's 250: dKyr_kazanbai_tamari_move (Dragon Roost's settled ash)
    // starts at mEff[mTamariStart + 200] = mEff[250] (mTamariStart is 50), one past the end. On the
    // GameCube that element lay over this object's tail and the next block's padding; on PC it
    // reached the next heap block's header (its mPrev's upper half took mTimer, e.g. 0x1b), and
    // freeing that block at the next room change faulted in JKRExpHeap::recycleFreeBlock.
    /* 0x0014 */ SNOW_EFF mEff[251];
#else
    /* 0x0014 */ SNOW_EFF mEff[250];
#endif
    /* 0x36C4 */ cXyz mOldEyePos;
    /* 0x36D0 */ f32 field_0x36d0;
    /* 0x36D4 */ f32 field_0x36d4;
    /* 0x36D8 */ s16 mEffCount;
    /* 0x36DA */ s16 mTamariStart;
    /* 0x36DC */ void *field_0x36dc;
    // Where each was drawn in the step before, for the picture between two steps
    moving::Swarm<ARRAY_SIZE(mEff)> mLast;
};

struct STAR_EFF {
    STAR_EFF();
    ~STAR_EFF();

    /* 0x00 */ u8 field_0x00[0x1C - 0x00];
    /* 0x1C */ f32 mAnimCounter;
    /* 0x20 */ u8 field_0x20[0x28 - 0x20];
    /* 0x28 */ f32 mSin;
    /* 0x2C */ u8 field_0x2c[0x34 - 0x2C];
};

class dKankyo_star_Packet : public J3DPacket {
public:
    dKankyo_star_Packet() {}

    virtual void draw();
    virtual ~dKankyo_star_Packet();

    /* 0x10 */ const ResTIMG* mpTexture;
    /* 0x14 */ STAR_EFF mEffect[1];
    /* 0x48 */ s16 mEffectNum;
};

struct POISON_EFF {
    POISON_EFF();
    ~POISON_EFF();

    /* 0x00 */ s8 mStatus;
    /* 0x04 */ cXyz mPos;
    /* 0x10 */ f32 field_0x10;
    /* 0x14 */ f32 field_0x14;
    /* 0x18 */ f32 field_0x18;
    /* 0x1C */ f32 field_0x1c;
    /* 0x20 */ f32 field_0x20;
    /* 0x24 */ f32 mAlpha;
    /* 0x28 */ f32 mSize;
    /* 0x2C */ s16 field_0x2c;
    /* 0x2E */ s16 field_0x2e;
};

STATIC_ASSERT(sizeof(POISON_EFF) == 0x30);

class dKankyo_poison_Packet : public J3DPacket {
public:
    dKankyo_poison_Packet() {}

    virtual void draw();
    virtual ~dKankyo_poison_Packet();

    /* 0x0010 */ POISON_EFF mEff[1000];
    /* 0xBB90 */ cXyz mBasePos;
    /* 0xBB9C */ cXyz field_0xbb9c;
    /* 0xBBA8 */ s32 mCount;
    /* 0xBBAC */ const ResTIMG* mpTexture;
    // Where each was drawn in the step before, for the picture between two steps
    moving::Swarm<ARRAY_SIZE(mEff)> mLast;
};

struct CLOUD_EFF {
    CLOUD_EFF();
    ~CLOUD_EFF();

    /* 0x00 */ s8 mStatus;
    /* 0x04 */ cXyz mPos;
    /* 0x10 */ cXyz mBasePos;
    /* 0x1C */ cXyz mPntWindVel;
    /* 0x28 */ cXyz mVelRndm;
    /* 0x34 */ f32 field_0x34;
    /* 0x38 */ f32 mWindSpeed;
    /* 0x3C */ u16 mAnimCounter;
    /* 0x40 */ f32 mAlpha;
    /* 0x44 */ f32 mSize;
    /* 0x48 */ f32 mInitialSize;
};

class dKankyo_cloud_Packet : public J3DPacket {
public:
    dKankyo_cloud_Packet() {}

    virtual void draw();
    virtual ~dKankyo_cloud_Packet();

    /* 0x0010 */ const ResTIMG* mpTexture;
    /* 0x0014 */ s32 mCount;
    /* 0x0018 */ CLOUD_EFF mEff[100];
    // Where each was drawn in the step before, for the picture between two steps
    moving::Swarm<ARRAY_SIZE(mEff)> mLast;
};

struct HOUSI_EFF {
    HOUSI_EFF();
    ~HOUSI_EFF();

    /* 0x00 */ s8 mStatus;
    /* 0x04 */ cXyz mPos;
    /* 0x10 */ cXyz mBasePos;
    /* 0x1C */ cXyz mSpeed;
    /* 0x28 */ cXyz mScale;
    /* 0x34 */ f32 field_0x34;
    /* 0x38 */ f32 field_0x38;
    /* 0x3C */ u16 field_0x3c;
    /* 0x3E */ u8 field_0x3E[0x40 - 0x3E];
    /* 0x40 */ f32 mAlpha;
    /* 0x44 */ f32 field_0x44;
    /* 0x48 */ f32 field_0x48;
    /* 0x4C */ u16 field_0x4c;
};

class dKankyo_housi_Packet : public J3DPacket {
public:
    dKankyo_housi_Packet() {}

    virtual void draw();
    virtual ~dKankyo_housi_Packet();

    /* 0x0010 */ const ResTIMG* mpTex;
    /* 0x0014 */ HOUSI_EFF mEffect[300];
    /* 0x5DD4 */ u8 field_0x5DD4[0x5DDC - 0x5DD4];
    /* 0x5DDC */ f32 field_0x5ddc;
    /* 0x5DE0 */ s16 mCount;
    /* 0x5DE2 */ u8 field_0x5de2[0x5DE8 - 0x5DE2];
    // Where each was drawn in the step before, for the picture between two steps
    moving::Swarm<ARRAY_SIZE(mEffect)> mLast;
};

struct VRKUMO_EFF {
    VRKUMO_EFF();
    ~VRKUMO_EFF();

    /* 0x00 */ s8 mStatus;
    /* 0x01 */ u8 field_0x01[0x04 - 0x01];
    /* 0x04 */ cXyz mPosition;
    /* 0x10 */ u8 field_0x10[0x1C - 0x10];
    /* 0x1C */ f32 mHeight;
    /* 0x20 */ f32 mAlpha;
    /* 0x24 */ f32 mDistFalloff;
    /* 0x28 */ f32 mSpeed;
};

class dKankyo_vrkumo_Packet : public J3DPacket {
public:
    dKankyo_vrkumo_Packet() {}

    virtual void draw();
    virtual ~dKankyo_vrkumo_Packet();

    /* 0x0014 */ const ResTIMG* mpCloudTx1;
    /* 0x0018 */ const ResTIMG* mpCloudTx2;
    /* 0x001C */ const ResTIMG* mpCloudTx3;
    /* 0x0020 */ VRKUMO_EFF mInst[100];
};

struct WAVE_EFF {
    WAVE_EFF();
    ~WAVE_EFF();

    /* 0x00 */ cXyz mPos;
    /* 0x0C */ cXyz mBasePos;
    /* 0x18 */ f32 mSpeed;
    /* 0x1C */ f32 mScale;
    /* 0x20 */ f32 mCounterSpeed;
    /* 0x24 */ f32 mCounter;
    /* 0x28 */ f32 mAlpha;
    /* 0x2C */ f32 mStrengthEnv;
    /* 0x30 */ s16 field_0x30;
    /* 0x32 */ s16 field_0x32;
    /* 0x34 */ s8 mStatus;
};

class dKankyo_wave_Packet : public J3DPacket {
public:
    dKankyo_wave_Packet() {}

    virtual void draw();
    virtual ~dKankyo_wave_Packet();

    /* 0x0010 */ const ResTIMG* mpTexUsonami;
    /* 0x0014 */ const ResTIMG* mpTexUsonamiM;
    /* 0x0018 */ WAVE_EFF mEff[300];
    /* 0x41B8 */ f32 mSkewWidth;
    /* 0x41BC */ f32 mSkewDir;
    // What each was like when it was drawn last, for the picture between two steps
    struct Crest {
        cXyz mPlace;
        f32 mWidth, mHeight, mLean;
        u32 mStep;
    } mLast[ARRAY_SIZE(mEff)]{};
};

struct KAMOME_EFF {
    KAMOME_EFF();
    ~KAMOME_EFF();

    /* 0x00 */ JPABaseEmitter* mpEmitter;
    /* 0x04 */ cXyz mPos;
    /* 0x10 */ s16 mAngleY;
    /* 0x12 */ s16 mAngleX;
    /* 0x14 */ f32 mAngleYSpeed;
    /* 0x18 */ f32 mScale;
    /* 0x1C */ s16 mTimer;
    /* 0x1E */ u8 mStatus;
};

struct WIND_EFF {
    WIND_EFF();
    ~WIND_EFF();

    /* 0x00 */ JPABaseEmitter* mpEmitter;
    /* 0x04 */ cXyz mBasePos;
    /* 0x10 */ cXyz mPos;
    /* 0x1C */ f32 mStateTimer;
    /* 0x20 */ f32 mAlpha;
    /* 0x24 */ int mState;
    /* 0x28 */ int field_0x28;
    /* 0x2C */ s16 field_0x2c;
    /* 0x2E */ s16 mAngleY;
    /* 0x30 */ s16 mAngleXZ;
    /* 0x32 */ u8 field_0x32;
};

// is this the correct name?
struct WINDEFF_SET {
    /* 0x000 */ WIND_EFF mWindEff[30];
    /* 0x618 */ KAMOME_EFF mKamomeEff[10];
    /* 0x758 */ u8 mbHasCustomWindPower;
    /* 0x759 */ u8 field_0x759;
};

void dKyw_wether_init();
void dKyw_wether_init2();
void dKyw_wether_move();
void dKyw_wether_move_draw();
void dKyw_wether_move_draw2();
void dKyw_wether_draw();
void dKyw_wether_draw2();
void dKyw_wether_proc();
void dKyw_wether_delete();
void dKyw_wether_delete2();
void dKyw_rain_set(int);
void dKyw_wind_set();
void dKyw_wind_init();
int dKyw_get_windsdir();
void dKyw_pntwind_init();
void dKy_wave_chan_init();
f32 dKyw_get_wind_pow();
f32* dKyw_get_wind_power();
cXyz dKyw_get_wind_vecpow();
void dKyw_squal_set(cXyz* i_pos, s16 i_x, s16 i_y, f32 i_radius, f32 i_minRadius, f32 i_strength,
    f32 i_speed, f32 i_maxStrength);
cXyz * dKyw_get_wind_vec();
void squal_proc();
void dKyw_pntwind_set(WIND_INFLUENCE*);
void dKyw_pntwind_cut(WIND_INFLUENCE*);
void dKyw_pntwind_get_info(cXyz* param_0, cXyz* i_dir, f32* i_power);
void dKyw_pwind_cylinder_set(WIND_INFLUENCE*);
cXyz dKyw_pntwind_get_vecpow(cXyz* pPos);
void dKyw_evt_wind_set(s16 i_windX, s16 i_windY);
void dKyw_evt_wind_set_go();
void dKyw_tact_wind_set(s16 i_windX, s16 i_windY);
void dKyw_get_AllWind_vec(cXyz* param_0, cXyz* i_direction, f32* i_power);
cXyz dKyw_get_AllWind_vecpow(cXyz* param_0);
int dKyw_get_tactwind_dir();
BOOL dKyw_gbwind_use_check();
void dKyw_tornado_Notice(cXyz* param_0);
void dKyw_custom_windpower(f32 i_windpower);
void dKyw_tact_wind_set_go();

#endif /* D_KANKYO_WETHER_H */
