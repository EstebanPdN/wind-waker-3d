<h1 align="center">Wind Waker 3D</h1>

<p align="center">
  <a href="https://github.com/EstebanPdN/wind-waker-3d/releases"><img src="https://img.shields.io/badge/dynamic/json?url=https%3A%2F%2Festebanpdn.github.io%2Fdata%2Fport-downloads.json&amp;query=%24.windwaker.versions%5B0%5D.tag&amp;label=release&amp;color=207451&amp;cacheSeconds=3600" alt="Latest release including prereleases" height="22"></a>
  <a href="#project-status"><img src="Documentation/badges/platform.svg" alt="Supported Nintendo 3DS models" height="22"></a>
  <a href="https://github.com/EstebanPdN/wind-waker-3d/releases"><img src="https://img.shields.io/github/downloads/EstebanPdN/wind-waker-3d/total?label=downloads&amp;color=29698A" alt="Downloads of all GitHub release assets, including checksums and QR codes" height="22"></a>
  <a href="https://github.com/EstebanPdN/wind-waker-3d/issues"><img src="https://img.shields.io/github/issues/EstebanPdN/wind-waker-3d?label=issues&amp;color=7559A2" alt="Open issues" height="22"></a>
  <a href="https://github.com/EstebanPdN/wind-waker-3d"><img src="https://img.shields.io/github/stars/EstebanPdN/wind-waker-3d?style=flat&amp;color=a56c19&amp;label=stars" alt="GitHub stars" height="22"></a>
</p>

<p align="center"><img src="Documentation/images/showcase-rounded.webp" width="1200" alt="Wind Waker 3D on a Nintendo 3DS mockup with Outset Island on the upper screen and its map on the touch screen"></p>

<p align="center">
  <strong>A native port of <em>The Legend of Zelda: The Wind Waker</em> for Old and New Nintendo 3DS.</strong>
</p>

<p align="center">
  <a href="#download-and-installation">Download</a> ·
  <a href="#project-status">Status</a> ·
  <a href="#features">Features</a> ·
  <a href="#game-data">Game data</a> ·
  <a href="#building">Build guide</a> ·
  <a href="#credits">Credits</a> ·
  <a href="#community-and-bug-reports">Bug reports</a>
</p>

<p align="center">
  <a href="https://estebanpdn.github.io/"><img src="Documentation/images/website.svg" alt="Website" width="142" height="46"></a>
  <a href="https://estebanpdn.github.io/discord"><img src="Documentation/images/discord-official.svg" alt="Join Discord" width="166" height="46"></a>
  <a href="https://www.youtube.com/@EstebansForge"><img src="https://raw.githubusercontent.com/EstebanPdN/CitroGX/1954162cdf331aaa0b5793b4b95fcc43497b8c1d/docs/images/youtube.svg" alt="YouTube" width="142" height="46"></a>
  <a href="https://www.patreon.com/c/EstebanPdN"><img src="Documentation/images/patreon.svg" alt="Support on Patreon" width="216" height="46"></a>
</p>

<p align="center">This project was developed with the help of <a href="https://openai.com/codex/">OpenAI Codex</a> and <a href="https://claude.com/product/claude-code">Claude Code</a>.</p>

## Project status

**Public beta.** Back up your saves before updating. You may see frame drops or graphics glitches, and the game can crash. A full playthrough is still unverified.

Beta-02 runs in GC Mode on Old 3DS and 2DS. On New 3DS, choose GC or HD Mode and a 30 or 60 FPS limit.

## Features

Sail in widescreen or 4:3. Use the lower screen to read charts, equip items and change settings.

<p align="center">
  <img src="https://raw.githubusercontent.com/EstebanPdN/estebanpdn.github.io/8a0bf8b0bfa7a591c1e2abbf6f262931583fd488/public/assets/wind-waker/hd-beach-en.webp" alt="The beach on the upper screen in HD Mode" width="55%">
  <img src="https://raw.githubusercontent.com/EstebanPdN/estebanpdn.github.io/8a0bf8b0bfa7a591c1e2abbf6f262931583fd488/public/assets/wind-waker/chart-en.webp" alt="The sea chart on the touch screen" width="44%">
</p>

- On Old 3DS, swipe the map to move the camera and press **SELECT** for the GameCube Z button.
- Press **START** twice to skip supported cutscenes.
- Choose a language at file selection with the European disc.
- Transfer a GCI save between Dolphin and the port when the regions match. Back up your SD card first.

<p align="center">
  <img src="https://raw.githubusercontent.com/EstebanPdN/estebanpdn.github.io/8a0bf8b0bfa7a591c1e2abbf6f262931583fd488/public/assets/wind-waker/items-en.webp" alt="The touch inventory" width="48%">
  <img src="https://raw.githubusercontent.com/EstebanPdN/estebanpdn.github.io/8a0bf8b0bfa7a591c1e2abbf6f262931583fd488/public/assets/wind-waker/options-en.webp" alt="The Options screen" width="48%">
</p>

See the [console guide](Documentation/technical/console.md) for controls and save locations.

<a id="installation"></a>
<a id="releases"></a>

## Download and installation

<p align="center">
  <a href="https://github.com/EstebanPdN/wind-waker-3d/releases/tag/beta-02"><strong>beta-02</strong></a> · <a href="https://github.com/EstebanPdN/wind-waker-3d/releases">All releases</a>
</p>

<p align="center">
  <a href="https://github.com/EstebanPdN/wind-waker-3d/releases/download/beta-02/Wind-Waker-3D-beta-02.cia"><img src="https://raw.githubusercontent.com/EstebanPdN/forge.store/7d0fe7bce5b8e6afb5bab1da6c8a1ad6afc90298/docs/images/download-cia.svg" alt="Download CIA (beta-02)" width="210" height="46"></a>
</p>

<a id="game-data"></a>

Use a 3DS or 2DS with Luma3DS and about 1.4 GB free on the SD card. If you already have working beta-01 data, keep it and go to step 3.

1. In [Forge 3DS Converter](https://github.com/EstebanPdN/forge-3ds-converter/releases/latest), choose **The Wind Waker**. Open your own GameCube disc image, USA (`GZLE01`) or Europe (`GZLP01`), revision 0.
2. Copy `data.waker` to `sdmc:/3ds/WindWaker/data.waker`.
3. Install the CIA with FBI or scan the QR on the [beta-02 release page](https://github.com/EstebanPdN/wind-waker-3d/releases/tag/beta-02). The same CIA supports both regions.

The European disc includes English, German, French, Spanish and Italian. [Installation guide](https://estebanpdn.github.io/wind-waker-3d.html#install)

## Powered by CitroGX

The renderer draws directly on the 3DS GPU. I brought its lighting and shadow techniques to [CitroGX](https://github.com/EstebanPdN/CitroGX/pull/11). [How the renderer replaces GameCube GX](Documentation/explained/02-why-nothing-is-translated.md) explains the approach.

<a id="targets"></a>

<details>
<summary>Development targets and measurements</summary>

| Target | Meaning |
| --- | --- |
| Complete | The whole game can be played from the title to the credits |
| Faithful | Pictures match the GameCube game, compared side by side at the same resolution |
| 60 pictures per second | In every scene. The game logic keeps its original 30 steps per second |
| 40 % time in reserve | Game logic, command building and GPU work each use at most 60 % of their respective periods. [HD measurements](Documentation/measurements/hd-effect-timings.csv) still show misses. |
| Upper screen | The game |
| Lower screen | Touch inventory, charts and settings. The developer terminal is under Opciones. |

These are targets. I check them on the console.

**In development.** The USA version has passed a 435-room survey on New 3DS.
The [European build](Documentation/technical/room-validation.md#pal-full-package-on-new-3ds) has passed
a six-location performance run, creation of a Spanish save and a restart from that save.
A full playthrough and the performance reserve across the game remain unverified.

</details>

## Building

On macOS, install Xcode’s command line tools, CMake, Ninja and devkitPro. Follow the [build guide](Documentation/technical/building.md) and select `GZLE01` for the USA or `GZLP01` for Europe. The [disc conversion guide](Documentation/technical/building.md#data-for-the-3ds) explains how to prepare data for a regional build.

<a id="folders"></a>

<details>
<summary>Source folders</summary>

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

</details>

## License

See [third-party credits and licenses](THIRD_PARTY.md) for the license of each component. Game data and artwork belong to their respective owners. This independent fan project is unaffiliated with Nintendo.

## Credits

- [zeldaret](https://github.com/zeldaret/tww) — The Wind Waker decompilation.
- [SwitchWaker](https://github.com/centollOS/SwitchWaker) — desktop port and regional support.
- Dusklight, Aurora, OpenDSP, devkitPro and OpenMoji contributors — [code, tools and artwork](THIRD_PARTY.md).

<a id="bug-reports"></a>

## Community and bug reports

[Join the Discord](https://estebanpdn.github.io/discord) for help.

[Open an issue](https://github.com/EstebanPdN/wind-waker-3d/issues/new/choose) with the version or commit, console model, disc region, location and steps to reproduce the problem.
L + R + SELECT creates a diagnostic folder under `sdmc:/3ds/WindWaker/dumps/`. Wait for confirmation before turning off the system.
Keep the dump private. It includes game memory, screen captures and logs. Share only a short, redacted description in public.
