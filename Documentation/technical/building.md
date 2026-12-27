# Building

Needed: a Mac with Xcode's command line tools, CMake, Ninja and devkitPro (devkitARM, libctru, makerom, picasso).

## Converter (runs on the Mac)

```sh
cmake -G Ninja -S Tools/convert -B Build/convert -DCMAKE_BUILD_TYPE=Release
ninja -C Build/convert
Build/convert/wwconvert check "The Wind Waker EU.iso"
# Optional, requires a separate zeldaret/tww checkout under Upstream/tww
python3 -I Tools/convert/check_layout.py
```

## Program for the 3DS

```sh
cmake -G Ninja -S Source/platforms/3ds -B Build/3ds \
  -DWW_REGION=GZLE01 -DCMAKE_TOOLCHAIN_FILE="$PWD/Source/platforms/3ds/cmake/devkitarm.cmake" -DDEVKITPRO="$HOME/devkitpro"
ninja -C Build/3ds windwaker_cia     # the game
ninja -C Build/3ds ww_test_cia       # the same with forge.test's part, for test runs
ninja -C Build/3ds ww_viewer_cia     # the model viewer
```

Choose `GZLE01` for a USA disc or `GZLP01` for a European disc. Reconfigure the same build
directory when changing regions. Both use the same title ID and the same data filename.
The European build reads the matching resource indices from `Source/disc_layout/GZLP01`
and three PAL-specific units from `Source/game/src/pal`. The USA build
uses `Source/disc_layout/GZLE01`. The two builds have different resource numbering.

### One program for both consoles

The program asks the console what it is when it starts and picks its [profile](console.md#two-profiles).
It gets 80 MiB on an Old 3DS and 124 MiB on a New one. An earlier test with 96 MiB on the Old 3DS coincided
with a HOME Menu fault before the program started.

The light of the HD mode comes from the player's own Wii U disc and goes into the same private folder as the
artwork below:

```sh
python3 -I Tools/3ds/pack_hd_light.py "/path/to/content/Common" Build/convert/hd_light.dat
python3 -I Tools/3ds/pack_hd_tints.py Build/convert/wwconvert "/path/to/disc.iso" "/path/to/content/Common" Build/convert/hd_tints.dat
```

Use the same GameCube disc for the tint table and the converted game. HDV2 stores reversible RGB changes
and checks the original vertex colours on first use. The older HDV1 table remains readable.

### Personal GamePad artwork

The optional local build reads the Spanish UI from the player's own US HD pack.
The texture compiler uses the local Bluewake readers and Pillow 12.2 or newer.
It writes only to the ignored converter build directory.

```sh
python3 Tools/3ds/pack_gamepad.py "/path/to/permanent_2d_UsSpanish.pack" Build/convert
python3 Tools/3ds/pack_opening.py "The Wind Waker EU.iso" Build/convert
cmake -S Source/platforms/3ds -B Build/3ds -DWW_PRIVATE_GAMEPAD="$PWD/Build/convert"
ninja -C Build/3ds windwaker_cia
```

The optional opening page contains just the prologue engraving. Without it,
the game reads the same artwork from the player's data.waker. The title logo
appears only on the upper screen. The resulting CIA and
CXI embed the player's art. CMake remembers this option.
For a public build, clear it with `cmake -S Source/platforms/3ds -B Build/3ds -DWW_PRIVATE_GAMEPAD=` and rebuild.
The PAL build still needs PAL GameCube data. Both builds take equipment, chart
ownership, room visibility and progress from the running GameCube game.

In the touch inventory, tap an item and then Y, X or Z. Z maps to ZL or ZR on New 3DS.
On Old 3DS, SELECT acts as Z. Drag inside the right side of the map page for the C stick.
Melodías and Equipo open the learned songs and the equipment. Touch a bag
to see its contents. The chart arrows select a treasure chart. Opening one
sets the usual game flag. Undeciphered Triforce charts remain locked.

The lines of Opciones are in `Source/platforms/3ds/system/options.inc`, for the build with and without this artwork.
Their values are in `Source/port/include/port/settings.hpp` and are kept in `sdmc:/3ds/WindWaker/settings.txt`.

### Training

The compiler makes better code when it knows which parts of the program run often. `Source/training/training.xz` holds
these counts; without them the program is the same, only slower. After bigger changes they are made again:

1. Configure a second folder with `-DWW_TRAIN=ON` and build it. This program counts every branch and is slow.
2. Let it play a plan through many places that ends with the word `training`. It writes `out/training.gcfn`.
3. `python3 -I Tools/3ds/training.py pack training.gcfn Source/training/training.xz`

The next build finds the file by itself. `-DWW_TRAINING=` (empty) builds without it.

A function that was changed after the training is compiled as without it.

## Data for the 3DS

Choose **The Wind Waker** in the local Forge 3DS Converter and drop a single GameCube ISO on it.
The converter writes `data.waker` next to the source. If a file with that name already exists,
move it first. The source stays intact. Copy the result to `sdmc:/3ds/WindWaker/data.waker`.
Only that file supplies disc data. Use the corresponding program for the disc region.

| Disc | Build setting | New save |
| --- | --- | --- |
| USA, revision 0 | `-DWW_REGION=GZLE01` | `USA/Card A/01-GZLE-gczelda.gci` |
| Europe, revision 0 | `-DWW_REGION=GZLP01` | `EUR/Card A/01-GZLP-gczelda.gci` |

The European game reads the save language first. On a new card it uses the system language
for English, German, French, Spanish or Italian, with English as the fallback.

To make a separate local app from an installed Forge 3DS Converter 2.1.0 on macOS, build
`wwconvert` first, then run the following with Node and the Electron ASAR CLI available.

```sh
python3 -I Tools/convert/build_forge.py --asar "$(command -v asar)"
```

The adapter creates a locally signed copy in the user's Applications folder. Automatic updates
are disabled in that copy. The converter checks the disc ID, revision, DOL and filesystem before
packing. It then compares the index and unmodified streams, including both THP films,
with the ISO before publishing the finished file.

For a manual development conversion, use a new output path. The command-line packer writes
directly to that path. A development pack made with `nofilms` will fail the full game's startup check.

```sh
mkdir -p Build/data
Build/convert/wwconvert check "The Wind Waker EU.iso"
test ! -e Build/data/data.waker && Build/convert/wwconvert pack "The Wind Waker EU.iso" Build/data/data.waker all
```

To check an installed local converter against an existing package, use Python 3.11 or newer.
The optional repack uses temporary storage, verifies that bad inputs and existing files are
rejected, and compares the result byte for byte.

```sh
python3 -I Tools/convert/check_package.py "The Wind Waker EU.iso" Build/data/data.waker --repack
```

To decode every picture of the packaged title loop and epilogue on a Mac with the game's decoder,
use the following check. It walks THP component bounds, follows the entire frame chain and verifies
the final frame offset. It produces no media. Audio synchronization and display pacing need a
separate run on the New 3DS.

```sh
mkdir -p Build/tmp
clang++ -O2 -std=c++20 -Wl,-dead_strip -fsanitize=address,undefined -fno-sanitize-recover=all \
  -ISource/port/include -ISource/render/include Tools/mac/check_films.cpp Source/port/src/film.cpp \
  -o Build/tmp/check_films
Build/tmp/check_films Build/data/data.waker
```

To test presentation and time in reserve separately, run the pace check once without the option
and once with `--reserve 30`. The second check also evaluates the worst sampled logic, build
and GPU times at the display's 59.83 Hz. Gameplay normally runs every other refresh. The checker accounts separately for single-refresh steps such as menus.
Older logs lack presentation timings and can only be checked without `--require-presented`.

```sh
python3 -I Tools/checks/pace.py --plan plan.txt log.txt
python3 -I Tools/checks/pace.py --plan plan.txt --reserve 30 --require-presented log.txt
```

## Viewer data

```sh
Build/convert/wwconvert export "The Wind Waker USA.iso" "/res/Stage/sea/Room44.arc" <folder>
```

The files go to `sdmc:/3ds/WindWaker/viewer/` together with a `scenes.txt`.

## Checks

| Check | What it does |
| --- | --- |
| `Tools/mac/check_disc.py` | The disc is the right one |
| `wwconvert check` | Every model converts, and vertices and looks give the same result as the source |
| `Tools/3ds/check_pica_shader.py` | The vertex program respects the rules of the real chip. Runs with every build |
| `Tools/checks/check_no_gx.py --strict` | Rule number one. Fails if a single GX call is left |
| `Tools/checks/check_no_gx.py --elf` | The same for the finished program. Runs with every link; also fails when a called function is missing |
| `Tools/mac/mixer_check.sh` | The sound mixer gives the same answers as the reference's sound chip |
| The plan's word `probe 3000` | The game's collision gives the same answers, bit by bit, as the original's way through all lists |

## Tools for finding out

| Tool | What it does |
| --- | --- |
| CMake option `WW_PROFILE`, `Tools/checks/profile.py ELF PROFILE --steps N` | How often each function of the game's thread is called, and roughly where the time goes. It makes the game four times as slow and small functions look large. With `WW_PROFILE_SOUND`: the sound's thread |
| CMake option `WW_COUNTERS` | What core 0 waits for, by actor: cache misses, stalls, wrong branches |
| CMake option `WW_SAMPLE`, `Tools/checks/samples.py ELF SAMPLES --steps N --by` | Where the time of the real build goes. It reads the kernel's memory. **Do not use it as it is**: on 2026-12-26 a New 3DS was lost in a run with it, for a reason not yet known. Never on an Old 3DS |
| CMake option `WW_CHECK_PAIRS`, `Tools/checks/pairs.cpp` | Whether the lists of a step's two pictures are what they would be one by one |
| CMake option `WW_CHECK_COPIES` | Whether the copies of the picture drawn in a list are what the buffers hold |
| CMake option `WW_GPU_TRACE`, `Tools/checks/gpu_trace.py` | When each job of the GPU was given and ended |
| `Tools/checks/compare_runs.py RUN_BEFORE RUN_NOW` | Late pictures, step, builder and GPU of two runs, room by room |
| `Tools/checks/room_plan.py --every N` | A plan that visits a spread of the rooms |
| The plan's word `costs 2` | What each drawing of the next two pictures costs the GPU |
| The plan's word `lists 2`, `Tools/checks/read_list.py` | Saves the GPU's lists and checks every command in them |
| `Tools/mac/compare.py` | The same places on the Mac and here, side by side, with the difference |

All words of a plan are listed in `Source/port/include/port/harness.hpp`.
