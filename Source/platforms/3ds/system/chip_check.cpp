// The sound chip's program (Source/dsp) on the console, without the game: the port's mixer does the same work and every
// sample is compared. Test build only, cases 8101 and following: one kind of work after the other, each with a limit
// of time, so that a fault names its place.
#include "port/host.hpp"
#include "port/log.hpp"
#include "port/mixer.hpp"
#undef WW_PORT_MIXER_HPP
#define mixer chipside
#include "port/mixer.hpp"
#undef mixer

#include "../../../dsp/random_channels.hpp"
#include "../../../dsp/game_protocol.h"
#include "JSystem/JAudio/JASDriverTables.h"

extern "C" {
#include <3ds/types.h>
#include <3ds/svc.h>
#include <3ds/thread.h>
#include <3ds/result.h>
#include <3ds/os.h>
#include <3ds/allocator/linear.h>
#include <3ds/services/dsp.h>
#include <3ds/ndsp/ndsp.h>
extern const unsigned char ww_chip[], ww_chip_end[];
}
#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace {

using Voice = JASystem::DSPInterface::DSPBuffer;
using Echo = JASystem::DSPInterface::FXBuffer;

Voice gMine[64], gChips[64];
Echo gEcho[4];
alignas(4) u16 gList[GAME_LIST_WORDS];
vu16* gBox;

// This check runs in a test process that exits immediately after the result.
// Neither the per-part deadline nor the game loop can catch a stall inside
// ndspInit or ndspExit. Keep their arguments alive until process exit.
Result gStartResult;
bool boundedAudioCall(void (*call)(void*)) {
    Thread worker = threadCreate(call, nullptr, 16 * 1024, 0x31, 0, false);
    if (!worker) return false;
    // A wait timeout is a positive status on 3DS. Only zero means joined.
    if (threadJoin(worker, 5'000'000'000ULL) != 0) return false;
    threadFree(worker);
    return true;
}

vu16* word(unsigned at) { return gBox + (at - GAME_BOX); }
void copy(unsigned at, const u16* from, unsigned words) {
    volatile u32* const to = reinterpret_cast<volatile u32*>(word(at));
    for (unsigned i = 0; i < (words + 1) / 2; ++i) to[i] = reinterpret_cast<const u32*>(from)[i];
}

void begin(Voice& v, unsigned memory) {
    v = {};
    v.field_0x0 = 1, v.field_0x8 = 1;
    v.field_0x4 = u16(2048 + dice(4096));
    v.field_0x100 = 9, v.field_0x64 = 16;
    const u32 length = 600 + dice(20000);
    v.field_0x118 = 0x4000 + dice(memory / 9 - 0x1000) * 9;
    v.field_0x114 = length;
    v.field_0x102 = u16(dice(2)), v.field_0x110 = dice(length - 100);
    v.field_0x104 = s16(dice(2000)), v.field_0x106 = s16(dice(2000));
    v.field_0x120[0] = 0x7FFF, v.field_0x148[0] = 0x7FFF;
    BE(u16)* const way = &v.field_0x10[0][0];
    way[0] = 0x0D00, way[1] = way[2] = u16(dice(3000));
    way[4] = 0x0D60, way[5] = way[6] = u16(dice(3000));
}

struct Step { const char* name; unsigned what, channels; };
constexpr Step kSteps[]{{"silence", 0, 0}, {"one packed", 0, 1}, {"packed", 0, 12}, {"pitches", 1, 12}, {"plain", 2, 12}, {"waves", 4, 12}, {"filter", 8, 12},
                        {"second filter", 16, 12}, {"room", 32, 12}, {"buffers", 64, 12}, {"ends", 128 | 256, 12}, {"everything", ~0u, 20}, {"many", 64, 48}};

} // namespace

extern "C" const char* ww_chip_check(unsigned test) {
    constexpr unsigned kMemory = 1 << 20;
    if (!os::startAram(kMemory)) return "no memory";
    gRandom = test * 7919;
    for (unsigned i = 0; i < kMemory; ++i) os::aram(0)[i] = u8(dice(256));
    svcFlushProcessDataCache(CUR_PROCESS_HANDLE, u32(os::aram(0)), kMemory);
    s16* const lines = static_cast<s16*>(std::calloc(176 * 80, 2));
    if (!lines) return "no memory for the delay lines";
    unsigned at = 0;
    for (unsigned i = 0; i < 4; ++i) {           // As the game has them
        Echo& e = gEcho[i];
        const unsigned blocks = i < 2 ? 32 : 56;
        e.field_0x0 = 1, e.field_0x2 = s16(blocks), e.field_0x4 = u32(lines + at * 80);
        e.field_0x8 = s16(i & 1 ? 0x0D60 : 0x0D00), e.field_0xa = i < 2 ? 8192 : 16384;
        e.field_0x10[6] = i < 2 ? 16383 : 22528;
        at += blocks;
    }
    const auto *const curve = reinterpret_cast<const s16*>(JASystem::DSPInterface::DSPRES_FILTER), *const packed = reinterpret_cast<const s16*>(JASystem::DSPInterface::DSPADPCM_FILTER);
    mixer::tables(64, gMine, curve, packed, gEcho), chipside::tables(64, gChips, curve, packed, gEcho);
    mixer::level(5.999f), chipside::level(5.999f);

    port::log("chip check: starting the chip\n"), port::flushLog();
    ndspUseComponent(ww_chip, u32(ww_chip_end - ww_chip), 0xFF, 0xFF);
    if (!boundedAudioCall([](void*) { gStartResult = ndspInit(); })) return "chip startup incomplete after 5 s or worker unavailable";
    if (R_FAILED(gStartResult)) return port::log("ndspInit %08lx\n", (unsigned long)gStartResult), "the chip does not start";
    port::log("chip check: ndsp initialized\n"), port::flushLog();
    u32 place = 0;
    if (R_FAILED(DSP_ConvertProcessAddressFromDspDram(GAME_BOX, &place))) return "no address";
    gBox = reinterpret_cast<vu16*>(place);
    port::log("chip check: box at %08lx, magic %04x\n", (unsigned long)place, unsigned(gBox[GAME_MAGIC])), port::flushLog();
    if (gBox[GAME_MAGIC] != GAME_MAGIC_VALUE) return "the program is not there";
    Handle answer;
    if (R_FAILED(svcCreateEvent(&answer, RESET_ONESHOT))) return "no event";
    const Result registered = DSP_RegisterInterruptEvents(answer, DSP_INTERRUPT_PIPE, 4);
    port::log("chip check: event %08lx\n", (unsigned long)registered), port::flushLog();
    alignas(4) u16 table[256];
    std::memcpy(table, chipside::curve(), 512), copy(GAME_CURVE, table, 256);
    u16 factors[32];
    chipside::packedFactors(factors);
    std::memcpy(table, factors, 64), copy(GAME_PACKED, table, 32);

    const u32 sounds = osConvertVirtToPhys(os::aram(0));
    unsigned events = 0;
    const char* wrong = nullptr;
    for (const Step& step : kSteps) {
        gWhat = step.what;
        gBox[GAME_MOST_TICKS] = 0;
        unsigned different = 0, worst = 0, sum = 0, channels = 0;
        port::log("chip check: %s\n", step.name), port::flushLog();
        for (Voice& v : gMine) v = {};
        for (Voice& v : gChips) v = {};
        for (unsigned n = 0; n < 200; ++n) {
            for (unsigned i = 0; i < step.channels; ++i) {
                Voice& v = gMine[i];
                const bool starts = !u16(v.field_0x0) || u16(v.field_0x2);
                if (starts) begin(v, kMemory - 0x8000);
                if (step.what) change(v, starts);
                if (starts || step.what) gChips[i] = v;
            }
            s16 l[80], r[80];
            mixer::beginPart(), mixer::mix(0, 64), mixer::endPart(l, r);
            if (!chipside::beginList(gList, GAME_LIST_WORDS, true)) return "a form the chip has not learned";
            chipside::describe(0, 64, sounds);
            const unsigned words = chipside::endList(), slot = (u16(gBox[GAME_ASKED]) + 1) % GAME_SLOTS;
            channels = std::max<unsigned>(channels, gList[LIST_COUNT]);
            copy(GAME_LIST, gList, words);
            u16 echo[16];
            chipside::describeEcho(echo);
            std::memcpy(table, echo, 32), copy(GAME_BOX + GAME_ECHO, table, 16);
            gBox[GAME_STARTS + slot] = 0;
            __asm__ volatile("mcr p15, 0, %0, c7, c10, 5" :: "r"(0));
            const u16 number = u16(gBox[GAME_ASKED] + 1);
            gBox[GAME_ASKED] = number;
            const u64 start = svcGetSystemTick();
            while (gBox[GAME_DONE] != number && svcGetSystemTick() - start < 26811185) // 100 ms
                if (!svcWaitSynchronization(answer, 5000000)) ++events;
            if (gBox[GAME_DONE] != number) {
                port::log("part %u of %s: no answer, asked %u, done %u, magic %04x, %u words, %u channels\n", n, step.name, number, unsigned(gBox[GAME_DONE]), unsigned(gBox[GAME_MAGIC]), words, gList[LIST_COUNT]);
                port::flushLog();
                return "the chip stopped";
            }
            sum += gBox[GAME_TICKS];
            const vu16* const got = word(GAME_RESULTS + slot * 160);
            bool same = true;
            for (unsigned i = 0; i < 160; ++i) {
                const int want = i < 80 ? l[i] : r[i - 80], have = s16(got[i]), gap = std::abs(have - want);
                if (gap && !different && same) port::log("part %u of %s: %s %u is %d, shall be %d, %u channels\n", n, step.name, i < 80 ? "left" : "right", i % 80, have, want, gList[LIST_COUNT]);
                same &= !gap, worst = std::max<unsigned>(worst, gap);
            }
            different += !same;
            for (unsigned i = 0; i < step.channels && !wrong; ++i)
                if (u16(gMine[i].field_0x60) != u16(gChips[i].field_0x60) || u16(gMine[i].field_0x2) != u16(gChips[i].field_0x2)) wrong = "records differ", port::log("records of channel %u differ\n", i);
        }
        port::log("chip check: %s: %u of 200 parts differ, most %u, %u channels, on average %.1f %% of a part's time, at most %.1f %%, errors %u, events %u\n", step.name, different, worst, channels,
                  sum / 200.0 * 64 / 327680 * 100, gBox[GAME_MOST_TICKS] * 64 / 327680.0 * 100, unsigned(gBox[GAME_ERRORS]), events);
        port::flushLog();
        if (different && !wrong) wrong = "samples differ";
    }
    if (!wrong && !events) wrong = "no events";
    if (!boundedAudioCall([](void*) { ndspExit(); })) return "chip shutdown incomplete after 5 s or worker unavailable";
    return wrong;
}
