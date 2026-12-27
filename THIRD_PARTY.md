# What this port is built on

This port contains no game data. The owner's own disc is read by the converter on their computer.

| Work | Where in this repository | Licence |
| --- | --- | --- |
| [The Wind Waker decompilation](https://github.com/zeldaret/tww) by the zeldaret contributors | `Source/game` (the game's own source, in the form of the next entry) | CC0 1.0 |
| [SwitchWaker](https://github.com/centollOS/SwitchWaker) by Pulpparty, depende3000 and contributors, a native port for computers: the game's source made safe for little-endian machines, and the ideas behind several small helpers | `Source/game`, parts of `Source/port/src/hooks.cpp`, the list of a story state in `Source/port/src/harness.cpp` | `game/` CC0 1.0, own code MIT |
| Dusklight, the native port of Twilight Princess | `Source/port/include/helpers` and ideas in `Source/port/src/hooks.cpp` | CC0 1.0 |
| Aurora: the GameCube SDK's headers and its matrix functions | `Source/extern/aurora` | MIT |
| [OpenDSP](https://github.com/Cellenseres/OpenDSP) by Cellenseres, a program for the 3DS's sound chip, with minimp3 inside | `Source/extern/opendsp` | BSD-2-Clause; minimp3: CC0 1.0, notice beside it |
| [libctru](https://github.com/devkitPro/libctru), devkitARM, makerom, picasso | Tools and library of the build, not in this repository | zlib and others |

The renderer (`Source/render`), the converter (`Tools/convert`), the console services (`Source/platforms/3ds`) and
the port's own drawing code (`Source/port`) were written for this project. The Twilight Princess port of the same
author was the model for the renderer.

### Touch screen compass

Compass (1F9ED) from [OpenMoji](https://openmoji.org/), by the OpenMoji contributors, licensed under [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/). The 618 px PNG is scaled and converted to RGB565 for the handheld. The converted compass retains that license.


### Presentation and regional sources

The project icon, wordmark and screenshots are presentation material. Their respective owners retain rights to game artwork and trademarks.
The European resource indices in `Source/disc_layout/GZLP01` come from zeldaret/tww at `a89a38d00ce9cd841190f34999e392663b97683b`. The regional menu and actor includes in `Source/game/src/pal` come from SwitchWaker at `108051434f2f67437947e78015b3dd409be6e1c6`.

The README uses [Wind Waker background artwork](https://www.chithot.com/10588/the-legend-of-zelda-wind-waker-20-years-of-cel-shaded-adventure/) from Nintendo, reproduced by Chit Hot.
