// The parts of a film file (THP) that the game's player reads, and what it keeps of them.
//
// The file is used as it is on the disc, with big-endian numbers: BE() turns them round at each access. The pictures'
// decoder is the port's own (port/film.hpp).
#ifndef COS_THP_EXTRAS_H
#define COS_THP_EXTRAS_H

#include <dolphin/types.h>

#include "helpers/endian.h"

namespace film {
struct Picture;
}

struct THPAudioRecordHeader {
    /* 0x00 */ BE(u32) offsetNextChannel;
    /* 0x04 */ BE(u32) sampleSize;
    /* 0x08 */ BE(s16) lCoef[8][2];
    /* 0x28 */ BE(s16) rCoef[8][2];
    /* 0x48 */ BE(s16) lYn1;
    /* 0x4A */ BE(s16) lYn2;
    /* 0x4C */ BE(s16) rYn1;
    /* 0x4E */ BE(s16) rYn2;
};  // Size: 0x50

struct THPAudioDecodeInfo {
    u8* encodeData;
    u32 offsetNibbles;
    u8 predictor;
    u8 scale;
    s16 yn1;
    s16 yn2;
};

struct THPTextureSet {
    film::Picture* picture;
    s32 frameNumber;
    u32 step;               // The last step of the renderer that shows it
};

struct THPAudioBuffer {
    s16* buffer;
    s16* curPtr;
    u32 validSample;
};

struct THPVideoInfo {
    /* 0x00 */ BE(u32) xSize;
    /* 0x04 */ BE(u32) ySize;
    /* 0x08 */ BE(u32) videoType;
};  // Size: 0x0C

struct THPAudioInfo {
    /* 0x00 */ BE(u32) sndChannels;
    /* 0x04 */ BE(u32) sndFrequency;
    /* 0x08 */ BE(u32) sndNumSamples;
    /* 0x0C */ BE(u32) sndNumTracks;
};  // Size: 0x10

struct THPFrameCompInfo {
    /* 0x00 */ BE(u32) numComponents;
    /* 0x04 */ u8 frameComp[16];
};  // Size: 0x14

struct THPHeader {
    /* 0x00 */ char magic[4];
    /* 0x04 */ BE(u32) version;
    /* 0x08 */ BE(u32) bufsize;
    /* 0x0C */ BE(u32) audioMaxSamples;
    /* 0x10 */ BE(f32) frameRate;
    /* 0x14 */ BE(u32) numFrames;
    /* 0x18 */ BE(u32) firstFrameSize;
    /* 0x1C */ BE(u32) movieDataSize;
    /* 0x20 */ BE(u32) compInfoDataOffsets;
    /* 0x24 */ BE(u32) offsetDataOffsets;
    /* 0x28 */ BE(u32) movieDataOffsets;
    /* 0x2C */ BE(u32) finalFrameDataOffsets;
};  // Size: 0x30

#define THP_AUDIO_BUFFER_COUNT 3
#define THP_READ_BUFFER_COUNT  10
// Three on the GameCube. Here a picture that is no longer shown is still waited for by the steps being drawn.
#define THP_TEXTURE_SET_COUNT  6

#endif // COS_THP_EXTRAS_H
