// The controller and the television of the GameCube.
//
// The buttons keep their letters. The circle pad is the stick, the C stick the yellow one; L and R are the two
// triggers pressed to the bottom, ZL and ZR the purple Z.
#include "port/host.hpp"
#include "render/render.hpp"

#include <dolphin/gba.h>
#include <dolphin/os.h>
#include <dolphin/pad.h>
#include <dolphin/si.h>
#include <dolphin/vi.h>

extern "C" {
#include <3ds/types.h>
#include <3ds/services/hid.h>
#include <3ds/services/irrst.h>
#include <3ds/svc.h>
#include <3ds/thread.h>
}

#include <algorithm>
#include <cstring>

namespace {

os::PadScript gScript;
int gTouchX, gTouchY;
bool gBlocked;                           // The lower screen's menu has the buttons

// The circle pad gives about 156 at its edge, the GameCube's stick about 100 of which the game uses 87.
s8 stick(int v) { return s8(std::clamp(v * 100 / 156, -127, 127)); }

// The SDK's own form of a stick: an octagon with a dead middle.
void clampStick(s8& px, s8& py, int most, int corner, int least) {
    int x = px, y = py;
    const int sx = x < 0 ? -1 : 1, sy = y < 0 ? -1 : 1;
    x = std::max(0, x * sx - least), y = std::max(0, y * sy - least);
    if (x || y) {
        const int limit = corner * most;
        const int d = corner * y <= corner * x ? corner * x + (most - corner) * y : corner * y + (most - corner) * x;
        if (limit < d) x = limit * x / d, y = limit * y / d;
    }
    px = s8(sx * x), py = s8(sy * y);
}
void clampTrigger(u8& t) { t = t <= 30 ? 0 : u8(std::min<int>(t, 180) - 30); }

} // namespace

namespace os {
void touchCamera(int x, int y) {
    gTouchX = std::clamp(x * 3, -110, 110);
    gTouchY = std::clamp(-y * 3, -110, 110);
}
void padScript(PadScript script) { gScript = script; }
void blockPad(bool blocked) { gBlocked = blocked; }
} // namespace os

extern "C" {

BOOL PADInit() { return TRUE; }
BOOL PADReset(u32) { return TRUE; }
BOOL PADRecalibrate(u32) { return TRUE; }
void PADSetSpec(u32) {}
void PADSetAnalogMode(u32) {}
void PADControlMotor(u32, u32) {}        // Nothing in this console shakes

u32 PADRead(PADStatus* status) {
    std::memset(status, 0, 4 * sizeof *status);
    for (int i = 1; i < 4; ++i) status[i].err = PAD_ERR_NO_CONTROLLER;
    PADStatus& s = status[0];
    if (!gBlocked) {
        const u32 held = hidKeysHeld();
        static constexpr struct { u32 key; u16 button; } kButtons[]{
            {KEY_A, PAD_BUTTON_A}, {KEY_B, PAD_BUTTON_B}, {KEY_X, PAD_BUTTON_X}, {KEY_Y, PAD_BUTTON_Y}, {KEY_START, PAD_BUTTON_START},
            {KEY_DUP, PAD_BUTTON_UP}, {KEY_DDOWN, PAD_BUTTON_DOWN}, {KEY_DLEFT, PAD_BUTTON_LEFT}, {KEY_DRIGHT, PAD_BUTTON_RIGHT},
            {KEY_L, PAD_TRIGGER_L}, {KEY_R, PAD_TRIGGER_R}, {KEY_ZL, PAD_TRIGGER_Z}, {KEY_ZR, PAD_TRIGGER_Z}};
        for (const auto& b : kButtons)
            if (held & b.key) s.button |= b.button;
        circlePosition main{}, second{};
        hidCircleRead(&main);
        if (os::old3ds()) {
            if (held & KEY_SELECT) s.button |= PAD_TRIGGER_Z;
            second.dx = gTouchX;
            second.dy = gTouchY;
        } else irrstCstickRead(&second);
        s.stickX = stick(main.dx), s.stickY = stick(main.dy);
        s.substickX = stick(second.dx), s.substickY = stick(second.dy);
    }
    if (gScript) gScript(&s);
    if (s.button & PAD_TRIGGER_L) s.triggerLeft = 255;
    if (s.button & PAD_TRIGGER_R) s.triggerRight = 255;
    return PAD_CHAN0_BIT;
}

void PADClamp(PADStatus* status) {
    for (int i = 0; i < 4; ++i) {
        PADStatus& s = status[i];
        if (s.err) continue;
        clampStick(s.stickX, s.stickY, 72, 40, 15);
        clampStick(s.substickX, s.substickY, 59, 31, 15);
        clampTrigger(s.triggerLeft), clampTrigger(s.triggerRight);
    }
}

u32 SIProbe(s32 channel) { return channel ? 0x8 : 0x09000000; } // A controller in the first socket, nothing in the others

// ---- The Game Boy Advance on the other sockets: nobody has plugged one in -----------------------------------------

void GBAInit(void) {}
s32 GBAGetStatus(s32, u8* status) { if (status) *status = 0; return GBA_NOT_READY; }
s32 GBAReset(s32, u8* status) { if (status) *status = 0; return GBA_NOT_READY; }
s32 GBAGetProcessStatus(s32, u8* percent) { if (percent) *percent = 0; return GBA_NOT_READY; }
s32 GBARead(s32, u8*, u8*) { return GBA_NOT_READY; }
s32 GBAWrite(s32, u8*, u8*) { return GBA_NOT_READY; }
s32 GBAJoyBoot(s32, s32, s32, u8*, s32, u8*) { return GBA_NOT_READY; }

// ---- The television -----------------------------------------------------------------------------------------------

u32 VIGetRetraceCount(void) { return render::refreshes(); }
void VIWaitForRetrace(void) { render::waitRefresh(render::refreshes() + 1); }
void VISetBlack(BOOL) {}                 // The renderer shows nothing before the first picture

static volatile VIRetraceCallback sAfterRefresh;
static bool sRefreshThread;

static void refreshed(void*) {
    unsigned at = render::refreshes();
    for (;;) {
        render::waitRefresh(++at);
        at = std::max(at, render::refreshes());
        const BOOL level = OSDisableInterrupts();
        if (const VIRetraceCallback f = sAfterRefresh) f(at);
        OSRestoreInterrupts(level);
        if (!sAfterRefresh) svcSleepThread(100'000'000);
    }
}

VIRetraceCallback VISetPostRetraceCallback(VIRetraceCallback f) {
    const VIRetraceCallback was = sAfterRefresh;
    sAfterRefresh = f;
    if (f && !sRefreshThread) sRefreshThread = threadCreate(refreshed, nullptr, 16 * 1024, 0x1B, 0, true) != nullptr;
    return was;
}

} // extern "C"
