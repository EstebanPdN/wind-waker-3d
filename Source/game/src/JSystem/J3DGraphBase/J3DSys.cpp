#include "JSystem/JSystem.h" // IWYU pragma: keep

#include "JSystem/J3DGraphBase/J3DSys.h"

J3DSys j3dSys;
Mtx J3DSys::mCurrentMtx;
Vec J3DSys::mCurrentS;
Vec J3DSys::mParentS;

J3DSys::J3DSys() {
    MTXIdentity(mViewMtx);
    mCurrentMtxCalc = NULL;
    mModel = NULL;
    mMatPacket = NULL;
    for (int i = 0; i < J3DSysDrawBuf_MAX; i++) mDrawBuffer[i] = NULL;
    mTexture = NULL;
    for (int i = 0; i < 2; i++) {
        mSceneLight[i].there = false;
        mSceneLight[i].kept = NULL;
    }
    mSceneLightStamp = 0;
    mWrites = WRITES_OWN;
}

void J3DSys::setSceneLight(int no, const render::Light& light) {
    mSceneLight[no].value = light;
    mSceneLight[no].there = true;
    mSceneLight[no].kept = NULL;
    mSceneLightStamp++;
}

const render::Light* J3DSys::keepSceneLight(int no) {
    SceneLight& light = mSceneLight[no];
    if (!light.there) return NULL;
    if (light.kept == NULL || light.step != render::step()) {
        render::Light* kept = render::keep<render::Light>();
        if (kept != NULL) *kept = light.value;
        light.kept = kept;
        light.step = render::step();
    }
    return light.kept;
}
