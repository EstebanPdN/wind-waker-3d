#ifndef JUTVIDEO_H
#define JUTVIDEO_H

#include "dolphin/types.h"

// The size of the picture as the game measures it. The frame buffers, the retrace callbacks and the wait for the
// graphics chip that this class had on the GameCube are the renderer's own business here (Source/render).
class JUTVideo {
public:
    static JUTVideo* createManager();
    static void destroyManager();

    u16 getFbWidth() const { return 640; }
    u16 getEfbHeight() const { return 480; }
    u32 getXfbHeight() const { return 480; }
    void getBounds(u16& width, u16& height) const {
        width = getFbWidth();
        height = getEfbHeight();
    }

    static JUTVideo* getManager() { return sManager; }

private:
    static JUTVideo* sManager;
};

inline JUTVideo* JUTGetVideoManager() {
    return JUTVideo::getManager();
}

inline void JUTDestroyVideoManager() {
    JUTVideo::destroyManager();
}

#endif /* JUTVIDEO_H */
