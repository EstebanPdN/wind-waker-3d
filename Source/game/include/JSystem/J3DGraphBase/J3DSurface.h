#ifndef J3DSURFACE_H
#define J3DSURFACE_H

#include "render/render.hpp"
#include "dolphin/types.h"

class J3DMaterial;
class J3DTexture;
struct ResTIMG;

// What a material looked like at one moment. The objects of a room share models and set the material's colours,
// light, images and coordinates just before they are entered for drawing, one object after the other; what is drawn
// later comes from here.
//
// A packet has a whole surface, often one that all objects with the model share. An object's own differences lie in a
// second one, of which only the parts named at its birth count.
class J3DSurface {
public:
    enum Part : u16 {
        PART_MAT_COLOR = 0x001,
        PART_AMB_COLOR = 0x002,
        PART_LIGHT     = 0x004,      // Channels too
        PART_TEX_MTX   = 0x008,
        PART_IMAGE     = 0x010,
        PART_LOOK      = 0x020,
        PART_STAGE_NUM = 0x040,
        PART_COLOR     = 0x080,      // Registers and constants
        PART_FOG       = 0x100,
        PART_BLEND     = 0x200,      // And depth
        PART_PIXEL     = 0x400,      // Alpha test, sides
        PART_ALL       = 0x7FF,
    };
    // The parts that the flags of a model's own differences (mDoExt_J3DModel__create) stand for.
    static u16 partsOf(u32 diffFlag);

    explicit J3DSurface(u16 parts) : mParts(parts), mTaken(0), mKept(NULL) {}

    // `base`: the whole surface these differences belong to.
    void take(J3DMaterial& material, const J3DTexture* images, const J3DSurface* base = NULL);
    void takeImages(J3DMaterial& material, const J3DTexture* images);
    bool hasPart(Part part) const { return (mParts & part) != 0; }
    const ResTIMG* getImage(u32 no) const { return mImage[no]; }

    // For drawing: in the memory of the step being drawn. Null when that is full, or when nothing is to be drawn.
    static const render::Surface* keep(const J3DSurface& base, const J3DSurface* own);

private:
    const render::Surface* make(const J3DSurface& base) const;
    const J3DSurface& having(Part part, const J3DSurface& base) const { return mParts & part ? *this : base; }

    u16 mParts;
    u32 mTaken;                      // A new number each time it is taken; 0: never
    u8 mStageNum, mFullStageNum;
    u8 mSource[3];                   // The coordinate of the material whose matrix is in mTexMtx[n]; 0xFF: none
    u8 mWorldTexMtx;                 // Bit n: mTexMtx[n] starts from the world
    bool mFogRound;
    bool mHasLight;
    u16 mChannel[2];
    const native::Look* mLook;
    const native::Look* mShortLook;
    const ResTIMG* mImage[8];
    render::Matrix mTexMtx[3];
    native::Registers mColors;
    native::PixelState mPixel;
    f32 mFogStart, mFogEnd;
    render::Light mLight;
    mutable const render::Surface* mKept; // What was kept last, in which step, for which base, light and writes
    mutable u32 mKeptStep, mKeptBase, mKeptLight;
    mutable u8 mKeptWrites;
};

#endif /* J3DSURFACE_H */
