#ifndef J3DPACKET_H
#define J3DPACKET_H

#include "JSystem/J3DGraphBase/J3DDrawBuffer.h"
#include "JSystem/J3DGraphBase/J3DShape.h"
#include "JSystem/J3DGraphBase/J3DSurface.h"
#include "JSystem/J3DGraphBase/J3DSys.h"
#include "JSystem/JUtility/JUTAssert.h"
#include "dolphin/types.h"

class J3DMatPacket;
class J3DDrawBuffer;
class J3DMaterial;
class J3DMaterialAnm;
class J3DModel;
class J3DTexture;

// Something entered in a draw buffer, to be drawn when the buffer is.
class J3DPacket {
public:
    J3DPacket() {
        mpNextPacket = NULL;
        mpFirstChild = NULL;
        mpUserData = NULL;
    }

    void addChildPacket(J3DPacket*);

    J3DPacket* getNextPacket() const { return mpNextPacket; }
    void setNextPacket(J3DPacket* i_packet) { mpNextPacket = i_packet; }

    void drawClear() {
        mpNextPacket = NULL;
        mpFirstChild = NULL;
    }

    void setUserArea(uintptr_t area) { mpUserData = (void*)area; }
    uintptr_t getUserArea() const { return (uintptr_t)mpUserData; }

    virtual bool isSame(J3DMatPacket*) const;
    virtual int entry(J3DDrawBuffer*);
    virtual void draw() {}
    virtual ~J3DPacket() {}

public:
    J3DPacket* mpNextPacket;
    J3DPacket* mpFirstChild;
    void* mpUserData;
};

class J3DDrawPacket : public J3DPacket {
public:
    J3DDrawPacket() : mFlags(0), mpSurface(NULL) {}

    enum {
        LOCKED = 0x01,               // Keeps the surface it has when its model is entered
    };

    bool checkFlag(u32 flag) const { return (mFlags & flag) != 0; }
    void onFlag(u32 flag) { mFlags |= flag; }
    void offFlag(u32 flag) { mFlags &= ~flag; }
    void lock() { onFlag(LOCKED); }
    void unlock() { offFlag(LOCKED); }
    bool isLocked() const { return checkFlag(LOCKED); }

    J3DSurface* getSurface() const { return mpSurface; }
    void setSurface(J3DSurface* pSurface) { mpSurface = pSurface; }

public:
    u32 mFlags;
    J3DSurface* mpSurface;
};

// A shape of one object. Its surface, if it has one, holds what this object has of its own.
class J3DShapePacket : public J3DDrawPacket {
public:
    J3DShapePacket() : mpShape(NULL), mpModel(NULL) {}
    J3DError newDiffSurface(u32 diffFlag);

    virtual void draw();             // With the surface of the packet that is being drawn
    void draw(const J3DSurface& base);
    void draw(const render::Surface* surface); // With another one altogether

    void setShape(J3DShape* pShape) { mpShape = pShape; }
    void setModel(J3DModel* pModel) { mpModel = pModel; }
    J3DShape* getShape() const { return mpShape; }
    J3DModel* getModel() const { return mpModel; }

public:
    J3DShape* mpShape;
    J3DModel* mpModel;
};

// A material of one object, with its shape; other objects' shapes with the same material may join it.
class J3DMatPacket : public J3DDrawPacket {
public:
    J3DMatPacket();
    void addShapePacket(J3DShapePacket*);

    J3DMaterial* getMaterial() { return mpMaterial; }
    J3DShapePacket* getShapePacket() { return mpShapePacket; }
    void setShapePacket(J3DShapePacket* packet) { mpShapePacket = packet; }
    void setMaterial(J3DMaterial* pMaterial) {
        J3D_ASSERT(646, pMaterial != NULL, "Error : null pointer.");
        mpMaterial = pMaterial;
    }
    void setTexture(J3DTexture* pTexture) { mpTexture = pTexture; }
    J3DTexture* getTexture() { return mpTexture; }
    J3DShapePacket* getInitShapePacket() { return mpInitShapePacket; }
    void setInitShapePacket(J3DShapePacket* packet) { mpInitShapePacket = packet; }
    void setMaterialAnmID(J3DMaterialAnm* materialAnm) { mpMaterialAnm = materialAnm; }
    void setMaterialID(u32 id) { mDiffFlag = id; }
    bool isChanged() { return (mDiffFlag & 0x80000000) != 0; }
    bool isEnabled_Diff() { return mpInitShapePacket->getSurface() != NULL; }
    // Whether this packet shows the images that the material has now in the table: the original joined packets
    // whose first images had the same address.
    bool isSameTexture(J3DMaterial* pMaterial, J3DTexture* pTexture) const;

    virtual int entry(J3DDrawBuffer* pBuffer) {
        J3DDrawBuffer::sortFunc func = J3DDrawBuffer::sortFuncTable[pBuffer->getSortMode()];
        return (pBuffer->*func)(this);
    }
    virtual void draw();
    virtual bool isSame(J3DMatPacket*) const;

public:
    J3DShapePacket* mpInitShapePacket;
    J3DShapePacket* mpShapePacket;
    J3DMaterial* mpMaterial;
    u32 mDiffFlag;                   // The material's number: equal numbers are drawn together
    J3DTexture* mpTexture;
    J3DMaterialAnm* mpMaterialAnm;
};

class J3DCallBackPacket : public J3DPacket {
public:
    J3DCallBackPacket() : mpCallBack(NULL) {}
    virtual ~J3DCallBackPacket() {}
    virtual void draw();

public:
    typedef void (*CallBack)(J3DCallBackPacket* pPacket, u32 timing);
    CallBack mpCallBack;
};

#endif /* J3DPACKET_H */
