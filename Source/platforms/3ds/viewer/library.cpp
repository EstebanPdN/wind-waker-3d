#include "library.hpp"

#include "JSystem/J3DGraphAnimator/J3DAnimation.h"
#include "JSystem/J3DGraphAnimator/J3DJoint.h"
#include "JSystem/J3DGraphAnimator/J3DModel.h"
#include "JSystem/J3DGraphBase/J3DDrawBuffer.h"
#include "JSystem/J3DGraphBase/J3DSys.h"
#include "JSystem/J3DGraphLoader/J3DAnmLoader.h"
#include "JSystem/J3DGraphLoader/J3DModelLoader.h"
#include "JSystem/JMath/JMath.h"

#include <cstdlib>
#include <malloc.h>
#include <new>

// The game has forms of `new` with an alignment and a heap; its heaps are not here.
void* operator new[](std::size_t size, int align) { return memalign(align < 0 ? -align : align, size); }
void* operator new(std::size_t size, int align) { return memalign(align < 0 ? -align : align, size); }

namespace viewer::library {

struct Object {
    J3DModel* model;
    J3DAnmTransform* animation;
    J3DMtxCalcMayaAnm* calc;
};

namespace {
J3DDrawBuffer* gBuffers[2];
render::Light gLight;
} // namespace

void start() {
    JMANewSinTable(12);
    for (J3DDrawBuffer*& b : gBuffers) b = new J3DDrawBuffer(0x100);
    gBuffers[J3DSysDrawBuf_Xlu]->setZSort();
}

Object* make(const void* file, const void* animation) {
    J3DModelData* data = J3DModelLoaderDataBase::loadBinaryDisplayList(file, 0x2020);
    if (!data) return nullptr;
    auto* object = new Object{};
    // As mDoExt_J3DModel__create(data, 0x80000, 0x11000022) and most actors do it.
    object->model = new J3DModel();
    if (object->model->entryModelData(data, data->isLocked() ? 0x20000 : 0x80000, 1) != J3DErrType_Success) return nullptr;
    if (!data->isLocked() && object->model->newDiffSurfaces(0x11000022) != J3DErrType_Success) return nullptr;
    if (animation) {
        object->animation = static_cast<J3DAnmTransform*>(J3DAnmLoaderDataBase::load(animation));
        if (object->animation) object->calc = new J3DMtxCalcMayaAnm(object->animation);
    }
    return object;
}

void beginStep(const render::Matrix& view, const float* lightPlace) {
    j3dSys.setViewMtx(view.m);
    for (int i = 0; i < 3; ++i) gLight.place[i] = lightPlace[i];
    gLight.color[0] = 1, gLight.color[1] = gLight.color[2] = gLight.color[3] = 0;
    j3dSys.setSceneLight(0, gLight);
    for (int i = 0; i < 2; ++i) {
        gBuffers[i]->frameInit();
        gBuffers[i]->setZMtx(j3dSys.getViewMtx());
        j3dSys.setDrawBuffer(gBuffers[i], i);
    }
}

void update(Object& object, const render::Matrix& root, float frame) {
    J3DModel* model = object.model;
    J3DModelData* data = model->getModelData();
    render::Matrix base = root;
    model->setBaseTRMtx(base.m);
    if (object.calc) {
        object.animation->setFrame(frame);
        data->getJointNodePointer(0)->setMtxCalc(object.calc);
    }
    model->calc();
    data->getJointNodePointer(0)->setMtxCalc(NULL);
    if (!data->isLocked()) {
        model->calcMaterial();
        model->diff();
    }
    model->entry();
}

void draw() {
    for (J3DDrawBuffer* b : gBuffers) b->draw();
}

unsigned frames(const Object& object) { return object.animation ? unsigned(object.animation->getFrameMax()) : 0; }

} // namespace viewer::library
