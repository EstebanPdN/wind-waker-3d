// What the processor and the 3DS's sound chip say to each other about the game's 64 channels. Word addresses in the
// chip's data memory; the processor sees them through DSP_ConvertProcessAddressFromDspDram().
//
// For every 80 samples the processor writes a list of the channels that sound (what to read, at which pitch, into which
// buffers) and raises GAME_ASKED. The chip mixes, leaves 80 samples for each side and sets GAME_DONE to the same number.
// Up to eight lists wait; pipe 4 tells when one with LIST_SIGNAL is done. All that can be known without a sample
// (positions, ends, loops, volumes) stays with the processor, so it never waits for the chip in between.
#ifndef WW_DSP_GAME_PROTOCOL_H
#define WW_DSP_GAME_PROTOCOL_H

#define GAME_BOX          0x0D40
#define GAME_MAGIC        0          // By the chip, when it is ready
#define GAME_ASKED        1
#define GAME_DONE         2
#define GAME_TICKS        3          // What the last part took, in 64 ticks of its timer
#define GAME_MOST_TICKS   4          // The longest one
#define GAME_ERRORS       5          // Lists it could not read
#define GAME_HISTORY_AT   7          // Word address of channel and echo history in X memory
#define GAME_ECHO         8          // Four times: blocks (0: off), buffer it is heard in, tap, volume
#define GAME_STARTS       24         // Where list number n lies: [n & 7], in words from GAME_LIST
#define GAME_BOX_WORDS    32
#define GAME_MAGIC_VALUE  0x5757
#define GAME_SLOTS        8
#define GAME_RESULTS      0x6A00     // [n & 7]: 80 left, 80 right

#define GAME_PART         80
#define GAME_VOICES       64
#define GAME_BUSES        11
#define GAME_LINE_BLOCKS  176        // Of all four delay lines together
#define GAME_HISTORY_WORDS (GAME_VOICES * 36 + GAME_LINE_BLOCKS * GAME_PART + 8 + 4)
#define GAME_MOST_NEEDED  640        // Samples a channel can use up in a part

// Tables, once: 64 places between two samples, four factors each; sixteen pairs of factors for packed samples, the
// older sample's first, both times -2.
#define GAME_CURVE        0xDC00
#define GAME_PACKED       0xDD00
#define GAME_LIST         0xDE00
#define GAME_LIST_WORDS   0x2200

// The list: a head of 8 words, then the channels one after the other.
#define LIST_COUNT        0
#define LIST_LEVEL        1          // The last volume, 4096 for one
#define LIST_CLEAR        2          // Delay lines to start anew, one bit each
#define LIST_SIGNAL       3
#define LIST_HEAD         8

// A channel: 8 words, its pieces, its ways, the factors of its filters.
#define CH_NUMBER         0
#define CH_FLAGS          1
#define CH_PIECES         2          // | first sample taken of the last open block << 8
#define CH_WAYS           3          // | samples taken of it << 8
#define CH_PITCH          4          // 4096 for one
#define CH_FRACTION       5
#define CH_END            6          // The sample the next part begins at
#define CH_WORDS          7          // Of all of it
#define CH_HEAD           8

#define CH_START          0x01       // Nothing is remembered
#define CH_HOLD           0x02       // It stands still on its last sample
#define CH_NEAREST        0x04       // Too fast to be weighted
#define CH_READY          0x08       // 80 finished samples follow instead of pieces
#define CH_FILTER         0x10       // Eight factors
#define CH_SECOND         0x20       // Four factors

// A piece: 8 words
#define PIECE_KIND        0
#define PIECE_TAKE        1          // Samples of it that are used
#define PIECE_BLOCKS      2
#define PIECE_SKIP        3          // Samples in front that are not
#define PIECE_ADDRESS     4          // Low, high: the bytes in the main memory
#define PIECE_LAST        6          // The two samples in front, newer first, when PIECE_LOOPED
#define PIECE_WORDS       8
#define PIECE_PACKED      0
#define PIECE_SILENCE     1
#define PIECE_HERE        2          // The samples follow it, an even number of words
#define PIECE_LOOPED      0x100

// A way: 4 words. Step 0: the volume stays.
#define WAY_BUS           0
#define WAY_VOLUME        1          // 0x8000 for one, half of a sample
#define WAY_STEP          2          // Low, high: for each sample, 32768 times as fine
#define WAY_WORDS         4

#endif // WW_DSP_GAME_PROTOCOL_H
