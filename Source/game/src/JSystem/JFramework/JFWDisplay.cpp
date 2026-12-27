//
// Translation Unit: JFWDisplay.cpp
//

#include "JSystem/JSystem.h" // IWYU pragma: keep

#include "JSystem/JFramework/JFWDisplay.h"
#include "JSystem/J2DGraph/J2DOrthoGraph.h"
#include "JSystem/JUtility/JUTAssert.h"
#include "JSystem/JUtility/JUTConsole.h"
#include "JSystem/JUtility/JUTDbPrint.h"
#include "JSystem/JUtility/JUTProcBar.h"
#include "JSystem/JUtility/JUTVideo.h"
#include "port/frame.hpp"

JFWDisplay* JFWDisplay::sManager = NULL;

/* 8025527C-802552EC       .text __ct__10JFWDisplayFPC16_GXRenderModeObjP7JKRHeapQ26JUTXfb10EXfbNumberb */
JFWDisplay::JFWDisplay() : mClearColor(0, 0, 0, 0) {
    mpFader = NULL;
    mFrameRate = 1;
    mTickRate = 0;
    JUTProcBar::create();
    JUTProcBar::clear();
}

/* 802552EC-80255354       .text __dt__10JFWDisplayFv */
JFWDisplay::~JFWDisplay() {
    waitBlanking(2);
    JUTProcBar::destroy();
}

/* 80255354-802553EC       .text createManager__10JFWDisplayFP7JKRHeapQ26JUTXfb10EXfbNumberb */
JFWDisplay* JFWDisplay::createManager() {
    if (sManager == NULL) {
        sManager = new JFWDisplay();
    }
    return sManager;
}

/* 802558CC-80255AB8       .text beginRender__10JFWDisplayFv */
void JFWDisplay::beginRender() {
    JUTProcBar::getManager()->wholeLoopEnd();
    JUTProcBar::getManager()->wholeLoopStart();
    frame::begin(mTickRate, mFrameRate, mClearColor.toUInt32());
    JUTProcBar::getManager()->gpStart();
}

/* 80255AB8-80255B58       .text endRender__10JFWDisplayFv */
void JFWDisplay::endRender() {
    u16 width, height;
    JUTVideo::getManager()->getBounds(width, height);
    J2DOrthoGraph ortho(0.0f, 0.0f, width, height, -1.0f, 1.0f);

    if (mpFader != NULL) {
        ortho.setPort();
        mpFader->control();
    }
    ortho.setPort();
    JUTDbPrint::getManager()->flush();

    if (JUTConsoleManager::getManager() != NULL) {
        ortho.setPort();
        JUTConsoleManager::getManager()->draw();
    }

    ortho.setPort();
    JUTProcBar::getManager()->draw();
    JUTAssertion::flushMessage_dbPrint();

    frame::end();
    JUTProcBar::getManager()->cpuStart();
}

/* 80255B58-80255CE4       .text endFrame__10JFWDisplayFv */
void JFWDisplay::endFrame() {
    JUTProcBar::getManager()->cpuEnd();
    JUTProcBar::getManager()->gpEnd();
}

/* 80255CE4-80255D34       .text waitBlanking__10JFWDisplayFi */
void JFWDisplay::waitBlanking(int duration) {
    while (duration-- > 0) {
        frame::wait(mTickRate, mFrameRate);
    }
}
