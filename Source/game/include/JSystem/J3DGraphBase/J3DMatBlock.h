#ifndef J3DMATBLOCK_H
#define J3DMATBLOCK_H

// The parts of a material that change while the game runs. How its colours and images are put together does not: that
// is a look, compiled for the PICA200 by the converter (native::Look); a material only names one.

#include "JSystem/J3DGraphBase/J3DStruct.h"
#include "JSystem/J3DGraphBase/J3DTevs.h"
#include "JSystem/J3DGraphBase/J3DTexture.h"

struct J3DGXColorS10 {
    J3DGXColorS10() {}
    J3DGXColorS10(const GXColorS10& other) : mColor(other) {}
    J3DGXColorS10& operator=(const GXColorS10& color) {
        mColor = color;
        return *this;
    }

    GXColorS10 mColor;
};

struct J3DGXColor {
    J3DGXColor() {}
    J3DGXColor(const GXColor& other) : mColor(other) {}
    J3DGXColor& operator=(const GXColor& color) {
        mColor = color;
        return *this;
    }

    GXColor mColor;
};

// Image coordinates.
class J3DTexGenBlock {
public:
    u32 getTexGenNum() const { return mTexGenNum; }
    void setTexGenNum(u32 num) { mTexGenNum = num; }
    J3DTexCoord* getTexCoord(u32 idx) { return idx < 8 ? &mTexCoord[idx] : NULL; }
    J3DTexMtx* getTexMtx(u32 idx) { return idx < 8 ? mTexMtx[idx] : NULL; }
    void setTexMtx(u32 idx, J3DTexMtx* pMtx) { mTexMtx[idx] = pMtx; }
    void calc();
    void reset(const J3DTexGenBlock& from);

    u32 mTexGenNum;
    J3DTexCoord mTexCoord[8];
    J3DTexMtx* mTexMtx[8];
};

// The look, its images and its colours.
class J3DTevBlock {
public:
    u16 getTexNo(u32 idx) const { return idx < 8 ? mTexNo[idx] : 0xFFFF; }
    void setTexNo(u32 idx, u16 no) { mTexNo[idx] = no; }
    void setTexNo(u32 idx, const u16* pNo) { mTexNo[idx] = *pNo; }
    // The source's stages. The last one of a character's material is the light on its edge: with one stage less the
    // material is drawn with a look of its own.
    u8 getTevStageNum() const { return mTevStageNum; }
    void setTevStageNum(u8 num) { mTevStageNum = num; }
    void setTevStageNum(const u8* pNum) { mTevStageNum = *pNum; }
    J3DGXColorS10* getTevColor(u32 idx) { return mUsed ? &mTevColor[idx] : NULL; }
    void setTevColor(u32 idx, const J3DGXColorS10* pColor) { mTevColor[idx] = *pColor; }
    void setTevColor(u32 idx, const J3DGXColorS10& color) { mTevColor[idx] = color; }
    J3DGXColor* getTevKColor(u32 idx) { return mUsed ? &mTevKColor[idx] : NULL; }
    void setTevKColor(u32 idx, const J3DGXColor* pColor) { mTevKColor[idx] = *pColor; }
    void setTevKColor(u32 idx, const J3DGXColor& color) { mTevKColor[idx] = color; }
    // Which constant colour a stage reads: native::Material::konstSelect.
    u8 getTevKColorSel(u32 idx) const { return mUsed && mSource && idx < 8 ? mSource->konstSelect[idx] : 0; }
    void reset(const J3DTevBlock& from);

    bool mUsed;                      // False for a model whose materials cannot be changed
    u8 mTevStageNum;
    u16 mTexNo[8];
    J3DGXColorS10 mTevColor[4];
    J3DGXColor mTevKColor[4];
    const native::Material* mSource; // The file's record of the stages in use
    const native::Look* mLook;
    const native::Look* mShortLook;  // One stage less; null: there is none
};

// Bends a coordinate by the colours of another image.
struct J3DIndTexMtx : public J3DIndTexMtxInfo {
    J3DIndTexMtx() : J3DIndTexMtxInfo(j3dDefaultIndTexMtxInfo) {}
    Mtx3P getOffsetMtx() { return mOffsetMtx; }
    s8 getScaleExp() { return mScaleExp; }
    void setScaleExp(s8 i_scaleExp) { mScaleExp = i_scaleExp; }
};  // Size: 0x1C

class J3DIndBlock {
public:
    u8 getIndTexStageNum() const { return mUsed ? 1 : 0; }
    J3DIndTexMtx* getIndTexMtx(u32 idx) { return mUsed && idx < 3 ? &mIndTexMtx[idx] : NULL; }

    bool mUsed;
    J3DIndTexMtx mIndTexMtx[3];
};

struct J3DFog : public J3DFogInfo {
    J3DFog() : J3DFogInfo(j3dDefaultFogInfo) {}
    J3DFogInfo* getFogInfo() { return this; }
    void setType(u8 type) { mType = type; }
};

struct J3DAlphaComp {
    u32 mWord;                       // native::PixelState::alphaTest
};

// What is drawn covers what is there, or is mixed with it.
struct J3DBlend {
    bool isMix() const { return mMix; }
    void setMix(bool mix) { mMix = mix; }
    void setSrcFactor(native::Factor f) { mSrcFactor = u8(f); }
    void setDstFactor(native::Factor f) { mDstFactor = u8(f); }
    void setBlendInfo(const J3DBlendInfo& info) {
        mMix = info.mMix;
        setSrcFactor(info.mSrcFactor);
        setDstFactor(info.mDstFactor);
    }
    u32 word() const { return mMix ? native::blendWord(native::Factor(mSrcFactor), native::Factor(mDstFactor)) : native::kCover; }

    bool mMix;
    u8 mSrcFactor, mDstFactor;       // native::Factor
};

struct J3DZMode {
    bool getCompareEnable() const { return mCompareEnable; }
    void setCompareEnable(bool on) { mCompareEnable = on; }
    bool getUpdateEnable() const { return mUpdateEnable; }
    void setUpdateEnable(bool on) { mUpdateEnable = on; }
    void setZModeInfo(const J3DZModeInfo& info) {
        mCompareEnable = info.mCompareEnable;
        mFunc = u8(info.mFunc);
        mUpdateEnable = info.mUpdateEnable;
    }
    // Without the colours that are written: native::PixelState::depth.
    u32 word() const { return mCompareEnable ? native::depthWord(native::Compare(mFunc), mUpdateEnable ? native::kWriteDepth : 0) : 0; }

    bool mCompareEnable;
    bool mUpdateEnable;
    u8 mFunc;                        // native::Compare
};

// What becomes of a pixel after its colour is known.
class J3DPEBlock {
public:
    J3DFog* getFog() { return mHasFog ? &mFog : NULL; }
    J3DAlphaComp* getAlphaComp() { return mUsed ? &mAlphaComp : NULL; }
    J3DBlend* getBlend() { return mUsed ? &mBlend : NULL; }
    J3DZMode* getZMode() { return mUsed ? &mZMode : NULL; }
    void reset(const J3DPEBlock& from);

    bool mUsed;
    bool mHasFog;
    J3DAlphaComp mAlphaComp;
    J3DBlend mBlend;
    J3DZMode mZMode;
    J3DFog mFog;
};

// How a channel of the vertices' colour is lit.
struct J3DColorChan {
    void setLightMask(u8 mask) { mBits = (mBits & 0xFF) | mask << 8; }
    u8 getLightMask() const { return mBits >> 8; }

    u16 mBits;                       // native::ChannelBit
};

class J3DColorBlock {
public:
    J3DGXColor* getMatColor(u32 idx) { return mUsed ? &mMatColor[idx] : NULL; }
    J3DGXColor* getAmbColor(u32 idx) { return mUsed ? &mAmbColor[idx] : NULL; }
    u8 getColorChanNum() const { return mColorChanNum; }
    J3DColorChan* getColorChan(u32 idx) { return mUsed ? &mColorChan[idx] : NULL; }
    void setLight(u32 idx, J3DLightObj* pLight) {
        if (mUsed && idx < 2) mLight[idx] = pLight;
    }
    J3DLightObj* getLight(u32 idx) { return idx < 2 ? mLight[idx] : NULL; }
    native::Cull getCullMode() const { return mCullMode; }
    void setCullMode(native::Cull mode) { mCullMode = mode; }
    void reset(const J3DColorBlock& from);

    bool mUsed;
    u8 mColorChanNum;
    J3DColorChan mColorChan[4];
    J3DGXColor mMatColor[2];
    J3DGXColor mAmbColor[2];
    J3DLightObj* mLight[2];          // Null: the scene's own
    native::Cull mCullMode;
};

#endif /* J3DMATBLOCK_H */
