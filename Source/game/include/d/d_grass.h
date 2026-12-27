#ifndef D_GRASS_H
#define D_GRASS_H

#include "SSystem/SComponent/c_xyz.h"
#include "dolphin/mtx/mtx.h"
#include "JSystem/J3DGraphBase/J3DPacket.h"
#include "port/plants.hpp"

class dCcMassS_HitInf;
class cCcD_Obj;
class fopAc_ac_c;

class dGrass_data_c {
public:
    dGrass_data_c();
    ~dGrass_data_c();

    void WorkCo(fopAc_ac_c*, u32, int);
    void WorkAt_NoCutAnim(fopAc_ac_c*, u32, int, dCcMassS_HitInf*, cCcD_Obj*);
    void WorkAt(fopAc_ac_c*, u32, int, dCcMassS_HitInf*);
    void hitCheck(int);

public:
    u8 mState;
    u8 mInitFlags;
    s8 mAnimIdx;
    s8 mItemIdx;
    cXyz mPos;
    dGrass_data_c* mpNextData;
    plants::Lean mLean;
};

class dGrass_anm_c {
public:
    dGrass_anm_c();

    u8 mState;
    s16 mRotY;
    s16 mRotX;
};

class dGrass_room_c {
public:
    void newData(dGrass_data_c*);
    void deleteData();
    dGrass_data_c* getData() { return mpData; }
    dGrass_room_c();

    /* 0x0 */ dGrass_data_c* mpData;
};

class dGrass_packet_c : public J3DPacket {
public:
    dGrass_packet_c();
    
    void calc();
    void update();
    void setData(dGrass_data_c*, int, cXyz&, int, s8);
    dGrass_data_c* newData(cXyz&, int, s8);
    s32 newAnm();
    void setAnm(int, s16);
    dGrass_data_c* getData() { return mGrassData; }
    dGrass_anm_c* getAnm() { return mGrassAnm; }
    dGrass_anm_c& getAnm(int idx) { return mGrassAnm[idx]; }
    void deleteAnm(int idx) { mGrassAnm[idx].mState = 0; }
    void deleteRoom(int roomNo) { mGrassRoom[roomNo].deleteData(); }

    u16 getKusaRunPID() { return mCoParticle; }
    u16 getKusaKenPID() { return mAtParticle; }

    // TODO
    void getNum() {}

    virtual void draw();
    virtual ~dGrass_packet_c();

    u16 mNextIdx;
    dGrass_data_c mGrassData[1500];
    dGrass_anm_c mGrassAnm[104];
    moving::Turn mGrassTurn[104]; // How the plants of each animation lean
    dGrass_room_c mGrassRoom[64];
    const native::Model* mpShape;
    const native::Model* mpShapeCut;
    const native::Image* mpImage;
    u16 mCoParticle;
    u16 mAtParticle;
};

#endif /* D_GRASS_H */
