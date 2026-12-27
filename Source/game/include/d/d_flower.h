#ifndef D_FLOWER_H
#define D_FLOWER_H

#include "JSystem/J3DGraphBase/J3DPacket.h"
#include "SSystem/SComponent/c_xyz.h"
#include "dolphin/mtx/mtx.h"
#include "port/plants.hpp"

class dCcMassS_HitInf;
class cCcD_Obj;
class fopAc_ac_c;

class dFlower_data_c {
public:
    dFlower_data_c();
    ~dFlower_data_c();

    void WorkCo(fopAc_ac_c*, u32, int);
    void WorkAt_NoCutAnim(fopAc_ac_c*, u32, int, dCcMassS_HitInf*, cCcD_Obj*);
    void WorkAt(fopAc_ac_c*, u32, int, dCcMassS_HitInf*);
    void hitCheck(fopAc_ac_c*, int);

    u8 field_0x00;
    s8 field_0x01;
    s8 field_0x02;
    u8 field_0x03;
    cXyz field_0x04;
    dFlower_data_c* field_0x40;
    plants::Lean mLean;
};

class dFlower_anm_c {
public:
    dFlower_anm_c();

    u8 field_0x00;
    s16 field_0x02;
    s16 field_0x04;
};

class dFlower_room_c {
public:
    void newData(dFlower_data_c*);
    void deleteData();

    dFlower_room_c();

    /* 0x0 */ dFlower_data_c* field_0x0;
}; // Size: 0x4

class dFlower_packet_c : public J3DPacket {
public:
    dFlower_packet_c();

    void calc();
    void update();
    void setData(dFlower_data_c*, int, s8, cXyz&, int, s8);
    dFlower_data_c* newData(s8, cXyz&, int, s8);
    int newAnm();
    void setAnm(int, s16);
    void deleteRoom(int roomNo) { mRoom[roomNo].deleteData(); }

    virtual void draw();
    virtual ~dFlower_packet_c();

    dFlower_anm_c* getAnm() { return mAnm; }
    dFlower_anm_c* getAnm(int idx) { return &mAnm[idx]; }
    void deleteAnm(int i) { mAnm[i].field_0x00 = 0; }

    dFlower_data_c* getData() { return mData; }

    void setPlayerSwordTop(cXyz& pos) { field_0x45fc = pos; }
    void setPlayerSwordMoveAngY(s16 angle) { field_0x45f8 = angle; }
    cXyz& getPlayerSwordTop() { return field_0x45fc; }
    void setPlayerSwordAngY(s16 angle) { field_0x45F6 = angle; }
    void setPlayerCutFlg(BOOL flag) { field_0x45f4 = flag; }


    u16 field_0x0010;
    dFlower_data_c mData[200];
    dFlower_anm_c mAnm[72];
    moving::Turn mTurn[72]; // How the flowers of each animation lean
    dFlower_room_c mRoom[64];
    bool field_0x45f4;
    s16 field_0x45F6;
    s16 field_0x45f8;
    cXyz field_0x45fc;
    bool mGarden; // The second kind: that of the private oasis, else the tall one
};

#endif /* D_FLOWER_H */
