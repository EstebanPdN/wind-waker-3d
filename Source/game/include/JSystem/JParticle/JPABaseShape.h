#ifndef JPABASESHAPE_H
#define JPABASESHAPE_H

#include "JSystem/JParticle/JPAEmitter.h"
#include "render/native_format.h"
#include "helpers/endian.h"

class JKRHeap;

class JPAColorRegAnmKey {
public:
    /* 0x00 */ BE(s16) m00;
    /* 0x02 */ GXColor m02;
};  // Size: 0x06

struct JPABaseShapeData {
    /* 0x00 */ BE(u32) mFlags;
    /* 0x04 */ BE(s16) mPrmAnimDataOffs;
    /* 0x06 */ BE(s16) mEnvAnimDataOffs;
    /* 0x08 */ BE(f32) mBaseSizeX;
    /* 0x0c */ BE(f32) mBaseSizeY;
    /* 0x10 */ BE(s16) mLoopOffset;
    /* 0x12 */ BE(u16) mBlendFlags;
    /* 0x14 */ u8 mAlphaFlags;
    /* 0x15 */ u8 mAlphaCmpRef0;
    /* 0x16 */ u8 mAlphaCmpRef1;
    /* 0x17 */ u8 mZFlags;
    /* 0x18 */ u8 mTextureFlags;
    /* 0x19 */ u8 mTextureAnmKeyNum;
    /* 0x1a */ u8 mTextureIndex;
    /* 0x1b */ u8 mColorFlags;
    /* 0x1c */ u8 prmAnmKeyNum;
    /* 0x1d */ u8 envAnmKeyNum;
    /* 0x1e */ BE(s16) mColorRegAnmMaxFrm;
    /* 0x20 */ GXColor mPrmColor;
    /* 0x24 */ GXColor mEnvColor;
    /* 0x28 */ BE(f32) mTilingX;
    /* 0x2c */ BE(f32) mTilingY;
    /* 0x30 */ BE(f32) mTexStaticTransX;
    /* 0x34 */ BE(f32) mTexStaticTransY;
    /* 0x38 */ BE(f32) mTexStaticScaleX;
    /* 0x3c */ BE(f32) mTexStaticScaleY;
    /* 0x40 */ BE(f32) mTexScrollTransX;
    /* 0x44 */ BE(f32) mTexScrollTransY;
    /* 0x48 */ BE(f32) mTexScrollScaleX;
    /* 0x4c */ BE(f32) mTexScrollScaleY;
    /* 0x50 */ BE(f32) mTexScrollRotate;
};  // Size: 0x54

class JPABaseShape {
public:
    enum Type {
        /*  0 */ JPAType_Point,
        /*  1 */ JPAType_Line,
        /*  2 */ JPAType_Billboard,
        /*  3 */ JPAType_Direction,
        /*  4 */ JPAType_DirectionCross,
        /*  5 */ JPAType_Stripe,
        /*  6 */ JPAType_StripeCross,
        /*  7 */ JPAType_Rotation,
        /*  8 */ JPAType_RotationCross,
        /*  9 */ JPAType_DirBillboard,
        /* 10 */ JPAType_YBillboard,
    };

    JPABaseShape(const u8 * pData, JKRHeap * pHeap);
    u8 getType() { return pBsd->mFlags & 0x0F; }
    u8 getDirType() { return (pBsd->mFlags >> 4) & 0x07; }
    u8 getRotType() { return (pBsd->mFlags >> 7) & 0x07; }
    u8 getBasePlaneType() { return (pBsd->mFlags >> 10) & 0x01; }
    f32 getBaseSizeX() { return pBsd->mBaseSizeX; }
    f32 getBaseSizeY() { return pBsd->mBaseSizeY; }
    s16 getLoopOffset() { return pBsd->mLoopOffset; }
    s16 getColLoopOffset() { return mColLoopOffset; }
    s16 getTexLoopOffset() { return mTexLoopOffset; }
    BOOL isEnableGlobalColAnm() { return mGlobalAnmFlags & 0x02; }
    BOOL isEnableGlobalTexAnm() { return mGlobalAnmFlags & 0x01; }
    u32 getListOrder() { return pBsd->mFlags & 0x200000; }
    u32 getChildOrder() { return pBsd->mFlags & 0x400000; }
    // How a pixel's colour comes about: 0 the image, 1 prm times the image, 2 the image leads from prm to white,
    // 3 it leads from env to prm, 4 prm times the image and env on top, 5 prm.
    u8 getColorWay() { return (pBsd->mFlags >> 15) & 0x07; }
    // The alpha is prm's alone, not the image's times prm's.
    bool isPlainAlpha() { return (pBsd->mFlags >> 18) & 0x01; }
    // Blending, depth and alpha test in the PICA's words.
    const native::PixelState& getPixelState() const { return mPixelState; }
    u32 isEnableAnmTone() { return pBsd->mFlags & 0x80000; }
    u32 isEnableProjection() { return pBsd->mFlags & 0x100000; }
    u32 isClipOn() { return pBsd->mFlags & 0x800000; }
    BOOL isEnableTextureAnm() { return pBsd->mTextureFlags & 0x01; }
    BOOL textureIsEmpty() { return !(pBsd->mTextureFlags & 0x02); }
    u8 getTextureAnmType() { return (pBsd->mTextureFlags >> 2) & 0x07; }
    u8 getTextureAnmKeyNum() { return pBsd->mTextureAnmKeyNum; }
    u8 getTextureIndex() { return pBsd->mTextureIndex; }
    u8 getTextureIndex(u8 idx) { return mpTexAnmIdxArr[idx]; }
    BOOL isEnablePrm() { return pBsd->mColorFlags & 0x01; }
    BOOL isEnableEnv() { return pBsd->mColorFlags & 0x04; }
    BOOL isEnablePrmAnm() { return pBsd->mColorFlags & 0x02; }
    BOOL isEnableEnvAnm() { return pBsd->mColorFlags & 0x08; }
    GXColor getPrmColor() { return pBsd->mPrmColor; }
    GXColor getEnvColor() { return pBsd->mEnvColor; }
    GXColor getPrmColor(s16 idx) { return mpPrmColorArr[idx]; }
    GXColor getEnvColor(s16 idx) { return mpEnvColorArr[idx]; }
    u8 getColorRegAnmType() { return (pBsd->mColorFlags >> 4) & 0x07; }
    s16 getColorRegAnmMaxFrm() { return pBsd->mColorRegAnmMaxFrm; }
    u32 isEnableTexScrollAnm() { return pBsd->mFlags & 0x1000000; }
    f32 getTilingX() { return pBsd->mTilingX; }
    f32 getTilingY() { return pBsd->mTilingY; }
    f32 getTexStaticTransX() { return pBsd->mTexStaticTransX; }
    f32 getTexStaticTransY() { return pBsd->mTexStaticTransY; }
    f32 getTexStaticScaleX() { return pBsd->mTexStaticScaleX; }
    f32 getTexStaticScaleY() { return pBsd->mTexStaticScaleY; }
    f32 getTexScrollTransX() { return pBsd->mTexScrollTransX; }
    f32 getTexScrollTransY() { return pBsd->mTexScrollTransY; }
    f32 getTexScrollScaleX() { return pBsd->mTexScrollScaleX; }
    f32 getTexScrollScaleY() { return pBsd->mTexScrollScaleY; }
    f32 getTexScrollRotate() { return pBsd->mTexScrollRotate; }

    /* 0x00 */ const JPABaseShapeData* pBsd;
    /* 0x04 */ const u8 * mpTexAnmIdxArr;
    /* 0x08 */ const GXColor * mpPrmColorArr;
    /* 0x0C */ const GXColor * mpEnvColorArr;
    /* 0x10 */ s16 mColLoopOffset;
    /* 0x12 */ s16 mTexLoopOffset;
    /* 0x14 */ u8 mGlobalAnmFlags;
    /* 0x18 */ native::PixelState mPixelState;
};

#endif /* JPABASESHAPE_H */
