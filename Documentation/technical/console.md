# The console's part

What the game expects from its console, and who does it here. Code: `Source/platforms/3ds`.

## Threads

The GameCube had one processor. Threads could only interrupt each other by rank, and "interrupts off" meant that
nobody else ran. The game relies on that in many places.

All threads of the game therefore run on core 0, ranked as in the original. One lock stands for "interrupts off".

| Core | New 3DS | Physical Old 3DS |
| --- | --- | --- |
| 0 | Game logic, collisions, sound library and loading | Same, plus lower LCD and locally mixed audio frames |
| 1 | System | Command builder and selected audio frames, within the system allocation |
| 2 | Mixer, command builder and lower LCD | Unavailable |

### Two profiles

There is one program. `os::old3ds()` knows the console from the start and everything below follows it.

| | New 3DS | Old 3DS |
| --- | --- | --- |
| What is short | The GPU | The processor |
| Memory | 124 MiB | 80 MiB |
| Command builder | Core 2 | Core 1, up to 80% of it |
| Mixer | Core 2 | Core 0 or 1, whichever is free |
| Mixer, in test since 2026-12-26 | The sound chip | The sound chip |
| Lower screen | Core 2 | Core 0, when nothing else wants it |
| HD mode | Can be switched on | Not there |

On an Old 3DS, at the beginning of each audio frame the scheduler checks whether the command builder is busy.
It keeps the frame on core 0 when busy and otherwise sends it to core 1.
If the worker cannot start, frames stay local. See [Sound](sound.md).

## Memory

| Piece | Size | For |
| --- | --- | --- |
| Linear memory | About 60 MB on Old, 108 MB on New | The game's heaps (42.5 or 61 MB), the GameCube's sound memory (10.27 MB), the renderer's step memory and command lists |
| Ordinary heap | 4.25 MB | The port's own data |

The painter works while the game already does its next step. So memory that the game frees is kept back until the last
picture that may read it has been drawn. This lies in the game's own heap class (`JKRExpHeap`).

## Files

`sdmc:/3ds/WindWaker/`

| File | What it is |
| --- | --- |
| `data.waker` | The converted disc with both movies, made by the [local converter](building.md#data-for-the-3ds) |
| `USA/Card A/01-GZLE-gczelda.gci`, `EUR/Card A/01-GZLP-gczelda.gci` | Dolphin GCI files for USA and Europe |
| `memorycard.gci`, `memorycard-pal.gci` | Existing saves stay in place unless the corresponding Dolphin file is present |
| `log.txt`, `log.txt.last` | What happened in this start and in the one before |
| `plan.txt` | Test builds only: what to do (see below) |
| `tour/NNN/` | Results of an automatic tour: `summary.csv` and a picture of every room |

`data.waker` keeps the table of the disc with its numbers, because the game remembers files by number. The content
is converted for direct reads. Every file starts at a multiple of 512 bytes.
The loader checks the region, size, complete-package marker, file table checksum, directory structure,
resource bounds and native part offsets before use. The table checksum covers offsets and sizes,
so it cannot detect every kind of payload corruption. The runtime ignores older development overlays.
The test card uses `survey.gci` or `survey-pal.gci` to keep tests separate from real saves.

## The lower screen

The lower screen shows only the prologue engraving during the title, file selection,
card prompts and name entry. Touch controls stay inactive until gameplay. Normal gameplay
opens on Ítems. When the lower view shows the wallet, the upper HUD suppresses
the rupee counter and sparkle. Mapa opens the local view when available. Acercar and Alejar
use the original map scales. Cartas and Plantas lead to the sea chart or dungeon chart.
Touch MAPA again to return to the local view. In open water the sea chart plots the current
position and heading. In rooms without authored art, the fallback uses registered static
ground geometry and excludes moving objects. A chart remains available if no safe ground
projection can be built.

Opciones contains the graphics, sound and control menus and the developer terminal.

![Zones](../pictures/2026-12-24/23-terminal-zones-title.png)

| Tab | What it does |
| --- | --- |
| STATS | Speed, scene, memory; switch between 5:3 and the original 4:3 picture |
| ZONES | 151 stages with 435 rooms, to travel there |
| TEST | Tours: everything, 40 rooms by chance, main zones, all stages, all rooms |
| EXIT | Touched twice, leaves the game |

START+SELECT starts and stops a tour. L+R+SELECT writes both screens, the game arena, metadata and a recent log to a fresh folder in `dumps/`. Only a finished dump has a `COMPLETE` marker. Keep its contents private.

## Plans

A plan is a list of lines that the test build works through while the game runs: go to a place, wait, press buttons,
measure, take a picture, record sound. `Source/port/include/port/harness.hpp` explains every word. Example:

```
stage sea 44 206
wait 60
measure outset 300
shot outset
end
```

For a touch screen check, this PAL plan opens Controls using the same tap handler as the stylus.
It uses the test card, mutes the output and leaves the player's settings file alone. Keep the three
comment lines in this order at the beginning of the file.

```
# test-card
# silent
# defaults
stage sea 44 0
until player
wait 75
tap 260 20
tap 160 172
bottom controls
shot upper
end
```

`bottom` reads the 320 × 240 RGB565 LCD after the panel thread has drawn the requested view.
The result is a 24-bit BMP at the original dimensions. `shot` captures the 400 × 240 upper screen.
Leave screen captures outside timed intervals since the SD writes can stall the game.

For hardware speed runs, put `until player` after each stage and let the camera settle before `measure`.
Use the same stage, entry, event bits and wait count for both sides of a comparison. On the Mac run
`python3 Tools/checks/pace.py log.txt` against the returned log. It checks for a real console, a complete plan,
matched frame counters, a fresh picture at every refresh and no lost draws. A passed forge.test job alone only
means the plan finished. Emulator logs and runs with command copies enabled are diagnostic.

If a step is slow, `timings on` before a measurement records the longest actor call, excluding its children,
on steps over 33 ms and steps that saw a repeated picture. Switch it off again with `timings off`.
The GPU runs asynchronously and the repeat can appear several steps after the cause.

## When something goes wrong

- A crash writes the address, the way there, and what the game was doing ("During: execute OBJ_IKADA").
- A failed check of the game stops it with file and line on the lower screen.
- If no step ends for 20 seconds, the state of every thread goes to the log.
- If the GPU stops, the test records the list it stopped in (`list-<picture>-<part>.bin`).
  `Tools/checks/read_list.py --check` reads it. The receiver can return and upload the report with the GPU
  still stalled. Restart the console before the next graphics test. See [command audits](renderer.md#diagnosing-a-stopped-list).
- Luma3DS writes a crash of any program to `/luma/dumps/arm11`. `Tools/checks/read_dump.py` says which program it was,
  where it stopped and why.
- A program never asks for the free memory of a whole region (`osGetMemRegionFree`). The kernel then walks its list of
  free pages, and it can stop there. This happened to forge.test on 2026-12-24.

## New 3DS HD and motion checks

The [panel](../../Tools/3ds/forge_panel.json) has a focused set named `new-pal-hd-checks` and a
35-part `new-pal-motion` survey. Both use the isolated test card. The test builds for the HD survey
use the CPU mixer. The standalone DSP startup check is excluded after the [hardware stall](sound.md).

| Case | Evidence |
| --- | --- |
| 8210 | Bottom screen labels and rapid HD changes |
| 8604 | [Foam and occlusion at Outset](../../Tools/checks/hd_foam.py), six angles at two heights per mode |
| 8605, 8610 | [Turns, close shadows and timing controls](../../Tools/checks/hd_shadows.py) |
| 8611 | [Eight matched areas](../../Tools/checks/motion_survey.py), indoor and outdoor |
| 8612, 8613 | [HUD isolation](../../Tools/checks/hd_interface.py) in 5:3 and 4:3, then changing prompts |
| 8614, 8617 | Timing comparisons in both orders for the transparent mask and ambient occlusion |
| 8616 | Fixed cameras at six water materials in both modes |
| 8618 | Steep surfaces with the original shadow lookup, generated normals and the sun disabled |
| 8619 | Steering and rain. Confirm the ship flag, positions, event status and weather in the log |
| 500000 + 100 × first + count | Paired room walks in zero-based `places.inc` order |

Pass the corresponding local test CIA and full receipt ID to the linked checks. A completed script
alone does not establish a match. Check the actual room and entry, graphics mode, displacement,
consecutive display IDs and the time between refreshes. A burst can have three distinct images
and still span a repeated refresh. Review flagged frames alongside adjacent ones.

## Old 3DS LCD tests

Use the private PAL test title for these checks. The following numbers select built-in
plans via the Forge Test frames field. They leave the SD plan, normal saves and user
settings alone. The first check only inspects the SD and application memory.

| Number | Evidence |
| --- | --- |
| 8100 | SD capacity, PAL package validation and core budget |
| 8200 | Outset, HUD placement, local map, walking, zoom and chart |
| 8201 | Inventory, gear, songs, bag, charts and options |
| 8202 | Pause transition, return to play and dungeon floor selection |
| 8203 | Title loop, film dimming and return |
| 8204 | Timed gameplay intervals without SD image writes |
| 8205 | House, open water and Hyrule |
| 8206 | Repeated Outset and house route. The actors interval enables diagnostic timing |
| 8207 | Ground cache replay and independent collision probes |
| 8208 | Map border, zoom, movement and dungeon placement |
| 8300, 8301, 8302 | The same nine scenes with blue clothes, green tunic, or green tunic and Mirror Shield |
| 8303 | Day, dusk, moonlight and story-driven storm aboard the boat |
| 8304 | Twelve early observations at step 45 before a transition, without timing |
| 8305 | On board with items, overview, detail, overview again, charts and return |
| 8400 | Title loop, touch lock during the film and return to title |
| 8401 | PAL file creation on a fresh RAM-only card, prologue and first movement |
| 8402 | Nineteen upper and lower screen pairs around the green menu transition |
| 8500 | Four slow entrances with local audio, followed by separate diagnostic steps per entrance |
| 8501, 8503 | Fifteen slow entrances and two additional caves with local audio |
| 8502 | Twelve local-audio observations timed from step 15 to step 45 |
| 8504 | Ending on layer 8 from a fresh boot, measured over 270 steps |
| 8505 | Six direct entries followed by a check of resident background rooms |
| 8506 | Same route as 8500 with three cache transfers per picture at most |
| 8507, 8508 | Same route with mixing on core 1, then with adaptive scheduling |
| 8509, 8510 | Same routes as 8501 and 8503 using adaptive scheduling |
| 8511, 8512 | Same routes as 8509 and 8510 with the smaller transfer budget |
| 8513 | Same short route as 8502 using the ordinary game's scheduling |
| 100000 + 100 × first + count | Room survey in zero-based places.inc order |

The `old-pal` set in `Tools/3ds/forge_panel.json` selects 41 jobs for the private test
slot. Select the intended Old explicitly. The manifest in
`old-queue-pal.csv` records the submitted order,
run IDs, source digest and expected counts. Each major weather or equipment change
starts with a fresh launch. Within an outfit, the storm comes last. Keep hardware
results from different builds in separate comparisons.

Run `python3 Tools/checks/old_survey.py list` to obtain the range codes. The two fortress
towers and Greatfish start independently. The ending has its own pair. After a
watchdog stop between KATA_RM 2 and 3, room 3 also starts independently. This
does not test that specific transition. Use `shots RUN` to unpack native PNGs from a targeted run
or `report RUN ...` for the room CSV. Both check the device model, region, receipt and file
hashes. Use `--pal` for verified GZLP01 Mac references. The older reference uses the
USA disc. The comparison reports both
full-screen mean absolute RGB error and an interior rectangle that avoids the HUD corners.
It is evidence for review, not an automatic judgment of artistic or camera fidelity.

Run `python3 Tools/checks/pace.py --model old --reserve 40 --require-presented LOG` to
check actual presentation and peak times. A passed queue entry only records completion.

Use `Tools/checks/pal_queue.py --device ID` to audit the local receipts for the
recorded queue. It checks the digest, console identity, case, capture counts, map
border pixels and presentation timings before writing the two result tables.
`pending` means that the receipt has not arrived. A status of `passed` does not
establish the frame rate. See `at_refresh` and `with_reserve` separately.

The four-panel comparison uses the original game on Dolphin in its PAL 4:3
display aspect, the Mac's 800 × 480 source averaged to 400 × 240, and unscaled
400 × 240 and 320 × 240 captures from the Old. The first 162 rooms and the
31 visual fixtures used a temporary card and counted dumps from boot. New
room observations use the restored-state clock. The native programs count
game steps since the player appeared. The images
can differ in camera animation, weather particles, lightning or story progress.
Check the visual state as well as the requested entrance. Mac/Old pixel error
is never reported as a measurement against Dolphin.

Use `python3 Tools/checks/pal_dolphin.py` in the image comparison environment to
check original-game frames independently of the ports. The output archive contains
unmodified PAL dumps. The CSV reports mean absolute channel differences on a 0–255
scale for each pair. The comparison converts the PAL presentation to 320 × 240
and uses the central 320 columns of each wide image, with the HUD corners excluded.
The dark strip is a diagnostic for reviewing skies, walls and cinematic bars.
The comparison never substitutes a Mac frame for a missing original. It excludes
flat original frames and unconfirmed Old visits from the three-way score. The
optional `--early DIR --run ID` pairs the earlier Dolphin checkpoints with
case 8304 and keeps them separate from the timed images.

### Dolphin state workflow

The local PAL survey now uses one Dolphin 2609a process. Its private entry
state was saved between file selection and the first PLAY scene. The source
state and the original disc stay unchanged. To request a different room,
the runner updates the return place and the pending stage in a scratch copy
of that state. For the two fortress towers it also clears the rescue bit.
The original game constructs the room. No new GCI is made. This direct
entry tests rendering and does not establish ordinary story progression.

With the same private PAL disc and checkpoint present, run
`python3 Tools/mac/dolphin_sweep.py --check` to verify existing records
without opening the game. Use `--catalog` to decode each state again, verify
its active scene and write `Documentation/measurements/dolphin-states-pal.csv`.
Use `--complete-states` to add states for any rooms with only boot captures
while preserving their original images. Running the sweep without either inspection flag starts an
isolated muted Dolphin and skips verified entries. It uses the Pipes input
device, slots 1 and 3 in its temporary profile, and the host's LZ4 library.
The emulator saves the resulting scene as a checkpoint in
`Build/compare/GZLP01-NNN.sav`, where NNN is the zero-based zone index.
These private states include game memory and stay outside releases.

The controller pauses once the first non-black sequence has advanced about
104 more dumps. The receipt records the actual offset and the active stage,
room, entrance and layer read from the saved state. Camera cuts can still
differ from the native captures. A redirect is retained for inspection and
excluded from pixel scoring. The restore timing table
includes emulator pauses, input delays, the scratch copy and the wait for
the first image. It measures restoration on the Mac, not game FPS.
