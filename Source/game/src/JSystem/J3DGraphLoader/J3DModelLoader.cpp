#include "JSystem/JSystem.h" // IWYU pragma: keep

#include "JSystem/J3DGraphLoader/J3DModelLoader.h"
#include "JSystem/JKernel/JKRHeap.h"
#include "JSystem/JUtility/JUTNameTab.h"
#include "string.h"

// What the game asks of a model when it loads one.
enum {
    LOAD_ORIGINALS = 0x00200000,     // Keep each material as the file has it, to go back to
    LOAD_WARP = 0x01000000,          // Its materials' warping images can be moved
    LOAD_WARP_FILE = 0x03000000,     // The same for locked models
    LOAD_CLOSED = 0x00001000,        // Nothing of a locked model's materials can be changed
};

// Makes the library's objects from a file. The file's numbers are used where they are; only what the game changes is
// copied.
struct J3DFileReader {
    const u8* start;

    explicit J3DFileReader(const void* file) : start((const u8*)file) {}

    template <typename T>
    const T* at(u32 offset) const {
        return offset != 0 ? (const T*)(start + offset) : NULL;
    }

    JUTNameTab* names(u32 offset) const {
        return offset != 0 ? new JUTNameTab(at<ResNTAB>(offset)) : NULL;
    }

    void joints(J3DJointTree& tree, const native::Model& file) const {
        tree.mJointNum = file.jointCount;
        tree.mJointName = names(file.jointNames);
        tree.mJointNodePointer = new J3DJoint*[file.jointCount];
        const native::Joint* source = at<native::Joint>(file.joints);
        for (u16 i = 0; i < file.jointCount; i++, source++) {
            J3DJoint* joint = new J3DJoint();
            joint->mJntNo = i;
            joint->mKind = source->kind;
            joint->mScaleCompensate = source->noParentScale == 0xFF ? 0 : source->noParentScale;
            J3DTransformInfo& info = joint->mTransformInfo;
            info.mScale.x = source->scale[0];
            info.mScale.y = source->scale[1];
            info.mScale.z = source->scale[2];
            info.mRotation.x = source->rotation[0];
            info.mRotation.y = source->rotation[1];
            info.mRotation.z = source->rotation[2];
            info.mTranslate.x = source->translation[0];
            info.mTranslate.y = source->translation[1];
            info.mTranslate.z = source->translation[2];
            joint->mRadius = source->radius;
            joint->mMin.x = source->low[0];
            joint->mMin.y = source->low[1];
            joint->mMin.z = source->low[2];
            joint->mMax.x = source->high[0];
            joint->mMax.y = source->high[1];
            joint->mMax.z = source->high[2];
            tree.mJointNodePointer[i] = joint;
        }

        tree.mWEvlpMtxNum = file.envelopeCount;
        tree.mWEvlpMixMtxNum = at<u8>(file.envelopeSizes);
        tree.mWEvlpMixMtxIndex = at<u16>(file.envelopeJoints);
        tree.mWEvlpMixWeight = at<f32>(file.envelopeWeights);
        tree.mInvJointMtx = at<Mtx>(file.inverseBind);
        tree.mDrawMtxData.mEntryNum = file.drawMatrixCount;
        tree.mDrawMtxData.mDrawFullWgtMtxNum = file.rigidMatrixCount;
        tree.mDrawMtxData.mDrawMtxFlag = at<u8>(file.drawMatrixKinds);
        tree.mDrawMtxData.mDrawMtxIndex = at<u16>(file.drawMatrixNumbers);
    }

    // Images, and materials as the file has them. `File`: a model or a table, both name these alike.
    template <typename File>
    void materials(J3DMaterialTable& table, const File& file, J3DMaterial::Kind kind, bool warp) const {
        table.mTexture = new J3DTexture(file.imageCount, at<ResTIMG>(file.images));
        table.mTextureName = names(file.imageNames);
        table.mMaterialNum = file.materialCount;
        table.mMaterialName = names(file.materialNames);
        table.mMaterialNodePointer = new J3DMaterial*[file.materialCount];
        const native::Material* source = at<native::Material>(file.materials);
        for (u16 i = 0; i < file.materialCount; i++) {
            table.mMaterialNodePointer[i] = new J3DMaterial();
            table.mMaterialNodePointer[i]->load(start, source[i], i, kind, warp);
        }
    }

    // Materials that are one in the file get one number: their packets may be drawn together.
    void numbers(J3DMaterialTable& table, const native::Model& file, u32 flags) const {
        const u16* ids = at<u16>(file.materialIds);
        s32 last = -1;
        for (u16 i = 0; i < file.materialCount; i++) {
            if (last < ids[i]) {
                table.mUniqueMatNum++;
                last = ids[i];
            }
        }
        if (flags & LOAD_ORIGINALS) {
            table.mMaterialBase = new J3DMaterial[table.mUniqueMatNum];
            const native::Material* source = at<native::Material>(file.materials);
            for (u16 i = 0; i < table.mUniqueMatNum; i++) {
                table.mMaterialBase[i].load(start, source[i], i, J3DMaterial::KIND_NORMAL, (flags & LOAD_WARP) != 0);
                table.mMaterialBase[i].mDiffFlag = (uintptr_t)&table.mMaterialBase[i] >> 4;
            }
        }
        for (u16 i = 0; i < file.materialCount; i++) {
            J3DMaterial* material = table.mMaterialNodePointer[i];
            if (material->mKind == J3DMaterial::KIND_LOCKED) {
                material->mDiffFlag = 0xC0000000;
            } else if (flags & LOAD_ORIGINALS) {
                material->mpOrigMaterial = &table.mMaterialBase[ids[i]];
                material->mDiffFlag = material->mpOrigMaterial->mDiffFlag;
            } else {
                material->mDiffFlag = ((uintptr_t)table.mMaterialNodePointer >> 4) + ids[i];
            }
        }
    }

    void shapes(J3DShapeTable& table, const native::Model& file) const {
        table.mShapeNum = file.shapeCount;
        table.mShapeNodePointer = new J3DShape*[file.shapeCount];
        for (u16 i = 0; i < file.shapeCount; i++) table.mShapeNodePointer[i] = new J3DShape(&file, i);
    }

    // A joint whose shape turns to the eye says so itself.
    static void billboards(J3DModelData& data) {
        for (u16 i = 0; i < data.getJointNum(); i++) {
            J3DJoint* joint = data.getJointNodePointer(i);
            if (joint->getMesh() == NULL || joint->getMesh()->getShape() == NULL) continue;
            switch (joint->getMesh()->getShape()->getSource().matrixKind) {
            case 1:
                joint->setMtxType(J3DJntMtxType_BBoard);
                data.mbHasBillboard = true;
                break;
            case 2:
                joint->setMtxType(J3DJntMtxType_YBBoard);
                data.mbHasBillboard = true;
                break;
            default:
                joint->setMtxType(J3DJntMtxType_Normal);
                break;
            }
        }
    }

    J3DModelData* model(u32 flags) const {
        const native::Model& file = *(const native::Model*)start;
        J3DModelData* data = new J3DModelData();
        if (data == NULL) return NULL;
        data->mBinary = &file;
        data->mFlags = flags | file.flags;

        J3DJointTree& tree = data->mJointTree;
        tree.mFlags = data->mFlags;
        tree.mModelDataType = file.locked ? 1 : 0;
        tree.mHierarchy = at<J3DModelHierarchy>(file.hierarchy);
        switch (data->mFlags & 0xF) {
        case 0:
            tree.mBasicMtxCalc = new J3DMtxCalcBasic();
            break;
        case 1:
            tree.mBasicMtxCalc = new J3DMtxCalcSoftimage();
            break;
        case 2:
            tree.mBasicMtxCalc = new J3DMtxCalcMaya();
            break;
        }
        joints(tree, file);

        J3DMaterial::Kind kind = J3DMaterial::KIND_NORMAL;
        if (file.locked) kind = flags & LOAD_CLOSED ? J3DMaterial::KIND_LOCKED : J3DMaterial::KIND_PATCHED;
        materials(data->mMaterialTable, file, kind, (flags & (file.locked ? LOAD_WARP_FILE : LOAD_WARP)) != 0);
        data->mMaterialTable.mbIsLocked = kind == J3DMaterial::KIND_LOCKED;
        numbers(data->mMaterialTable, file, file.locked ? 0 : flags);
        shapes(data->mShapeTable, file);

        const J3DModelHierarchy* hierarchy = data->getHierarchy();
        data->makeHierarchy(NULL, &hierarchy);
        billboards(*data);
        if (file.locked && data->newSharedSurfaces() != J3DErrType_Success) return NULL;
        return data;
    }
};

static bool isModel(const void* file, bool locked) {
    const native::Model* model = (const native::Model*)file;
    return model != NULL && model->magic == native::kModelMagic && model->version == native::kVersion && (model->locked != 0) == locked;
}

J3DModelData* J3DModelLoaderDataBase::load(const void* file, u32 flags) {
    return isModel(file, false) ? J3DFileReader(file).model(flags) : NULL;
}

J3DModelData* J3DModelLoaderDataBase::loadBinaryDisplayList(const void* file, u32 flags) {
    return isModel(file, true) ? J3DFileReader(file).model(flags) : NULL;
}

J3DMaterialTable* J3DModelLoaderDataBase::loadMaterialTable(const void* file) {
    const native::Table* source = (const native::Table*)file;
    if (source == NULL || source->magic != native::kTableMagic || source->version != native::kVersion) return NULL;
    J3DMaterialTable* table = new J3DMaterialTable();
    if (table == NULL) return NULL;
    J3DFileReader reader(file);
    reader.materials(*table, *source, J3DMaterial::KIND_NORMAL, true);
    // Numbers of their own, marked as changed: a table's materials are only copied from.
    const u16* ids = reader.at<u16>(source->materialIds);
    for (u16 i = 0; i < source->materialCount; i++)
        table->getMaterialNodePointer(i)->mDiffFlag = 0x80000000 | (u32)((uintptr_t)table->getMaterialNodePointer(0) + ids[i]);
    return table;
}
