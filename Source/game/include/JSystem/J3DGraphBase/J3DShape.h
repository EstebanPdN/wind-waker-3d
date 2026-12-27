#ifndef J3DSHAPE_H
#define J3DSHAPE_H

#include "JSystem/JUtility/JUTAssert.h"
#include "dolphin/mtx/vec.h"
#include "dolphin/types.h"
#include "render/native_format.h"

class J3DMaterial;

enum J3DShpFlag {
    J3DShpFlag_Hide = 0x0001,        // Not entered for drawing
    J3DShpFlag_Hidden = 0x0010,      // Of a packet: entered, not drawn
};

// Triangles with one material. They stay in the file, ready for the GPU.
class J3DShape {
public:
    J3DShape();
    J3DShape(const native::Model* file, u16 index);

    void onFlag(u32 flag) { mFlags |= flag; }
    void offFlag(u32 flag) { mFlags &= ~flag; }
    bool checkFlag(u32 flag) const { return !!(mFlags & flag); }
    void show() { offFlag(J3DShpFlag_Hide); }
    void hide() { onFlag(J3DShpFlag_Hide); }

    J3DMaterial* getMaterial() const { return mMaterial; }
    u32 getIndex() const { return mIndex; }
    f32 getRadius() const { return mRadius; }
    Vec* getMin() { return &mMin; }
    Vec* getMax() { return &mMax; }
    const native::Model* getFile() const { return mFile; }
    const native::Shape& getSource() const { return ((const native::Shape*)((const u8*)mFile + mFile->shapes))[mIndex]; }

private:
    friend class J3DJointTree;

    const native::Model* mFile;
    J3DMaterial* mMaterial;
    u16 mIndex;
    u32 mFlags;
    f32 mRadius;
    Vec mMin;
    Vec mMax;
};

#endif /* J3DSHAPE_H */
