#ifndef M_DO_M_DO_MACHINE_H
#define M_DO_M_DO_MACHINE_H

#include "dolphin/types.h"

bool mDoMch_Create();
void mDoMch_HeapCheckAll();

// The picture as the game measures it. How it lies on the upper screen is port/picture.hpp's business.
class mDoMch_render_c {
public:
    static u16 getFbWidth() { return 640; }
    static u16 getEfbHeight() { return 480; }
};

#endif /* M_DO_M_DO_MACHINE_H */
