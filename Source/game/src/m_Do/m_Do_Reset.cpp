/**
 * m_Do_Reset.cpp
 * Game Reset Management
 */

#include "m_Do/machine.h" // IWYU pragma: keep
#include "m_Do/m_Do_Reset.h"
#include "JSystem/JUtility/JUTGamePad.h"
#include "dolphin/os/OS.h"
#include "m_Do/m_Do_DVDError.h"
#include "m_Do/m_Do_MemCard.h"
#include "m_Do/m_Do_audio.h"
#include "render/render.hpp"

#if VERSION <= VERSION_JPN
int mDoRst::mResetFlag;
int mDoRst::mResetPrepare;
int mDoRst::m3ButtonResetFlag;
int mDoRst::m3ButtonResetPort = -1;
#else
mDoRstData* mDoRst::mResetData;
#endif

/* 80017D7C-80017E40       .text mDoRst_reset__FiUli */
// The port's OSResetSystem starts the program again; what the GameCube kept in its save region is kept with it.
void mDoRst_reset(int param_0, u32 param_1, int param_2) {
    mDoDvdErr_ThdCleanup();
    JUTGamePad::clearForReset();
    mDoAud_zelAudio_c::offInitFlag();
    render::finish();
    OSSetSaveRegion(mDoRst::mResetData, (u8*)&mDoRst::getResetData + 0x10);
    OSResetSystem(param_0, param_1, param_2);
}

/* 80017E40-80017EF0       .text mDoRst_resetCallBack__FiPv */
void mDoRst_resetCallBack(int port, void*) {
    if (mDoRst::isReset()) {
        return;
    }
#if VERSION == VERSION_DEMO
    if (mDoRst::isResetPrepare()) {
        return;
    }
#endif
    if (port == -1) {
        JUTGamePad::clearForReset();
        JUTGamePad::CRumble::setEnabled(0xF0000000);
    } else {
        if (mDoRst::is3ButtonReset()) {
            JUTGamePad::clearResetOccurred();
            JUTGamePad::setResetCallback(mDoRst_resetCallBack, NULL);
            return;
        }
        mDoRst::on3ButtonReset();
        mDoRst::set3ButtonResetPort(port);
        JUTGamePad::clearForReset();
        JUTGamePad::CRumble::setEnabled(0xF0000000);
    }
#if VERSION > VERSION_JPN
    if (DVDCheckDisk() == 0) {
        mDoRst_reset(1, 0x80000000, 0);
    }
#endif
#if VERSION == VERSION_DEMO
    mDoRst::onResetPrepare();
#else
    mDoRst::onReset();
#endif
}
