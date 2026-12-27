#ifndef JPAEXTEXSHAPE_H
#define JPAEXTEXSHAPE_H

#include "dolphin/types.h"
#include "helpers/endian.h"

struct JPAExTexShapeData {
    /* 0x00 */ BE(u32) mFlags;
    /* 0x04 */ BE(Mtx23) mIndTexMtx;
    /* 0x1C */ s8 mExpScale;
    /* 0x1D */ u8 field_0x1d[3];
    /* 0x20 */ u8 mIndTextureID;
    /* 0x21 */ u8 mSubTextureID;
    /* 0x22 */ u8 mSecondTextureID;
};  // Size: 0x24

// More images for an emitter: one that bends the first, and one that is laid over the result.
class JPAExTexShape {
public:
    JPAExTexShape(const u8*);
    // 0 nothing is bent, 1 by the bending image, 2 by that and a second one (in no file of the game).
    u32 getIndTexMode() { return (mpData->mFlags >> 0) & 0x03; }
    void getIndTexMtx(Mtx23& out) { mpData->mIndTexMtx.to_host(out); }
    s8 getExpScale() { return mpData->mExpScale; }
    u8 getIndTextureID() { return mpData->mIndTextureID; }
    u8 getSubTextureID() { return mpData->mSubTextureID; }
    BOOL isEnableSecondTex() { return (mpData->mFlags & 0x100); }
    u8 getSecondTexIndex() { return mpData->mSecondTextureID; }

public:
    /* 0x00 */ const JPAExTexShapeData* mpData;
};

#endif /* JPAEXTEXSHAPE_H */
