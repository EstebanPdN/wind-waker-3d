#ifndef J3DMATERIAL_H
#define J3DMATERIAL_H

#include "JSystem/J3DGraphBase/J3DMatBlock.h"
#include "JSystem/J3DGraphBase/J3DPacket.h"
#include "JSystem/J3DGraphBase/J3DShape.h"
#include "JSystem/J3DGraphBase/J3DTexture.h"
#include "dolphin/types.h"

class J3DJoint;
class J3DMaterialAnm;

// What a shape looks like, as the game may change it. Drawing never reads it: it reads the surface that was taken
// from it (J3DSurface).
class J3DMaterial {
public:
    enum Kind : u8 {
        KIND_NORMAL,                 // Its surface is taken each time an object is entered
        KIND_PATCHED,                // Its surface is the file's; objects change parts of it for themselves
        KIND_LOCKED,                 // Its surface is the file's, nothing can be changed
    };

    J3DMaterial() { initialize(); }
    void initialize();
    void load(const void* file, const native::Material& source, u16 index, Kind kind, bool indirect);

    void calc();                     // The coordinates' matrices
    void takeSurface();              // For the packet that is being entered
    void diff(u32 flag);             // For the object whose packet is set
    void copy(const J3DMaterial* from);
    void reset();
    void change();
    J3DError newSharedSurface();

    J3DMaterial* getNext() { return mNext; }
    void setNext(J3DMaterial* material) { mNext = material; }
    J3DShape* getShape() { return mShape; }
    J3DJoint* getJoint() { return mJoint; }
    u32 getMaterialMode() { return mMaterialMode; }
    void setMaterialMode(u32 mode) { mMaterialMode = mode; }
    bool isDrawModeOpaTexEdge() { return (mMaterialMode & 3) == 0; }
    u16 getIndex() { return mIndex; }
    J3DMaterialAnm* getMaterialAnm() { return mMaterialAnm; }
    void setMaterialAnm(J3DMaterialAnm* i_anm) { mMaterialAnm = i_anm; }
    J3DSurface* getSharedSurface() { return mSharedSurface; }

    J3DTevBlock* getTevBlock() { return &mTevBlock; }
    J3DColorBlock* getColorBlock() { return &mColorBlock; }
    J3DTexGenBlock* getTexGenBlock() { return &mTexGenBlock; }
    J3DIndBlock* getIndBlock() { return &mIndBlock; }
    J3DPEBlock* getPEBlock() { return &mPEBlock; }

    u16 getTexNo(u32 idx) { return mTevBlock.getTexNo(idx); }
    J3DGXColor* getTevKColor(u32 idx) { return mTevBlock.getTevKColor(idx); }
    void setTevKColor(u32 idx, const J3DGXColor* i_color) { mTevBlock.setTevKColor(idx, i_color); }
    J3DGXColorS10* getTevColor(u32 idx) { return mTevBlock.getTevColor(idx); }
    void setTevColor(u32 idx, const J3DGXColorS10* i_color) { mTevBlock.setTevColor(idx, i_color); }
    u8 getTevStageNum() const { return mTevBlock.getTevStageNum(); }
    J3DFog* getFog() { return mPEBlock.getFog(); }
    J3DZMode* getZMode() { return mPEBlock.getZMode(); }
    J3DBlend* getBlend() { return mPEBlock.getBlend(); }
    J3DAlphaComp* getAlphaComp() { return mPEBlock.getAlphaComp(); }
    J3DTexMtx* getTexMtx(u32 idx) { return mTexGenBlock.getTexMtx(idx); }
    void setTexMtx(u32 idx, J3DTexMtx* texMtx) { mTexGenBlock.setTexMtx(idx, texMtx); }
    J3DTexCoord* getTexCoord(u32 idx) { return mTexGenBlock.getTexCoord(idx); }
    u32 getTexGenNum() const { return mTexGenBlock.getTexGenNum(); }
    J3DIndTexMtx* getIndTexMtx(u32 idx) { return mIndBlock.getIndTexMtx(idx); }
    u8 getIndTexStageNum() const { return mIndBlock.getIndTexStageNum(); }
    void setCullMode(native::Cull i_mode) { mColorBlock.setCullMode(i_mode); }

public:
    J3DMaterial* mNext;
    J3DShape* mShape;
    J3DJoint* mJoint;
    u32 mMaterialMode;               // 1 opaque, 2 alpha tested, 4 translucent
    u16 mIndex;
    Kind mKind;
    u32 mDiffFlag;                   // A number for materials that are the same; bit 31: changed since
    J3DColorBlock mColorBlock;
    J3DTexGenBlock mTexGenBlock;
    J3DTevBlock mTevBlock;
    J3DIndBlock mIndBlock;
    J3DPEBlock mPEBlock;
    J3DMaterial* mpOrigMaterial;     // As it was in the file, for reset()
    J3DMaterialAnm* mMaterialAnm;
    J3DSurface* mSharedSurface;
};

#endif /* J3DMATERIAL_H */
