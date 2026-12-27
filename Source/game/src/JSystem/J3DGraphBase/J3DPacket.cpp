#include "JSystem/JSystem.h" // IWYU pragma: keep

#include "JSystem/J3DGraphBase/J3DPacket.h"
#include "JSystem/J3DGraphAnimator/J3DModel.h"
#include "JSystem/J3DGraphBase/J3DMaterial.h"
#include "JSystem/J3DGraphBase/J3DSys.h"
#include "JSystem/JKernel/JKRHeap.h"

bool J3DPacket::isSame(J3DMatPacket*) const {
    return false;
}

int J3DPacket::entry(J3DDrawBuffer*) {
    return 1;
}

void J3DPacket::addChildPacket(J3DPacket* pPacket) {
    if (mpFirstChild == NULL) {
        mpFirstChild = pPacket;
    } else {
        pPacket->mpNextPacket = mpFirstChild;
        mpFirstChild = pPacket;
    }
}

void J3DCallBackPacket::draw() {
    if (mpCallBack != NULL)
        mpCallBack(this, 0);

    for (J3DPacket* pPacket = mpFirstChild; pPacket != NULL; pPacket = pPacket->getNextPacket())
        pPacket->draw();

    if (mpCallBack != NULL)
        mpCallBack(this, 1);
}

J3DMatPacket::J3DMatPacket() {
    mpInitShapePacket = NULL;
    mpShapePacket = NULL;
    mpMaterial = NULL;
    mDiffFlag = -1;
    mpTexture = NULL;
    mpMaterialAnm = NULL;
}

void J3DMatPacket::addShapePacket(J3DShapePacket* pShape) {
    if (mpShapePacket == NULL) {
        mpShapePacket = pShape;
    } else {
        pShape->mpNextPacket = mpShapePacket;
        mpShapePacket = pShape;
    }
}

bool J3DMatPacket::isSame(J3DMatPacket* pOther) const {
    return mDiffFlag == pOther->mDiffFlag && !(mDiffFlag >> 0x1F);
}

bool J3DMatPacket::isSameTexture(J3DMaterial* pMaterial, J3DTexture* pTexture) const {
    const J3DSurface* own = mpInitShapePacket != NULL ? mpInitShapePacket->getSurface() : NULL;
    const J3DSurface* images = own != NULL && own->hasPart(J3DSurface::PART_IMAGE) ? own : mpSurface;
    for (u32 i = 0; i < 8; i++)
        if (images->getImage(i) != pTexture->find(pMaterial->getTexNo(i))) return false;
    return true;
}

void J3DMatPacket::draw() {
    j3dSys.setTexture(mpTexture);
    j3dSys.setMatPacket(this);
    if (mpSurface == NULL) return;
    for (J3DShapePacket* packet = mpShapePacket; packet != NULL; packet = (J3DShapePacket*)packet->getNextPacket())
        packet->draw(*mpSurface);
}

J3DError J3DShapePacket::newDiffSurface(u32 diffFlag) {
    mpSurface = new J3DSurface(J3DSurface::partsOf(diffFlag));
    return mpSurface != NULL ? J3DErrType_Success : J3DErrType_OutOfMemory;
}

void J3DShapePacket::draw() {
    J3DMatPacket* packet = j3dSys.getMatPacket();
    if (packet != NULL && packet->getSurface() != NULL) draw(*packet->getSurface());
}

void J3DShapePacket::draw(const J3DSurface& base) {
    if (checkFlag(J3DShpFlag_Hidden) || mpShape == NULL) return;
    draw(J3DSurface::keep(base, mpSurface));
}

void J3DShapePacket::draw(const render::Surface* surface) {
    if (checkFlag(J3DShpFlag_Hidden) || mpShape == NULL) return;
    j3dSys.setModel(mpModel);
    if (surface != NULL) render::mesh(surface, mpModel->pose(), *mpShape->getFile(), mpShape->getIndex());
}
