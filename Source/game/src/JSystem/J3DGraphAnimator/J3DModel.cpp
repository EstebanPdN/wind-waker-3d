#include "JSystem/JSystem.h" // IWYU pragma: keep

#include "JSystem/J3DGraphAnimator/J3DModel.h"
#include "JSystem/J3DGraphAnimator/J3DJoint.h"
#include "JSystem/J3DGraphAnimator/J3DMaterialAnm.h"
#include "JSystem/J3DGraphBase/J3DSys.h"
#include "JSystem/JKernel/JKRHeap.h"
#include "port/hd.hpp"
#include "port/host.hpp"
#include "port/visual_pose.hpp"
#include "string.h"

namespace {
// Private model flags, independent of the file's load and material flags.
constexpr u32 kVisualEnvelopes = 1u << 28;
constexpr u32 kPendingEnvelopes = 1u << 29;
}

void port::deferVisualEnvelopes(J3DModel* model) {
    if (model && model->getModelData()->getWEvlpMtxNum())
        model->onFlag(kVisualEnvelopes);
}

void J3DModel::initialize() {
    mModelData = NULL;
    mFlags = 0;
    mDiffFlag = 0;
    mCalcCallBack = NULL;
    mUserArea = 0;
    mBaseScale.x = 1.0f;
    mBaseScale.y = 1.0f;
    mBaseScale.z = 1.0f;
    MTXIdentity(mBaseTransformMtx);
    mpScaleFlagArr = NULL;
    mpEvlpScaleFlagArr = NULL;
    mpNodeMtx = NULL;
    mpWeightEnvMtx = NULL;
    mpMatPacket = NULL;
    mpShapePacket = NULL;
    mpSkinDeform = NULL;
    field_0xc4 = NULL;
    field_0xc8 = NULL;
    mpVisibilityManager = NULL;
    mPose = NULL;
    mPoseMtx = NULL;
    mPoseStep = 0;
    mPoseCount = 0;
    mStill = false;
    mShadowNormals = nullptr;
}

s32 J3DModel::entryModelData(J3DModelData* pModelData, u32 modelFlag, u32) {
    mModelData = pModelData;
    const u16 jointNum = pModelData->getJointNum();
    const u16 envelopeNum = pModelData->getWEvlpMtxNum();
    if (jointNum == 0) return J3DErrType_OutOfMemory;

    mpScaleFlagArr = new u8[jointNum];
    mpNodeMtx = new Mtx[jointNum];
    if (mpScaleFlagArr == NULL || mpNodeMtx == NULL) return J3DErrType_OutOfMemory;
    memset(mpScaleFlagArr, 1, jointNum);
    if (envelopeNum != 0) {
        mpEvlpScaleFlagArr = new u8[envelopeNum];
        mpWeightEnvMtx = new Mtx[envelopeNum];
        if (mpEvlpScaleFlagArr == NULL || mpWeightEnvMtx == NULL) return J3DErrType_OutOfMemory;
    }

    s32 ret = createShapePacket(pModelData);
    if (ret != J3DErrType_Success) return ret;
    return createMatPacket(pModelData, modelFlag);
}

s32 J3DModel::createShapePacket(J3DModelData* pModelData) {
    const u16 shapeNum = pModelData->getShapeNum();
    if (shapeNum == 0) return J3DErrType_Success;
    mpShapePacket = new J3DShapePacket[shapeNum];
    if (mpShapePacket == NULL) return J3DErrType_OutOfMemory;
    for (u16 i = 0; i < shapeNum; i++) {
        mpShapePacket[i].setShape(pModelData->getShapeNodePointer(i));
        mpShapePacket[i].setModel(this);
    }
    return J3DErrType_Success;
}

s32 J3DModel::createMatPacket(J3DModelData* pModelData, u32 flag) {
    const u16 materialNum = pModelData->getMaterialNum();
    if (materialNum == 0) return J3DErrType_Success;
    mpMatPacket = new J3DMatPacket[materialNum];
    if (mpMatPacket == NULL) return J3DErrType_OutOfMemory;

    const bool fromFile = pModelData->getModelDataType() == 1;
    const bool shared = fromFile || (flag & (J3DMdlFlag_Unk20000 | J3DMdlFlag_Unk80000));
    for (u16 i = 0; i < materialNum; i++) {
        J3DMaterial* material = pModelData->getMaterialNodePointer(i);
        J3DShapePacket* shapePacket = getShapePacket(material->getShape()->getIndex());
        J3DMatPacket& packet = mpMatPacket[i];
        packet.setMaterial(material);
        packet.setInitShapePacket(shapePacket);
        packet.addShapePacket(shapePacket);
        packet.setTexture(pModelData->getTexture());
        packet.setMaterialID(material->mDiffFlag);
        if (fromFile) packet.lock();
        if (shared) {
            if (material->newSharedSurface() != J3DErrType_Success) return J3DErrType_OutOfMemory;
            packet.setSurface(material->getSharedSurface());
        } else {
            packet.setSurface(new J3DSurface(J3DSurface::PART_ALL));
            if (packet.getSurface() == NULL) return J3DErrType_OutOfMemory;
        }
    }
    return J3DErrType_Success;
}

s32 J3DModel::newDiffSurfaces(u32 diffFlag) {
    mDiffFlag = diffFlag;
    for (u16 i = 0; i < mModelData->getShapeNum(); i++) {
        s32 ret = getShapePacket(i)->newDiffSurface(diffFlag);
        if (ret != J3DErrType_Success) return ret;
    }
    return J3DErrType_Success;
}

void J3DModel::lock() {
    for (u16 i = 0; i < mModelData->getMaterialNum(); i++) mpMatPacket[i].lock();
}

void J3DModel::unlock() {
    for (u16 i = 0; i < mModelData->getMaterialNum(); i++) mpMatPacket[i].unlock();
}

void J3DModel::calcMaterial() {
    j3dSys.setModel(this);
    j3dSys.setTexture(mModelData->getTexture());
    for (u16 i = 0; i < mModelData->getMaterialNum(); i++) {
        j3dSys.setMatPacket(&mpMatPacket[i]);
        J3DMaterial* material = mModelData->getMaterialNodePointer(i);
        if (material->getMaterialAnm() != NULL) material->getMaterialAnm()->calc(material);
        material->calc();
    }
}

void J3DModel::diff() {
    for (u16 i = 0; i < mModelData->getMaterialNum(); i++) {
        j3dSys.setMatPacket(&mpMatPacket[i]);
        mModelData->getMaterialNodePointer(i)->diff(mDiffFlag);
    }
}

s32 J3DModel::setSkinDeform(J3DSkinDeform* pSkinDeform, u32 flags) {
    mpSkinDeform = pSkinDeform;
    offFlag(J3DMdlFlag_SkinPosCpu | J3DMdlFlag_SkinNrmCpu);
    if (pSkinDeform == NULL) return 5;
    if (!(flags & 2)) onFlag(J3DMdlFlag_SkinPosCpu);
    if (!(flags & 4)) onFlag(J3DMdlFlag_SkinNrmCpu);
    return J3DErrType_Success;
}

void J3DModel::calcAnmMtx() {
    j3dSys.setModel(this);
    J3DMtxCalc* calc = mModelData->getBasicMtxCalc();
    j3dSys.setCurrentMtxCalc(calc);
    if (checkFlag(J3DMdlFlag_Unk00002)) calc->init(j3dDefaultScale, j3dDefaultMtx);
    else calc->init(mBaseScale, mBaseTransformMtx);
    calc->recursiveCalc(mModelData->getRootNode());
    mPose = NULL;
}

// The original multiplied each joint by its place in the model at rest for every weight; there are far more weights
// than joints, so here each product is made once.
void J3DModel::calcWeightEnvelopeMtx() {
    offFlag(kPendingEnvelopes);
    const u16 envelopeNum = mModelData->getWEvlpMtxNum();
    if (envelopeNum == 0) return;
    enum { SPARE = 192 };
    static Mtx spare[SPARE];
    static u8 made[SPARE];
    memset(made, 0, sizeof(made));

    const u16* joint = mModelData->getWEvlpMixMtxIndex();
    const f32* weight = mModelData->getWEvlpMixWeight();
    for (u16 i = 0; i < envelopeNum; i++) {
        // In registers: a sum in memory waits for the one before it, twelve times for each weight.
        f32 s0 = 0.0f, s1 = 0.0f, s2 = 0.0f, s3 = 0.0f, s4 = 0.0f, s5 = 0.0f;
        f32 s6 = 0.0f, s7 = 0.0f, s8 = 0.0f, s9 = 0.0f, s10 = 0.0f, s11 = 0.0f;
        u8 even = 1;
        for (u8 j = mModelData->getWEvlpMixMtxNum(i); j != 0; j--, joint++, weight++) {
            const u16 no = *joint;
            // Only the uncached path uses this temporary. MTXConcat writes
            // all twelve words, so avoid a 48-byte clear on every weight.
            [[gnu::uninitialized]] Mtx other;
            const f32* m;
            if (no < SPARE) {
                if (!made[no]) {
                    MTXConcat(mpNodeMtx[no], mModelData->getInvJointMtx(no), spare[no]);
                    made[no] = 1;
                }
                m = spare[no][0];
            } else {
                MTXConcat(mpNodeMtx[no], mModelData->getInvJointMtx(no), other);
                m = other[0];
            }
            const f32 w = *weight;
            s0 += m[0] * w; s1 += m[1] * w; s2 += m[2] * w; s3 += m[3] * w;
            s4 += m[4] * w; s5 += m[5] * w; s6 += m[6] * w; s7 += m[7] * w;
            s8 += m[8] * w; s9 += m[9] * w; s10 += m[10] * w; s11 += m[11] * w;
            even &= mpScaleFlagArr[no];
        }
        f32* const to = mpWeightEnvMtx[i][0];
        to[0] = s0; to[1] = s1; to[2] = s2; to[3] = s3;
        to[4] = s4; to[5] = s5; to[6] = s6; to[7] = s7;
        to[8] = s8; to[9] = s9; to[10] = s10; to[11] = s11;
        mpEvlpScaleFlagArr[i] = even;
    }
    mPose = NULL;
}

void J3DModel::update() {
    calc();
    entry();
}

void J3DModel::calc() {
    j3dSys.setModel(this);
    if (mpVisibilityManager != NULL) mpVisibilityManager->setVisibility(mModelData);
    if (field_0xc4 != NULL) field_0xc4->calc(this);
    if (field_0xc8 != NULL) field_0xc8->calc(this);
    calcAnmMtx();
    // The game culls after execute. A culled model can discard this pose's
    // weights when the next joint update arrives. Skinning and model-level
    // callbacks may read them immediately and retain the original order.
    if (checkFlag(kVisualEnvelopes) && !mpSkinDeform && !mCalcCallBack && !field_0xc4 && !field_0xc8)
        onFlag(kPendingEnvelopes);
    else
        calcWeightEnvelopeMtx();
    if (mpSkinDeform != NULL) mpSkinDeform->deform(this);
    if (mCalcCallBack != NULL) mCalcCallBack(this, 0);
}

void J3DModel::entry() {
    hd::tint(*mModelData->getBinary());
    j3dSys.setModel(this);
    j3dSys.setTexture(mModelData->getTexture());
    for (u16 i = 0; i < mModelData->getJointNum(); i++) {
        J3DJoint* joint = mModelData->getJointNodePointer(i);
        if (joint->getMesh() != NULL) joint->entryIn();
    }
}

// Further than this in one step: it was put somewhere else, it did not move there.
static const f32 l_jumpDistance = 500.0f;

const render::Pose* J3DModel::pose() {
    const u32 step = render::step();
    if (mPose != NULL && mPoseStep == step) return mPose;
    if (checkFlag(kPendingEnvelopes)) calcWeightEnvelopeMtx();

    const u16 jointNum = mModelData->getJointNum();
    const u16 envelopeNum = mModelData->getWEvlpMtxNum();
    const u16 count = jointNum + envelopeNum;
    bool even = true;
    for (u16 i = 0; i < jointNum; i++) even &= mpScaleFlagArr[i] != 0;

    u8* memory = (u8*)render::keepBytes(sizeof(render::Pose) + count * sizeof(render::Matrix) + (even ? 0 : count));
    if (memory == NULL) return NULL;
    render::Pose* pose = (render::Pose*)memory;
    render::Matrix* now = (render::Matrix*)(pose + 1);

    if (checkFlag(J3DMdlFlag_Unk00002)) {
        Mtx base;
        MTXCopy(mBaseTransformMtx, base);
        for (int i = 0; i < 3; i++) {
            base[i][0] *= mBaseScale.x;
            base[i][1] *= mBaseScale.y;
            base[i][2] *= mBaseScale.z;
        }
        for (u16 i = 0; i < jointNum; i++) MTXConcat(base, mpNodeMtx[i], now[i].m);
        for (u16 i = 0; i < envelopeNum; i++) MTXConcat(base, mpWeightEnvMtx[i], now[jointNum + i].m);
    } else {
        memcpy(now, mpNodeMtx, jointNum * sizeof(Mtx));
        if (envelopeNum != 0) memcpy(now + jointNum, mpWeightEnvMtx, envelopeNum * sizeof(Mtx));
    }

    // One model that shows several things in one step is not followed from step to step.
    const bool again = mPoseStep == step && mPoseCount != 0;
    const render::Matrix* before = NULL;
    if (!again && mPoseMtx != NULL && mPoseStep + 1 == step && mPoseCount == count) {
        const f32 x = now->m[0][3] - mPoseMtx->m[0][3];
        const f32 y = now->m[1][3] - mPoseMtx->m[1][3];
        const f32 z = now->m[2][3] - mPoseMtx->m[2][3];
        if (x * x + y * y + z * z < l_jumpDistance * l_jumpDistance) before = mPoseMtx;
    }

    pose->now = now;
    pose->before = before;
    pose->even = NULL;
    if (!even) {
        // The original asked the joints' marks also for weighted matrices, by the number of the weighted one.
        u8* marks = (u8*)(now + count);
        for (u16 i = 0; i < jointNum; i++) marks[i] = mpScaleFlagArr[i];
        for (u16 i = 0; i < envelopeNum; i++) marks[jointNum + i] = i < jointNum ? mpScaleFlagArr[i] : 0;
        pose->even = marks;
    }
    pose->count = count;
    pose->eye = checkFlag(J3DMdlFlag_Unk00001);
    pose->bent = isCpuSkinningOn();
    pose->still = mStill;
    pose->shadowNormals = mStill && render::gHdTry == 49 ? mShadowNormals : nullptr;
    pose->stamp = 0;
    pose->made = 0;

    mPose = pose;
    mPoseMtx = again ? NULL : now;
    mPoseStep = step;
    mPoseCount = count;
    return pose;
}
