#ifndef J3DJOINTTREE_H
#define J3DJOINTTREE_H

#include "JSystem/J3DGraphAnimator/J3DJoint.h"
#include "dolphin/types.h"
#include "global.h"
#include "helpers/endian.h"

class JUTNameTab;

// INF1 disc data, stored big-endian (phase 4; Dusklight's J3DJointTree.h declares the same).
struct J3DModelHierarchy {
    /* 0x0 */ BE(u16) mType; // TODO enum
    /* 0x2 */ BE(u16) mValue;

    inline u16 getValue() const { return mValue; }
};

class J3DMaterialTable;

// The matrices the source's vertices name: a joint each, then the weighted ones.
struct J3DDrawMtxData {
    /* 0x0 */ u16 mEntryNum;
    /* 0x2 */ u16 mDrawFullWgtMtxNum;
    /* 0x4 */ const u8* mDrawMtxFlag;
    /* 0x8 */ const u16* mDrawMtxIndex;
};  // Size: 0xC

class J3DShapeTable;
class J3DShape;

class J3DJointTree {
public:
    J3DJointTree() { clear(); }
    void clear();
    void makeHierarchy(J3DNode*, const J3DModelHierarchy**, J3DMaterialTable*, J3DShape**);

    virtual ~J3DJointTree() {}

    J3DDrawMtxData * getDrawMtxData() { return &mDrawMtxData; }
    u16 getWEvlpMtxNum() const { return mWEvlpMtxNum; }
    u8 getWEvlpMixMtxNum(u16 idx) const { return mWEvlpMixMtxNum[idx]; }
    const u16* getWEvlpMixMtxIndex() { return mWEvlpMixMtxIndex; }
    const f32* getWEvlpMixWeight() { return mWEvlpMixWeight; }
    u16 getDrawFullWgtMtxNum() const { return mDrawMtxData.mDrawFullWgtMtxNum; }
    u16 getJointNum() const { return mJointNum; }
    u16 getDrawMtxNum() const { return mDrawMtxData.mEntryNum; }
    u8 getDrawMtxFlag(u16 idx) const { return mDrawMtxData.mDrawMtxFlag[idx]; }
    u16 getDrawMtxIndex(u16 idx) const { return mDrawMtxData.mDrawMtxIndex[idx]; }
    JUTNameTab* getJointName() const { return mJointName; }
    const J3DModelHierarchy* getHierarchy() const { return mHierarchy; }
    void setHierarchy(const J3DModelHierarchy* hierarchy) { mHierarchy = hierarchy; }
    void setBasicMtxCalc(J3DMtxCalc* calc) { mBasicMtxCalc = calc; }
    J3DJoint* getRootNode() { return mRootNode; }
    J3DJoint* getJointNodePointer(u16 idx) const { return mJointNodePointer[idx]; }
    J3DMtxCalc* getBasicMtxCalc() { return mBasicMtxCalc; }
    const Mtx& getInvJointMtx(int idx) { return mInvJointMtx[idx]; }
    u32 getModelDataType() const { return mModelDataType; }
    void setModelDataType(u32 type) { mModelDataType = type; }
    bool checkFlag(u32 flag) { return mFlags & flag; }
    void setFlag(u32 flag) { mFlags = flag; }

private:
    friend struct J3DFileReader;

    /* 0x04 */ const J3DModelHierarchy* mHierarchy;
    /* 0x08 */ u32 mFlags;
    /* 0x0C */ u32 mModelDataType;
    /* 0x10 */ J3DJoint* mRootNode;
    /* 0x14 */ J3DMtxCalc* mBasicMtxCalc;
    /* 0x18 */ u16 mJointNum;
    /* 0x1C */ J3DJoint** mJointNodePointer;
    /* 0x20 */ u16 mWEvlpMtxNum;
    /* 0x24 */ const u8* mWEvlpMixMtxNum;
    /* 0x28 */ const u16* mWEvlpMixMtxIndex;
    /* 0x2C */ const f32* mWEvlpMixWeight;
    /* 0x30 */ const Mtx* mInvJointMtx;
    /* 0x34 */ J3DDrawMtxData mDrawMtxData;
    /* 0x44 */ JUTNameTab* mJointName;
};  // Size: 0x48

#endif /* J3DJOINTTREE_H */
