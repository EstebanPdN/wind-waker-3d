# The renderer

Code: `Source/render`. Interface for the game: `Source/render/include/render/render.hpp`.
Data format: `Source/render/include/render/native_format.h`.

## Rule number one

**No line of code translates GX.** There is no GX state, no display list of the GameCube, no table that maps one
interface to the other. The game's drawing code is rewritten against this renderer. What stays of GX are value names
in `Source/sdk/include/dolphin/gx`, because the game's files store those values (wrap modes, blend modes).
`Tools/checks/check_no_gx.py` counts what is left in the game code and fails if the finished program contains a GX
function.

## The way of a picture

| Step | Core | What happens |
| --- | --- | --- |
| Record | 0 | The game draws a step. Each call notes one entry in the step's memory (1.5 MB, three steps in rotation) |
| Paint | 2, or 1 on an Old 3DS | The painter walks over the record once and writes the commands of both pictures: halfway to the last step, and the step itself |
| Draw | GPU | The command list, which clears first, and the copy to the screen buffer. Two jobs per picture in an own queue |
| Show | – | One of three screen buffers in video memory is shown at the next screen refresh |

The game waits only if the GPU still reads memory that the next step needs.

## Materials: looks

A material of the disc becomes a `Look`: up to three images, three coordinates, six combiner stages and a table of
bytes for the colours that change while the game runs. The vertex colour carries the first mix of the source for
free: `clamp(mix(low, high, raster[select]))` for each component.

`Surface` is a look with the values of the moment: colours, images, texture matrices, pixel state, lights and fog.

## HD mode

New 3DS only, off unless the player switches it on. It gives the picture the light of the Wii U version. Images and models
stay the GameCube's. Code: `Source/port/src/hd.cpp`, `Painter::noteLight` and `Painter::sunlight`.

**Colours.** `hd_light.dat` holds the Wii U's palettes and skies of 88 scenes in the disc's own layout, so the game mixes them
by hour and weather as always. The Wii U keeps colours as amounts of light and gives the sun a strength above 1. The part
above 1 is the *gain*.

**Painted light.** Only a surface whose vertex RGB interpolates between C0 and K0 can use black as the lower
endpoint. A wave or a lamp that takes its colour directly from C0 keeps the room palette. In the HDV2 table the
per-vertex data are reversible RGB changes. The loader verifies the original colours before applying the changes.
Applying the same changes a second time restores the original. Alpha, texture coordinates and normals stay intact.
See [the packer](../../Tools/3ds/pack_hd_tints.py) and [the room material check](../../Source/port/include/port/painted_light.hpp).

**Gain.** Nearly every opaque material mixes a shadow colour C0 and a light colour K0 by a ramp. The picture's alpha has no other
use there, so the look writes `ramp × gain` into it, and one pass at the end multiplies the picture by `1 + alpha`. It costs no
extra pass over the scene. Planks, leaves and nets need their alpha for the test. They take the gain inside the material: both
colours are halved, the light's one is multiplied by `1 + gain`, and the stage that multiplies with the image doubles.

**The sun's shadows.** A 512 × 512 image of what the sun sees, 2,400 units wide, compared by the PICA's own shadow unit. A
shadow keeps the light of the air, a colour of its own in the Wii U's palettes. Rooms do not move, so they stay in a second
image that is drawn again only when the sun has turned by 0.3° or the eye has left the middle. Each step copies it and adds
what moves. A separate 128 × 128 map centred near the player lets the head shade the body and includes nearby
foliage. Its scissor must be disabled before clearing the LCD. Otherwise colour, depth and stencil survive
outside that small rectangle and produce a seam near the right edge of the rotated screen.

- A look that already uses three images has no unit left for the sun. Its fog moves into the alpha of the vertex colour. If that alpha
  is taken, too, the vertex colour's red carries it, and the constant colour gets a stage of its own.
- The sun never stands lower than a sine of 0.45 for the shadows. Lower, they have no end and the ground shades itself.

**Corners.** Darkness where surfaces meet, from the depth of neighbouring pixels, in the same pass as the bloom.

**Bloom.** What is brighter than 0.8 after the gain, at a quarter of the size, blurred and added with 0.6.

**Air.** The Wii U's palette has a colour for the light of the air. It is added to the sky by height above the horizon, and to
clouds and haze.

## Halfway pictures

A `Pose` holds the matrices now and one step ago, both already in front of the eye. The halfway matrix is their
average. What had no place one step ago follows the camera's movement only.
The average of two views is slightly bent. The projection contains the correction, so that the view itself turns as
a rigid body. Drawings on the screen's plane are not averaged.

### Two lists from one walk

The two lists of a step differ in little: matrices in front of the eye, the places of lights, coordinates measured from
places or normals, the projection when it changes, and how far particles have moved. `Painter::paintBoth()` works these out
for both moments where they are needed and writes them to each list. Everything between them is written once and copied to
the second list while it is still in the cache.

- A mesh or a run of clusters is in both lists if either picture shows it. What the other picture does not show lies
  outside its screen.
- The small images for shadows are drawn in the first list only, and reading the picture back happens in the second only.
  After either, the painter forgets what the registers hold where the lists no longer agree.
- A joint that needs the exact way for normals in one picture takes it in both.

`Tools/checks/pairs.cpp` runs the painter itself on the Mac over random scenes. It carries out both kinds of lists and compares
every register, constant and fixed value at each drawing. On 2026-12-26, 24,000 scenes with 22.7 million drawings had no
difference. Three faults planted on purpose were found. A build with `WW_CHECK_PAIRS` does the same on a console with the
game's own steps.

## Picture and depth

| Item | Value |
| --- | --- |
| Colour | 32 bits, 240×400 in memory, because the screen lies on its side |
| Depth | 24 bits, 1 at the near plane and 0 at the far plane. "Less" of the game is "greater" here |
| Front faces | Turn clockwise, seen from the eye |
| Images | First row in memory is the bottom one, so coordinates of the disc are used unchanged |

## Rules learned from the console

1. Clearing colour and depth in one job gives **one** end signal, that of the first fill unit.
2. Each thread that waits needs an event of its own. A one-shot event wakes one thread only.
3. A stopped GPU is recognised by the age of the running job. Both the game and the builder can notice the
   same timeout. Under the queue lock only the first writes the report. The next picture must not reuse a
   command buffer or a vertex buffer when the wait ended because the GPU stopped.
4. The texture cache is emptied at the first draw of each picture. An address can hold another image than before.
5. Read and write access of the picture is reduced to what a surface needs. It must be preceded by a flush.
6. Vertex attributes: the stride is the sum of all sizes, and padding never comes first.
7. The vertex program writes each output register once, whole, at its end.
8. The copy unit goes from tiles to tiles only when it halves the picture. A copy of full size is a plain copy of
   memory; otherwise the console leaves stripes of old memory in it. The emulator shows the right picture both ways.
9. The colour units round: a mix goes to the nearest value, and "sum minus one half" is exactly a + b - 128. The
   emulator is half a step off there. The console counts.
10. An image must begin at a multiple of 128 bytes. Any other address stops the GPU until the console is switched off.
    The painter leaves such an image out and counts it (`Numbers::crooked`); the emulator draws it.
11. The fixed value of a vertex attribute does not last. A mesh that brings the attribute itself leaves its last vertex
    there. So the values are sent again whenever the format of the vertices changes (`Painter::constants`). The emulator
    keeps them.
12. The length of a list must be a multiple of 16 bytes. A list that ends in the middle of 16 bytes stops the GPU until the
    console is switched off; the emulator draws it.
13. Keep images with four bits per texel (ETC1, L4, A4) in shared memory on all three units. This is a conservative
    cache policy. With the restriction only on the second and third units, Hyroom still stopped in a texture-only
    test. The CPU copy of the stalled list matched all 34,228 submitted words. It included 58 ETC1 and 13 L4
    bindings in VRAM on unit zero. With all three units covered the opening ran through step 635 after the player
    appeared. This does not establish which individual binding, or which other cache allocation, caused the stop.

The 70 rules of the Twilight Princess port also apply.

## Cost, measured on a New 3DS

See the log and the
diary.

## Drawing by hand

Besides models, the game draws hundreds of small things corner by corner: menus, particles, ropes, waves.

| Call | For |
| --- | --- |
| `quads()` / `batch()` | Corners written directly into the step's memory, 16 to 40 bytes each |
| `copies()` | The same small model many times: grass, chain links, bubbles of lava |
| `MovingVertex` | A corner with its own movement since the last step, so that the halfway picture is right |
| `flat()` | Things on the screen's plane, never averaged |

`render/hand.hpp` describes a look in one expression, for example
`fogged(raster(look({mix(C0, C1, Image0)}), …))`. It is calculated by the compiler. **A look that breaks a rule of
the chip does not compile.**

Corners of the world are written relative to a point near the eye (`render::origin()`). The vertex program calculates
with 24 bits, and the great sea is 200,000 units wide: far from the middle, single units would get lost.

### Surfaces that share their corners

`render::shared()` takes the corners of a small shape once, with a pattern of indices. Bent particles use
it: each point of their grid belongs to up to four cells, and it is computed and transformed once. Bands
of two or three points a row (stripes, the wakes of ships) go through `JPAPen::Sheet`, which makes one
surface of them instead of quads between each pair of rows.

Some emitters draw their particles twice, first only their depth. `Sheet::again()` hands the same sheet to
the renderer a second time when nothing but the look has changed. Puffs of smoke (`dPa_smokePcallBack`) do
the same with five corners each: the first list makes them with their light, the second adds the colour.

`render::unseen()` tells whether a ball lies outside both pictures of a step. Particles and rows of a sheet
for which it is true are left out. An answer is only given when the ball is outside one side of the
picture now and one side of the halfway picture, with a margin for the GPU's precision.

Two checks run on the Mac without a console. They take about a second each.

```sh
T=$(mktemp -d)
c++ -std=c++20 -O2 -I Source/render/include -I Source/render/src Tools/checks/sight.cpp -o "$T/sight" && "$T/sight"
clang++ -std=gnu++20 -O2 -w -DTARGET_PC=1 -DVERSION=2 -DWW_3DS=1 -DMTX_USE_PS=1 \
  -include Source/port/include/pc/cos_pc_config.h -include Source/sdk/include/cos_sdk_extras.h \
  -ISource/render/include -ISource/port/include -ISource/sdk/include -ISource/extern/aurora/include -ISource/game/include \
  Tools/checks/sheet.cpp Source/game/src/JSystem/JParticle/JPAPen.cpp Source/port/src/texels.cpp -o "$T/sheet" && "$T/sheet"
```

| Check | Result on 2026-12-26 |
| --- | --- |
| `sight` | 2,000,000 balls, 1,342,974 left out, none of them wrongly |
| `sheet` | 4,000 bands of two and three points, 7,999,866 corners in the same order; places differ by 0.00195 units at most, movements by 1/32, the image's coordinates by 0.0000019 |
| Quads before and after the shared grids | 357,715,776 bytes of corners, identical |

More checks compare loops that were rewritten for the ARM11 with the ones they replace. Their
commands stand at the top of each file.

| Check | What it compares | Result on 2026-12-26 |
| --- | --- | --- |
| `Tools/checks/planes.cpp` | Planes, lists and boxes of moving collision (`cBgW`) | 20,000 files, 3,179,371 triangles, identical bits |
| `Tools/checks/angles.cpp` | `cM_rad2s` without `fmod` | 119,108,858 angles, identical |
| `Tools/checks/sheet_line.cpp` | The points of a band's lines (`port/sheet_line.hpp`) | 11,492,400 points, within 0.0000005 of their size |
| `Tools/checks/texels.cpp` | Reading an image that bends another (`port/texels.cpp`) | 818,495 places, identical |
| `Tools/checks/keys.cpp` | The search for animation keys | 8,000,000 frames, identical |
| `Tools/checks/sea_table.cpp` | The heights of the waves, made where they are read (`port/sea_table.hpp`) | 36,373,936 heights, identical |

## The GPU's interrupts

The interrupt at the end of one job starts the next: GSP, a system program, passes it to a thread of
libctru, and that thread gives GSP the next job. Until December 26 a picture was a chain of up to six jobs:
clear, list, copies, more list, the transfer to the LCD's buffer.

A build with the CMake option `WW_GPU_TRACE` logs when each job was given and when its interrupt came.
`Tools/checks/gpu_trace.py LOG` reads it. On an Old 3DS 65 to 73% of the interrupts came on a grid of 2 ms;
chance alone would give 20 to 35%. GSP runs on core 1, where the game may use 80% of the time and builds its
lists, so each handover waits for the system's turn. The New 3DS builds on another core and has no such grid.

| Job | Old 3DS, median | Old 3DS, least | New 3DS at 268 MHz |
| --- | ---: | ---: | ---: |
| Clear | 1.8 ms | 0.5 ms | 0.34 ms |
| Copy | 1 to 1.7 ms | 0.2 ms | |
| Transfer | 1.4 ms | 0.28 ms | 0.3 to 0.5 ms |

A higher priority for libctru's thread made no difference: 15.79 and 15.75 ms.

So the list clears the buffers and makes the copies itself, as quads (`Painter::empty`, `Painter::drawCopy`),
and a picture is two jobs: the list and the transfer. Images for the GPU's own memory and pictures the CPU
reads still are jobs of their own. The old way remains for a list that has no room for the quads.

A build with `WW_CHECK_COPIES` makes all three copies at the end of a picture and compares them with the
buffers. On a New 3DS colour and depth were identical in 35 pictures out of 35. The small copy differs from the
mean of four pixels by 1.25 steps of 255 at most, which is how the GPU rounds. This needs a copy target of
RGBA8. As RGB8 it came out wrong in nearly every pixel, while Azahar drew it right.

## Marks

The stencil buffer holds a small number for each pixel. `Surface::marks` says what a shape does with it.

| Mark | What it does |
| --- | --- |
| `Count`, `Uncount` | Raise the number where the shape is visible; draw only where it is raised, and lower it |
| `Set`, `Unset`, `Clear` | The same with one bit out of eight, so that shapes cannot disturb each other |
| `Where` | Draw only where any mark is set |
| `Number` | Write a number from 1 to 255, for the photos |

Whoever sets marks removes them again. Shadows, the glow of lamps, the light of mirrors and puddles work this way.

## Copies of the picture

Some effects need the picture drawn so far: heat haze, depth of field, screen transitions.

| Copy | Size | For |
| --- | --- | --- |
| `Soft` | half | haze, blur, depth of field |
| `Sharp` | full | grey world, menus, transitions |
| `Depth` | half | how far each pixel is away |

A copy is only made if something after it in the same step really shows it, or if a later step asks for it.

## The GPU's own memory

6 MB belong to the GPU alone. The picture, its depth, the copies and the three buffers of the screen take 3.1 MB. The rest
holds copies of what is drawn at the moment (`video.cpp`).

- Only what lies unchanged in memory since it was read from a file gets a copy. The file system says where a file was
  read to (`render::fileLoaded`), the game's memory manager says when a place is given to somebody else
  (`render::memoryTaken`). What the game draws or calculates itself is never copied.
- An image or a mesh is copied at the start of the picture after its first use, at most 256 KB a picture. Until then
  the GPU reads it where it is.
- When the memory is full, what was not seen for a second goes.
- A plan can select `video off`, `video images`, `video meshes` or `video on` (both). Changing the mode clears
  the cache and the requests left by the preceding picture. For timing, start the same scene at the same point
  for each mode. A moving camera can change the cost by more than the cache does.

## Diagnosing a stopped list

`audit` in a test plan reserves a second copy of the four command buffers (2.5 MiB). Before submission the
builder copies only the words in use. On a stall the report compares these bytes with the list in the queue.
The ordinary dump contains the latter. A mismatch also writes the original with 10 added to the part number.
This comparison covers CPU-visible command memory. It cannot tell which bytes the GPU actually read.
Leave the audit off for final timings.

`Tools/checks/read_list.py --check` returns a failure status for malformed lengths, short commands, a missing
final command or an invalid draw. Pass all the parts of each picture together so that earlier register values
are available.

## Questions to the picture

- `askDepth(x, y)`: is the sun covered? The answer arrives two or three steps later. Nobody waits for it.
- `readPicture()` and `readMarks()`: for the photos.

## Pace

The test log's `screen` line counts buffers actually presented. It divides the difference of two presentation
counts by the elapsed system ticks sampled at the corresponding vertical blanks. The panel refreshes at about
59.83 Hz. A perfect interval has zero repeats. Loading, capturing images and writing lists are outside the measured
intervals, so check long continuous runs as well as the per-room figures.

### Per-picture peaks

A VBlank identifies the buffer that reached the display. The builder passes its duration with the
transfer job for that picture. The last GPU interrupt saves the clear, list, copy and transfer times
beside the LCD buffer. At the next refresh the renderer records that buffer's costs once. A repeated
refresh increments the repeat counter and never contributes a second timing for the same picture.

The `presented` line counts new pictures and reports the maximum build and GPU times for the interval.
The counter reset and the starting screen count share the device lock. The `logic` line reports the
number and worst cost of one-refresh and two-refresh steps separately. The per-step mean and 95th
percentile still sample the latest displayed picture once per logic step. They can miss an interpolated
picture. Use the presentation peaks to decide whether the 30% target held during the interval.

```sh
python3 -I Tools/checks/pace.py --plan plan.txt --reserve 30 --require-presented log.txt
```

This check requires the number of timed pictures to equal the number shown. The one-refresh and
two-refresh step counts must add up to the measured steps. With 59.83 Hz, one refresh allows 11.70 ms
of work and two allow 23.40 ms while keeping the requested reserve. Workload headroom is a separate
test from presentation cadence. Loading pauses outside the measured intervals remain outside its scope.

### December 25 performance pass

The controlled comparison used the same European disc data,
400 × 240 view, fixed test plan, New 3DS and isolated
save. The selected run records include the baseline,
optimized measurements and two independent checks of collision results. No control used a profiling
build for its timing. Captures and stage changes are outside the measured intervals.

| Location | Mean logic, ms | Mean GPU, ms | Peak GPU, ms | Lowest reserve after |
| --- | ---: | ---: | ---: | ---: |
| Title | 13.35 → 12.99 | 7.97 → 6.91 | 13.10 → 11.00 | 28.03% |
| Windfall camera orbit | 11.60 → 11.46 | 7.53 → 6.98 | 13.87 → 11.78 | 29.53% |
| Hyrule barrier | 4.46 → 4.44 | 15.31 → 13.51 | 15.96 → 14.61 | 12.56% |
| Castle hall | 15.67 → 14.10 | 10.50 → 8.81 | 17.67 → 15.62 | 6.55% |
| Fortress | 17.61 → 15.47 | 11.17 → 10.83 | 12.67 → 12.14 | 27.36% |
| Cavern | 18.02 → 14.75 | 11.76 → 10.50 | 12.96 → 12.06 | 27.83% |

The optimized run showed 3,768 new pictures in 62.977 measured seconds. All six intervals held
59.83 Hz with zero repeats or lost draws. Both runs captured exactly the same RGB values at
all 576,000 sampled pixels. These checks compare against the previous port. They do not establish
visual identity with the original game at other times. None of the six samples kept 30% free on
every timer. The title passed the GPU limit but its peak logic step took 24.06 ms.

**Vertex work.** A single draw uses the same switches for every vertex. `Tools/3ds/scene_paths.py`
extracts six common paths from the assembled scene shader, folds the known branches and drops
calculations that cannot reach an active output. Even unused texture coordinates get a full
output write. The generated upload keeps the two general entries and the original operand
descriptors. The build checks the instruction limit and runs the existing PICA path validator
on each extra entry. A symbolic test compares the exact operations producing each active output
component. Other switch combinations use the original shader.

**Command building.** The painter compares the bits of adjacent projection, material, lighting
and texture rows and submits a single span covering changes. The cache resets for each picture.
This trade moves a small amount of work to the command builder. Its highest observed time in
these six intervals was 5.92 ms. A separate experiment skipped ramp sampling for geometry
estimated to lie entirely before the fog. This changed pixels near the castle and was discarded.

**Collision work.** The cavern profile attributed 310 ground queries per step to gameplay, most
from movable boxes. A 32 KiB table remembers only the fixed room contribution, keyed by exact
position, current lower bound, room, collision filters and registration generation. Hash collisions
replace an entry. Moving platforms, actors and self-exclusion checks remain live. Registration,
release, geometry replacement and changes to path attributes invalidate the table.

The plan's `groundaudit on` and `groundaudit off` commands recheck every would-be hit using the
original tree walk. In a separate route they rechecked 203,518 queries with no difference in hit,
polygon or height bits. The `probe` command also varied filters and heights at 8,000 positions,
including revisiting the cavern and moving at Windfall. Across 80,000 ground and 32,000 other
collision checks, every answer matched. Both diagnostic modes stay outside the reported timings.

**Extended validation.** The longer plan covered 19
intervals. The first seven include a 60-second camera orbit and a return to Ice Ring Isle. The rest
target locations with high costs in the earlier room survey. The recorded timings
cover 16,708 new pictures in 279.2522 measured seconds with zero repeats and zero lost draws.
Eight of those intervals kept at least 30% free at the measured peaks. The remaining eleven need more
work. The largest GPU peaks were 17.33 ms on Ice Ring Isle and 16.57 ms in Cave10 room 9. The largest
logic peak was 30.97 ms in sea sector 30. The display queue can mask an isolated slow picture.
The test covers sampled play and does not guarantee performance during loading or other actions.

The complete extended log and
build checksums identify the run. The two test wrappers
contain identical executable content. The release programs were built for both regions from the
same optimization sources. The physical runs used the PAL data and the forge.test entry point.
The isolated builds preserve the terminal used in the baseline. Concurrent work on a separate
touch interface was excluded from the comparison.

To regenerate the comparison with the corresponding local forge.test run folders, run

```sh
python3 Tools/checks/compare_zones.py "$BEFORE" "$AFTER" Documentation/measurements/2026-12-25-zone-plan.txt
```

### The castle

The first isolation run passed the intervals
without copies and with meshes, then stopped with images alone. The next run
kept the four-bit textures in shared memory and reached the end. Separate intervals show different camera angles.

With the extra copies turned off, the first four rooms
showed two repeats in the hall. The actor timing run
located a 32.84 ms player update immediately before one repeat. Animation controllers are evaluated on the game
thread. J3DModel and J3DSurface copy the resulting matrices into the step record, so changing the player's keyframes
can release the animation controller without waiting for the GPU. The separate equipment heaps still wait for
draws that use their models.

The per-draw log also shows the two passes that
turn the castle grey. Near alpha is four times the shift, far alpha adds a non-negative depth term before the
multiplication. At a shift of 64 or more both saturate at 255. One RGB-only pass over the sharp copy then suffices.
For smaller shifts the fade still depends on depth.

In the eight-room run the longest game step in
the first hall interval fell from 55.90 to 23.61 ms and Hyrule's mean GPU time from 16.24 to 15.02 ms. The
ship and the tower yielded identical captures to the earlier run. The mean absolute RGB differences in the
hall and Hyrule were 1.00 and 0.10 on a scale of 255. The recorded step of the game does not identify which
of the queued pictures was on the screen.

### Logic and display

| Scene | Steps per second | Pictures per step |
| --- | --- | --- |
| Play, name entry, opening | 30 | 2 |
| Logos, menus, films | 60 | 1 |

A step that is up to four screen refreshes late is caught up. Beyond that the clock starts again from now.
At the start of two-picture rendering, the first wait with time to spare ends one refresh earlier. Subsequent
steps keep their original period. After a long loading pause the scheduler may build that lead again.
The lower terminal uses the same presentation count and clock as the log.

### Dense mist

The original Ice Ring Isle profile took
6.57 ms for 86 translucent weather quads drawn over one another. These sprites ignore depth. With at least
48 visible quads and a full 400 × 240 viewport, the renderer now draws the field into a 32 KiB RGBA8
target (64 × 128 in the LCD's sideways coordinates). It keeps their order, movement and fog calculation.
The GPU clears this target to transparent black, blends with source alpha for RGB and one for alpha, then
composites the resulting premultiplied colour over the full-sized scene with linear sampling. The composite
writes RGB only. Depth, stencil and the picture's alpha are preserved. The scene and interface stay at native
resolution. A smaller group, a different viewport or no space for the target uses the direct draw.

The two controls below use the same executable and entry (sea, room 40, point 1). Each measures 55 steps
starting 20 steps after the player appears. The `lastshot` command drains queued pictures after the sample,
so both captures show step 75. The absolute channel difference averaged 0.996 of 255, with a maximum of 9.
The pictures are close but not identical.

| Method | Mean GPU time | GPU 95th percentile | New pictures/s | Repeats |
| --- | ---: | ---: | ---: | ---: |
| Direct draw | 19.15 ms | 19.96 ms | 51.49 | 17 |
| Filtered layer | 14.62 ms | 15.35 ms | 59.83 | 0 |

A continuous run presented 1,198 fresh
pictures over 20.023 seconds, including the automatic change from point 1 to point 0. Four Windfall input
segments, Dragon Roost, Forest Haven and Outset also held the display rate. The earlier
cross-check includes the survey's exact
30-step wait and 90-step measurement, before the final allocation and input instrumentation changes.

`Tools/checks/mist_route.py` selects locations from the disc's weather actors and the terminal catalog.
The route includes rooms where the effect depends on position, story or camera. An entry does not guarantee
that dense mist is active at that point. A test plan can select `mist direct` or `mist layer`. Use `hold`
before `measure` to start a stick or button sequence in the same step as a timing window.

The weather route reached all 74 requested
stage, room and entrance triples. Its 90-step intervals yielded 13,175 new pictures in 220.2005 seconds,
without repeats or lost draws. This includes the original Ice Ring Isle window after travel.
Four additional entrances occurred during automatic transitions. The timers do not include the gaps between
samples. This is a targeted follow-up to the older 435-entry survey.

The sustained run included 40 seconds of
the hall, 30 seconds of the barrier, 20 seconds each of MajyuE and SubD51, then a 60.1358-second Windfall
camera input and 30.0512 seconds on Ice Ring Isle after travel. It also checked the title. The longest window
presented 3,598 fresh pictures, the return to the island 1,798.

Runs 38, 39, 41 and 42 used the same New 3DS test CIA (SHA-256
`7e898b0723f344dc34ae82defa87ba87c03199ca327ded16ae514400babe645b`).
Across these 90 timed windows, the panel presented 29,579 new pictures in 494.3716 seconds (59.83 Hz),
with zero repeats and zero lost draws. Run 37 is the deliberate slow control on that same binary.
Run 40 used the earlier prototype. Neither is included in the total.

```sh
m=Documentation/measurements/2026-12-24
python3 Tools/checks/mist_route.py > Build/tmp/plan-mist-rooms.txt
for n in 38 39 41 42; do
    python3 Tools/checks/pace.py --plan "$m/$n-plan.txt" "$m/$n"-*-on-new-3ds.txt
done
```

## Earlier baseline

The first continuous hall test repeated
one picture at step 40. With the one-refresh lead, the same 640 steps yielded 1,278 new pictures in 21.3601 s.

| Physical New 3DS run | Measured intervals | New pictures | Time | Repeats | Lost draws |
| --- | ---: | ---: | ---: | ---: | ---: |
| Hall | 1 | 1,278 | 21.3601 s | 0 | 0 |
| Title and 28 other entries | 29 | 7,805 | 130.4509 s | 0 | 0 |
| Windfall before and after movement | 2 | 436 | 7.2872 s | 0 | 0 |

All three runs used the same test CIA (SHA-256 `bd46bfcc788a5ffeb9e9d3d117a908f78a2dd3577d294e49f2357e838c962eb4`).
The total is 9,519 fresh pictures in 159.0982 s at 400 × 240 (59.83 Hz). The MiniKaz interval includes
the transition to sea room 20. The figures exclude time between samples and do not cover all 435 rooms.

Windfall also ran a sequence of 1,296 steps with stick, camera and button inputs. Link went from the dock into
the water. Between steps 600 and 1,800, the cumulative repeat count stayed at 588 and the lost count stayed at zero.
This is a separate check between the two timed windows. The earlier total includes the pause for saving the
first screenshot.

From the project root, check the reported rates and the order and length of the samples against the plans.

```sh
m=Documentation/measurements/2026-12-24
python3 Tools/checks/pace.py --plan "$m/20-plan.txt" "$m/20-hall-paced-on-new-3ds.txt"
python3 Tools/checks/pace.py --plan "$m/21-plan.txt" "$m/21-title-and-28-rooms-on-new-3ds.txt"
python3 Tools/checks/pace.py --plan "$m/22-plan.txt" "$m/22-windfall-movement-on-new-3ds.txt"
```
