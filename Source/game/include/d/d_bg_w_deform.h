#ifndef D_BG_W_DEFORM_H
#define D_BG_W_DEFORM_H

#include "d/d_bg_w_sv.h"
#include "JSystem/J3DGraphAnimator/J3DSkinDeform.h"
#include "JSystem/J3DGraphAnimator/J3DModel.h"

// Ground on something that bends: its corners are the vertices of the model, numbered as in the model's file. The
// original bent the vertices on the CPU for the picture too; here the GPU does that, and the few that are ground are
// brought to the world once more.
class dBgWDeform : public dBgWSv, public J3DSkinDeform {
public:
    virtual ~dBgWDeform() {}

    void MoveAfterAnmCalc(J3DModel* model);
    
    void SetVtx(Vec* pPos) {
        if (GetVtxTbl() == NULL) {
            SetVtxTbl(pPos);
            CopyBackVtx();
        } else {
            SetVtxTbl(pPos);
        }
    }

    bool Set(cBgD_t*, J3DModel*, u32);

public:
    /* 0x00 */ /* dBgWSv */
    /* 0xC4 */ /* J3DSkinDeform */
    Vec* mVtx = NULL;       // In the world
    u16* mMtxNo = NULL;     // For each the matrix it follows: a joint, or after the joints an envelope
};

#endif /* D_BG_W_DEFORM_H */
