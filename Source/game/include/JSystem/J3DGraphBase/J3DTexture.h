#ifndef J3DTEXTURE_H
#define J3DTEXTURE_H

#include "JSystem/J3DGraphBase/J3DStruct.h"
#include "JSystem/J3DGraphBase/J3DTevs.h"
#include "JSystem/JUtility/JUTAssert.h"
#include "JSystem/JUtility/JUTTexture.h"
#include "dolphin/mtx/mtx.h"
#include "dolphin/types.h"

// The images a model's materials name by number: the ones of its file, or others the game put in their place.
class J3DTexture {
private:
    /* 0x0 */ u16 mNum;
    /* 0x4 */ const ResTIMG** mpRes;

public:
    // Images that lie one after the other in a file.
    J3DTexture(u16 num, const ResTIMG* res);
    virtual ~J3DTexture() { delete[] mpRes; }

    u16 getNum() const { return mNum; }
    const ResTIMG* getResTIMG(u16 index) const {
        J3D_ASSERT(72, index < mNum, "Error : range over.");
        return mpRes[index];
    }
    void setResTIMG(u16 index, const ResTIMG& timg) {
        J3D_ASSERT(81, index < mNum, "Error : range over.");
        mpRes[index] = &timg;
    }
    // Null for a number without an image.
    const ResTIMG* find(u16 index) const { return index < mNum ? mpRes[index] : NULL; }
};

// Moves the coordinates of an image. For coordinates made from places or normals this is only the part behind the
// model's own matrix: the renderer puts that in front when it draws, for the moment it draws.
class J3DTexMtx : public J3DTexMtxInfo {
public:
    J3DTexMtx() : J3DTexMtxInfo(j3dDefaultTexMtxInfo) {}
    J3DTexMtx(const J3DTexMtxInfo& info) : J3DTexMtxInfo(info) {}
    void calc();

    J3DTexMtxInfo& getTexMtxInfo() { return *this; }
    J3DTextureSRTInfo& getTextureSRT() { return mSRT; }
    Mtx& getMtx() { return mMtx; }
    // Its coordinates start from the world, not from in front of the eye.
    bool isWorld() const;

private:
    /* 0x64 */ Mtx mMtx;
};  // Size: 0x94

// Which of the material's texture matrices a coordinate goes through.
struct J3DTexCoord {
    enum { NONE = 0xFF };

    u8 getTexMtxNo() const { return mTexMtxNo; }
    void setTexMtxNo(u8 no) { mTexMtxNo = no; }

    u8 mTexMtxNo = NONE;
};

#endif /* J3DTEXTURE_H */
