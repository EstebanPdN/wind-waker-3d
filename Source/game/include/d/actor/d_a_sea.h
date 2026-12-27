#ifndef D_A_SEA_H
#define D_A_SEA_H

#include "dolphin/types.h"
#include "f_op/f_op_actor.h"
#include "JSystem/J3DGraphBase/J3DPacket.h"
#include "JSystem/JUtility/JUTTexture.h"
#include "port/sea_table.hpp"

class daSea_WaterHeightInfo_Mng {
public:
    /* 0x00 */ u8 mHeight[9][9];
    /* 0x51 */ u8 m51[0x54 - 0x51];
    /* 0x54 */ /* vtable */

public:
    int Pos2Index(f32, f32*);
    int GetHeight(f32, f32);
    int GetHeight(int, int);
    void GetArea(int, int, f32*, f32*, f32*, f32*);
    void SetInf();
    virtual ~daSea_WaterHeightInfo_Mng() {}
};
STATIC_ASSERT(sizeof(daSea_WaterHeightInfo_Mng) == 0x58);

struct daSea_WaveInfoDat {
    /* 0x00 */ f32 mHeight;
    /* 0x04 */ f32 mKm;
    /* 0x08 */ s16 mPhase;
    /* 0x0C */ f32 mScaleX;
    /* 0x10 */ f32 mScaleZ;
    /* 0x14 */ int mCounterMax;
};

class daSea_WaveInfo {
public:
    /* 0x00 */ daSea_WaveInfoDat* mWaveInfoTable;
    /* 0x04 */ f32 m04[4];
    /* 0x14 */ int mCounters[4];
    /* 0x24 */ f32 mCurScale;
    /* 0x28 */ /* vtable */

public:
    daSea_WaveInfo();
    virtual ~daSea_WaveInfo();
    void AddCounter();
    f32 GetRatio(int);
    f32 GetKm(int);
    f32 GetScale(f32);

    void SetDat(daSea_WaveInfoDat* dat) { mWaveInfoTable = dat; }
    f32 GetBaseHeight(int no) { return mWaveInfoTable[no].mHeight; }
    s16 GetPhai(int no) { return mWaveInfoTable[no].mPhase; }
    f32 GetVx(int no) { return mWaveInfoTable[no].mScaleX; }
    f32 GetVz(int no) { return mWaveInfoTable[no].mScaleZ; }
    void GetRamdaRecp(int no) {}
};

class daSea_packet_c : public J3DPacket {
public:
    bool create(cXyz&);
    void CleanUp();
    daSea_packet_c();
    void SetFlat();
    void ClrFlat();
    f32 CalcFlatInterTarget(cXyz&);
    void CalcFlatInter();
    void SetCullStopFlag();
    void CheckRoomChange();
    void execute(cXyz&);
    void draw();
    ~daSea_packet_c() {}

    f32 getMinX() { return mDrawMinX; }
    f32 getMinZ() { return mDrawMinZ; }
    f32 getMaxX() { return mDrawMaxX; }
    f32 getMaxZ() { return mDrawMaxZ; }
    void ChkNowUse() {}
    void GetSrcDataHeight(f32, f32) {}
    bool ChkCullStop() { return mCullStopFlag == 1; }
    void end() {}
    void getPos() {}
    void GetCenterP() {}

public:
    /* 0x010 */ daSea_WaterHeightInfo_Mng mWaterHeightMgr;
    /* 0x068 */ daSea_WaveInfo mWaveInfo;
    /* 0x094 */ cXyz mPlayerPos;
    /* 0x0A0 */ int mIdxX;
    /* 0x0A4 */ int mIdxZ;
    /* 0x0A8 */ f32 mFlatInter;
    /* 0x0AC */ f32 mFlatTarget;
    /* 0x0B0 */ f32 mFlatInterCounter;
    ResTIMG mTexSea[2];                // The lines on the water, and the same image for the deeper ones
    f32 mSway[64][16];                 // How far the lines are moved: rows of the image that says so, at the grid's
                                       // sixteen places, in parts of the lines' image
    /* 0x114 */ f32 mDrawMinX;
    /* 0x118 */ f32 mDrawMinZ;
    /* 0x11C */ f32 mDrawMaxX;
    /* 0x120 */ f32 mDrawMaxZ;
    /* 0x124 */ port::sea::HeightTable<65> mHeightTable;
    /* 0x128 */ cXyz mCurPos;
    f32 mWaveHeight;                   // No wave is higher
    bool mEntered;                     // Its picture is still to come in this step's

    // What was one step ago, for the picture between two steps
    port::sea::HeightTable<65> mHeightTableBefore;
    f32 mBeforeMinX, mBeforeMinZ;
    u32 mTableStep, mTableStepBefore;  // The steps the two tables are of
    u32 mDrawStep;
    /* 0x138 */ u8 mInitFlag;
    /* 0x139 */ u8 mCullStopFlag;
    /* 0x13A */ u8 m13A;
    /* 0x13B */ u8 m13B;
    /* 0x13C */ int mRoomNo;
    /* 0x140 */ int mFlags;
    /* 0x144 */ s16 mAnimCounter;
    /* 0x146 */ u8 field_146[0x148 - 0x146];
    
    static f32 BASE_HEIGHT;
};

class sea_class : public fopAc_ac_c {
    /* 0x290 */ u32 field_0x290;
    /* 0x294 */ u32 field_0x294;
};

void daSea_Init();
bool daSea_ChkAreaBeforePos(f32, f32);
bool daSea_ChkArea(f32, f32);
f32 daSea_calcWave(f32, f32);
void daSea_GetPoly(void*, void (*)(void*, cXyz&, cXyz&, cXyz&), const cXyz&, const cXyz&);
void daSea_execute(cXyz&);
// How far down the sky is to be seen where the sea will cover the rest, from 0, the picture's upper edge, to 1. The sea is
// solid, comes last of all that belongs to the sky, and lifts the scissor (mDoGph_sceneScissor) for itself.
f32 daSea_skyEnd(const struct view_class*);

#endif /* D_A_SEA_H */
