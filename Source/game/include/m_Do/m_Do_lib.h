#ifndef M_DO_M_DO_LIB_H
#define M_DO_M_DO_LIB_H

#include "JSystem/J3DU/J3DUClipper.h"

typedef struct Vec Vec;

struct mDoLib_clipper {
    // The side planes depend on the near plane, FOV and aspect only.
    // setup() computes them once. clip() reads the far distance directly.
    static void changeFar(f32 far) {
        mClipper.setFar(far);
    }

    static BOOL clip(const Mtx m, Vec* max, Vec* min) {
        return mClipper.clip(m, max, min);
    }

    static BOOL clip(const Mtx m, Vec center, f32 radius) {
        return mClipper.clip(m, center, radius);
    }
    
    static BOOL clip(J3DModel* model) {
        return mClipper.clipByBox(model);
    }

    static f32 getFar() { return mSystemFar; }
    static f32 getFovyRate() { return mFovyRate; }
    
    static void resetFar() {
        mClipper.setFar(mSystemFar);
    }

    static void setup(f32, f32, f32, f32);

    static J3DUClipper mClipper;
    static f32 mSystemFar;
    static f32 mFovyRate;
};

void mDoLib_project(Vec* src, Vec* dst);
void mDoLib_pos2camera(Vec* src, Vec* dst);
u32 mDoLib_cnvind32(u32 r3);
u16 mDoLib_cnvind16(u16 r3);

#endif /* M_DO_M_DO_LIB_H */
