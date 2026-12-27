# Room and progression tests

## What each result establishes

The source of the location list is `Source/port/src/places.inc`. Separate manifests describe the owner's
GZLE01 and GZLP01 discs. A location is a stage and a room. A point identifies an entrance, and a layer selects the
version of the scene. Loading one point does not exercise every exit or every story layer.

| Disc records | Count | How to read the result |
| --- | ---: | --- |
| Terminal locations | 435 | A direct entry with a player record. A capture is counted only after the player appears. |
| Other room archives without a spawn | 57 | These include connected geometry, collision-only rooms and unused rooms. Check the loading table and actual transitions. |
| Special debug entries | 4 | A_R00, E3ROOP, I_SubAN room 4 and Msmoke need separate investigation. |
| Ending | 1 | ENDumi needs layer 8 and event bit 2D01. |
| Total room archives | 497 | All ranges and triangle indices were checked from the disc. |
| Additional records without archives | 12 | Cave08 points without separate RoomN.arc files. These do not add to the 497. |

`Tools/checks/disc_rooms.py` reads room archives directly, keeping the paths within each one. For instance,
PShip has both bdl/model.bdl and bdl2/model.bdl. Identical model files do not prove identical rooms. A link
from an RTBL record means a room can be loaded, not that the test player entered it.

## European disc verification

The regional checks match each executable on both
discs against the corresponding decompilation hash list. The PAL archive audit checked 497 room
archives, 631 models and 502,065 collision faces. The two editions produced identical room and
Tingle switch CSVs, including the same 435 terminal entries. These tests read files. They cannot
establish that a player can finish a quest or collect a statue.

Run the following from the project root to repeat the PAL audit with the European disc's own offsets.

```sh
python3 -I Upstream/SwitchWaker/native/tools/disc_manifest.py --game GZLP01 \
  --disc "The Wind Waker EU.iso" --out Build/tmp/manifest-eu.json
python3 Tools/checks/disc_rooms.py --iso "The Wind Waker EU.iso" --manifest Build/tmp/manifest-eu.json
Build/convert/wwconvert looks "The Wind Waker EU.iso" Build/tmp/pal-materials.txt
```

The material report lists the 108 locations
flagged by the colour checker, shared by both discs. The reference still applies fog when the
compiled material has to omit it. Of 11,618 PAL materials, 97 use programs outside the target
of a mean error below 2 channel values out of 255. Another 11 use a fallback within that error
threshold. The checker tests synthetic inputs for each program, so a match does not establish
that a gameplay screenshot is pixel-identical. The older screen comparisons below use USA data.

### PAL full package on New 3DS

The complete SD readback matched the
SHA-256 digest of the 1,287,498,752-byte PAL file from the local Forge converter. The test
executable read only `data.waker` for disc data. It used an isolated card. The regular
program uses a separate title ID and does not include the forge.test receiver code.

The first attempt caught 1,304 invalid texture uses. They came from the translated free-camera
caption in Windfall. Its static storage address ended in 0x20, so the pixels 128 bytes later
were still misaligned. The PAL buffer now uses the PICA alignment of 128 bytes. The localized
pause menu also reserves the native size for its seven texture allocation sites. The successful
repeat run had zero misaligned
uses. The plan samples six locations, including
a camera orbit. Screenshots, loading and scene transitions are outside those six intervals.

| Sample | Pictures timed | Peak logic (ms) | Peak build (ms) | Peak GPU (ms) | 30% reserve |
| --- | ---: | ---: | ---: | ---: | --- |
| [Title](../pictures/2026-12-24/48-eu-title.png) | 358 | 20.04 | 4.42 | 12.52 | No |
| [Gallery](../pictures/2026-12-24/48-eu-figureG.png) | 238 | 4.57 | 2.31 | 3.10 | Yes |
| [Outset](../pictures/2026-12-24/48-eu-link.png) | 238 | 16.37 | 2.83 | 6.10 | Yes |
| [Windfall](../pictures/2026-12-24/48-eu-windfall.png) | 598 | 19.82 | 4.70 | 13.53 | No |
| [Hyrule](../pictures/2026-12-24/48-eu-barrier.png) | 358 | 6.61 | 3.34 | 15.77 | No |
| [Castle hall](../pictures/2026-12-24/48-eu-hall.png) | 358 | 24.97 | 5.40 | 17.49 | No |

All 2,148 displayed pictures were timed during 35.9011 measured seconds. Each interval matched
59.83 Hz with zero repeats and no lost draws. A missed work budget does not always produce a
repeated picture because earlier completed pictures can cover the delay. Four samples exceeded
the GPU budget. The hall also exceeded the logic budget. The older preflight used one timing
sample per step and missed some peaks. Use the complete readback and the per-picture results
above for the current PAL build.

### PAL game creation and restart

The new game plan started with an empty isolated PAL
card. It went through the title, the new-card dialog, the first slot, name entry, the prologue,
the Outset introduction, movement, the pause menu and the save confirmation. It used no stage
warp, story flag or inventory preset. The run log
shows two card writes. The menu was in Spanish. The early story capture fell on a black frame,
so that screenshot cannot establish whether the entire prologue was drawn correctly.

| [Outset](../pictures/2026-12-24/49-eu-awake.png) | [Inventory](../pictures/2026-12-24/49-eu-inventory.png) | [Quest Status](../pictures/2026-12-24/49-eu-collection.png) |
| --- | --- | --- |
| ![On the lookout](../pictures/2026-12-24/49-eu-awake.png) | ![Inventory](../pictures/2026-12-24/49-eu-inventory.png) | ![Collection](../pictures/2026-12-24/49-eu-collection.png) |

The 98,368-byte GZLP01 card had matching primary and backup data blocks. Checksums of
all three slots in both blocks passed. The saved language was Spanish. In a new process,
the [file menu](../pictures/2026-12-24/50-eu-files.png) loaded slot one. The [player returned](../pictures/2026-12-24/50-eu-reloaded.png)
to `sea`, room 44, point 128, matching the recorded return point. Both 180-step intervals
passed the 30% reserve check with every presented picture timed. First play showed 358 pictures
and reload showed 359. This is the first save and reload only, with the rest of the story open.

### Title movie and return

The host decoder run processed 2,113 title
frames and 15,176 epilogue frames from each region with the native decoder and sanitizers.
The European hardware test waited at the title, through the opening sequence and the second
title, until the game selected the actual movie.

The capture run shows the
[movie](../pictures/2026-12-24/51-eu-film-middle.png) playing at its authored 4:3 ratio.
A capture immediately before the return measurement caused a 1,377.82 ms first step and the
display repeated once. The timing check rejected that sample.

The control run moved the
capture after all four intervals. The movie presented 3,897 new pictures over three consecutive
intervals. The decoder advanced from frame 31 to frame 1,984 with no logged skip. A THP picture
normally remains for two refreshes. After the video, the [title screen](../pictures/2026-12-24/52-eu-title-after.png)
presented 238 new pictures in 3.9779 seconds. All four intervals passed the 30% reserve threshold and
the refresh check. No claim is made about audio synchronization, unmeasured transitions, or playing
the epilogue through to the credits on hardware.

### PAL title, movement and language preflight

The first hardware probe used the verified portion of the European package up to the movies.
The test loader rejected any request beyond those bytes. No movie playback or full-package boot
is inferred from these runs. The two earlier logs predate the expression sampler correction.

| First probe | New pictures | Repeats | Peak game step (ms) | Peak GPU (ms) |
| --- | ---: | ---: | ---: | ---: |
| Title | 298 | 0 | 17.66 | 10.03 |
| Outset | 358 | 0 | 18.08 | 6.32 |
| Windfall, camera orbit | 478 | 0 | 16.22 | 12.25 |
| Castle hall | 358 | 0 | 23.71 | 17.56 |
| Hyrule barrier | 358 | 0 | 7.40 | 15.79 |

Only the title and Outset kept 30% of the time in reserve throughout these five samples.
The game runs one logic step per two refreshes. At 59.83 Hz the 70% limits are 23.40 ms
for a logic step and 11.70 ms per GPU picture. A queued picture can cover a single slow draw.

The two stage files that differ between discs contain file selection and the room data for
`figureG`. Both were exercised in the second probe.
The new-card prompt appeared in Spanish. This test chose No and then entered the gallery through the
test harness. All three measured intervals passed the pacing and time reserve checks.
Across the two probes, 2,864 pictures were presented in 47.868 measured seconds, with no repeats.

| [Title](../pictures/2026-12-24/44-pal-title.png) | [New card prompt](../pictures/2026-12-24/45-pal-file-select.png) |
| --- | --- |
| ![The PAL title on New 3DS](../pictures/2026-12-24/44-pal-title.png) | ![Spanish prompt](../pictures/2026-12-24/45-pal-file-select.png) |

### Gallery expression regression

The gallery exposed stripes across Link's mouth in both regions. In an instrumented PAL run,
the sampled 192 × 96 texture matched the converted bytes for the current expression.
The source has one level and uses linear filtering. Disabling the generated levels removed
the stripes. The converter now preserves that sampling rule on the single-level
`mouthS3TC.*` textures. A new package is required for the change.

| Before | After |
| --- | --- |
| ![Original preflight image](../pictures/2026-12-24/46-face-before.png) | ![Corrected texture selection](../pictures/2026-12-24/46-face-after.png) |

Both shots were taken 120 game steps after player creation. With the corrected data,
idle animation, a camera turn and movement passed both checks. The camera approached the wall
during movement, so the last frame could not verify the mouth at close range.

## Captures

These tables describe the build **before** the dense mist change. The Ice Ring Isle sample is kept as the
regression case. See [the later same-build controls](renderer.md#dense-mist) for the fix and its visual impact.

The room table and
hardware batches cover all 435 distinct direct entries.
The disc catalog includes the remaining archives and the
records without archives. The survey is a set of short samples. It does not follow the story.

| Observation | Result |
| --- | --- |
| Console | New 3DS XL, 400 × 240 |
| Measured logic steps | 435 × 90 = 39,150 |
| Measured time | 1,294.7946 seconds across the 435 intervals |
| Fresh pictures | 77,441 |
| Intervals at 59.83 Hz with no repeats | 434 |
| Ice Ring Isle, sea room 40 point 1 | 51.37 fps, 29 repeated pictures, GPU 17.65 ms mean and 20.87 ms at the 95th percentile |
| Lost draws reported by the renderer | 0 |
| Entries and player room confirmed at capture | 407 |
| Only the entry logged | 16 |
| Transition or restart during sample | 12 |

The frame for sea room 40 was black during a transition on both systems. Excluding it, the median absolute
channel difference across the other 434 paired images was 3.92 at the requested step and 3.76 after alignment.
Sixty pairs still had a mean channel error above 10 after alignment. This threshold selects images for review,
not a count of rendering bugs. The largest differences included rain on the console and blue sky on the Mac
in sea rooms 24–27, and an enemy hit flash in I_SubAN room 9. The reference starts each location separately
whereas the hardware test changes rooms within a batch.

The first batch used the preceding test build. The remaining runs enabled the separate card, packed pictures
and player-room logging. For a batch, `result` reports whether the game reached the end of the plan.
The separate `issues` field reports missed refreshes even for a completed plan.

### Follow-up runs

The 89 additional pairs keep the original samples intact.
The 45-step shots caught both MiniHyo and MiniKaz before their exits. A hit flash in I_SubAN room 9 raised
the original best-match error to 77.84. The earlier shot scored 5.02. Holding the camera fixed reduced the
error in Abship room 5 from 37.03 to 2.10. A_nami still scored 24.39 with a fixed camera.

The weather and ice run started in sea room
25 instead of arriving from room 24. The error dropped from 110.43 to 12.71. Other sectors also changed,
so this comparison is sensitive to the sequence of visits.

Ice Ring Isle reproduced the slowdown before the transition at 50.11 fps. Afterwards the game presented 240
pictures in 4.0113 s at 59.83 Hz. In picture 2576, draw 263 took 6.5655 ms in the isolated draw profiler.
It used the weather renderer's l_lookInFog with 344 vertices. Grouped draws using the particle look at
0x7e3568 took 5.34 ms. These costs are diagnostic and are not added to the ordinary interval timings.
The extra capture at step 45 shows the ice. Step 132 was still black on the console.

The long alternate route stopped
when the game looked for event data in sea_E room 44 after room 0. The 77 earlier entries were intact.
The remaining four were captured on a fresh boot. The isolated transition
also passed. The failure after the long sequence is unresolved. The ending test
entered ENDumi directly on layer 8. Step 30 was a grey fade, while step 330 showed the scene. Its 270 measured
steps yielded 538 fresh pictures, no repeats and no lost draws.

The Mac reference is SwitchWaker built from the same disc, with the comparison patch in Tools/mac.
It uses the GameCube game's rendering path and can have faults of its own. It is not a capture from a GameCube.
The reference renders 800 × 480 with the 5:3 projection. Each 2 × 2 area is averaged to one 3DS pixel.
The physical console captures the displayed upper screen at 400 × 240. The diagnostic terminal is excluded.

The normal plan requests noon, waits for the player and captures 120 logic steps later. The console measures
90 steps after a 30-step wait. The initial batch logs stage, point and player arrival. Later batches also log
the actual stage, room and player room at capture. A transition or an unmatched room needs review. A direct
entry uses test flags and is not a playthrough. The two fortress towers require an independent boot before
the rescue sets 2D01. Applying that bit early selected a different animation bank and stopped the Mac reference.

The room report includes an error at the requested step and the lowest error within the reference window
from six steps before to twelve steps after. Both errors are mean absolute RGB channel differences on a scale
of 0 to 255. The offset and fraction of pixels with a channel difference above 16 refer to the best match.
No tolerance turns a different image into a pixel-perfect match. Moving enemies, random effects and different
camera positions can cause large differences. Check the actual images and repeat suspect cases at a fixed
camera or earlier in the scene. A flat picture, a missing pair and an unexpected destination are separate cases.

## Reproduction

Use the project's Python environment for the catalog, plans, extraction and save checks. Image comparison
also needs NumPy and Pillow. Keep captures and game saves out of version control.

```sh
python3 Tools/checks/disc_rooms.py
python3 Tools/checks/room_survey.py list > Build/tmp/rooms.tsv
python3 Tools/mac/compare.py shoot Build/tmp/rooms.tsv Build/compare/wide
python3 Tools/checks/room_survey.py plan 17 76 > Build/tmp/plan-all.txt
python3 Tools/checks/room_survey.py collect "$RUN_ID"
python3 Tools/checks/room_survey.py compare
```

A plan goes to 3ds/WindWaker/plan.txt before launching the test build on the New 3DS. The first line
`# test-card` selects survey.gci and leaves memorycard.gci alone. A second line `# packed` requests
lossless batch output when the test build has zlib. Each record in survey.bin has a 48-byte zero-padded
name, a little-endian payload length, a 54-byte BMP header and zlib-compressed BGR rows. Each colour channel
stores its difference from the previous pixel modulo 256, reset at each row. The reader also accepts individual
BMP files. A truncated last entry must be recaptured. The normal display and gameplay do not use this format.

## Completion

A complete run must begin with a blank test card, play through the prologue, earn items and enter later areas
through the game's own transitions. The save must reload through the title and file menu. Inspect both savedata
blocks, all three slot checksums and the expected return point with `Tools/checks/card_progress.py`.
Keep evidence of boss victories, the ending, charts, songs, health upgrades, treasure, optional quests,
photographs and figurines. A correctly serialized inventory, a developer warp and a previously completed file
cannot establish that the game can be completed normally.

### Verified on the physical console

The new-game route did not use a stage command, a story flag, or an inventory preset. Starting with no test
card, it chose to create the game file, selected the first slot, entered a name and ran the prologue. The
introductory event on Outset finished and the controller moved the player away from the lookout rail.
The first run included a screenshot write in
the first timed step and repeated a picture. The second run
separated the shot from the sample. It presented 358 pictures in 5.9835 seconds with zero repeats.
It also opened the inventory, switched to Quest Status, returned to the inventory and saved through the pause menu.

After exiting the application, file select
showed the named slot. Loading returned the player to sea room 44, point 128, and presented another 358 pictures
without a repeat in the measured window. The save verification
used a copy of the GCI from the console. SwitchWaker loaded it via the file menu and compared the resulting state
with the saved slot, excluding the date that is updated when the game packs a slot.

The Mac save sweep covered Outset before and after riding the boat, sailing, Dragon Roost Cavern, Forbidden
Woods, Windfall and the item-get sequence. Both Outset tests initially timed out before the introductory dialogue
had finished. Both passed on retry with a longer limit. All seven cases saved and reloaded equal on the Mac.
For the full new-game input sequence, the uncapped reference outran the prologue stream and missed the scripted
inputs. At normal speed it reached the player-control milestone at frame 12,420.

### Open limits

The earlier USA model check processed 2,758 models. Its zero failures
mean the converter finished. It also reported 45 material instances with a missing image and ten without fog.
Those findings matter for visual parity. In the Mac reference, A_R00 and E3ROOP gave black screens at frames
380, 420 and 540 without reaching the player. I_SubAN room 4 stopped in the chest code and Msmoke stopped
in door creation. They are not visual passes.

The controller backend reports GBA_NOT_READY for the link calls. The game-tree alternative for Tingle chests
is off in pc_qol.h. The switch audit matches the five
statue chests to their room switches in M_NewD2 15, kindan 14, Siren 6, M_Dai 9 and kaze 3.
Neither Game Boy Advance interaction nor complete collection is verified by these tests.
