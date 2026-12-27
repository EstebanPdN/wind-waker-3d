// What core 0 waits for: the ARM11's own counters, actor by actor and part of the picture by part. Only in builds with
// the CMake option WW_COUNTERS, whose package asks for the system call; never played. Two events can be counted at a
// time next to the cycles, so each step counts another pair. Everything that runs on the core counts, the sound too.
#include "port/host.hpp"
#include "port/log.hpp"

#ifndef WW_COUNTERS

namespace os {
void countStart() {}
void countStep() {}
void counted(const char*, const char*) {}
void countEnd(const char*, unsigned) {}
} // namespace os

#else

#include <3ds.h>
#include <algorithm>
#include <iterator>

namespace {

struct Pair { PerfCounterEvent event[2]; const char* name[2]; };
constexpr Pair kPairs[]{
    {{PERFCOUNTEREVT_CORE_INST_EXECUTED, PERFCOUNTEREVT_CORE_INST_CACHE_MISS}, {"instructions", "fetched lines"}},
    {{PERFCOUNTEREVT_CORE_DATA_CACHE_READ_MISS, PERFCOUNTEREVT_CORE_DATA_CACHE_WRITE_MISS}, {"read misses", "write misses"}},
    {{PERFCOUNTEREVT_CORE_STALL_BY_LACK_OF_INST, PERFCOUNTEREVT_CORE_STALL_BY_DATA_HAZARD}, {"no instruction", "data hazard"}},
    {{PERFCOUNTEREVT_CORE_INST_MICRO_TLB_MISS, PERFCOUNTEREVT_CORE_DATA_MICRO_TLB_MISS}, {"small TLB code", "small TLB data"}},
    {{PERFCOUNTEREVT_CORE_MAIN_TLB_MISS, PERFCOUNTEREVT_CORE_STALL_BY_LSU_FULL}, {"main TLB", "memory unit full"}},
    {{PERFCOUNTEREVT_CORE_BRANCH_MISS_PREDICTED, PERFCOUNTEREVT_CORE_DATA_CACHE_LINE_EVICTION}, {"wrong branches", "evictions"}},
};
constexpr unsigned kKinds = unsigned(std::size(kPairs));
struct Slot { const char *what, *who; u64 cycles; u64 cyclesOf[kKinds]; u64 events[kKinds][2]; } gSlots[160];
bool gOn;
unsigned gKind;

u64 value(u32 counter) {
    u64 v = 0;
    svcControlPerformanceCounter(&v, PERFCOUNTEROP_GET_VALUE, counter, 0);
    return v;
}
void begin(unsigned kind) {
    gKind = kind;
    u64 none;
    for (u32 i = 0; i < 2; ++i) svcControlPerformanceCounter(&none, PERFCOUNTEROP_SET_EVENT, PERFCOUNTERREG_CORE_COUNT_REG_0 + i, kPairs[kind].event[i]);
    svcControlPerformanceCounter(&none, PERFCOUNTEROP_RESET, 7, 7);
}

} // namespace

namespace os {
void countStart() {
    u64 none;
    const Result r = svcControlPerformanceCounter(&none, PERFCOUNTEROP_ENABLE, 0, 0);
    gOn = R_SUCCEEDED(r);
    port::log("counters: %08lx\n", (unsigned long)r);
    std::fill(std::begin(gSlots), std::end(gSlots), Slot{});
    if (!gOn) return;
    svcControlPerformanceCounter(&none, PERFCOUNTEROP_SET_VIRTUAL_COUNTER_ENABLED, 1, 0);
    begin(0);
}
void countStep() {
    if (gOn) begin((gKind + 1) % kKinds);
}
// All since the last call belongs to `who`.
void counted(const char* what, const char* who) {
    if (!gOn) return;
    const u64 a = value(PERFCOUNTERREG_CORE_COUNT_REG_0), b = value(PERFCOUNTERREG_CORE_COUNT_REG_1), cycles = value(PERFCOUNTERREG_CORE_CYCLE_COUNTER);
    for (Slot& s : gSlots) {
        if (s.who && (s.who != who || s.what != what)) continue;
        s.who = who, s.what = what;
        s.cycles += cycles, s.cyclesOf[gKind] += cycles;
        s.events[gKind][0] += a, s.events[gKind][1] += b;
        break;
    }
    u64 none;
    svcControlPerformanceCounter(&none, PERFCOUNTEROP_RESET, 7, 0);
}
void countEnd(const char* name, unsigned steps) {
    if (!gOn || !steps) return;
    u64 none;
    svcControlPerformanceCounter(&none, PERFCOUNTEROP_DISABLE, 0, 0);
    gOn = false;
    Slot all{};
    all.what = "everything", all.who = "";
    for (const Slot& s : gSlots) {
        all.cycles += s.cycles;
        for (unsigned k = 0; k < kKinds; ++k) all.cyclesOf[k] += s.cyclesOf[k], all.events[k][0] += s.events[k][0], all.events[k][1] += s.events[k][1];
    }
    const auto line = [&](const Slot& s) {
        port::log("counters %s: %s %s: %.0f cycles a step; of 1000 cycles:", name, s.what, s.who, double(s.cycles) / steps);
        for (unsigned k = 0; k < kKinds; ++k)
            for (unsigned i = 0; i < 2; ++i) port::log(" %s %.1f", kPairs[k].name[i], s.cyclesOf[k] ? 1000.0 * double(s.events[k][i]) / double(s.cyclesOf[k]) : 0.0);
        port::log("\n");
    };
    line(all);
    std::sort(std::begin(gSlots), std::end(gSlots), [](const Slot& a, const Slot& b) { return a.cycles > b.cycles; });
    for (unsigned i = 0; i < 24 && gSlots[i].who; ++i) line(gSlots[i]);
}
} // namespace os

#endif
