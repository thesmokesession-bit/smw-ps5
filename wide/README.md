### ⬇️ [**Download the latest release**](https://gitlab.com/wiredlainn/wide-snes-NX/-/releases/permalink/latest)

*The project lives on GitLab now: https://gitlab.com/wiredlainn/wide-snes-NX*

# wide-snes-NX
Native Super Mario World port for the Nintendo Switch with a 16:9 resolution, based on Vitor Vilela's Wide SNES mod for Super Mario World + BSNES HD and Snesrev's native smw port.

The game runs as a native C reimplementation of Super Mario World (no SNES CPU emulation), drawn at **398x224 (16:9)** instead of 256x224. The widescreen behaviour (camera, sprite spawn/despawn ranges, window effects, the Lunar Magic edited level margins, the title and overworld borders...) follows the *Super Mario World Widescreen* patch by Vitor Vilela, which normally needs the bsnes-hd emulator.

> No game data is included in this repository. You need your own copy of the game (see [Requirements](#requirements)).

## Screenshots
Running on a Nintendo Switch (1280x720 captures of the 398x224 picture).

<p>
<img src="docs/screenshots/01-title-screen.jpg" width="49%"> <img src="docs/screenshots/02-luigi-forest-pipes.jpg" width="49%">
<img src="docs/screenshots/03-luigi-riding-yoshi.jpg" width="49%"> <img src="docs/screenshots/04-yoshis-house.jpg" width="49%">
<img src="docs/screenshots/05-water-level.jpg" width="49%"> <img src="docs/screenshots/06-hills-and-pokey.jpg" width="49%">
<img src="docs/screenshots/07-castle-entrance.jpg" width="49%">
</p>

## Features
- Native 16:9 widescreen, ported from wide-snes: level margins, sprites, overworld, title screen, fades and window effects.
- 22 sprite slots (the original has 12) with extra OAM space and no per-scanline sprite limit, so sprites never pop in on the wide edges.
- Status bar split into the corners during levels (MARIO / lives on the left, coins and score on the right, the middle stays centered).
- **Luigi mode:** hold **L + R** on the file select screen and the labels change from MARIO to LUIGI. Press **A** (still holding) to start a 1 player game as Luigi, on the same save file. In a 2 player game Luigi stays player 2.
- Lives, coins, power-up, Yoshi, item box and bonus stars of both players are stored per save file in `saves/smw_players.bin` (the original save only stores progress), and restored when you load the file.
- Optional separate Luigi sprites, including a fixed rider/arms Yoshi graphic, (see [luigi/README.md](luigi/README.md)).
- A small log (`smw_levels.log`, overwritten every session, flushed in the background) with level loads, deaths and some sprite events, for bug reports.

## Requirements
You need the original Super Mario World ROM, **renamed to `smw.sfc`**. It must be exactly this dump (the same one the upstream project requires):

| | |
|---|---|
| Game | Super Mario World (USA), version 1.0 (rev 0) |
| Cartridge | SNS-MW-USA, LoROM, 4 Mbit (512 KB), 2 KB battery SRAM |
| Internal title | `SUPER MARIOWORLD` (21 bytes, space padded) |
| Internal header | region 01 (USA), version 00, checksum 0xA0DA, complement 0x5F25 |
| File size | 524,288 bytes, **no** 512 byte copier header (headerless `.sfc`) |
| SHA-1 | `6b47bb75d16514b6a476aa0c73a683a2a4c18765` |
| MD5 | `cdd3c8c37322978ca8669b34bc89c804` |
| CRC32 | `B19ED489` |

Other versions (Europe/Japan, rev 1.1, headered dumps, ROM hacks) will not work. Check the SHA-1 before anything else (`sha1sum smw.sfc`, or `certutil -hashfile smw.sfc SHA1` on Windows).

The ROM is only used once, to extract graphics and data into `smw_assets.dat` (see below). The Switch build then needs both `smw.sfc` and `smw_assets.dat` next to the `.nro`.

## Installing on the Switch
1. Download the SD card zip (`wide-snes-NX-1.0.4-sd.zip`) from the [Releases](https://gitlab.com/wiredlainn/wide-snes-NX/-/releases/permalink/latest) page and extract it onto the root of your SD card. It creates `sd:/switch/smw/` with `smw.nro` and `smw.ini`.
2. Put your ROM in a folder as `smw.sfc` and create `smw_assets.dat` on a PC from this repository (needs [Python 3](https://www.python.org/)):
   - Windows: double click `extract_assets.bat`
   - anywhere: `python assets/restool.py`
3. Copy `smw.sfc` and `smw_assets.dat` into `sd:/switch/smw/`. The folder should look like this:
   ```
   sd:/switch/smw/smw.nro          (from the release zip)
   sd:/switch/smw/smw.ini          (from the release zip, edit to taste)
   sd:/switch/smw/smw.sfc          (YOUR rom, renamed)
   sd:/switch/smw/smw_assets.dat   (generated in step 2)
   sd:/switch/smw/luigi/           (optional: Luigi sprites, see luigi/README.md)
   ```
4. Launch **Super Mario World** from the Homebrew Menu.

The game creates a `saves/` folder next to the `.nro` for your saves.

### Controls (Switch)
The pad follows the SNES layout by physical position: **A/B/X/Y** = SNES A/B/X/Y, **L/R** = L/R, **−** = Select, **+** = Start, D-pad = D-pad. Everything can be remapped in `smw.ini`. The same file also holds the picture options: `ExtendedAspectRatio` is the number of extra pixels drawn on each side of the 4:3 picture, and `71` (16:9) is what the levels are laid out for.

On PC the default keys are the ones of the upstream project (arrow keys, Z/X/A/S/C/V, Enter, Right Shift); see `smw.ini`.

## Building
See [BUILDING.md](BUILDING.md) for the PC build and the Switch build (devkitPro + `switch-sdl2`). The built `.nro` is not stored in the repository, it comes with the releases. The Switch app metadata (name *Super Mario World*, author *Wiredlainn*, version *1.0.4*, icon) lives in `src/platform/switch/Makefile` and `src/platform/switch/icon.jpg`.

## Status and known issues
This is version **1.0.4**. It is playable, but young:
- The overworld Luigi is Mario's overworld sprite with Luigi's colors (the Luigi graphics only cover the levels).
- Not every part of the original wide-snes patch is ported yet. Ludwig's room (candles, windows and pillars across the whole picture) and the credits sprites (Peach, Yoshis, eggs and the "thank you" text drawn anywhere in the wide picture) are done, but the credits are only partly ported: the walk-in start positions are unchanged, so some sprites pop in at the edge. The Bowser castle roof needs nothing: in wide-snes that code only moves the roof to the SA-1 sprite manager. The full list is in [docs/WIDE_PORT_CHECKLIST.md](docs/WIDE_PORT_CHECKLIST.md).
- Lunar Magic ROM hacks are only supported as far as the upstream project supports them.
- Luigi's Yoshi arms fix and the separate Luigi sprites need the optional files described in `luigi/README.md`.

If you find a bug, please attach `smw_levels.log` (it is next to the `.nro`) and say which level it happened in.

## Credits
- **snesrev** and contributors: the native reimplementation of Super Mario World this port is built on ([snesrev/smw](https://github.com/snesrev/smw)). **Lywx** and contributors: the Nintendo Switch platform layer of that project.
- **Vitor Vilela** & friends: *Super Mario World Widescreen* (wide-snes), whose game-side changes and level edits are ported here. Everything marked as "ported from wide-snes" is based on that patch.
- **DerKoun** (bsnes-hd): the widescreen rendering model that wide-snes was designed for.
- **elzo-d**: [LakeSnes](https://github.com/elzo-d/LakeSnes), the PPU and DSP implementation the project uses.
- **Bensalot, DiscoTheBat & Smallhacker**: *Separate Luigi GFX*. The author of the *Fixed Yoshi arms* patch for it.
- **Wiredlainn**: Switch widescreen port, Luigi mode, extra sprite slots, status bar corners, player data saves and the release packaging.

More notices are in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

## Legal
This project is not affiliated with or endorsed by Nintendo. *Super Mario World* and everything related to it are Nintendo's property. This repository contains no ROM, no extracted graphics or audio and no Luigi graphics: you build those from your own copy. As in the upstream project, some data tables derived from the game are part of the source code (for example the level object lists edited by wide-snes in `src/widescreen_levels.c`). The icon of the `.nro` is the application icon of the original game; replace `src/platform/switch/icon.jpg` and rebuild if you prefer your own.

The code is released under the MIT license, see [LICENSE.txt](LICENSE.txt).
