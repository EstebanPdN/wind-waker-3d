// The program of the GameCube's sound chip: mixes the channels that the game's sound library plays.
#ifndef WW_PORT_MIXER_HPP
#define WW_PORT_MIXER_HPP

#include <dolphin/types.h>

namespace mixer {

constexpr unsigned kPart = 80;           // Samples mixed at once

// The channels' and the effects' records (JASDSPInterface.h), the table of the resampler, the one of the packed samples.
void tables(unsigned channels, void* records, const s16* resampler, const s16* adpcm, void* effects);
void level(float level);

void beginPart();
void mix(unsigned first, unsigned count);
void endPart(s16* left, s16* right);

// The same work for the 3DS's sound chip (Source/dsp): writes down what the channels do in the next part and moves their
// records on as if it had been mixed. `sounds`: where the sound memory lies for the chip.
bool beginList(u16* list, unsigned room, bool signal); // False: there is something the chip has not learned
void describe(unsigned first, unsigned count, u32 sounds);
unsigned endList();                      // Its words
void describeEcho(u16 (&lines)[16]);     // As the last list needs them
void heard(int peak);                    // A part has come back
const s16* curve();                      // The tables for it
void packedFactors(u16 (&factors)[32]);

// Since the start, for the log and the lower screen.
struct Numbers {
    unsigned parts, voices;              // Mixed; heard in the last one
    unsigned kinds;                      // Of samples met, one bit each: 5, 8, 9 and 16 packed or plain, 33 streams (bit 0), waves (bit 1)
    unsigned ways;                       // Bits 0 to 10 the buffers met, 16 glides in a room, 17 first filter, 18 second filter
    int peak;                            // The loudest sample since the last question
};
Numbers numbers();

// Set once, before DspBoot. On Old 3DS a worker shares the builder's core.
enum class OldSchedule { Local, Worker, Adaptive };
void setOldSchedule(OldSchedule);
OldSchedule oldSchedule();
void missedBlock();
unsigned missedBlocks();
struct WorkerTime { unsigned workUs, mixUs, groups, parallelGroups; };
void beginTiming();
WorkerTime endTiming();
unsigned startWork();
void finishWork(unsigned start);

#if !defined(__arm__)
extern u8* mainMemory;                   // Of the test on the Mac (Tools/mac/mixer_check.cpp)
#endif

} // namespace mixer

#endif // WW_PORT_MIXER_HPP
