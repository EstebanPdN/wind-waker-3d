// NOT KNOWN TO BE SAFE: on 2026-12-26 the New 3DS was lost in a run with this thread, a minute after the game began. Three runs
// with an earlier form, which did not read the game's stack, had passed. An Old 3DS without it was lost three minutes later, so
// the network may be the reason.
//
// Where the time of the real build goes: only in builds with the CMake option WW_SAMPLE, whose package asks for one more
// system call, and only for the New 3DS, which can be restarted from the Mac if the kernel does not like it.
//
// profile.cpp marks every call, which makes the game four times as slow and small functions look large. Here nothing in
// the game is changed. A thread just above the game's own wakes every half millisecond, and notes the registers that the
// kernel put away when it took the core from the game: they lie near the end of the page of the kernel's stack for that
// thread, below the 0xB0 bytes of its own and the floating point registers. The kernel's memory is only read. Tools/checks/samples.py reads them.
#include "port/harness.hpp"
#include "port/host.hpp"
#include "port/log.hpp"

#if defined(WW_SAMPLE) && defined(WW_PROFILE)
#error "one of them at a time: WW_SAMPLE or WW_PROFILE"
#endif

#ifdef WW_SAMPLE

#include <3ds.h>

#include <algorithm>
#include <atomic>
#include <string>

namespace {

constexpr unsigned kStack = 80, kMost = 8000;
constexpr s64 kPeriod = 500'000;     // Nanoseconds
struct Sample { u32 doing, stack, back, at, state, word[kStack]; }; // sp, lr, pc, cpsr, the words from sp on

Sample* gSamples;
volatile u32 gCount;
volatile u32 gEnd;                   // Of the page of the kernel's stack for the game's thread
u32* volatile gTo;
u32 gLow, gTop;                      // The stack of the game's thread
std::atomic<bool> gOn{false}, gReading{false};
u64 gBegan;

// They run in the kernel's mode on the caller's own stack. What svcBackdoor() gives back is no result: it is where the
// kernel's stack for the thread stands (0xFF497EF0, say).
s32 nothing() { return 0; }
s32 readPage() {
    const auto* from = reinterpret_cast<const volatile u32*>(gEnd - 0xD8);
    for (unsigned i = 0; i < 4; ++i) gTo[i] = from[i];
    return 0;
}

void read(void*) {
    for (;;) {
        svcSleepThread(gOn ? kPeriod : 5'000'000);
        gReading = true;
        if (gOn && gCount < kMost) {
            Sample& s = gSamples[gCount];
            s.doing = harness::doingNumber();
            gTo = &s.stack;
            svcBackdoor(readPage);
            const u32 room = s.stack >= gLow && s.stack < gTop ? std::min<u32>((gTop - s.stack) / 4, kStack) : 0;
            for (unsigned i = 0; i < kStack; ++i) s.word[i] = i < room ? reinterpret_cast<const volatile u32*>(s.stack)[i] : 0;
            gCount = gCount + 1;
        }
        gReading = false;
    }
}

bool make() {
    if (os::old3ds()) return false;
    gSamples = static_cast<Sample*>(linearAlloc(kMost * sizeof(Sample)));
    if (!gSamples) return false;
    gEnd = (u32(svcBackdoor(nothing)) & ~0xFFFu) + 0x1000;
    port::log("samples: page to %08lx\n", (unsigned long)gEnd);
    // The kernel's stacks for threads lie here; anything else is not what this file was written for.
    if (gEnd < 0xFF400000 || gEnd > 0xFF800000) return false;
    MemInfo memory;
    PageInfo page;
    if (R_FAILED(svcQueryMemory(&memory, &page, u32(&page)))) return false;
    gLow = memory.base_addr, gTop = memory.base_addr + memory.size;
    s32 priority = 0x30;
    svcGetThreadPriority(&priority, CUR_THREAD_HANDLE);
    return threadCreate(read, nullptr, 8 * 1024, priority - 1, 0, true) != nullptr;
}

} // namespace

namespace os {

void profileStart() {
    static const bool made = make();
    if (!made) return;
    gCount = 0;
    gBegan = svcGetSystemTick();
    gOn = true;
}
void profileSound() {}
void profileEnd(const char* name) {
    if (!gOn) return;
    gOn = false;
    while (gReading) svcSleepThread(10'000);
    const u32 head[4]{0x504D4153, sizeof(Sample) / 4, gCount, u32((svcGetSystemTick() - gBegan) / u64(SYSCLOCK_ARM11 / 1000))}; // "SAMP", ms
    const std::string file = std::string("samples-") + name + ".bin";
    port::log("samples %s: %lu, %s\n", name, (unsigned long)gCount, saveFile(file.c_str(), head, sizeof head, gSamples, gCount * sizeof(Sample)) ? "saved" : "not saved");
}

} // namespace os

#endif
