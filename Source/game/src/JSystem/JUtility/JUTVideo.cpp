//
// Translation Unit: JUTVideo.cpp
//

#include "JSystem/JSystem.h" // IWYU pragma: keep

#include "JSystem/JUtility/JUTVideo.h"

JUTVideo* JUTVideo::sManager;

/* 802C7C34-802C7C8C       .text createManager__8JUTVideoFPC16_GXRenderModeObj */
JUTVideo* JUTVideo::createManager() {
    if (sManager == NULL) {
        sManager = new JUTVideo();
    }
    return sManager;
}

/* 802C7C8C-802C7CD4       .text destroyManager__8JUTVideoFv */
void JUTVideo::destroyManager() {
    delete sManager;
    sManager = NULL;
}
