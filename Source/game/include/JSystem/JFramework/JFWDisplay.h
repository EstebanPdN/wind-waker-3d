#ifndef JFWDISPLAY_H
#define JFWDISPLAY_H

#include "JSystem/JUtility/JUTFader.h"
#include "dolphin/types.h"

// The frame around everything the game draws: the pace, the colour the picture starts with, and the fader and the
// debug texts that come last. The picture itself is the renderer's (Source/render).
class JFWDisplay {
public:
    JFWDisplay();
    static JFWDisplay* createManager();
    void waitBlanking(int);

    virtual void beginRender();
    virtual void endRender();
    virtual void endFrame();
    virtual ~JFWDisplay();

    static JFWDisplay* getManager() { return sManager; }

    BOOL startFadeOut(int fadeTime) {
        if (mpFader != NULL) {
            return mpFader->startFadeOut(fadeTime);
        }
        return 1;
    }

    BOOL startFadeIn(int fadeTime) {
        if (mpFader != NULL) {
            return mpFader->startFadeIn(fadeTime);
        }
        return 1;
    }

    // How long a step of the game lasts: in the clock's ticks, or in pictures of the television.
    void setTickRate(u32 rate) {
        mTickRate = rate;
        mFrameRate = 0;
    }
    u16 getFrameRate() const { return mFrameRate; }
    void setFrameRate(u16 framerate) {
        mFrameRate = framerate;
        mTickRate = 0;
    }

    void setFader(JUTFader* fader) { mpFader = fader; }
    JUTFader* getFader() { return mpFader; }
    void setClearColor(JUtility::TColor color) { mClearColor = color; }

    static JFWDisplay* sManager;

private:
    /* 0x04 */ JUTFader* mpFader;
    /* 0x0C */ JUtility::TColor mClearColor;
    /* 0x20 */ u16 mFrameRate;
    /* 0x24 */ u32 mTickRate;
};

#endif /* JFWDISPLAY_H */
