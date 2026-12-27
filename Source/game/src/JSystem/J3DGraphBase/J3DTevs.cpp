#include "JSystem/JSystem.h" // IWYU pragma: keep

#include "JSystem/J3DGraphBase/J3DTevs.h"
#include "JSystem/J3DGraphBase/J3DTexture.h"
#include "JSystem/J3DGraphBase/J3DTransform.h"
#include "JSystem/JKernel/JKRHeap.h"

const J3DLightInfo j3dDefaultLightInfo = {
    {0.0f, 0.0f, 0.0f},
    {0.0f, -1.0f, 0.0f},
    {0xFF, 0xFF, 0xFF, 0xFF},
    {1.0f, 0.0f, 0.0f},
    {1.0f, 0.0f, 0.0f},
};

const J3DTexMtxInfo j3dDefaultTexMtxInfo = {
    0x01, 0x00, {0xFF, 0xFF},
    {0.0f, 0.0f, 0.0f},
    {1.0f, 1.0f, 0, 0.0f, 0.0f},
    {
        {1.0f, 0.0f, 0.0f, 0.0f},
        {0.0f, 1.0f, 0.0f, 0.0f},
        {0.0f, 0.0f, 1.0f, 0.0f},
        {0.0f, 0.0f, 0.0f, 1.0f},
    },
};

const J3DIndTexMtxInfo j3dDefaultIndTexMtxInfo = {
    {
        {0.5f, 0.0f, 0.0f},
        {0.0f, 0.5f, 0.0f},
    },
    1,
};

const J3DFogInfo j3dDefaultFogInfo = {
    0, 0, 0x140,
    0.0f, 0.0f, 0.1f, 10000.0f,
    {0xFF, 0xFF, 0xFF, 0x00},
    {},
};

bool J3DTexMtx::isWorld() const {
    switch (mInfo & 0x7F) {
    case J3DTexMtxMode_ProjmapBasic:
    case J3DTexMtxMode_Unknown5:
    case J3DTexMtxMode_Projmap:
    case J3DTexMtxMode_EnvmapOldEffectMtx:
    case J3DTexMtxMode_EnvmapEffectMtx:
        return true;
    }
    return false;
}

void J3DTexMtx::calc() {
    // From places and normals between -1 and 1 to an image, for the newer and the older kind of matrix.
    static const Mtx half = {
        {0.5f, 0.0f, 0.5f, 0.0f},
        {0.0f, -0.5f, 0.5f, 0.0f},
        {0.0f, 0.0f, 1.0f, 0.0f},
    };
    static const Mtx halfOld = {
        {0.5f, 0.0f, 0.0f, 0.5f},
        {0.0f, -0.5f, 0.0f, 0.5f},
        {0.0f, 0.0f, 1.0f, 0.0f},
    };
    const bool maya = (mInfo & 0x80) != 0;
    bool effect = true;
    Mtx m;
    switch (mInfo & 0x7F) {
    case J3DTexMtxMode_Envmap:
        effect = false;
        // fallthrough
    case J3DTexMtxMode_Projmap:
    case J3DTexMtxMode_ViewProjmap:
    case J3DTexMtxMode_EnvmapEffectMtx:
        if (maya) J3DGetTextureMtxMaya(mSRT, m);
        else J3DGetTextureMtx(mSRT, mCenter, m);
        MTXConcat(m, half, m);
        break;
    case J3DTexMtxMode_EnvmapOld:
        effect = false;
        // fallthrough
    case J3DTexMtxMode_EnvmapOldEffectMtx:
        if (maya) J3DGetTextureMtxMayaOld(mSRT, m);
        else J3DGetTextureMtxOld(mSRT, mCenter, m);
        MTXConcat(m, halfOld, m);
        break;
    case J3DTexMtxMode_ProjmapBasic:
    case J3DTexMtxMode_ViewProjmapBasic:
    case J3DTexMtxMode_Unknown4:
    case J3DTexMtxMode_Unknown5:
        if (maya) J3DGetTextureMtxMayaOld(mSRT, m);
        else J3DGetTextureMtxOld(mSRT, mCenter, m);
        break;
    default:
        effect = false;
        if (maya) J3DGetTextureMtxMayaOld(mSRT, m);
        else J3DGetTextureMtxOld(mSRT, mCenter, m);
        break;
    }
    if (effect) J3DMtxProjConcat(m, mEffectMtx, mMtx);
    else MTXCopy(m, mMtx);
}

J3DTexture::J3DTexture(u16 num, const ResTIMG* res) : mNum(num), mpRes(NULL) {
    if (num == 0) return;
    mpRes = new const ResTIMG*[num];
    if (mpRes == NULL) {
        mNum = 0;
        return;
    }
    for (u16 i = 0; i < num; i++) mpRes[i] = &res[i];
}
