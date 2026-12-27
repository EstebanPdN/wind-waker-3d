// Random changes of the game's channels, for the tests of the sound chip's program (Tools/dsp/check.cpp on the Mac,
// Source/platforms/3ds/system/chip_check.cpp on the console).
#ifndef WW_DSP_RANDOM_CHANNELS_HPP
#define WW_DSP_RANDOM_CHANNELS_HPP

#include "JSystem/JAudio/JASDSPInterface.h"

namespace {

using RandomVoice = JASystem::DSPInterface::DSPBuffer;

u32 gRandom;
unsigned gWhat = ~0u;                            // Of the changes, one bit each
unsigned dice(unsigned n) { return gRandom = gRandom * 1664525 + 1013904223, (gRandom >> 8) % n; }

// Something else of a channel that begins or goes on.
void change(RandomVoice& v, bool starts) {
    if (starts) {
        if (gWhat & 1 && !dice(4)) v.field_0x4 = u16(dice(8) ? 1024 + dice(16384) : dice(40000));
        const unsigned kind = u16(v.field_0x100);
        if (gWhat & 2 && u32(v.field_0x118) && kind != 0x21 && !dice(6)) {        // The same bytes, read in another way
            static constexpr struct { u16 kind, samples; } kKinds[]{{5, 16}, {8, 1}, {16, 1}};
            const auto& k = kKinds[dice(3)];
            v.field_0x100 = k.kind, v.field_0x64 = k.samples;
        } else if (gWhat & 4 && !dice(12)) v.field_0x100 = u16(dice(13)), v.field_0x118 = 0;
        if (gWhat & 24 && !dice(3)) {
            const unsigned taps = gWhat & 8 ? dice(9) : 0;
            v.field_0x108 = u16(taps | (gWhat & 16 && dice(2) ? 0x20 : 0));
            for (unsigned i = 0; i < 8; ++i) v.field_0x120[i] = s16(int(dice(20000)) - 10000);
            for (unsigned i = 0; i < 4; ++i) v.field_0x148[i] = s16(int(dice(16000)) - 8000);
        }
        if (gWhat & 32 && !dice(4)) v.field_0x58 = 1, v.field_0x50 = u16(dice(65536)), v.field_0x52 = u16(dice(8192)), v.field_0x54 = s16(dice(8192)), v.field_0x56 = s16(dice(8192));
    }
    static constexpr u16 kBuses[]{0x0D00, 0x0D60, 0x0DC0, 0x0E20, 0x0E80, 0x0EE0, 0x0F40, 0x0CA0, 0x09A0, 0x0FA0, 0x0B00};
    if (gWhat & 64 && (starts || !dice(8)))
        for (unsigned i = 2; i < 6; ++i)
            if (dice(2)) (&v.field_0x10[0][0])[i * 4] = kBuses[dice(11)], (&v.field_0x10[0][0])[i * 4 + 1] = u16(int(dice(8192)) - 4096);
    if (gWhat & 128 && !dice(300)) v.field_0x10a = 1;
    if (gWhat & 256 && !dice(300)) v.field_0xc = u16(dice(2));
}

} // namespace

#endif // WW_DSP_RANDOM_CHANNELS_HPP
