#ifndef J3DUCLIPPER_H
#define J3DUCLIPPER_H

#include "dolphin/mtx/mtxvec.h"
#include "dolphin/types.h"

class J3DModel;

class J3DUClipper {
public:
    J3DUClipper() { init(); }
    virtual ~J3DUClipper() {}
    void init();
    void calcViewFrustum();
    BOOL clip(const Mtx, Vec, f32);
    BOOL clip(const Mtx, Vec*, Vec*);
    u32 clipByBox(J3DModel*);

    void setFovy(f32 fovy) { mFovY = fovy; }
    void setAspect(f32 aspect) { mAspect = aspect; }
    void setNear(f32 near) { mNear = near; }
    void setFar(f32 far) { mFar = far; }
    void setBefore(const J3DUClipper& before, const Mtx toBefore);
    void forgetBefore() { mHasBefore = false; }

    f32 getFar() { return mFar; }

private:
    BOOL clipBefore(const Vec& p, f32 radius) const;

    // Of the picture between two steps, which looks from between two views: the sides and the near plane of the view one
    // step ago, in front of the eye of now. What lies outside of now but inside of these is still seen there.
    struct Side { Vec normal; f32 from; };
    Side mBefore[5];
    bool mHasBefore = false;
    /* 0x04 */ Vec mPlane[4];
    /* 0x34 */ u8 _34[0x4C - 0x34];
    /* 0x4C */ f32 mFovY;
    /* 0x50 */ f32 mAspect;
    /* 0x54 */ f32 mNear;
    /* 0x58 */ f32 mFar;
};

#endif /* J3DUCLIPPER_H */
