<h1 align="center">Wind Waker 3D</h1>

<p align="center">
  <a href="https://github.com/EstebanPdN/wind-waker-3d/releases"><img src="https://img.shields.io/github/v/release/EstebanPdN/wind-waker-3d?include_prereleases&amp;sort=date&amp;display_name=tag&amp;label=release&amp;color=207451" alt="Newest release including prereleases" height="22"></a>
  <a href="#project-status"><img src="Documentation/badges/platform.svg" alt="Supported Nintendo 3DS models" height="22"></a>
  <a href="https://github.com/EstebanPdN/wind-waker-3d/releases"><img src="https://img.shields.io/github/downloads/EstebanPdN/wind-waker-3d/total?label=downloads&amp;color=29698A" alt="Downloads of all GitHub release assets, including checksums and QR codes" height="22"></a>
  <a href="https://github.com/EstebanPdN/wind-waker-3d/issues"><img src="https://img.shields.io/github/issues/EstebanPdN/wind-waker-3d?color=7559A2&amp;label=issues" alt="Open issues" height="22"></a>
  <a href="https://github.com/EstebanPdN/wind-waker-3d"><img src="https://img.shields.io/github/stars/EstebanPdN/wind-waker-3d?style=flat&amp;color=a56c19&amp;label=stars" alt="GitHub stars" height="22"></a>
</p>

<p align="center"><img src="Documentation/images/showcase-rounded.webp" width="1200" alt="Wind Waker 3D on a Nintendo 3DS mockup with Outset Island on the upper screen and its map on the touch screen"></p>

<p align="center">
  <strong>A native port of <em>The Legend of Zelda: The Wind Waker</em> for Old and New Nintendo 3DS.</strong>
</p>

<p align="center">
  <a href="https://github.com/EstebanPdN/wind-waker-3d/releases">Download</a> ·
  <a href="#project-status">Status</a> ·
  <a href="#features">Features</a> ·
  <a href="Documentation/technical/building.md">Build guide</a> ·
  <a href="#game-data">Game data</a> ·
  <a href="#bug-reports">Bug reports</a>
</p>

<p align="center">
  <a href="https://estebanpdn.github.io/"><img src="Documentation/images/website.svg" alt="Website" width="142" height="46"></a>
  <a href="https://estebanpdn.github.io/discord"><img src="Documentation/images/discord-official.svg" alt="Join Discord" width="166" height="46"></a>
  <a href="https://www.youtube.com/@EstebansForge"><img src="https://raw.githubusercontent.com/EstebanPdN/CitroGX/1954162cdf331aaa0b5793b4b95fcc43497b8c1d/docs/images/youtube.svg" alt="YouTube" width="142" height="46"></a>
  <a href="https://www.patreon.com/c/EstebanPdN"><img src="Documentation/images/patreon.svg" alt="Support on Patreon" width="216" height="46"></a>
</p>

## Project status

**Public beta.** This repository contains the port and its disc converter. Back up your saves before updating. You may encounter frame rate drops, graphical glitches or crashes.

<p align="center">
  <a href="https://github.com/EstebanPdN/wind-waker-3d/releases/tag/beta-02"><strong>beta-02</strong></a> · <a href="https://github.com/EstebanPdN/wind-waker-3d/releases">All releases</a>
</p>

<p align="center">
  <a href="https://github.com/EstebanPdN/wind-waker-3d/releases/download/beta-02/Wind-Waker-3D-beta-02.cia"><img src="https://raw.githubusercontent.com/EstebanPdN/forge.store/7d0fe7bce5b8e6afb5bab1da6c8a1ad6afc90298/docs/images/download-cia.svg" alt="Download CIA (beta-02)" width="210" height="46"></a>
</p>

[Installation guide on Esteban’s Forge](https://estebanpdn.github.io/wind-waker-3d.html#install) · [Game data](#game-data)

I built the port from the decompiled game code. It reads data from your own GameCube disc (USA or Europe, revision 0). The beta-02 CIA runs in GC Mode on Old 3DS and 2DS. On New 3DS you can choose GC or HD Mode.

**In development.** The USA version has passed a 435-room survey on New 3DS.
The [European build](Documentation/technical/room-validation.md#pal-full-package-on-new-3ds) has passed
a six-location performance run, creation of a Spanish save and a restart from that save.
A full playthrough and the performance reserve across the game remain unverified.
See the [disc conversion and installation guide](Documentation/technical/building.md#data-for-the-3ds)
for the region-specific builds and the single game data file.


## Features

- Sail in widescreen or choose the original 4:3 aspect ratio.
- The European version starts in the 3DS system language, even with an imported save. You can switch languages at file selection for the current session.
- Equip items, check charts and change settings on the touch screen.
- The lower screen shows the prologue engraving during file selection and name entry.
- Press START twice during a supported cutscene to skip with a fade. Interactive choices still require input.
- Transfer a matching regional GCI save between the port and Dolphin. Back up your card before replacing a file.

See the [console guide](Documentation/technical/console.md) for controls, save locations and diagnostics.

## Rule number one: no GX translation

The GameCube draws through an interface called GX. **No line of this project translates GX to the 3DS**, not even
temporarily. Everything on the screen is drawn by code written for the PICA200, the graphics chip of the 3DS.
The reasons are in [Documentation/explained/02-why-nothing-is-translated.md](Documentation/explained/02-why-nothing-is-translated.md).

## Targets

| Target | Meaning |
| --- | --- |
| Complete | The whole game can be played from the title to the credits |
| Faithful | Pictures match the GameCube game, compared side by side at the same resolution |
| 60 pictures per second | In every scene. The game logic keeps its original 30 steps per second |
| 40 % time in reserve | Game logic, command building and GPU work each use at most 60 % of their respective periods. [HD measurements](Documentation/measurements/hd-effect-timings.csv) still show misses. |
| Upper screen | The game |
| Lower screen | Touch inventory, charts and settings. The developer terminal is under Opciones. |

A target is only called reached after it was measured on the console.

## Folders

| Folder | Content |
| --- | --- |
| `Source/game` | The decompiled game, with the parts that drew through GX rewritten for the PICA200 |
| `Source/render` | The native drawing engine |
| `Source/port` | The console services the game expects (files, memory, controller, saves, sound) |
| `Source/platforms/3ds` | Program start, log, packages and the model viewer for the 3DS |
| `Source/sdk` | Type definitions of the original development kit, without its graphics functions |
| `Source/disc_layout` | Names and positions of data on the disc. No game data |
| `Tools/convert` | Mac program that turns the player's disc into data the PICA200 reads directly |
| `Tools/mac`, `Tools/3ds` | Reference pictures, comparison and build checks |
| `Documentation` | Diary, explanations, technical texts, measurements and pictures |

## Game data

Use your own GameCube disc image, USA `GZLE01` or Europe `GZLP01`, revision 0.
Select The Wind Waker in the local Forge 3DS Converter and choose the ISO. Copy the resulting
`data.waker` to `sdmc:/3ds/WindWaker/data.waker` and use the program for the same region when building from source. The beta-02 CIA supports both regions.
The European version reads English, German, French, Spanish and Italian text from the PAL disc.
The repository excludes the ISO, converted game data and save files.


## Bug reports

[Open an issue](https://github.com/EstebanPdN/wind-waker-3d/issues/new/choose) with the commit, console model, disc region, location and steps to reproduce the problem.
L + R + SELECT creates a diagnostic folder under `sdmc:/3ds/WindWaker/dumps/`. Wait for confirmation before turning off the system.
Keep the dump private. It includes game memory, screen captures and logs. Share only a short, redacted description in public.

## Use of AI

Everyone has explicit permission to let AI tools and agents access, clone and index this repository. You may provide EstebanPdN’s original code and documentation in this repository to any AI system for context, training or fine-tuning. You may also use AI to adapt and reuse those contributions in new projects, including commercial ones, without asking for further permission. Follow the licenses that apply to the code you use and keep all required notices. This permission excludes game data, game images and other third-party materials.

## Credits

See [third-party credits and licenses](THIRD_PARTY.md). This independent fan project is unaffiliated with Nintendo.
