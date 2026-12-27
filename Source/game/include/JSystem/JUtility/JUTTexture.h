#ifndef JUTTEXTURE_H
#define JUTTEXTURE_H

#include "dolphin/types.h"
#include "render/native_format.h"

// An image as the converter wrote it: the record, and somewhere behind it the pixels in a form the PICA200 reads.
// Width, height and wrap modes are at the places and have the meanings of the disc's image header.
struct ResTIMG : native::Image {};

// The images of the 2D library hold their record through this.
class JUTTexture {
public:
    JUTTexture() : mTexInfo(NULL) {}
    JUTTexture(const ResTIMG* p_timg, u8) : mTexInfo(p_timg) {}

    void storeTIMG(const ResTIMG* p_timg, u8 = 0) {
        if (p_timg) mTexInfo = p_timg;
    }

    const ResTIMG* getTexInfo() const { return mTexInfo; }
    s32 getTransparency() const { return mTexInfo->alpha; }
    s32 getWidth() const { return mTexInfo->width; }
    s32 getHeight() const { return mTexInfo->height; }
    bool operator==(const JUTTexture& other) const { return mTexInfo == other.mTexInfo; }
    bool operator!=(const JUTTexture& other) const { return mTexInfo != other.mTexInfo; }

private:
    const ResTIMG* mTexInfo;
};

#endif /* JUTTEXTURE_H */
