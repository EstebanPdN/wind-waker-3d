// Where the time of the game's own thread goes, function by function. Only in builds with the CMake option WW_PROFILE,
// which are never played: every function compiled with -pg calls __gnu_mcount_nc at its start, and the hooks below keep
// a list of the functions the thread is in. A second thread on the third core reads that list five thousand times a
// second. The method and the hooks come from the Twilight Princess port (DuskLight, runtime/profile_sampler.cpp).
//
// With WW_PROFILE_SOUND the thread is the sound's.
//
// A file for each measurement: profile-<name>.txt, read by Tools/checks/profile.py.
#include "port/host.hpp"
#include "port/log.hpp"

#if defined(WW_SAMPLE)               // samples.cpp has the same three
#elif !defined(WW_PROFILE)

namespace os {
void profileStart() {}
void profileSound() {}
void profileEnd(const char*) {}
} // namespace os

#else

#include <3ds.h>

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#define UNSEEN __attribute__((no_instrument_function))

extern "C" {
struct ProfileThread {
    u32* top;                        // +0: the next free entry
    u32* limit;                      // +4
    u32* table;                      // +8: calls and prologue of the function at pc: table + (pc >> 4) * 8
    u32* base;                       // +12: the first entry
};
__thread ProfileThread* ww_profile_state = nullptr;
void ww_profile_exit();
u32 ww_profile_decode(u32 pc);
extern const u32 __start__[];
extern const char __exidx_start[];
}

namespace {

constexpr unsigned kEntry = 4, kDepth = 512; // Words of an entry: return address, function, its place on the stack, the stack at entry
constexpr unsigned kEdges = 32768;
constexpr u32 kOwn = 0xFFFFFFFF;     // In place of the caller: time in the function itself
constexpr s64 kPeriod = 200'000;     // Nanoseconds
struct Edge { u32 from, function, count; };
ProfileThread gThread;
Edge* gEdges;
u32 *gTable, gText, gWords;          // The table starts at address gText, one pair for every 16 bytes
std::atomic<bool> gOn{false}, gReading{false};
u32 gSamples, gEmpty, gDropped;
u64 gBegan;

// ---- What GCC writes before the call: how far the stack pointer has come, and where the return address was put ----

constexpr u32 kSkip = 1, kKnown = 0x80000000;
UNSEEN unsigned bits(u32 v) { unsigned n = 0; for (; v; v &= v - 1) ++n; return n; }
UNSEEN int wordsOf(u32 w, bool& saves) { // Of the stack that one instruction takes; -1: not one of a prologue
    saves = false;
    if ((w & 0xFFFF0000) == 0xE92D0000) { // push
        if (w & 0x8000) return -1;
        saves = w & 0x4000;
        return int(bits(w & 0xFFFF));
    }
    if ((w & 0xFFFF0FFF) == 0xE52D0004) { saves = (w >> 12 & 15) == 14; return 1; } // str rX, [sp, #-4]!
    if ((w & 0xFFBF0E00) == 0xED2D0A00) return int(w & 0xFF); // vpush
    if ((w & 0xFFFFF000) == 0xE24DD000) { // sub sp, sp, #n
        const unsigned turn = (w >> 8 & 15) * 2;
        const u32 v = w & 0xFF, bytes = turn ? v >> turn | v << (32 - turn) : v;
        return bytes & 3 ? -1 : int(bytes / 4);
    }
    if ((w & 0xFFFFF000) == 0xE28DB000 || w == 0xE1A0B00D) return 0; // add fp, sp, #n; mov fp, sp
    return -1;
}
UNSEEN u32 decode(const u32* site, const u32* first) {
    const u32* from = site;
    bool saves = false;
    for (unsigned n = 0; n < 6 && from > first && wordsOf(from[-1], saves) >= 0; ++n) --from;
    unsigned words = 0, link = 0;
    for (const u32* at = from; at < site; ++at) {
        const int taken = wordsOf(*at, saves);
        if (taken < 0) return kSkip;
        if (saves) link = words + 1;
        words += unsigned(taken);
    }
    if (words > 0xFFF) return kSkip;
    return kKnown | words << 12 | (link ? words - link + 1 : 0);
}

[[noreturn]] UNSEEN void under() {
    port::log("profile: more returns than calls\n");
    port::flushLog();
    std::abort();
}

// ---- Reading ----

UNSEEN void count(u32 from, u32 function) {
    u32 at = (from * 0x9E3779B1u ^ function * 0x85EBCA6Bu) >> 17;
    for (unsigned n = 0; n < 64; ++n, at = (at + 1) & (kEdges - 1)) {
        Edge& e = gEdges[at];
        if (e.count && e.from == from && e.function == function) { ++e.count; return; }
        if (!e.count) { e = {from, function, 1}; return; }
    }
    ++gDropped;
}
UNSEEN void sample() {
    const u32* top = *static_cast<u32* const volatile*>(&gThread.top);
    ++gSamples;
    if (top <= gThread.base) { ++gEmpty; return; }
    unsigned depth = unsigned(top - gThread.base) / kEntry;
    if (depth > kDepth) depth = kDepth;
    u32 from = 0;
    for (unsigned i = 0; i < depth; ++i) {
        const u32 f = gThread.base[i * kEntry + 1];
        count(from, f);
        from = f;
    }
    count(kOwn, from);
}
UNSEEN void read(void*) {
    for (;;) {
        svcSleepThread(gOn ? kPeriod : 5'000'000);
        gReading = true;
        if (gOn) sample();
        gReading = false;
    }
}

// An Old build keeps its heap small; on a New 3DS there is linear memory to spare.
UNSEEN void* room(std::size_t size) {
    void* const p = linearAlloc(size);
    if (p) std::memset(p, 0, size);
    return p;
}

UNSEEN bool make() {
    gText = u32(__start__);
    gWords = (u32(__exidx_start) - gText + 15) / 16;
    gTable = static_cast<u32*>(room(gWords * 8));
    gEdges = static_cast<Edge*>(room(kEdges * sizeof(Edge)));
    auto* stack = static_cast<u32*>(room(4 * kEntry * (kDepth + 1)));
    if (!gTable || !gEdges || !stack) {
        port::log("profile: not enough memory\n");
        return false;
    }
    stack[0] = u32(&under), stack[1] = stack[2] = 0, stack[3] = 0xFFFFFFFF; // Below the first entry: no return gets past it
    gThread.base = gThread.top = stack + kEntry;
    gThread.limit = stack + kEntry * (kDepth + 1);
    gThread.table = gTable - std::size_t(gText >> 4) * 2;
    if (!threadCreate(read, nullptr, 16 * 1024, 0x18, os::old3ds() ? 0 : 2, true)) return false;
    port::log("profile: %lu KB of program, table %lu KB\n", gWords / 64, gWords / 128);
    return true;
}

} // namespace

namespace os {

UNSEEN void profileStart() {
    static const bool made = make();
    if (!made) return;
    std::memset(gEdges, 0, kEdges * sizeof(Edge));
    for (u32 i = 0; i < gWords; ++i) gTable[2 * i] = 0; // The prologues stay
    gSamples = gEmpty = gDropped = 0;
    gBegan = svcGetSystemTick();
#ifndef WW_PROFILE_SOUND
    ww_profile_state = &gThread;
#endif
    gOn = true;
}
UNSEEN void profileSound() {
#ifdef WW_PROFILE_SOUND
    if (gOn) ww_profile_state = &gThread;
#endif
}

UNSEEN void profileEnd(const char* name) {
    if (!gOn) return;
    gOn = false;
    while (gReading) svcSleepThread(10'000);
    const double seconds = double(svcGetSystemTick() - gBegan) / double(SYSCLOCK_ARM11);
    constexpr std::size_t kMostText = 3 << 20;
    static char* const out = static_cast<char*>(room(kMostText));
    if (!out) return;
    std::size_t size = 0;
    const auto add = [&](const char* format, auto... v) UNSEEN { if (size + 80 < kMostText) size += std::size_t(std::snprintf(out + size, 80, format, v...)); };
    add("profile seconds=%.3f samples=%lu empty=%lu dropped=%lu\n", seconds, gSamples, gEmpty, gDropped);
    for (unsigned i = 0; i < kEdges; ++i)
        if (const Edge& e = gEdges[i]; e.count) {
            if (e.from == kOwn) add("x %lx %lu\n", e.function, e.count);
            else add("e %lx %lx %lu\n", e.from, e.function, e.count);
        }
    for (u32 i = 0; i < gWords; ++i)
        if (gTable[2 * i]) add("c %lx %lu\n", gText + i * 16, gTable[2 * i]);
    const std::string file = std::string("profile-") + name + ".txt";
    port::log("profile %s: %s\n", file.c_str(), saveFile(file.c_str(), nullptr, 0, out, size) ? "saved" : "not saved");
}

} // namespace os

extern "C" UNSEEN u32 ww_profile_decode(u32 pc) {
    const u32* site = reinterpret_cast<const u32*>(pc - 8); // `push {lr}` and the call
    return site[0] == 0xE52DE004 ? decode(site, __start__) : kSkip;
}

// An entry's words: return address, function, the place on the stack that held the return address, the stack pointer at
// entry. Threads without a list pass through.
__asm__(R"hooks(
    .arch armv6k
    .fpu vfpv2
    .arm
    .text
    .align 4
    .global __gnu_mcount_nc
    .type __gnu_mcount_nc,%function
__gnu_mcount_nc:
    @ [sp] = the function's own return address, lr = inside the function
    push  {r0-r3}
    mrc   p15, 0, r0, c13, c0, 3
    ldr   r0, [r0, #12]             @ thread pointer (as __aeabi_read_tp)
    ldr   r1, .Lstate
    ldr   r1, [r0, r1]
    cmp   r1, #0
    beq   .Lplain
    ldmia r1, {r2, r3}              @ top, limit
    cmp   r2, r3
    bhs   .Lplain
    ldr   r0, [r1, #8]
    mov   r3, lr, lsr #4
    add   r0, r0, r3, lsl #3
    ldmia r0, {r3, ip}              @ calls, info
    add   r3, r3, #1
    str   r3, [r0]
    cmp   ip, #1
    beq   .Lplain
    blo   .Lslow
.Lknown:
    ldr   r3, [sp, #16]             @ return address
    stmia r2, {r3, lr}              @ entry: return, function
    mov   r0, ip, lsl #20
    movs  r0, r0, lsr #20           @ words to the saved lr plus one; 0: lr only
    add   lr, sp, #16
    streq r0, [r2, #8]              @ entry: no slot
    beq   1f
    add   r0, lr, r0, lsl #2
    ldr   lr, [r0]
    cmp   lr, r3                    @ the slot must hold the return address
    bne   .Lrestore
    ldr   lr, .Lexit
    str   lr, [r0]
    str   r0, [r2, #8]              @ entry: slot
1:  ldr   lr, .Lexit
    str   lr, [sp, #16]
    mov   r0, ip, lsl #8
    mov   r0, r0, lsr #20           @ words to the entry stack pointer
    add   r3, sp, #20
    add   r0, r3, r0, lsl #2
    str   r0, [r2, #12]             @ entry: stack pointer at entry
    add   r0, r2, #16
    str   r0, [r1]
    ldr   ip, [r2, #4]
    pop   {r0-r3}
    pop   {lr}
    bx    ip
.Lrestore:
    ldr   lr, [r2, #4]
.Lplain:
    mov   ip, lr
    pop   {r0-r3}
    pop   {lr}
    bx    ip
.Lslow:
    push  {r0, r1, r2, lr}
    vpush {d0-d7}
    mov   r0, lr
    bl    ww_profile_decode
    vpop  {d0-d7}
    mov   ip, r0
    pop   {r0, r1, r2, lr}
    str   ip, [r0, #4]
    cmp   ip, #1
    beq   .Lplain
    b     .Lknown
    .size __gnu_mcount_nc,.-__gnu_mcount_nc

    .global ww_profile_exit
    .type ww_profile_exit,%function
ww_profile_exit:
    @ a profiled function returned here; r0, r1 and the VFP registers hold its result
    mrc   p15, 0, r2, c13, c0, 3
    ldr   r2, [r2, #12]
    ldr   r3, .Lstate
    ldr   r2, [r2, r3]
    ldr   r3, [r2]
1:  ldr   ip, [r3, #-4]
    cmp   ip, sp                    @ entries of frames left without returning are below
    sublo r3, r3, #16
    blo   1b
    ldr   lr, [r3, #-16]!
    str   r3, [r2]
    bx    lr
    .size ww_profile_exit,.-ww_profile_exit
    .align 2
.Lstate:
    .word ww_profile_state(tpoff)
.Lexit:
    .word ww_profile_exit
)hooks");

#endif // WW_PROFILE
