# Sound

| Part | File |
| --- | --- |
| The game's sound library (JAudio) | `Source/game/src/JSystem/JAudio`, `Source/game/src/JAZelAudio` |
| The mixer: what the GameCube's sound chip did | `Source/port/src/mixer.cpp` |
| The same work on the 3DS's sound chip | `Source/dsp`, built by `Tools/dsp/build.sh` |
| The parts on their way to the chip and back | `Source/port/include/port/chip_queue.hpp` |
| The conversation with the library, and the way to the speakers | `Source/platforms/3ds/system/sound.cpp` |

## The conversation

The library asks for a frame of 560 pairs of samples, in seven parts of 80. For each part it writes the records of the
64 channels and lets them go in groups of sixteen. The mixer processes those groups in order. After the
fourth group it writes the part and calls the library, which writes the values of the next part.

On New 3DS the mixer uses core 2. On a physical Old 3DS the audio thread
chooses a local frame or a frame on the command builder's core. This
choice is latched in `DsyncFrame2` after the preceding frame's final
completion message. All groups of a frame go to the same destination.
An unavailable block is counted at the point where the playback routine
must reuse the previous samples. The diagnostic trace reports this count
separately from repeated LCD frames.

The finished frames wait in a queue of three (50 ms) in front of the 3DS's own sound chip. It plays them at 32,028.5 Hz,
the rate of the GameCube.

## The mixer

All in whole numbers of 16 and 32 bits, as in the original chip.

1. **Source.** Packed samples (9 or 5 bytes for 16), plain ones of 8 or 16 bits, a stream from the disc, or a wave
   that is made on the spot.
2. **Pitch.** Four neighbours are weighted with the factors of a table that the game hands over.
3. **Filters.** Up to eight taps, then a second one that also uses its own last two results.
4. **Ways.** Each channel goes into up to six buffers, or is placed in a room: left to right, front to back. Every
   volume glides over the 80 samples from its old to its new value.
5. **Echo.** Four delay lines. What comes out is filtered, heard, mixed with what the channels send, and goes in again.

## The same work on the 3DS's sound chip

On an Old 3DS the mixer takes 9 to 17 ms of a 33 ms step in busy rooms. The 3DS has a sound chip of its own (a Teak DSP at 134 MHz), so
the mixing is meant to go there. **State on 2026-12-26: exact in the emulated chip, not yet proven on a console.** The first run on the New 3DS
stopped after 1,301 pictures. The cause is still unknown.

**Hardware incident, 2026-12-26.** The isolated b26 test (case 8101, receipt
`5c4fdba0ff76433381cbfdc858cc8983`) left the New 3DS on a black screen with progress at zero.
The last log entry was `chip check: starting the chip`. No sample comparison ran. The stop request
was recorded, but the owner had to restart the console manually. The receiver marked the test failed
and advanced to the graphics queue. Keep the CPU mixer in use. The successful Teakra runs do not establish
that startup or shutdown is safe on hardware.

- **What the processor keeps.** Everything that can be known without a sample: positions, loops, ends, volumes. For each part it writes a
  list: which bytes to open, at which pitch, into which buffers (`Source/dsp/game_protocol.h`). It never waits for an answer in between.
- **What the chip does.** It fetches the packed bytes from the main memory, opens them, sets the pitch, filters, mixes and runs the four delay
  lines. 160 finished samples go back.
- **The queue.** Up to seven lists lie in the chip's memory. The library gets its message as soon as a list is there, and the message for the
  last part when the frame is complete.
- **Fallback.** If the program does not start or answer, or if the game asks for a form it has not learned, the processor mixes as before.
  After a controlled suspension the experimental path reloads the tables and restores the channel histories,
  delay lines and their cursors if all posted parts had completed. An abrupt reset can still drop pending parts.
- **The sound memory** lies in linear memory, because the chip reads it past the processor's cache. Whatever is copied there is flushed.

The program stands on OpenDSP (BSD, commit 7302b7a7) without its decoders and reverbs. It needs OpenDSP's compiler, teak-llvm, in
`Build/teak/OpenDSP`, and Teakra in `Build/teak/teakra` for the tests.

| Check | What it compares |
| --- | --- |
| `Tools/dsp/check.sh TRACE [PARTS] [SEED]` | Every sample and channel record of the chip's program in Teakra with the port's mixer. With a seed the channels are changed at random, for what no trace has |
| `Tools/dsp/flow.sh [SECONDS] [SEED] [again\|resume]` | The queue with the audio pipe handshake and real threads. `again` resets abruptly. `resume` saves the mixer history between frames, restarts the program and compares every sample against uninterrupted mixing. |
| Test build, case 8101 | The program on the console without the game, one kind of work after the other |

The controlled restart test in Teakra (45 seconds, seed 36) completed 2,020 frames and 31 restarts with
zero sample differences, lost parts, errors or out-of-bounds reads. This does not exercise the HOME Menu hooks
on the physical console. The ordinary build still selects the CPU mixer.

| Trace | Parts | Different samples | Channels, mean and most | Chip busy, mean and most |
| --- | ---: | ---: | ---: | ---: |
| Title | 2,547 | 0 | 4.4 / 15 | 6% / 16% |
| kaze 4 | 8,770 | 0 | 8.8 / 13 | 11% / 19% |
| Sea 30 | 8,798 | 0 | 19.0 / 28 | 22% / 39% |
| GanonA 1 | 15,637 | 0 | 23.4 / 39 | 27% / 49% |
| A_umikz 0 | 8,833 | 0 | 38.9 / 61 | 47% / 81% |

The share is counted in Teakra's cycles; the console may need more. Another 57,000 random parts were identical as well. They found two faults:
the compiler got a division by two of negative numbers wrong, and a channel that was silent when it began kept its old sound. One difference
remains by design: the chip limits a buffer to 16 bits with every channel, the port's mixer only at the end. It shows only far above the
game's volumes.

## The test

`Tools/mac/mixer_check.sh <trace>` compares the mixer with the reference. The Mac version of the game writes a trace of
everything it gives to its sound chip and everything it gets back (`WW_SOUND_TRACE`).

| Trace | Parts | Channel states that differ | Difference below the sound |
| --- | --- | --- | --- |
| Title | 2,547 | 0 of 11,191 | 61.5 dB |
| Outset, opening scene | 4,143 | 0 of 29,463 | 59.2 dB |

One field is left out of the comparison: the chip also counts the rest of packed sounds; the game never reads it.

`Tools/mac/mixer_arm.py TRACE...` runs the ARM11 code of the mixer's inner loops, written in assembly, on the Mac and
compares every sample and channel record with the same source built for the Mac.

## The game's side of the sound

JAudio itself (tracks, sequences, channels, oscillators) was rearranged so that it touches less memory: only what changes is
worked out and handed over. It has to come to the same state, bit by bit. `Tools/checks/sound_state.py [COMMIT] [SEEDS]`
plays random sequences with the present code and with an earlier commit and compares everything the sound chip would get.
All 24 seeds were identical to commit 1c36fdb on 2026-12-26.
