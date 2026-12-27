#ifndef J3DSYS_H
#define J3DSYS_H

#include "JSystem/J3DAssert.h"
#include "JSystem/JUtility/JUTAssert.h"
#include "dolphin/mtx/mtx.h"
#include "dolphin/types.h"
#include "render/render.hpp"

enum J3DError {
    J3DErrType_Success = 0,
    J3DErrType_Locked = 2,
    J3DErrType_OutOfMemory = 4,
};

enum J3DSysDrawBuf {
    /* 0x0 */ J3DSysDrawBuf_Opa,
    /* 0x1 */ J3DSysDrawBuf_Xlu,
    /* 0x2 */ J3DSysDrawBuf_MAX,
};

class J3DMtxCalc;
class J3DModel;
class J3DMatPacket;
class J3DDrawBuffer;
class J3DTexture;

// What the model library works with at the moment.
struct J3DSys {
public:
    J3DSys();

    MtxP getViewMtx() { return mViewMtx; }
    void setViewMtx(const Mtx m) { MTXCopy(m, mViewMtx); }

    void setModel(J3DModel* pModel) {
        J3D_ASSERT_NULLPTR(200, pModel);
        mModel = pModel;
    }
    J3DModel* getModel() { return mModel; }
    void setMatPacket(J3DMatPacket* pPacket) { mMatPacket = pPacket; }
    J3DMatPacket* getMatPacket() { return mMatPacket; }

    void setCurrentMtxCalc(J3DMtxCalc* pCalc) { mCurrentMtxCalc = pCalc; }
    J3DMtxCalc* getCurrentMtxCalc() { return mCurrentMtxCalc; }

    void setTexture(J3DTexture* pTex) { mTexture = pTex; }
    J3DTexture* getTexture() { return mTexture; }

    // Type 0: Opa Buffer
    // Type 1: Xlu Buffer
    void setDrawBuffer(J3DDrawBuffer* buffer, int type) {
        J3D_ASSERT_RANGE(114, type >= 0 && type < J3DSysDrawBuf_MAX);
        mDrawBuffer[type] = buffer;
    }
    J3DDrawBuffer* getDrawBuffer(int type) {
        J3D_ASSERT_RANGE(121, type >= 0 && type < J3DSysDrawBuf_MAX);
        return mDrawBuffer[type];
    }

    // The scene's lights, for materials that do not bring their own: 0 the main one, 1 the nearest other.
    void setSceneLight(int no, const render::Light& light);
    const render::Light* keepSceneLight(int no); // In the memory of the step being drawn
    u32 getSceneLightStamp() const { return mSceneLightStamp; } // A new number each time one is set

    // What the materials drawn from now on write, whatever they say themselves: how eyes are seen through hair.
    enum Writes : u8 {
        WRITES_OWN,
        WRITES_COLOR,                // Not the picture's alpha
        WRITES_ALPHA,                // Only that
        WRITES_OVER_MASK,            // Not the alpha, and it holds where the eyes are to be seen
        WRITES_LIGHT,                // Only the alpha, and there what the HD mode notes of an opaque material's light
        WRITES_UNMASK,               // Only the alpha, and only where mDoExt_eyeLightPacket marked the eyes; the marks go
    };
    void setWrites(Writes writes) { mWrites = writes; }
    Writes getWrites() const { return mWrites; }

    static Mtx mCurrentMtx;
    static Vec mCurrentS;
    static Vec mParentS;

    Mtx mViewMtx;
    J3DMtxCalc* mCurrentMtxCalc;
    J3DModel* mModel;
    J3DMatPacket* mMatPacket;
    J3DDrawBuffer* mDrawBuffer[J3DSysDrawBuf_MAX];
    J3DTexture* mTexture;

private:
    struct SceneLight {
        render::Light value;
        const render::Light* kept;
        u32 step;
        bool there;
    };
    SceneLight mSceneLight[2];
    u32 mSceneLightStamp;
    Writes mWrites;
};

extern J3DSys j3dSys;

#endif /* J3DSYS_H */
