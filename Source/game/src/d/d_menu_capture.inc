// The original name of this file is unknown, but it must exist because d_menu_window's function
// order is impossible to match without a .inc file containing these functions.

#include "d/d_menu_capture.h"
#include "d/d_menu_item.h"
#include "JSystem/J2DGraph/J2DOrthoGraph.h"
#include "d/d_com_inf_game.h"
#include "f_ap/f_ap_game.h"
#include "m_Do/m_Do_graphic.h"
#include "m_Do/m_Do_mtx.h"
#include "port/picture.hpp"

// The game's picture behind the menu, taken once.
void dDlst_MENU_CAPTURE_c::draw() {
    if (checkDrawFlag() == 1) {
        setDrawFlagOn2();
        picture::copy(render::Copy::Sharp, true);
    } else {
        picture::show(render::Copy::Sharp);
        dComIfGp_getCurrentGrafPort()->setPort();
    }
}

void dDlst_MENU_CLOTH_c::draw() {
    Mtx44 mtx;

    const view_port_class* viewport = dComIfGp_getCurrentViewport();
    const f32 aspect = viewport->mWidth / viewport->mHeight;
    C_MTXPerspective(mtx, 30.0f, aspect * g_HIO.mAspectRatio, 1.0f, 100000.0f);

    cloth_c->draw(mtx);

    dComIfGp_getCurrentGrafPort()->setPort();
}

dDlst_MENU_CAPTURE_c::~dDlst_MENU_CAPTURE_c() {}

dDlst_MENU_CLOTH_c::~dDlst_MENU_CLOTH_c() {}
