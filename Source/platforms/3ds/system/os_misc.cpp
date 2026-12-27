// Time, memory, caches, settings and the restart: what is left of the GameCube's system library.
#include "port/log.hpp"
#include "port/host.hpp"
#include "port/settings.hpp"

#include <dolphin/ar.h>
#include <dolphin/arq.h>
#include <dolphin/os.h>

extern "C" {
#include <3ds/allocator/linear.h>
#include <3ds/os.h>
#include <3ds/result.h>
#include <3ds/svc.h>
#include <3ds/services/apt.h>
#include <3ds/services/cfgu.h>
}

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

// Defined by the game itself and not in the SDK headers it is compiled with.
extern "C" {
OSModuleQueue __OSModuleList{};
u32 __OSFpscrEnableBits;
}

namespace {

constexpr u64 kTicksPerSecond = 268111856;   // Of the console's counter
constexpr u32 kSecondsTo2000 = 3155673600u;  // From 1900, where the console's clock starts

u64 gStartTick;                              // Of the counter, when the clock was read
OSTime gStartTime;                           // Ticks of the GameCube since 2000 at that moment
OSBootInfo gBoot;
char *gArenaLow, *gArenaHigh;

// Counter ticks as ticks of the GameCube's clock (40.5 MHz), without a division.
inline u64 converted(u64 ticks) {
    constexpr u64 kFactor = (u64(OS_TIMER_CLOCK) << 32) / kTicksPerSecond;
    return (ticks >> 32) * kFactor + ((ticks & 0xFFFFFFFFu) * kFactor >> 32);
}

} // namespace

namespace os {

double milliseconds() { return double(svcGetSystemTick() - gStartTick) * 1000.0 / double(kTicksPerSecond); }

bool startMemory(std::size_t arena, std::size_t aram) {
    gStartTick = svcGetSystemTick();
    const u64 now = osGetTime();             // Milliseconds since 1900, local
    gStartTime = OSTime((now - u64(kSecondsTo2000) * 1000) * (OS_TIMER_CLOCK / 1000));
    gArenaLow = static_cast<char*>(linearMemAlign(arena, 0x1000));
    if (!gArenaLow) return false;
    std::memset(gArenaLow, 0, arena);
    gArenaHigh = gArenaLow + arena;
    std::memcpy(gBoot.DVDDiskID.gameName, WW_DISC_ID, 4);
    std::memcpy(gBoot.DVDDiskID.company, "01", 2);
    gBoot.memorySize = u32(arena);
    gBoot.arenaLo = gArenaLow, gBoot.arenaHi = gArenaHigh;
    return startAram(aram);
}

// Use the original arena bounds. OSSetArenaLo/Hi move during boot.
const void* dumpArena(unsigned& size) {
    size = gBoot.memorySize;
    return gBoot.arenaLo;
}

// For a test: whether what the GPU shows wrong was only still in a cache.
void flushAll() {
    const u32 start = u32(gBoot.arenaLo), size = u32(gBoot.arenaHi) - start;
    const long r = svcFlushProcessDataCache(CUR_PROCESS_HANDLE, start, size);
    port::log("flushed %lu KB: %08lx\n", size / 1024, r);
}

} // namespace os

extern "C" {

// ---- Time ---------------------------------------------------------------------------------------------------------

OSTime OSGetTime(void) { return gStartTime + OSTime(converted(svcGetSystemTick() - gStartTick)); }
OSTime OSGetSystemTime(void) { return OSGetTime(); }
OSTime OSGetNativeTime(void) { return OSGetTime(); }
OSTime __OSGetSystemTime(void) { return OSGetTime(); }
OSTick OSGetTick(void) { return OSTick(OSGetTime()); }

void OSTicksToCalendarTime(OSTime ticks, OSCalendarTime* t) {
    OSTime rest = ticks % OS_TIMER_CLOCK;
    OSTime seconds = ticks / OS_TIMER_CLOCK;
    if (rest < 0) rest += OS_TIMER_CLOCK, --seconds;
    t->usec = int(OSTicksToMicroseconds(rest) % 1000);
    t->msec = int(OSTicksToMilliseconds(rest));
    s32 days = s32(seconds / 86400), inDay = s32(seconds % 86400);
    if (inDay < 0) inDay += 86400, --days;
    t->sec = inDay % 60, t->min = inDay / 60 % 60, t->hour = inDay / 3600;
    t->wday = ((days + 6) % 7 + 7) % 7;      // 1 January 2000 was a Saturday
    const auto leap = [](int y) { return (y % 4 == 0 && y % 100) || y % 400 == 0; };
    int year = 2000;
    while (days < 0) --year, days += leap(year) ? 366 : 365;
    while (days >= (leap(year) ? 366 : 365)) days -= leap(year) ? 366 : 365, ++year;
    t->year = year, t->yday = days;
    static constexpr int lengths[12]{31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    int month = 0;
    for (;; ++month) {
        const int length = lengths[month] + (month == 1 && leap(year));
        if (days < length) break;
        days -= length;
    }
    t->mon = month, t->mday = days + 1;
}

// ---- Memory -------------------------------------------------------------------------------------------------------

void OSInit(void) {}
void* OSGetArenaLo(void) { return gArenaLow; }
void* OSGetArenaHi(void) { return gArenaHigh; }
void OSSetArenaLo(void* p) { gArenaLow = static_cast<char*>(p); }
void OSSetArenaHi(void* p) { gArenaHigh = static_cast<char*>(p); }
void* OSAllocFromArenaLo(u32 size, u32 align) {
    char* p = reinterpret_cast<char*>((u32(gArenaLow) + align - 1) & ~(align - 1));
    gArenaLow = reinterpret_cast<char*>((u32(p) + size + align - 1) & ~(align - 1));
    return p;
}
void* OSInitAlloc(void* low, void*, int) { return low; }
u32 OSGetPhysicalMemSize(void) { return gBoot.memorySize; }

// JSystem's standard heap is the only user of the SDK's own, and the game never makes one.
OSHeapHandle OSCreateHeap(void*, void*) { return -1; }
void OSDestroyHeap(OSHeapHandle) {}
void* OSAllocFromHeap(OSHeapHandle, u32) { return nullptr; }
void OSFreeToHeap(OSHeapHandle, void*) {}
s32 OSCheckHeap(OSHeapHandle) { return -1; }
u32 OSReferentSize(void*) { return 0; }
void OSDumpHeap(OSHeapHandle) {}

// Addresses are what they are; address 0 of the GameCube holds facts about the machine.
void* OSPhysicalToCached(u32 p) { return p ? reinterpret_cast<void*>(p) : &gBoot; }
u32 OSCachedToPhysical(void* p) { return u32(p); }
void OSProtectRange(u32, void*, u32, u32) {}

// What the GPU or another chip reads must have left the processor's caches.
static void flush(void* p, u32 size) {
    if (size) svcFlushProcessDataCache(CUR_PROCESS_HANDLE, u32(p), size);
}
void DCStoreRange(void* p, u32 size) { flush(p, size); }
void DCStoreRangeNoSync(void* p, u32 size) { flush(p, size); }
void DCFlushRange(void* p, u32 size) { flush(p, size); }
void DCFlushRangeNoSync(void* p, u32 size) { flush(p, size); }
void DCInvalidateRange(void*, u32) {}        // Nothing but the processor writes the game's memory
void DCZeroRange(void* p, u32 size) { std::memset(p, 0, size); }

// ---- The machine --------------------------------------------------------------------------------------------------

u32 OSGetConsoleType(void) { return OS_CONSOLE_RETAIL1; }
u32 OSGetStackPointer(void) { return u32(__builtin_frame_address(0)); }
void OSClearContext(OSContext*) {}
void OSSetCurrentContext(OSContext*) {}
void OSFillFPUContext(OSContext*) {}
u32 PPCMfmsr(void) { return 0; }
void PPCMtmsr(u32) {}
OSErrorHandler OSSetErrorHandler(OSError, OSErrorHandler) { return nullptr; }

// The GameCube kept this in its own memory, not in the save: the game believes it more than the save.
u32 OSGetSoundMode(void) { return settings::now.mono ? OS_SOUND_MODE_MONO : OS_SOUND_MODE_STEREO; }
void OSSetSoundMode(u32 mode) {
    const bool mono = mode == OS_SOUND_MODE_MONO;
    if (mono != settings::now.mono) settings::now.mono = mono, settings::changed();
}
u32 OSGetProgressiveMode(void) { return OS_PROGRESSIVE_MODE_OFF; } // No television, no question about it
void OSSetProgressiveMode(u32) {}
u32 OSGetEuRgb60Mode(void) { return OS_EURGB60_ON; } // The LCD always uses the same refresh rate
void OSSetEuRgb60Mode(u32) {}
u8 OSGetLanguage(void) {
    u8 language = CFG_LANGUAGE_EN;
    if (R_SUCCEEDED(cfguInit())) {
        if (R_FAILED(CFGU_GetSystemLanguage(&language))) language = CFG_LANGUAGE_EN;
        cfguExit();
    }
    port::log("PAL system language (CFG): %u\n", unsigned(language));
    switch (language) {
    case CFG_LANGUAGE_DE: return OS_LANGUAGE_GERMAN;
    case CFG_LANGUAGE_FR: return OS_LANGUAGE_FRENCH;
    case CFG_LANGUAGE_ES: return OS_LANGUAGE_SPANISH;
    case CFG_LANGUAGE_IT: return OS_LANGUAGE_ITALIAN;
    default: return OS_LANGUAGE_ENGLISH;
    }
}
BOOL OSGetResetSwitchState(void) { return FALSE; }

// ---- Starting again -----------------------------------------------------------------------------------------------
//
// The game restarts itself when three buttons are held, as the console's own reset did, and keeps a few bytes over
// it. The program is started again by the system; those bytes and the code travel as its argument.

static struct { u32 magic, code, size; u8 bytes[32]; } sKept;
static constexpr u32 kKept = 0x54535257;     // "WRST"

void OSSetSaveRegion(void* start, void* end) {
    sKept.size = std::min<u32>(sizeof sKept.bytes, u32(static_cast<char*>(end) - static_cast<char*>(start)));
    if (start) std::memcpy(sKept.bytes, start, sKept.size);
}
u32 OSGetResetCode(void) { return sKept.magic == kKept ? sKept.code : 0; }
void OSResetSystem(int reset, u32 code, BOOL) {
    port::log("The game asks for a restart (%d, %08lx)\n", reset, code);
    sKept.magic = kKept;
    sKept.code = code;
    os::restart(&sKept, sizeof sKept);
}

// ---- The second memory --------------------------------------------------------------------------------------------
//
// The GameCube's sound memory (ARAM), reached there only by copies. Its addresses start at 0x4000. Linear memory, as the
// 3DS's sound chip reads it past the processor's cache.

static u8* sAram;
static u32 sAramSize, sAramUsed = 0x4000;

u32 ARInit(u32*, u32) { return 0x4000; }
u32 ARGetBaseAddress(void) { return 0x4000; }
u32 ARGetSize(void) { return sAramSize; }
u32 ARAlloc(u32 size) {
    const u32 at = sAramUsed;
    if (at + size > sAramSize) port::log("ARAlloc: %lu bytes do not fit, %lu of %lu used\n", size, at, sAramSize);
    sAramUsed += size;
    return at;
}
void ARQInit(void) {}
void ARQPostRequest(ARQRequest* request, u32, u32 type, u32, uintptr_t source, uintptr_t target, u32 size, ARQCallback callback) {
    if (type == ARQ_TYPE_MRAM_TO_ARAM) {
        std::memcpy(os::aram(u32(target)), reinterpret_cast<void*>(source), size);
        svcFlushProcessDataCache(CUR_PROCESS_HANDLE, u32(os::aram(u32(target))), size); // The sound chip reads it itself
    }
    else std::memcpy(reinterpret_cast<void*>(target), os::aram(u32(source)), size);
    if (!callback) return;
    const BOOL level = OSDisableInterrupts();
    callback(uintptr_t(request));
    OSRestoreInterrupts(level);
}

} // extern "C"

namespace os {

bool startAram(std::size_t size) {
    sAram = static_cast<u8*>(linearMemAlign(size, 0x1000));
    if (!sAram) return false;
    std::memset(sAram, 0, size);
    svcFlushProcessDataCache(CUR_PROCESS_HANDLE, u32(sAram), size);
    sAramSize = u32(size);
    return true;
}
unsigned char* aram(std::uint32_t address) { return address < sAramSize ? sAram + address : sAram; }

void restored(const void* bytes, std::size_t size) {
    if (size >= sizeof sKept && *static_cast<const u32*>(bytes) == kKept) std::memcpy(&sKept, bytes, sizeof sKept);
}

} // namespace os
