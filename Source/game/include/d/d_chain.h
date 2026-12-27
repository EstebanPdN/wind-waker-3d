#ifndef D_CHAIN_H
#define D_CHAIN_H

#include "JSystem/J3DGraphBase/J3DPacket.h"
#include "d/d_kankyo.h"
#include "port/moving.hpp"

class dChain_packet_c : public J3DPacket {
public:
    dChain_packet_c(int, dKy_tevstr_c*, f32);
    ~dChain_packet_c();
    void draw();

public:
    dKy_tevstr_c* mpTevStr;
    cXyz mScale;
    s32 mNum;
    cXyz* mPt;
    moving::Links mLinks;
};

#endif /* D_CHAIN_H */
