#ifndef JPATEXTURE_H
#define JPATEXTURE_H

#include "JSystem/JUtility/JUTTexture.h"
#include "dolphin/types.h"

class JKRHeap;

struct JPATextureData {
    // Probably magic / size / flags up top here, but they're unused.
    /* 0x00 */ char field_0x00[0x0C];
    /* 0x0C */ char mName[0x14];
    /* 0x20 */ ResTIMG mResTIMG;
};

// An image of a particle file. The game puts another one in its place for some names (JPAResourceManager::swapTexture).
class JPATexture {
public:
    JPATexture(const u8*);

    const char* getName() const { return mpData->mName; }
    const ResTIMG* getImage() const { return mpImage; }
    void setImage(const ResTIMG* image) {
        if (image != NULL)
            mpImage = image;
    }

public:
    const JPATextureData* mpData;
    const ResTIMG* mpImage;
};

// A soft white spot of 8 x 8 pixels, for emitters without an image.
struct JPADefaultTexture {
public:
    JPADefaultTexture() : mpImage(NULL) {}
    void initialize(JKRHeap *);
    const ResTIMG* getImage() const { return mpImage; }

public:
    const ResTIMG* mpImage;
};

#endif /* JPATEXTURE_H */
