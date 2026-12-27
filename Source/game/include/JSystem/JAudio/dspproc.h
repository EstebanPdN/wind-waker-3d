#ifndef DSPPROC_H
#define DSPPROC_H

#include "dolphin/dsp.h"
#include "dolphin/types.h"

// What the game's sound library asks of the sound chip and the program in it. On the GameCube that was dspproc.c and
// the three units under it; here it is the port's mixer (Source/platforms/3ds/system/sound.cpp).

void DspBoot(DSPCallback onMail);        // onMail: the chip has something to say, see DSPReadMailFromDSP
void DspFinishWork(u16 command);
void DSPReleaseHalt2(u32 group);         // The values of sixteen channels are ready for the next part of a frame
void DSPReleaseHalt();
void DsetupTable(u32 channelCount, u32 channels, u32 resampler, u32 adpcm, u32 effects);
void DsetDolbyDelay(u32 buffer, u16 length);
void DsetMixerLevel(f32 level);
void DsyncFrame2(u32 parts, u32 left, u32 right); // Start a frame of sound in so many parts

#endif /* DSPPROC_H */
