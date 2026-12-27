// The program of the GameCube's sound chip, written anew for the ARM11 in whole numbers.
//
// 64 channels, 80 samples at a time at 32 kHz. A channel reads packed samples, plain ones or a wave that is made here,
// brings them to its pitch with the four-point table the game hands over, filters them and goes into up to six buffers,
// each with a volume that glides from where it was to where it shall be. Four delay lines give the echo: what came
// out of a line is filtered, heard in the buffers it names and mixed with what the channels send, and goes in again.
#include "port/mixer.hpp"

#include "port/host.hpp"
#include "../../dsp/game_protocol.h"

#include "JSystem/JAudio/JASDSPInterface.h"

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <cstring>

#if defined(__ARM_FEATURE_SIMD32)
#include <arm_acle.h>
#endif

// The ARM game target enables automatic zeroing for legacy code. The
// portable mixer fills these scratch buffers itself, including short reads.
#if __has_cpp_attribute(gnu::uninitialized)
#define MIXER_SCRATCH [[gnu::uninitialized]]
#else
#define MIXER_SCRATCH
#endif

namespace mixer {
namespace {

using Voice = JASystem::DSPInterface::DSPBuffer;
using Echo = JASystem::DSPInterface::FXBuffer;

constexpr unsigned kVoices = 64, kBlock = 16;    // Samples in a packed block
constexpr unsigned kMostNeeded = kPart * 8;      // A pitch is below 8

// Where the channels go, by the place the buffer has in the chip's own memory.
enum Bus : u8 { FrontLeft, FrontRight, BackLeft, BackRight, Echo0, Echo1, Echo2, Echo3, Spare0, Spare1, Spare2, kBuses };
int busOf(unsigned place) {
    switch (place) {
    case 0x0D00: return FrontLeft;
    case 0x0D60: return FrontRight;
    case 0x0F40: return BackLeft;
    case 0x0CA0: return BackRight;
    case 0x0DC0: return Echo0;
    case 0x0E20: return Echo1;
    case 0x0E80: return Echo2;
    case 0x0EE0: return Echo3;
    case 0x09A0: return Spare0;
    case 0x0FA0: return Spare1;
    case 0x0B00: return Spare2;
    }
    return -1;
}

// A bus holds whole samples, as in the chip: the rounding of every channel can be heard in the original too. (With
// four bits behind the point the difference to the chip is 40 dB under the sound, without them 60; mixer_check.)
alignas(8) s32 gBus[kBuses][kPart];
unsigned gUsed = ~0u;                            // The buses that are not all zero, one bit each
s32* use(int bus) { return gUsed |= 1u << bus, gBus[bus]; }

// What the chip remembers of a channel from one part to the next.
struct State {
    const u8* at;                                // Packed or plain samples still to be read
    u32 left;                                    // Samples up to the end or to the jump back
    s16 last[2];                                 // The two samples the next packed block builds on
    s16 ready[kBlock];                           // Of the block being read
    u8 readyCount;
    s16 before[4];                               // The resampler looks back three samples
    s16 history[24];                             // Of the filter
    s16 in, out[2];                           // Of the second filter
    u32 position;                                // In a wave that is made here, in the ring of a stream
    bool begins;                                 // The sound chip has not heard of it yet
};
State gState[kVoices];

Voice* gVoice;
Echo* gEcho;
const s16* gCurve;                               // 64 places between two samples, four factors each
const s16* gWaves;                               // Four waves of 64 samples
const s16* gSine;                                // A quarter turn in 128 steps
const s16* gPacked;                              // Sixteen pairs of factors
s32 gLevel = 4096;
Numbers gNumbers;
// Only the current mixer updates the working counters. The terminal and
// survey can sample the last completed part without touching that state.
struct Meter {
    std::atomic<unsigned> parts{}, voices{}, kinds{}, ways{};
    std::atomic<int> peak{};
} meter;
unsigned gHeard;

struct Line { s16 tail[8]; unsigned place; };
Line gLine[4];

// The records name places in the main memory by 32 bits; the test on the Mac has a main memory of its own.
s16* memory(u32 place) {
#if defined(__arm__)
    return reinterpret_cast<s16*>(place);
#else
    return reinterpret_cast<s16*>(mainMemory + place);
#endif
}

s16 limit(s32 v) {
#if defined(__ARM_FEATURE_SAT)
    return s16(__ssat(v, 16));
#else
    return s16(std::clamp<s32>(v, -32768, 32767));
#endif
}

// A product of 32 and 16 bits without its lowest 16.
s32 upper(s32 a, s32 b) {
#if defined(__ARM_FEATURE_SIMD32)
    s32 v;
    __asm__("smulwb %0, %1, %2" : "=r"(v) : "r"(a), "r"(b));
    return v;
#else
    return s32(s64(a) * s16(b) >> 16);
#endif
}

// Two products of 16 bits at once.
struct Pair { u32 bits; };
Pair pair(const s16* p) {
    Pair v;
    std::memcpy(&v.bits, p, 4);
    return v;
}
s32 products(Pair a, Pair b, s32 sum) {
#if defined(__ARM_FEATURE_SIMD32)
    return __smlad(a.bits, b.bits, sum);
#else
    return sum + s32(s16(a.bits)) * s16(b.bits) + s32(s16(a.bits >> 16)) * s16(b.bits >> 16);
#endif
}

// ---- The loops that nearly all the time goes into ----
//
// In the ARM11's own words, because its compiler leaves two cycles of waiting behind nearly every load and product.
// Every result is the one of the plain version below, bit for bit (Tools/mac/mixer_arm.py runs both).

#if defined(__ARM_FEATURE_SIMD32)
#define KERNEL [[gnu::naked, gnu::noinline, gnu::target("arm")]]

// to[i] += volume * from[i] >> 16 for a whole part.
KERNEL void addSteady(s32*, const s16*, s32) {
    __asm__(R"(
        push    {r4-r9, lr}
        mov     r3, #20
        ldmia   r1!, {r8, r9}
    1:  ldmia   r0, {r4-r7}
        subs    r3, r3, #1
        smlawb  r4, r2, r8, r4
        smlawt  r5, r2, r8, r5
        smlawb  r6, r2, r9, r6
        smlawt  r7, r2, r9, r7
        ldmneia r1!, {r8, r9}
        stmia   r0!, {r4-r7}
        bne     1b
        pop     {r4-r9, pc}
    )");
}

// to[i] += (now * from[i] >> 16) >> 15, and now += step after each.
KERNEL void addGliding(s32*, const s16*, s32, s32) {
    __asm__(R"(
        push    {r4-r11, lr}
        mov     lr, #20
    1:  ldmia   r1!, {r8, r9}
        subs    lr, lr, #1
        smulwb  r10, r2, r8
        add     r2, r2, r3
        smulwt  r8, r2, r8
        add     r2, r2, r3
        smulwb  r11, r2, r9
        add     r2, r2, r3
        smulwt  r9, r2, r9
        add     r2, r2, r3
        ldmia   r0, {r4-r7}
        add     r4, r4, r10, asr #15
        add     r5, r5, r8, asr #15
        add     r6, r6, r11, asr #15
        add     r7, r7, r9, asr #15
        stmia   r0!, {r4-r7}
        bne     1b
        pop     {r4-r11, pc}
    )");
}

// A part at the channel's pitch out of `raw`: four neighbours, weighted by the curve. Returns where it ended. The end of
// a pair of samples lies under the start of the next one, so the two samples in front of `to` are written as well.
KERNEL u32 resample(s16*, const s16*, const s16*, u32, u32) {
    __asm__(R"(
        push    {r4-r11, lr}
        ldr     r4, [sp, #36]
        mov     r5, #0x1F8
        mov     r6, #40
        sub     r0, r0, #4
    1:  and     r7, r5, r3, lsr #3
        mov     r9, r3, lsr #12
        ssat    r11, #16, r11, asr #15
        add     r7, r2, r7
        add     r9, r1, r9, lsl #1
        add     r3, r3, r4
        pkhbt   r10, r10, r11, lsl #16
        ldmia   r7, {r7, r8}
        str     r10, [r0], #4
        and     r11, r5, r3, lsr #3
        ldr     r10, [r9, #4]
        ldr     r9, [r9]
        add     r11, r2, r11
        mov     lr, r3, lsr #12
        smuad   r7, r7, r9
        ldmia   r11, {r11, r12}
        add     lr, r1, lr, lsl #1
        smlad   r7, r8, r10, r7
        ldr     r8, [lr, #4]
        ldr     lr, [lr]
        add     r3, r3, r4
        ssat    r10, #16, r7, asr #15
        smuad   r11, r11, lr
        subs    r6, r6, #1
        smlad   r11, r12, r8, r11
        bne     1b
        ssat    r11, #16, r11, asr #15
        pkhbt   r10, r10, r11, lsl #16
        str     r10, [r0]
        mov     r0, r3
        pop     {r4-r11, pc}
    )");
}

// Opens packed blocks of 9 bytes. A sample is a step plus the two before it, each weighted; its two registers change
// places instead of being moved, and the product with the older one is made while the newer one is still on its way.
KERNEL void unpackNine(const u8*, unsigned, s16*, s16*, const s16*) {
    __asm__(R"(
        .macro  SAMPLE one, two, newer, older, shift
        and     \two, r7, r6, lsl #\shift
        mov     \two, \two, asr r5
        smlatb  \two, r4, \newer, \two
        ssat    \older, #16, \one, asr #11
        strh    \older, [r2], #2
        smlabb  \two, r4, \older, \two
        .endm
        push    {r4-r11, lr}
        ldr     lr, [sp, #36]
        ldrsh   r8, [r3]
        ldrsh   r9, [r3, #2]
        mov     r7, #0xF0000000
    1:  ldrb    r12, [r0]
        ldr     r6, [r0, #1]
        and     r4, r12, #15
        mov     r5, r12, lsr #4
        ldr     r4, [lr, r4, lsl #2]
        rev     r6, r6
        rsb     r5, r5, #17
        and     r10, r7, r6
        mov     r10, r10, asr r5
        smlatb  r10, r4, r9, r10
        smlabb  r10, r4, r8, r10
        SAMPLE  r10, r11, r8, r9, 4
        SAMPLE  r11, r10, r9, r8, 8
        SAMPLE  r10, r11, r8, r9, 12
        SAMPLE  r11, r10, r9, r8, 16
        SAMPLE  r10, r11, r8, r9, 20
        SAMPLE  r11, r10, r9, r8, 24
        SAMPLE  r10, r11, r8, r9, 28
        ldr     r6, [r0, #5]
        add     r0, r0, #9
        rev     r6, r6
        SAMPLE  r11, r10, r9, r8, 0
        SAMPLE  r10, r11, r8, r9, 4
        SAMPLE  r11, r10, r9, r8, 8
        SAMPLE  r10, r11, r8, r9, 12
        SAMPLE  r11, r10, r9, r8, 16
        SAMPLE  r10, r11, r8, r9, 20
        SAMPLE  r11, r10, r9, r8, 24
        SAMPLE  r10, r11, r8, r9, 28
        subs    r1, r1, #1
        ssat    r8, #16, r11, asr #11
        strh    r8, [r2], #2
        bne     1b
        strh    r8, [r3]
        strh    r9, [r3, #2]
        pop     {r4-r11, pc}
        .purgem SAMPLE
    )");
}

// One echo whose filter has a single tap, `count` samples: t = from[i] * tap >> 15 goes into its own buffer, and
// t * volume >> 15 into another. `factors`: the tap below, the volume above.
KERNEL void echoTap(const s16*, s32*, s32*, u32, unsigned) {
    __asm__(R"(
        push    {r4-r11, lr}
        ldr     r4, [sp, #36]
    1:  ldr     r5, [r0], #4
        ldmia   r1, {r10, r11}
        subs    r4, r4, #2
        smulbb  r6, r5, r3
        smultb  r7, r5, r3
        ldmia   r2, {r12, lr}
        mov     r6, r6, asr #15
        mov     r7, r7, asr #15
        smulbt  r8, r6, r3
        smulbt  r9, r7, r3
        add     r12, r12, r6
        add     lr, lr, r7
        add     r10, r10, r8, asr #15
        add     r11, r11, r9, asr #15
        stmia   r2!, {r12, lr}
        stmia   r1!, {r10, r11}
        bne     1b
        pop     {r4-r11, pc}
    )");
}

// to[i] = from[i], limited to 16 bits.
KERNEL void narrow(s16*, const s32*) {
    __asm__(R"(
        push    {r4-r7, lr}
        mov     r2, #20
    1:  ldmia   r1!, {r4-r7}
        subs    r2, r2, #1
        ssat    r4, #16, r4
        ssat    r5, #16, r5
        ssat    r6, #16, r6
        ssat    r7, #16, r7
        pkhbt   r4, r4, r5, lsl #16
        pkhbt   r5, r6, r7, lsl #16
        stmia   r0!, {r4, r5}
        bne     1b
        pop     {r4-r7, pc}
    )");
}

// The finished part: both sides times the level (below 8), limited. Returns the loudest sample.
KERNEL unsigned finish(const s32*, const s32*, s16*, s16*, s32) {
    __asm__(R"(
        push    {r4-r11, lr}
        ldr     r4, [sp, #36]
        mov     r5, #0
        mov     lr, #40
    1:  ldmia   r0!, {r6, r7}
        ldmia   r1!, {r8, r9}
        mov     r6, r6, lsl #4
        mov     r7, r7, lsl #4
        mov     r8, r8, lsl #4
        mov     r9, r9, lsl #4
        smulwb  r6, r6, r4
        smulwb  r7, r7, r4
        smulwb  r8, r8, r4
        smulwb  r9, r9, r4
        ssat    r6, #16, r6
        ssat    r7, #16, r7
        ssat    r8, #16, r8
        ssat    r9, #16, r9
        pkhbt   r6, r6, r7, lsl #16
        mov     r12, #0
        pkhbt   r8, r8, r9, lsl #16
        ssub16  r7, r12, r6
        str     r6, [r2], #4
        sel     r7, r7, r6
        ssub16  r9, r12, r8
        str     r8, [r3], #4
        sel     r9, r9, r8
        usub16  r12, r5, r7
        sel     r5, r5, r7
        usub16  r12, r5, r9
        sel     r5, r5, r9
        subs    lr, lr, #1
        bne     1b
        uxth    r0, r5
        cmp     r0, r5, lsr #16
        movlt   r0, r5, lsr #16
        pop     {r4-r11, pc}
    )");
}
#undef KERNEL
#else
void addSteady(s32* to, const s16* from, s32 volume) {
    for (unsigned i = 0; i < kPart; ++i) to[i] += upper(volume, from[i]);
}
void addGliding(s32* to, const s16* from, s32 now, s32 step) {
    for (unsigned i = 0; i < kPart; ++i, now += step) to[i] += upper(now, from[i]) >> 15;
}
u32 resample(s16* out, const s16* raw, const s16* curves, u32 at, u32 pitch) {
    for (unsigned i = 0; i < kPart; ++i, at += pitch) {
        const s16 *curve = curves + (at & 0xFFF) / 64 * 4, *from = raw + (at >> 12);
        out[i] = limit(products(pair(curve + 2), pair(from + 2), products(pair(curve), pair(from), 0)) >> 15);
    }
    return at;
}
void unpackNine(const u8* from, unsigned blocks, s16* to, s16* last, const s16* packed) {
    for (; blocks; --blocks, from += 9) {
        const s32 scale = 1 << (from[0] >> 4), a = packed[(from[0] & 15) * 2], b = packed[(from[0] & 15) * 2 + 1];
        for (unsigned i = 0; i < kBlock; ++i) {
            const s32 step = (i & 1 ? s32(u32(from[1 + i / 2]) << 28) >> 28 : s32(s8(from[1 + i / 2])) >> 4) * 0x800;
            const s16 v = limit((a * last[0] + b * last[1] + scale * step) >> 11);
            last[1] = last[0], last[0] = v;
            *to++ = v;
        }
    }
}
void echoTap(const s16* from, s32* to, s32* own, u32 factors, unsigned count) {
    for (unsigned i = 0; i < count; ++i) {
        const s32 t = from[i] * s16(factors) >> 15;
        own[i] += t, to[i] += t * (s32(factors) >> 16) >> 15;
    }
}
void narrow(s16* to, const s32* from) {
    for (unsigned i = 0; i < kPart; ++i) to[i] = limit(from[i]);
}
unsigned finish(const s32* fromLeft, const s32* fromRight, s16* left, s16* right, s32 level) {
    int peak = 0;
    for (unsigned i = 0; i < kPart; ++i) {
        left[i] = limit(upper(fromLeft[i] * 16, level)), right[i] = limit(upper(fromRight[i] * 16, level));
        peak = std::max({peak, std::abs(int(left[i])), std::abs(int(right[i]))});
    }
    return unsigned(peak);
}
#endif

// ---- Reading samples ----

// The smaller blocks: 5 bytes, two bits for a step.
void unpackFive(const u8* from, s16* to, s16 (&last)[2]) {
    const s32 scale = 1 << (from[0] >> 4), a = gPacked[(from[0] & 15) * 2], b = gPacked[(from[0] & 15) * 2 + 1];
    const Pair coefficients{u16(a) | (u32(u16(b)) << 16)};
    Pair history = pair(last);
    for (unsigned i = 1; i < 5; ++i)
        for (int shift = 6; shift >= 0; shift -= 2) {
            const s32 v = limit(products(coefficients, history, scale * ((s32(u32(from[i]) << (24 + 6 - shift)) >> 30) * 0x2000)) >> 11);
            history.bits = (history.bits << 16) | u16(v);
            *to++ = s16(v);
        }
    std::memcpy(last, &history.bits, sizeof history.bits);
}
void unpack(const u8* from, bool small, unsigned blocks, s16* to, s16 (&last)[2]) {
    if (!small) unpackNine(from, blocks, to, last, gPacked);
    else for (; blocks; --blocks, from += 5, to += kBlock) unpackFive(from, to, last);
}

struct Source { unsigned samples, bytes; };      // Of a block

// Goes to a sample of the voice's sound; a packed block is opened up to it.
void seek(const Voice& v, State& s, const Source& source, u32 sample) {
    const u8* base = os::aram(v.field_0x118);
    s.readyCount = 0;
    s.at = base + sample / source.samples * source.bytes;
    if (source.samples == kBlock && sample % kBlock) {
        s16 block[kBlock];
        unpack(s.at, source.bytes == 5, 1, block, s.last);
        s.at += source.bytes;
        s.readyCount = u8(kBlock - sample % kBlock);
        std::copy(block + sample % kBlock, block + kBlock, s.ready + kBlock - s.readyCount);
    }
}

// Reads so many samples; false when the sound came to its end (the rest is silence).
bool read(const Voice& v, State& s, const Source& source, s16* to, unsigned count) {
    while (count) {
        if (!s.left) {
            if (!v.field_0x102) {
                std::fill(to, to + count, s16(0));
                return false;
            }
            const u32 start = v.field_0x110, end = v.field_0x114;
            if (end <= start) {
                std::fill(to, to + count, s16(0));
                return false;
            }
            s.left = end - start;
            s.last[0] = v.field_0x104, s.last[1] = v.field_0x106;
            seek(v, s, source, start);
        }
        unsigned n = std::min<u32>(count, s.left);
        if (source.samples == kBlock) {
            if (s.readyCount) {
                n = std::min<unsigned>(n, s.readyCount);
                std::copy_n(s.ready + kBlock - s.readyCount, n, to);
                s.readyCount -= u8(n);
            } else if (n >= kBlock) {
                const unsigned blocks = n / kBlock;
                unpack(s.at, source.bytes == 5, blocks, to, s.last);
                s.at += blocks * source.bytes;
                n = blocks * kBlock;
            } else {
                unpack(s.at, source.bytes == 5, 1, s.ready, s.last);
                s.at += source.bytes;
                s.readyCount = kBlock;
                continue;
            }
        } else if (source.bytes == 8) {
            for (unsigned i = 0; i < n; ++i) to[i] = s16(s8(*s.at++) * 256);
        } else {
            for (unsigned i = 0; i < n; ++i, s.at += 2) to[i] = s16(s.at[0] << 8 | s.at[1]);
        }
        to += n, count -= n, s.left -= n;
    }
    return true;
}

// Copies samples whose high byte comes first, as the game leaves them for the chip.
void copySwapped(const s16* from, s16* to, unsigned count) {
#if defined(__ARM_FEATURE_SIMD32)
    for (; count >= 2; count -= 2, from += 2, to += 2) {
        const u32 two = __rev16(pair(from).bits);
        std::memcpy(to, &two, 4);
    }
#endif
    for (; count; --count, ++from) *to++ = s16(__builtin_bswap16(u16(*from)));
}

// Music from the disc: plain samples in a ring of the main memory, which the game fills while they are played. The
// game reads how much is left of the ring and of the piece.
bool stream(Voice& v, State& s, s16* to, unsigned count) {
    const s16* ring = memory(v.field_0x118);
    const u32 size = u32(v.field_0x114) >> 16, whole = v.field_0x74;
    if (!size || s.position > size) {
        std::fill_n(to, count, s16(0));
        return false;
    }
    u32 rest = size - s.position;
    v.field_0x6c = rest << 16;                   // As it was before this part, like the chip
    const unsigned n = std::min<u32>(count, whole);
    for (unsigned done = 0; done < n;) {
        if (!rest) rest = size;
        const unsigned some = std::min<u32>(n - done, rest);
        copySwapped(ring + (size - rest), to + done, some);
        rest -= some, done += some;
    }
    std::fill(to + n, to + count, s16(0));
    s.position = size - rest;
    v.field_0x74 = whole - n;
    return n == count;
}

// ---- A channel ----

// The waves that are made here.
bool wave(unsigned kind, State& s, u32 pitch, s16* to) {
    u32 at = s.position;
    switch (kind) {
    case 0:
    case 3:
        for (unsigned i = 0; i < kPart; ++i, at += pitch >> 1) to[i] = (at & 0xFFFF) < (kind ? 0x4000u : 0x8000u) ? 0x4000 : -0x4000;
        break;
    case 1:
        for (unsigned i = 0; i < kPart; ++i, at += pitch >> 1) to[i] = s16(at);
        break;
    case 4: case 7: case 10: case 11: case 12: {
        const s16* from = gWaves + (kind == 4 ? 0 : kind == 11 ? 2 : kind == 12 ? 3 : 1) * 64;
        for (unsigned i = 0; i < kPart; ++i, at += pitch >> 1) to[i] = from[at >> 10 & 63];
        break;
    }
    default: return false;
    }
    s.position = at & 0xFFFF;
    return true;
}

// The channel's own sound at its own pitch, 80 samples. False: nothing to hear.
bool make(unsigned number, Voice& v, s16* out) {
    State& s = gState[number];
    const unsigned kind = v.field_0x100;
    if (v.field_0x8) {                           // It starts
        s = {};
        v.field_0x8 = 0;
    }
    if (v.field_0xc) {                           // It stands still: the last sample goes on, so that nothing clicks
        std::fill(out, out + kPart, s16(v.field_0x66));
        return true;
    }
    const u32 pitch = v.field_0x4;
    if (kind < 0x21 && !u32(v.field_0x118)) {
        gNumbers.kinds |= 2;
        return wave(kind, s, pitch, out);
    }
    gNumbers.kinds |= kind < 32 ? 1u << kind : 1;

    const Source source{unsigned(s16(v.field_0x64)), kind};
    u32 at = u16(v.field_0x60);
    const unsigned needed = (at + kPart * pitch) >> 12;
    if (needed > kMostNeeded) {
        v.field_0x2 = 1;
        return false;
    }
    // The four history samples and every requested sample (including
    // silence at the end of a source) are written before interpolation.
    // Don't zero the maximum-pitch buffer for each active voice at 400 Hz.
    MIXER_SCRATCH s16 raw[4 + kMostNeeded];
    for (unsigned i = 0; i < 4; ++i) raw[i] = s.before[i];
    bool more;
    if (kind == 0x21) more = stream(v, s, raw + 4, needed);
    else if (kind == 9 || kind == 5 || kind == 8 || kind == 16) {
        if (!s.at) {
            const u32 start = source.samples == 1 ? u32(int(v.field_0x68)) : 0;
            s.left = u32(v.field_0x114) - start;
            seek(v, s, source, start);
        }
        more = read(v, s, source, raw + 4, needed);
    } else return false;
    if (!more) v.field_0x2 = 1;                  // The game takes the channel back

    if (pitch >> 12 >= 4)
        for (unsigned i = 0; i < kPart; ++i) at += pitch, out[i] = raw[at >> 12];
    else at = resample(out, raw, gCurve, at, pitch);
    for (unsigned i = 0; i < 4; ++i) s.before[i] = raw[(at >> 12) + i];
    v.field_0x60 = s16(at & 0xFFF);
    return true;
}

void filter(const Voice& v, State& s, s16* samples) {
    const unsigned mode = u16(v.field_0x108), taps = std::min<unsigned>(mode & 0x1F, 8);
    const bool plain = v.field_0x120[0] == 0x7FFF && !v.field_0x120[1] && !v.field_0x120[2] && !v.field_0x120[3];
    if (taps && !plain) {
        gNumbers.ways |= 1u << 17;
        MIXER_SCRATCH s16 factor[8], line[8 + kPart];
        for (unsigned i = 0; i < 8; ++i) factor[7 - i] = i < taps ? s16(v.field_0x120[i]) : s16(0);
        std::copy_n(s.history, 8, line);
        std::copy_n(samples, kPart, line + 8);
        std::copy_n(line + kPart, 8, s.history);
        for (unsigned i = 0; i < kPart; ++i) {
            s32 sum = 0;
            for (unsigned k = 0; k < 8; k += 2) sum = products(pair(factor + k), pair(line + 1 + i + k), sum);
            samples[i] = limit(sum >> 15);
        }
    }
    if (mode & 0x20 && !(v.field_0x148[0] == 0x7FFF && !v.field_0x148[1] && !v.field_0x148[2] && !v.field_0x148[3])) {
        gNumbers.ways |= 1u << 18;
        const s32 b1 = v.field_0x148[0], b2 = v.field_0x148[1], a1 = v.field_0x148[2], a2 = v.field_0x148[3];
        for (unsigned i = 0; i < kPart; ++i) {
            const s16 now = limit(s32((s64(b1) * samples[i] + s64(b2) * s.in + s64(a1) * s.out[0] + s64(a2) * s.out[1]) >> 15));
            s.in = samples[i];
            s.out[1] = s.out[0], s.out[0] = now;
            samples[i] = now;
        }
    }
}

// Adds the samples with a volume that glides; volumes are whole at 0x8000, a full one gives half the sample.
// Returns where the volume came to.
s32 add(int bus, const s16* from, s32 volume, s32 target) {
    if (!volume && !target) return 0;
    s32* to = use(bus);
    if (volume == target) {
        addSteady(to, from, volume);
        return volume;
    }
    const s32 step = (target - volume) * 32768 / s32(kPart);
    addGliding(to, from, volume * 32768, step);
    return (volume * 32768 + step * s32(kPart)) >> 15;
}

void channel(unsigned number) {
    Voice& v = gVoice[number];
    if (!u16(v.field_0x0) || u16(v.field_0x2)) return;
    alignas(8) MIXER_SCRATCH s16 room[4 + kPart];
    s16* const samples = room + 4;               // resample() writes in front of it
    if (!make(number, v, samples)) return;
    ++gHeard;
    if (!v.field_0xc) {
        filter(v, gState[number], samples);
        v.field_0x66 = samples[kPart - 1];
    }
    const bool leaving = v.field_0x10a;          // Asked to stop: it fades instead of breaking off
    if (v.field_0x58) {
        gNumbers.ways |= 1u << 16;
        // Four corners of a room: from left to right and from front to back.
        const unsigned place = u16(v.field_0x50), side = place >> 8 & 0x7F, back = place & 0x7F;
        const s32 volume = v.field_0x54, target = leaving ? volume / 2 : s32(s16(u16(v.field_0x56)));
        const s32 echo = u16(v.field_0x52);
        if (leaving && !target) v.field_0x2 = 1;
        const s32 leftRight[2]{gSine[side ^ 0x7F], gSine[side]}, frontBack[2]{gSine[back ^ 0x7F], gSine[back]};
        for (unsigned i = 0; i < 4; ++i) {
            const s32 corner = leftRight[i & 1] * frontBack[i >> 1] >> 16;
            static constexpr Bus kDry[]{FrontLeft, FrontRight, BackLeft, BackRight};
            const s32 now = corner * volume >> 16, then = corner * target >> 16;
            add(kDry[i], samples, now, then);
            if (echo && i < 2) add(Echo2 + i, samples, now * echo >> 15, then * echo >> 15);
        }
        v.field_0x54 = s16(target);
        return;
    }
    bool silent = true;
    for (unsigned i = 0; i < 6; ++i) {
        BE(u16)* const way = &v.field_0x10[0][0] + i * 4; // Buffer, volume asked for, volume now
        const s32 volume = s16(u16(way[2]));
        if (leaving) way[1] = u16(volume / 2);
        const s32 target = s16(u16(way[1]));
        silent &= !target;
        const int bus = busOf(way[0]);
        if (bus < 0) continue;
        gNumbers.ways |= 1u << bus;
        way[2] = u16(add(bus, samples, volume, target));
    }
    if (leaving && silent) v.field_0x2 = 1;
}

// ---- The delay lines ----

void filterLine(const Echo& e, s16* line) {
    s16 factor[8];
    for (unsigned i = 0; i < 8; ++i) factor[i] = e.field_0x10[i];
    for (unsigned i = 0; i < kPart; ++i) {
        s32 sum = 0;
        for (unsigned k = 0; k < 8; k += 2) sum = products(pair(line + i + k), pair(factor + k), sum);
        line[i] = limit(sum >> 15);
    }
}

s16* linePlace(const Echo& e, const Line& l) { return memory(e.field_0x4) + l.place * kPart; }

void echoOut(unsigned number) {
    const Echo& e = gEcho[number];
    Line& l = gLine[number];
    const unsigned mode = u16(s16(e.field_0x0));
    if (!mode || !u32(e.field_0x4) || !s16(e.field_0x2)) return;
    if (l.place >= u16(s16(e.field_0x2))) l.place = 0;
    const struct { int bus; s32 volume; } to[]{{busOf(u16(s16(e.field_0x8))), e.field_0xa}, {busOf(u16(s16(e.field_0xc))), e.field_0xe}};
    const s16* const from = linePlace(e, l);
    s32* own = use(Echo0 + number);

    // What the game asks for: the sample but one of the filter alone, heard on one side.
    const unsigned heard = to[0].volume ? 0 : 1;
    if ((mode & 3) == 1 && !to[heard ^ 1].volume && to[heard].bus >= 0 && to[heard].bus != int(Echo0 + number) && s16(e.field_0x10[6]) >= 0 &&
        !e.field_0x10[0] && !e.field_0x10[1] && !e.field_0x10[2] && !e.field_0x10[3] && !e.field_0x10[4] && !e.field_0x10[5] && !e.field_0x10[7]) {
        const u32 factors = u32(u16(s16(e.field_0x10[6]))) | u32(to[heard].volume) << 16;
        s32* other = use(to[heard].bus);
        echoTap(l.tail + 6, other, own, factors, 2);
        echoTap(from, other + 2, own + 2, factors, kPart - 2);
        std::memcpy(l.tail, from + kPart - 8, sizeof l.tail);
        return;
    }
    MIXER_SCRATCH s16 line[8 + kPart];
    std::copy_n(l.tail, 8, line);
    std::copy_n(from, kPart, line + 8);
    std::copy_n(line + kPart, 8, l.tail);
    if (mode & 1) filterLine(e, line);
    for (const auto& t : to) {
        if (t.bus < 0 || !t.volume) continue;
        s32* other = use(t.bus);
        for (unsigned i = 0; i < kPart; ++i) other[i] += line[i] * t.volume >> 15;
    }
    if (mode & 2) filterLine(e, line);
    for (unsigned i = 0; i < kPart; ++i) own[i] += line[i];
}

void echoIn(unsigned number) {
    const Echo& e = gEcho[number];
    Line& l = gLine[number];
    if (!s16(e.field_0x0) || !u32(e.field_0x4) || !s16(e.field_0x2)) return;
    narrow(linePlace(e, l), gBus[Echo0 + number]);
    if (++l.place >= u16(s16(e.field_0x2))) l.place = 0;
}

} // namespace

void tables(unsigned, void* records, const s16* resampler, const s16* packed, void* effects) {
    gCurve = resampler, gWaves = resampler + 256, gSine = resampler + 512;
    gPacked = packed;
    gVoice = static_cast<Voice*>(records);
    gEcho = static_cast<Echo*>(effects);
}
void level(float level) { gLevel = s32(level * 4096); }

void beginPart() {
    for (unsigned i = 0; i < kBuses; ++i)
        if (gUsed >> i & 1) std::memset(gBus[i], 0, sizeof gBus[i]);
    gUsed = 0;
    if (!gEcho) return;
    for (unsigned i = 0; i < 4; ++i) echoOut(i);
}

void mix(unsigned first, unsigned count) {
    if (!gVoice) return;
    for (unsigned i = first; i < first + count; ++i) channel(i);
}

void endPart(s16* left, s16* right) {
    s32 *const l = gBus[FrontLeft], *const r = gBus[FrontRight];
    // What lies behind the listener comes out of two speakers in opposite phase, as the surround sound of the time does it.
    if (gUsed & (1u << BackLeft | 1u << BackRight))
        for (unsigned i = 0; i < kPart; ++i) {
            const s32 back = (gBus[BackLeft][i] + gBus[BackRight][i]) / 2;
            l[i] += back, r[i] -= back;
        }
    int peak = 0;
    if (gLevel >= 0 && gLevel < 32768) peak = int(finish(l, r, left, right, gLevel));
    else
        for (unsigned i = 0; i < kPart; ++i) {
            left[i] = limit(s32(s64(l[i]) * gLevel >> 12));
            right[i] = limit(s32(s64(r[i]) * gLevel >> 12));
            peak = std::max({peak, std::abs(int(left[i])), std::abs(int(right[i]))});
        }
    gUsed |= 1u << FrontLeft | 1u << FrontRight;
    auto old = meter.peak.load(std::memory_order_relaxed);
    while (old < peak && !meter.peak.compare_exchange_weak(old, peak, std::memory_order_relaxed)) {}
    meter.voices.store(gHeard, std::memory_order_relaxed);
    gHeard = 0;
    meter.kinds.store(gNumbers.kinds, std::memory_order_relaxed);
    meter.ways.store(gNumbers.ways, std::memory_order_relaxed);
    meter.parts.store(++gNumbers.parts, std::memory_order_release);
    if (!gEcho) return;
    for (unsigned i = 0; i < 4; ++i) echoIn(i);
}

// ---- For the sound chip ----

namespace {

u16 gLines[16];                                  // The delay lines as the chip knows them
u32 gLinePlaces[4];
u16 gNewLines;

// The lines in the one form the game uses, as echoOut() has it. False: another one.
bool lines() {
    u16 now[16]{};
    unsigned blocks = 0;
    for (unsigned n = 0; n < 4; ++n) {
        const Echo& e = gEcho[n];
        const u32 place = e.field_0x4;
        const unsigned mode = u16(s16(e.field_0x0)), size = u16(s16(e.field_0x2));
        if (mode && place && size) {
            const unsigned heard = s16(e.field_0xa) ? 0 : 1;
            const int bus = busOf(u16(s16(heard ? e.field_0xc : e.field_0x8)));
            const s16 volume = heard ? e.field_0xe : e.field_0xa, other = heard ? e.field_0xa : e.field_0xe;
            if ((mode & 3) != 1 || other || bus < 0 || bus == int(Echo0 + n)) return false;
            for (unsigned i = 0; i < 8; ++i)
                if (i != 6 && s16(e.field_0x10[i])) return false;
            now[n * 4] = u16(size), now[n * 4 + 1] = u16(bus), now[n * 4 + 2] = u16(s16(e.field_0x10[6])), now[n * 4 + 3] = u16(volume);
            blocks += size;
        }
        if (now[n * 4] != gLines[n * 4] || place != gLinePlaces[n]) gNewLines = 15; // They lie one behind the other
        gLinePlaces[n] = place;
    }
    std::memcpy(gLines, now, sizeof gLines);
    return blocks <= GAME_LINE_BLOCKS;
}

void word32(u16* to, u32 v) { to[0] = u16(v), to[1] = u16(v >> 16); }

// Packed blocks: which of them are opened and what is taken of them, step for step as read() does it.
[[gnu::hot]] bool pieces(const Voice& v, State& s, const Source& source, unsigned count, u16* c, u16*& p, const u16* end, u32 sounds) {
    bool first = true;
    const auto put = [&](unsigned kind, unsigned take, unsigned blocks, unsigned skip) {
        p[PIECE_KIND] = u16(kind), p[PIECE_TAKE] = u16(take), p[PIECE_BLOCKS] = u16(blocks), p[PIECE_SKIP] = u16(skip);
        ++c[CH_PIECES];
        p += PIECE_WORDS;
    };
    while (count) {
        if (p + PIECE_WORDS > end) return false;
        unsigned skip = 0, looped = 0;
        if (!s.left) {
            const u32 start = v.field_0x110, stop = v.field_0x114;
            if (!v.field_0x102 || stop <= start) {
                put(PIECE_SILENCE, count, 0, 0);
                return false;
            }
            s.left = stop - start;
            looped = PIECE_LOOPED;
            word32(p + PIECE_LAST, u32(u16(s16(v.field_0x104))) | u32(u16(s16(v.field_0x106))) << 16);
            s.readyCount = 0;
            s.at = os::aram(v.field_0x118) + start / kBlock * source.bytes;
            skip = start % kBlock;
        }
        unsigned n = std::min<u32>(count, s.left);
        if (s.readyCount) {
            n = std::min<unsigned>(n, s.readyCount);
            if (first) c[CH_PIECES] |= u16((kBlock - s.readyCount) << 8), c[CH_WAYS] |= u16(n << 8);
            s.readyCount -= u8(n);
        } else {
            const unsigned blocks = (skip + n + kBlock - 1) / kBlock;
            word32(p + PIECE_ADDRESS, sounds + u32(s.at - os::aram(0)));
            put(PIECE_PACKED | looped, n, blocks, skip);
            s.at += blocks * source.bytes;
            s.readyCount = u8(blocks * kBlock - skip - n);
        }
        first = false;
        count -= n, s.left -= n;
    }
    return true;
}

// One channel. Returns where the next one goes; `c` when there is nothing to hear.
[[gnu::hot]] u16* describeChannel(unsigned number, u16* const c, const u16* end, u32 sounds) {
    Voice& v = gVoice[number];
    if (!u16(v.field_0x0) || u16(v.field_0x2) || c + 200 > end) return c;
    State& s = gState[number];
    u16* p = c + CH_HEAD;
    unsigned flags = 0;
    c[CH_NUMBER] = u16(number), c[CH_PIECES] = c[CH_WAYS] = 0;
    if (v.field_0x8) s = {}, v.field_0x8 = 0, s.begins = true;
    if (s.begins) flags = CH_START;
    const bool stands = v.field_0xc;
    const unsigned kind = v.field_0x100;
    const u32 pitch = v.field_0x4;
    if (stands) flags |= CH_HOLD;
    else if (kind < 0x21 && !u32(v.field_0x118)) {
        gNumbers.kinds |= 2;
        if (!wave(kind, s, pitch, reinterpret_cast<s16*>(p))) return c;
        flags |= CH_READY;
        p += kPart;
    } else {
        gNumbers.kinds |= kind < 32 ? 1u << kind : 1;
        const Source source{unsigned(s16(v.field_0x64)), kind};
        const u32 at = u16(v.field_0x60), after = at + kPart * pitch;
        const unsigned needed = after >> 12;
        if (needed > kMostNeeded) {
            v.field_0x2 = 1;
            return c;
        }
        bool more;
        if (kind == 9) {
            if (!s.at) s.left = v.field_0x114, s.readyCount = 0, s.at = os::aram(v.field_0x118);
            more = pieces(v, s, source, needed, c, p, end - 64, sounds);
        } else if (kind == 0x21 || kind == 5 || kind == 8 || kind == 16) {
            // Rare ones are read here; the chip gets their samples.
            const unsigned words = (needed + 1) & ~1u;
            if (p + PIECE_WORDS + words + 64 > end) return c;
            s16* const to = reinterpret_cast<s16*>(p + PIECE_WORDS);
            if (kind == 0x21) more = stream(v, s, to, needed);
            else {
                if (!s.at) {
                    const u32 start = source.samples == 1 ? u32(int(v.field_0x68)) : 0;
                    s.left = u32(v.field_0x114) - start;
                    seek(v, s, source, start);
                }
                more = read(v, s, source, to, needed);
            }
            p[PIECE_KIND] = PIECE_HERE, p[PIECE_TAKE] = u16(needed), p[PIECE_BLOCKS] = p[PIECE_SKIP] = 0;
            c[CH_PIECES] = 1;
            p += PIECE_WORDS + words;
        } else return c;
        if (!more) v.field_0x2 = 1;              // The game takes the channel back
        if (pitch >> 12 >= 4) flags |= CH_NEAREST;
        c[CH_PITCH] = u16(pitch), c[CH_FRACTION] = u16(at), c[CH_END] = u16(needed);
        v.field_0x60 = s16(after & 0xFFF);
    }
    ++gHeard;

    // Its ways: see channel()
    unsigned ways = 0;
    const auto way = [&](int bus, s32 volume, s32 target) -> s32 {
        if (!volume && !target) return 0;
        const s32 step = volume == target ? 0 : (target - volume) * 32768 / s32(kPart);
        p[WAY_BUS] = u16(bus), p[WAY_VOLUME] = u16(volume);
        word32(p + WAY_STEP, u32(step));
        p += WAY_WORDS, ++ways;
        return step ? (volume * 32768 + step * s32(kPart)) >> 15 : volume;
    };
    const bool leaving = v.field_0x10a;
    if (v.field_0x58) {
        gNumbers.ways |= 1u << 16;
        const unsigned place = u16(v.field_0x50), side = place >> 8 & 0x7F, back = place & 0x7F;
        const s32 volume = v.field_0x54, target = leaving ? volume / 2 : s32(s16(u16(v.field_0x56)));
        const s32 echo = u16(v.field_0x52);
        if (leaving && !target) v.field_0x2 = 1;
        const s32 leftRight[2]{gSine[side ^ 0x7F], gSine[side]}, frontBack[2]{gSine[back ^ 0x7F], gSine[back]};
        for (unsigned i = 0; i < 4; ++i) {
            const s32 corner = leftRight[i & 1] * frontBack[i >> 1] >> 16;
            static constexpr Bus kDry[]{FrontLeft, FrontRight, BackLeft, BackRight};
            const s32 now = corner * volume >> 16, then = corner * target >> 16;
            way(kDry[i], now, then);
            if (echo && i < 2) way(Echo2 + i, now * echo >> 15, then * echo >> 15);
        }
        v.field_0x54 = s16(target);
    } else {
        bool silent = true;
        for (unsigned i = 0; i < 6; ++i) {
            BE(u16)* const w = &v.field_0x10[0][0] + i * 4;
            const s32 volume = s16(u16(w[2]));
            if (leaving) w[1] = u16(volume / 2);
            const s32 target = s16(u16(w[1]));
            silent &= !target;
            const int bus = busOf(w[0]);
            if (bus < 0) continue;
            gNumbers.ways |= 1u << bus;
            w[2] = u16(way(bus, volume, target));
        }
        if (leaving && silent) v.field_0x2 = 1;
    }
    c[CH_WAYS] |= u16(ways);

    // Its filters: see filter()
    if (!stands) {
        const unsigned mode = u16(v.field_0x108), taps = std::min<unsigned>(mode & 0x1F, 8);
        if (taps && !(v.field_0x120[0] == 0x7FFF && !v.field_0x120[1] && !v.field_0x120[2] && !v.field_0x120[3])) {
            gNumbers.ways |= 1u << 17;
            flags |= CH_FILTER;
            for (unsigned i = 0; i < 8; ++i) p[7 - i] = i < taps ? u16(s16(v.field_0x120[i])) : u16(0);
            p += 8;
        }
        if (mode & 0x20 && !(v.field_0x148[0] == 0x7FFF && !v.field_0x148[1] && !v.field_0x148[2] && !v.field_0x148[3])) {
            gNumbers.ways |= 1u << 18;
            flags |= CH_SECOND;
            for (unsigned i = 0; i < 4; ++i) p[i] = u16(s16(v.field_0x148[i]));
            p += 4;
        }
    }
    c[CH_FLAGS] = u16(flags), c[CH_WORDS] = u16(p - c);
    s.begins = false;
    return p;
}

} // namespace

namespace { u16 *gList, *gListAt; const u16* gListEnd; }

bool beginList(u16* list, unsigned room, bool signal) {
    if (!gVoice || !gEcho || gLevel < 0 || gLevel >= 32768 || !lines()) return false;
    std::memset(list, 0, LIST_HEAD * 2);
    list[LIST_LEVEL] = u16(gLevel), list[LIST_CLEAR] = gNewLines, list[LIST_SIGNAL] = signal;
    gNewLines = 0;
    gList = list, gListAt = list + LIST_HEAD, gListEnd = list + room;
    return true;
}
void describe(unsigned first, unsigned count, u32 sounds) {
    for (unsigned i = first; i < first + count; ++i)
        if (u16* const next = describeChannel(i, gListAt, gListEnd, sounds); next != gListAt) gListAt = next, ++gList[LIST_COUNT];
}
unsigned endList() { return unsigned(gListAt - gList); }
void describeEcho(u16 (&to)[16]) { std::memcpy(to, gLines, sizeof gLines); }
void heard(int peak) {
    auto old = meter.peak.load(std::memory_order_relaxed);
    while (old < peak && !meter.peak.compare_exchange_weak(old, peak, std::memory_order_relaxed)) {}
    meter.voices.store(gHeard, std::memory_order_relaxed);
    gHeard = 0;
    meter.kinds.store(gNumbers.kinds, std::memory_order_relaxed);
    meter.ways.store(gNumbers.ways, std::memory_order_relaxed);
    meter.parts.store(++gNumbers.parts, std::memory_order_release);
}
const s16* curve() { return gCurve; }
void packedFactors(u16 (&to)[32]) {
    for (unsigned i = 0; i < 16; ++i) to[i * 2] = u16(-2 * gPacked[i * 2 + 1]), to[i * 2 + 1] = u16(-2 * gPacked[i * 2]);
}

Numbers numbers() {
    return {meter.parts.load(std::memory_order_acquire), meter.voices.load(std::memory_order_relaxed),
            meter.kinds.load(std::memory_order_relaxed), meter.ways.load(std::memory_order_relaxed),
            meter.peak.exchange(0, std::memory_order_relaxed)};
}

} // namespace mixer
