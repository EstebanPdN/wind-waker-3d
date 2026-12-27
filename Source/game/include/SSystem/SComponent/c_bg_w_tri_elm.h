#ifndef C_BG_W_TRI_ELM_H
#define C_BG_W_TRI_ELM_H

#include "SSystem/SComponent/c_m3d_g_pla.h"

class cBgW_TriElm {
public:
    /* 0x00 */ cM3dGPla m_plane;

#if !TARGET_PC // Nobody deletes one through a base; there are thousands of them, read at every step
    virtual ~cBgW_TriElm() {}
#endif
};

#endif
