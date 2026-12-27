#ifndef JPAKEYBLOCK_H
#define JPAKEYBLOCK_H

#include "dolphin/types.h"
#include "helpers/endian.h"

struct JPAKeyBlockData {
    /* 0x00 */ u8 mID;
    /* 0x01 */ u8 m01[0x04 - 0x01];
    /* 0x04 */ u8 mNumber;
    /* 0x05 */ u8 m05[0x06 - 0x05];
    /* 0x06 */ u8 mbLoopEnable;
};

class JPAKeyBlock {
public:
    JPAKeyBlock(const u8*);
    u8 getID() { return mpData->mID; }
    bool isLoopEnable() { return mpData->mbLoopEnable != 0; }
    u8 getNumber() { return mpData->mNumber; }
    const BE(f32)* getKeyDataPtr() { return mpKeyData; }

public:
    /* 0x00 */ const JPAKeyBlockData* mpData;
    /* 0x04 */ const BE(f32)* mpKeyData;
};

#endif /* JPAKEYBLOCK_H */
