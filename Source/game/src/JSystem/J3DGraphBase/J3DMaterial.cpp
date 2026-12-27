#include "JSystem/JSystem.h" // IWYU pragma: keep

#include "JSystem/J3DGraphBase/J3DMaterial.h"
#include "JSystem/J3DGraphBase/J3DSys.h"
#include "JSystem/JKernel/JKRHeap.h"
#include "string.h"

// ---- Parts ----

void J3DTexGenBlock::calc() {
    for (u32 i = 0; i < 8; i++)
        if (mTexMtx[i] != NULL) mTexMtx[i]->calc();
}

void J3DTexGenBlock::reset(const J3DTexGenBlock& from) {
    mTexGenNum = from.mTexGenNum;
    for (u32 i = 0; i < 8; i++) {
        mTexCoord[i] = from.mTexCoord[i];
        if (mTexMtx[i] != NULL && from.mTexMtx[i] != NULL) *mTexMtx[i] = *from.mTexMtx[i];
    }
}

void J3DTevBlock::reset(const J3DTevBlock& from) {
    mTevStageNum = from.mTevStageNum;
    memcpy(mTexNo, from.mTexNo, sizeof(mTexNo));
    for (u32 i = 0; i < 4; i++) {
        mTevColor[i] = from.mTevColor[i];
        mTevKColor[i] = from.mTevKColor[i];
    }
    mSource = from.mSource;
    mLook = from.mLook;
    mShortLook = from.mShortLook;
}

void J3DPEBlock::reset(const J3DPEBlock& from) {
    if (from.mHasFog) mFog = from.mFog;
    if (from.mUsed) {
        mAlphaComp = from.mAlphaComp;
        mBlend = from.mBlend;
        mZMode = from.mZMode;
    }
}

// The sides that are drawn stay as they are, as in the original.
void J3DColorBlock::reset(const J3DColorBlock& from) {
    mColorChanNum = from.mColorChanNum;
    for (u32 i = 0; i < 4; i++) mColorChan[i] = from.mColorChan[i];
    for (u32 i = 0; i < 2; i++) {
        mMatColor[i] = from.mMatColor[i];
        mAmbColor[i] = from.mAmbColor[i];
    }
}

// ---- The material ----

void J3DMaterial::initialize() {
    mNext = NULL;
    mShape = NULL;
    mJoint = NULL;
    mMaterialMode = 1;
    mIndex = -1;
    mKind = KIND_NORMAL;
    mDiffFlag = 0;
    mColorBlock = J3DColorBlock();
    mTexGenBlock = J3DTexGenBlock();
    mTevBlock = J3DTevBlock();
    mIndBlock = J3DIndBlock();
    mPEBlock = J3DPEBlock();
    mpOrigMaterial = NULL;
    mMaterialAnm = NULL;
    mSharedSurface = NULL;
}

static GXColor colorOf(const u8* c) {
    GXColor color = {c[0], c[1], c[2], c[3]};
    return color;
}

void J3DMaterial::load(const void* file, const native::Material& source, u16 index, Kind kind, bool indirect) {
    const u8* start = (const u8*)file;
    const bool open = kind != KIND_LOCKED;
    mMaterialMode = source.mode;
    mIndex = index;
    mKind = kind;

    mColorBlock.mUsed = open;
    mColorBlock.mColorChanNum = source.channelCount;
    for (u32 i = 0; i < 4; i++) mColorBlock.mColorChan[i].mBits = source.channel[i];
    mColorBlock.mMatColor[0] = colorOf(source.materialColor);
    mColorBlock.mMatColor[1] = mColorBlock.mMatColor[0];
    mColorBlock.mAmbColor[0] = colorOf(source.ambientColor);
    mColorBlock.mAmbColor[1] = mColorBlock.mAmbColor[0];
    mColorBlock.mCullMode = source.hidden ? native::Cull::Both : native::Cull(source.pixel.cull);

    mTevBlock.mUsed = open;
    mTevBlock.mTevStageNum = source.stageCount;
    for (u32 i = 0; i < 8; i++) mTevBlock.mTexNo[i] = source.image[i];
    for (u32 i = 0; i < 4; i++) {
        const s16* c = source.color[i];
        GXColorS10 color = {c[0], c[1], c[2], c[3]};
        mTevBlock.mTevColor[i] = color;
        mTevBlock.mTevKColor[i] = colorOf(source.konst[i]);
    }
    mTevBlock.mSource = &source;
    mTevBlock.mLook = (const native::Look*)(start + source.look);
    mTevBlock.mShortLook = source.shortLook ? (const native::Look*)(start + source.shortLook) : NULL;

    // Which matrix a coordinate goes through is known for the ones a look uses; no others matter.
    mTexGenBlock.mTexGenNum = source.coordinateCount;
    for (int i = 0; i < 2; i++) {
        const native::Look* look = i == 0 ? mTevBlock.mLook : mTevBlock.mShortLook;
        if (look == NULL) continue;
        for (int j = 0; j < 3; j++) {
            const native::LookCoordinate& c = look->coordinate[j];
            if (c.source < 8 && c.matrix < 8) mTexGenBlock.mTexCoord[c.source].setTexMtxNo(c.matrix);
        }
    }
    for (u32 i = 0; i < 8; i++)
        if (source.matrix[i] != 0) mTexGenBlock.mTexMtx[i] = new J3DTexMtx(*(const J3DTexMtxInfo*)(start + source.matrix[i]));

    mIndBlock.mUsed = open && indirect && source.warpMatrix != 0;
    if (mIndBlock.mUsed)
        for (u32 i = 0; i < 3; i++) *(J3DIndTexMtxInfo*)&mIndBlock.mIndTexMtx[i] = ((const J3DIndTexMtxInfo*)(start + source.warpMatrix))[i];

    mPEBlock.mUsed = open;
    mPEBlock.mHasFog = open;
    *mPEBlock.mFog.getFogInfo() = *(const J3DFogInfo*)&source.fog;
    mPEBlock.mAlphaComp.mWord = source.pixel.alphaTest;
    mPEBlock.mBlend.mMix = source.pixel.blend != native::kNoBlend;
    mPEBlock.mBlend.mSrcFactor = source.blendState & 15;
    mPEBlock.mBlend.mDstFactor = source.blendState >> 4;
    mPEBlock.mZMode.mCompareEnable = (source.depthState & native::DepthTest) != 0;
    mPEBlock.mZMode.mUpdateEnable = (source.depthState & native::DepthWrite) != 0;
    mPEBlock.mZMode.mFunc = source.depthState & 7;
}

void J3DMaterial::calc() {
    if (mKind != KIND_LOCKED) mTexGenBlock.calc();
}

void J3DMaterial::takeSurface() {
    J3DMatPacket* packet = j3dSys.getMatPacket();
    if (mKind != KIND_NORMAL || packet->isLocked()) return;
    packet->mDiffFlag = mDiffFlag;
    packet->mpTexture = j3dSys.getTexture();
    packet->getSurface()->take(*this, j3dSys.getTexture());
}

void J3DMaterial::diff(u32) {
    J3DMatPacket* packet = j3dSys.getMatPacket();
    if (mKind == KIND_LOCKED || !packet->isEnabled_Diff()) return;
    packet->getInitShapePacket()->getSurface()->take(*this, j3dSys.getTexture(), packet->getSurface());
}

void J3DMaterial::copy(const J3DMaterial* from) {
    mColorBlock.reset(from->mColorBlock);
    mTexGenBlock.reset(from->mTexGenBlock);
    mTevBlock.reset(from->mTevBlock);
    if (mIndBlock.mUsed && from->mIndBlock.mUsed) mIndBlock = from->mIndBlock;
    mPEBlock.reset(from->mPEBlock);
}

void J3DMaterial::reset() {
    if (mKind != KIND_NORMAL || !(mDiffFlag & 0x80000000)) return;
    mDiffFlag &= ~0x80000000;
    mMaterialMode = mpOrigMaterial->mMaterialMode;
    mMaterialAnm = NULL;
    copy(mpOrigMaterial);
}

void J3DMaterial::change() {
    if (mKind != KIND_NORMAL || (mDiffFlag & 0xC0000000)) return;
    mDiffFlag |= 0x80000000;
    mMaterialAnm = NULL;
}

J3DError J3DMaterial::newSharedSurface() {
    if (mSharedSurface == NULL) mSharedSurface = new J3DSurface(J3DSurface::PART_ALL);
    return mSharedSurface != NULL ? J3DErrType_Success : J3DErrType_OutOfMemory;
}
