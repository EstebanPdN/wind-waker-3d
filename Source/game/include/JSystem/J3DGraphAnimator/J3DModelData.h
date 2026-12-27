#ifndef J3DMODELDATA_H
#define J3DMODELDATA_H

#include "JSystem/J3DGraphAnimator/J3DJointTree.h"
#include "JSystem/J3DGraphAnimator/J3DMaterialAttach.h"
#include "JSystem/J3DGraphAnimator/J3DShapeTable.h"
#include "JSystem/J3DGraphBase/J3DSys.h"
#include "JSystem/J3DGraphBase/J3DMaterial.h"
#include "dolphin/gx/GXStruct.h" // GXColor: a plain colour

class JUTNameTab;

enum J3DMaterialCopyFlag {
    J3DMatCopyFlag_Material = 0x01,
    J3DMatCopyFlag_Texture = 0x02,
    J3DMatCopyFlag_All = J3DMatCopyFlag_Material | J3DMatCopyFlag_Texture,
};

enum {
    J3DMdlDataFlag_ConcatView = 0x10,
    J3DMdlDataFlag_NoUseDrawMtx = 0x20,
    J3DMdlDataFlag_NoAnimation = 0x100,
};

// What all objects with one model share: joints, materials, shapes. The numbers behind it stay in the file.
class J3DModelData {
public:
    J3DModelData() { clear(); }
    virtual ~J3DModelData() {}
    void clear();
    s32 newSharedSurfaces(); // For objects that do not take surfaces of their own
    void setMaterialTable(J3DMaterialTable*, J3DMaterialCopyFlag);

    J3DMaterialTable& getMaterialTable() { return mMaterialTable; }
    JUTNameTab* getMaterialName() const { return mMaterialTable.getMaterialName(); }
    u16 getShapeNum() const { return mShapeTable.getShapeNum(); }
    u16 getMaterialNum() const { return mMaterialTable.getMaterialNum(); }
    u16 getJointNum() const { return mJointTree.getJointNum(); }
    u16 getDrawMtxNum() const { return mJointTree.getDrawMtxNum(); }
    J3DMaterial* getMaterialNodePointer(u16 idx) const { return mMaterialTable.getMaterialNodePointer(idx); }
    u32 getVtxNum() const { return mBinary->positionCount; }
    u32 getNrmNum() const { return mBinary->normalCount; }
    // The positions as the source numbers them; null for all models but the few whose bent shape the game itself
    // needs (the ground on something that moves).
    const Vec* getVtxPosArray() const { return mBinary->positions ? (const Vec*)((const u8*)mBinary + mBinary->positions) : NULL; }
    J3DDrawMtxData* getDrawMtxData() { return mJointTree.getDrawMtxData(); }
    u8 getDrawMtxFlag(u16 idx) const { return mJointTree.getDrawMtxFlag(idx); }
    u16 getDrawMtxIndex(u16 idx) const { return mJointTree.getDrawMtxIndex(idx); }
    J3DShape* getShapeNodePointer(u16 idx) const { return mShapeTable.getShapeNodePointer(idx); }
    J3DJoint* getJointNodePointer(u16 idx) const { return mJointTree.getJointNodePointer(idx); }
    J3DJointTree& getJointTree() { return mJointTree; }
    JUTNameTab* getJointName() const { return mJointTree.getJointName(); }
    const Mtx& getInvJointMtx(int idx) { return mJointTree.getInvJointMtx(idx); }
    J3DTexture* getTexture() const { return mMaterialTable.getTexture(); }
    JUTNameTab* getTextureName() const { return mMaterialTable.getTextureName(); }
    void setTexture(J3DTexture* pTexture) { mMaterialTable.setTexture(pTexture); }
    void setTextureName(JUTNameTab* pTextureName) { mMaterialTable.setTextureName(pTextureName); }
    bool isLocked() { return mMaterialTable.isLocked(); }
    u16 getDrawFullWgtMtxNum() const { return mJointTree.getDrawFullWgtMtxNum(); }
    u16 getWEvlpMtxNum() const { return mJointTree.getWEvlpMtxNum(); }
    const u16* getWEvlpMixMtxIndex() { return mJointTree.getWEvlpMixMtxIndex(); }
    const f32* getWEvlpMixWeight() { return mJointTree.getWEvlpMixWeight(); }
    u8 getWEvlpMixMtxNum(u16 idx) const { return mJointTree.getWEvlpMixMtxNum(idx); }
    u32 getModelDataType() const { return mJointTree.getModelDataType(); }
    const J3DModelHierarchy* getHierarchy() const { return mJointTree.getHierarchy(); }
    J3DMtxCalc* getBasicMtxCalc() { return mJointTree.getBasicMtxCalc(); }
    void setBasicMtxCalc(J3DMtxCalc* calc) { mJointTree.setBasicMtxCalc(calc); }
    J3DJoint* getRootNode() { return mJointTree.getRootNode(); }
    bool checkFlag(u32 flag) const { return (mFlags & flag) ? true : false; }
    u32 getFlag() const { return mFlags; }
    bool checkBBoardFlag() const { return mbHasBillboard == 1; }
    s32 entryTexMtxAnimator(J3DAnmTextureSRTKey* anm) { return mMaterialTable.entryTexMtxAnimator(anm); }
    s32 entryTevRegAnimator(J3DAnmTevRegKey* anm) { return mMaterialTable.entryTevRegAnimator(anm); }
    s32 entryMatColorAnimator(J3DAnmColor* anm) { return mMaterialTable.entryMatColorAnimator(anm); }
    int setTexMtxAnimator(J3DAnmTextureSRTKey* pAnm, J3DTexMtxAnm* pTexAnm, J3DTexMtxAnm* pDualAnmR) {
        return mMaterialTable.setTexMtxAnimator(pAnm, pTexAnm, pDualAnmR);
    }
    int setTexNoAnimator(J3DAnmTexPattern* anm, J3DTexNoAnm* anmR) { return mMaterialTable.setTexNoAnimator(anm, anmR); }
    int setMatColorAnimator(J3DAnmColor* anm, J3DMatColorAnm* anmR) { return mMaterialTable.setMatColorAnimator(anm, anmR); }
    int removeTexNoAnimator(J3DAnmTexPattern* anm) { return mMaterialTable.removeTexNoAnimator(anm); }
    int removeTexMtxAnimator(J3DAnmTextureSRTKey* anm) { return mMaterialTable.removeTexMtxAnimator(anm); }
    int removeTevRegAnimator(J3DAnmTevRegKey* anm) { return mMaterialTable.removeTevRegAnimator(anm); }
    int removeMatColorAnimator(J3DAnmColor* anm) { return mMaterialTable.removeMatColorAnimator(anm); }
    void makeHierarchy(J3DNode* joint, const J3DModelHierarchy** hierarchy) {
        mJointTree.makeHierarchy(joint, hierarchy, &mMaterialTable, mShapeTable.mShapeNodePointer);
    }
    const native::Model* getBinary() { return mBinary; }

private:
    friend struct J3DFileReader;

    const native::Model* mBinary;
    u32 mFlags;
    u16 mbHasBillboard;
    J3DJointTree mJointTree;
    J3DMaterialTable mMaterialTable;
    J3DShapeTable mShapeTable;
};

#endif /* J3DMODELDATA_H */
