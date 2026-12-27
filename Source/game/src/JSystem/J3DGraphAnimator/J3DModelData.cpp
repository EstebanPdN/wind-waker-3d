#include "JSystem/JSystem.h" // IWYU pragma: keep

#include "JSystem/J3DGraphAnimator/J3DModelData.h"
#include "JSystem/JUtility/JUTNameTab.h"

void J3DJointTree::clear() {
    mHierarchy = NULL;
    mFlags = 0;
    mModelDataType = 0;
    mRootNode = NULL;
    mBasicMtxCalc = NULL;
    mJointNum = 0;
    mJointNodePointer = NULL;
    mWEvlpMtxNum = 0;
    mWEvlpMixMtxNum = NULL;
    mWEvlpMixMtxIndex = NULL;
    mWEvlpMixWeight = NULL;
    mInvJointMtx = NULL;
    mDrawMtxData.mEntryNum = 0;
    mDrawMtxData.mDrawFullWgtMtxNum = 0;
    mDrawMtxData.mDrawMtxFlag = NULL;
    mDrawMtxData.mDrawMtxIndex = NULL;
    mJointName = NULL;
}

void J3DJointTree::makeHierarchy(J3DNode* pRootNode, const J3DModelHierarchy** pHierarchy, J3DMaterialTable* pMaterialTable, J3DShape** pShapeTable) {
    enum {
        kTypeEnd        = 0x00,
        kTypeBeginChild = 0x01,
        kTypeEndChild   = 0x02,
        kTypeJoint      = 0x10,
        kTypeMaterial   = 0x11,
        kTypeShape      = 0x12,
    };

    J3DNode* pCurNode = pRootNode;

    while (true) {
        J3DNode* pNewNode = NULL;
        J3DMaterial* pNewMaterial = NULL;
        J3DShape* pNewShape = NULL;
        const J3DModelHierarchy* inf = *pHierarchy;

        switch (inf->mType) {
        case kTypeBeginChild:
            *pHierarchy = inf + 1;
            makeHierarchy(pCurNode, pHierarchy, pMaterialTable, pShapeTable);
            break;
        case kTypeEndChild:
            *pHierarchy = inf + 1;
            return;
        case kTypeEnd:
            return;
        case kTypeJoint:
            *pHierarchy = inf + 1;
            pNewNode = mJointNodePointer[inf->getValue()];
            break;
        case kTypeMaterial:
            *pHierarchy = inf + 1;
            pNewMaterial = pMaterialTable->getMaterialNodePointer(inf->getValue());
            break;
        case kTypeShape:
            *pHierarchy = inf + 1;
            pNewShape = pShapeTable[inf->getValue()];
            break;
        }

        if (pNewNode != NULL) {
            pCurNode = pNewNode;
            if (pRootNode == NULL)
                mRootNode = (J3DJoint*)pNewNode;
            else
                pRootNode->appendChild(pNewNode);
        } else if (pNewMaterial != NULL && pRootNode->getType() == 'NJNT') {
            ((J3DJoint*)pRootNode)->addMesh(pNewMaterial);
            pNewMaterial->mJoint = (J3DJoint*)pRootNode;
        } else if (pNewShape != NULL && pRootNode->getType() == 'NJNT') {
            pNewMaterial = ((J3DJoint*)pRootNode)->getMesh();
            pNewMaterial->mShape = pNewShape;
            pNewShape->mMaterial = pNewMaterial;
        }
    }
}

void J3DModelData::clear() {
    mBinary = NULL;
    mFlags = 0;
    mbHasBillboard = 0;
    mShapeTable.clear();
}

s32 J3DModelData::newSharedSurfaces() {
    for (u16 i = 0; i < getMaterialNum(); i++) {
        J3DMaterial* material = getMaterialNodePointer(i);
        // A surface that came with the file stays as the file had it.
        if (material->getSharedSurface() != NULL && material->mKind != J3DMaterial::KIND_NORMAL) continue;
        if (material->newSharedSurface() != J3DErrType_Success) return J3DErrType_OutOfMemory;
        material->getTexGenBlock()->calc();
        material->getSharedSurface()->take(*material, getTexture());
    }
    return J3DErrType_Success;
}

void J3DModelData::setMaterialTable(J3DMaterialTable* pMaterialTable, J3DMaterialCopyFlag flag) {
    if (flag & J3DMatCopyFlag_Material) {
        for (u16 i = 0; i < pMaterialTable->getMaterialNum(); i++) {
            const char* pName = pMaterialTable->getMaterialName()->getName(i);
            s32 nameIndex = getMaterialName()->getIndex(pName);
            if (nameIndex != -1)
                getMaterialNodePointer(nameIndex)->copy(pMaterialTable->getMaterialNodePointer(i));
        }
    }

    if ((flag & J3DMatCopyFlag_Texture) && pMaterialTable->getTexture()->getNum() != 0) {
        setTexture(pMaterialTable->getTexture());
        setTextureName(pMaterialTable->getTextureName());
    }
}
