#ifndef J3DMODEL_H
#define J3DMODEL_H

#include "JSystem/J3DGraphAnimator/J3DSkinDeform.h"
#include "JSystem/J3DGraphBase/J3DPacket.h"
#include "dolphin/mtx/mtx.h"
#include "dolphin/types.h"
#include "render/render.hpp"

class J3DModelData;

enum J3DMdlFlag {
    /* 0x00001 */ J3DMdlFlag_Unk00001 = 0x1, // The joints lead in front of the eye, not to the world
    /* 0x00002 */ J3DMdlFlag_Unk00002 = 0x2, // The joints are counted from the model's base
    /* 0x00004 */ J3DMdlFlag_SkinPosCpu = 0x4, // With SkinNrmCpu: image coordinates follow the bent vertices
    /* 0x00008 */ J3DMdlFlag_SkinNrmCpu = 0x8,
    /* 0x20000 */ J3DMdlFlag_Unk20000 = 0x20000, // The packets use the materials' shared surfaces
    /* 0x40000 */ J3DMdlFlag_Unk40000 = 0x40000,
    /* 0x80000 */ J3DMdlFlag_Unk80000 = 0x80000, // The same, made beforehand
};

typedef void (*J3DCalcCallBack)(J3DModel*, u32 timing);

class J3DAnmVisibilityFull;
class J3DMatPacket;
class J3DShapePacket;

class J3DVisibilityManager {
public:
    J3DVisibilityManager(J3DAnmVisibilityFull* visibility) {
        mAnmVisibility = visibility;
        mbActive = 1;
    }
    virtual ~J3DVisibilityManager() {}
    virtual void setVisibility(J3DModelData*);

    J3DAnmVisibilityFull* mAnmVisibility;
    int mbActive;
};

class J3DUnkCallBack {
public:
    virtual void calc(J3DModel*);
};

// An object made from a model's data: where its joints are, and its packets.
class J3DModel {
public:
    J3DModel() { initialize(); }

    void initialize();
    s32 entryModelData(J3DModelData*, u32 modelFlag, u32);
    s32 createShapePacket(J3DModelData*);
    s32 createMatPacket(J3DModelData*, u32);
    s32 newDiffSurfaces(u32 diffFlag); // This object's own differences from the shared surfaces
    void lock();
    void unlock();
    void diff();
    s32 setSkinDeform(J3DSkinDeform*, u32);
    void calcAnmMtx();
    void calcWeightEnvelopeMtx();
    MtxP getAnmMtx(int idx) { return mpNodeMtx[idx]; }
    void setAnmMtx(int idx, Mtx mtx) {
        MTXCopy(mtx, mpNodeMtx[idx]);
        mPose = NULL;
    }
    MtxP getWeightAnmMtx(int idx) { return mpWeightEnvMtx[idx]; }
    void setWeightAnmMtx(int idx, Mtx mtx) {
        MTXCopy(mtx, mpWeightEnvMtx[idx]);
        mPose = NULL;
    }

    // Where the joints are, for the step being drawn. Null when that step's memory is full.
    const render::Pose* pose();
    // It shows something else now, or was put somewhere else: no way leads there from where it was.
    void forgetPose() { mPoseMtx = NULL; }

    virtual void update();
    virtual void entry();
    virtual void calc();
    virtual void calcMaterial();
    virtual void viewCalc() {}       // The renderer brings the world in front of the eye
    virtual ~J3DModel() {}

    J3DModelData* getModelData() { return mModelData; }
    void setModelData(J3DModelData* modelData) { mModelData = modelData; }

    void onFlag(u32 flag) { mFlags |= flag; }
    void offFlag(u32 flag) { mFlags &= ~flag; }
    bool checkFlag(u32 flag) const { return (mFlags & flag) ? true : false; }
    bool isCpuSkinningOn() const { return (mFlags & J3DMdlFlag_SkinPosCpu) && (mFlags & J3DMdlFlag_SkinNrmCpu); }

    Mtx& getBaseTRMtx() { return mBaseTransformMtx; }
    void setBaseTRMtx(Mtx m) { MTXCopy(m, mBaseTransformMtx); }
    u32 getMtxCalcMode() { return mFlags & 0x03; }
    u8 getScaleFlag(int idx) const { return mpScaleFlagArr[idx]; }
    void setScaleFlag(int idx, u8 param_1) { mpScaleFlagArr[idx] = param_1; }
    u8 getEnvScaleFlag(int idx) const { return mpEvlpScaleFlagArr[idx]; }
    J3DMatPacket* getMatPacket(u16 idx) { return &mpMatPacket[idx]; }
    J3DShapePacket* getShapePacket(u16 idx) { return &mpShapePacket[idx]; }
    Vec* getBaseScale() { return &mBaseScale; }
    void setBaseScale(const Vec& scale) { mBaseScale = scale; }
    void setUserArea(uintptr_t area) { mUserArea = area; }
    uintptr_t getUserArea() const { return mUserArea; }
    void setVisibilityManager(J3DVisibilityManager* manager) { mpVisibilityManager = manager; }
    J3DSkinDeform* getSkinDeform() { return mpSkinDeform; }

private:
    J3DModelData* mModelData;
    u32 mFlags;
    u32 mDiffFlag;
    J3DCalcCallBack mCalcCallBack;
    uintptr_t mUserArea;
    Vec mBaseScale;
    Mtx mBaseTransformMtx;
    u8* mpScaleFlagArr;              // For each joint, 1: only turned, moved and sized evenly
    u8* mpEvlpScaleFlagArr;
    Mtx* mpNodeMtx;
    Mtx* mpWeightEnvMtx;
    J3DMatPacket* mpMatPacket;
    J3DShapePacket* mpShapePacket;
    J3DSkinDeform* mpSkinDeform;
    J3DUnkCallBack* field_0xc4;
    J3DUnkCallBack* field_0xc8;
    J3DVisibilityManager* mpVisibilityManager;

    const render::Pose* mPose;       // Null: the joints moved since it was made
    const render::Matrix* mPoseMtx;  // The matrices drawn last, with their number and step
    u32 mPoseStep;
    u16 mPoseCount;
public:
    bool mStill;                     // A room itself: it never moves (render::Pose::still)
    const void** mShadowNormals;     // Optional room-owned streams, indexed by shape.
};

#endif /* J3DMODEL_H */
