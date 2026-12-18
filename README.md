# Super Mario World — native PS5 port (16:9 widescreen)

<img src="ps5/sce_sys/icon0.png" width="180" alt="Super Mario World PS5 port icon">

[![Latest release](https://img.shields.io/github/v/release/thesmokesession-bit/smw-ps5?label=PS5%20build)](https://github.com/thesmokesession-bit/smw-ps5/releases/latest)
[![License](https://img.shields.io/github/license/thesmokesession-bit/smw-ps5)](LICENSE)

A native, no-emulator port of **Super Mario World** for jailbroken PlayStation 5,
built from [snesrev/smw](https://github.com/snesrev/smw) (MIT) with the complete
16:9 widescreen implementation from
[wide-snes-NX](https://gitlab.com/wiredlainn/wide-snes-NX) (MIT, based on
[Vitor Vilela's Super Mario World Widescreen](https://github.com/VitorVilela7/wide-snes)).

The game code runs compiled for the PS5's x86-64 CPU; no SNES CPU or PPU is
emulated at runtime. The PS5 layer uses the Payload SDK, PacBrew SDL2 for
audio/controllers and PS5_Vulkan/RADV's `VK_KHR_display` for video output.

<p align="center"><b>No game data is included.</b> You need a copy of the US ROM
you own (SHA-1 <code>6b47bb75d16514b6a476aa0c73a683a2a4c18765</code>) to extract
the levels/graphics/audio into <code>smw_assets.dat</code>.</p>

## Download

Signed PS5 builds are on the [Releases page](https://github.com/thesmokesession-bit/smw-ps5/releases/latest).
Releases contain no game data. Each archive contains the `PPSA99451` title
folder and an `extract/` folder with the Python asset extractor; you supply the
ROM and make `smw_assets.dat` with the instructions below.

## What works

- **16:9 widescreen, no stretching.** The frame is rendered at **398×224**
  instead of 256×224, revealing extra level to the left and right. The title
  screen, overworld and levels are widescreen; the in-level status bar is
  anchored to the corners. Gameplay, physics, levels and saves are the same as
  the 4:3 game. This is the wide-snes implementation.
- **4K output at 60 fps** through a small Vulkan presenter: a 398×224 RGB frame
  is scaled to a 3840×2160 `VK_KHR_display` swapchain. There is no CPU/GPU
  emulation in the loop and no overlaid shader stack.
- **Audio and controllers.** SDL2's PS5 drivers. The DualSense is assigned to
  player 1; the PS5 media remote is ignored. Button mapping and controller
  options are in `smw.ini`. The mix buffer is 512 samples for lower latency
  (the upstream default is 2048; 1024 is the fallback if a setup crackles).
- **Controller rumble.** A short low pulse when Mario lands and a stronger one
  when he is hurt, driven by the game's player flags.
- **Save-state and volume shortcuts.** L3+R3 saves state slot 1, L2+R2 loads it,
  and holding L3 while pressing D-pad Up/Down changes the volume. All are
  ordinary `smw.ini` gamepad mappings and can be remapped there.
- **Aspect toggle at launch.** Hold L1+R1 while the title starts to flip between
  16:9 and 4:3 for that run; the saved `ExtendedAspectRatio` value is untouched.
- **Saves.** Original 2 KB SRAM saves (`saves/smw.srm`), plus the extra
  per-save player data used by wide-snes-NX (`saves/smw_players.bin`).
- **Widescreen engine extras** from wide-snes-NX: 22 sprite slots (original 12)
  and larger OAM so sprites do not pop in at the wide edges; optional Luigi mode
  and separate Luigi graphics are supported if you provide the optional files.
- **4:3 fallback.** The earlier snesrev/smw port is kept in `smw/` and builds as
  a separate title folder. The wide build can also be switched to 4:3 with
  `ExtendedAspectRatio = 0` in `smw.ini` or the L1+R1 launch combo.

Tested on a jailbroken PS5 (firmware 13.60): 4K/60 at a 398×224 frame, DualSense,
audio and saving were confirmed. The target display is 60 Hz, so 120 Hz is not
implemented or claimed.

## Repository layout

| Path | Contents |
|---|---|
| `wide/` | wide-snes-NX game source with the PS5 changes applied |
| `smw/` | snesrev/smw game source with the PS5 changes applied (4:3 build) |
| `ps5/` | PS5 platform layer: POSIX shims, logging, Vulkan 2D presenter, SDK link recipe, build scripts, title metadata and icon |
| `docker/` | Recipe for the reproducible PS5 build image (`rush2-ps5-build`) |
| `scripts/make-release.sh` | Builds a release zip with the signed title but without game data |
| `patches/wide-ps5.patch`, `patches/smw-ps5.patch` | The PS5-specific source changes against the upstream game trees |
| `ps5/LICENSES/`, `THIRD_PARTY_NOTICES.md` | Third-party licence texts and credits |

No ROMs, extracted graphics/audio, screenshots, signed titles or save files are
tracked. The screenshots and Switch artwork from upstream are deliberately
excluded; the PS5 icon in this repository is original artwork. The tile icon
used on the developer's PS5 is game artwork taken from their own ROM and is not
published here.

## Build requirements

- A Linux container with the **PS5 payload SDK** (prospero toolchain),
  **PS5_Vulkan/RADV** built as a PS5 static archive, and the **PacBrew** sysroot
  with SDL2. The tested environment is the `rush2-ps5-build` image used by the
  Crimson Skies / JSRF / PS5_Burnout3 homebrew ports, with:

  - `RADV_ROOT=/opt/ps5/PS5_Vulkan`
    (PS5_Vulkan at commit `5b5e4fc2d80f`, payload SDK v0.42 fork,
    RADV release archive, `ps5-native-tool`, `runtime/libc.prx`)
  - `PACBREW=/opt/pacbrew/user/homebrew` (PacBrew v0.40.2, SDL2 2.30.12)
  - Docker: `rush2-ps5-build` (build it with
    `docker build --build-arg JOBS=3 -t rush2-ps5-build docker/`; see
    `docker/README.md`).

  The image recipe is in `docker/`. It is the standard PS5 Vulkan/SDL homebrew
  stack built from [PS5_Vulkan](https://github.com/mihawk-99/PS5_Vulkan) and
  [PacBrew](https://github.com/ps5-payload-dev/pacbrew-repo), adapted from the
  Crimson Skies / Perfect Eye build recipe; the link scripts here are adapted
  from the Crimson Skies / PS5_Burnout3 projects.

- A jailbroken PS5 to run the signed title (`kstuff` + ShadowMountPlus or an
  equivalent loader) and ps5upload/elfldr, or any tool that can copy the title
  folder to `/data/homebrew/`.

## Build, sign and package

From the repository root on a machine with Docker:

```sh
# once: build the PS5 environment image
docker build --build-arg JOBS=3 -t rush2-ps5-build docker/

# 16:9 widescreen build (the current target)
docker run --rm -v "$PWD:$PWD" -w "$PWD" rush2-ps5-build bash ps5/build-wide.sh

# 4:3 snesrev/smw build (fallback)
docker run --rm -v "$PWD:$PWD" -w "$PWD" rush2-ps5-build bash ps5/build-ps5.sh
```

Outputs:

- `dist-wide/PPSA99451/` — widescreen title folder
- `dist/PPSA99451/` — 4:3 title folder

Each folder contains a signed `eboot.bin`, `sce_sys/param.json`,
`sce_sys/icon0.png`, `sce_module/libc.prx`, `smw.ini`, a README and a
`licenses/` folder, and `smw_assets.dat` if that build's asset file was
generated.

The build scripts compile the game for x86-64 with `prospero-clang`, link it
against RADV/SDK/PacBrew through `ps5/link-smw.sh`, convert/sign the ELF with
`ps5-native-tool`, and lay out the title folder.

## Make a release zip without game data

```sh
scripts/make-release.sh                 # dist-wide/PPSA99451 -> releases/
scripts/make-release.sh dist/PPSA99451  # the 4:3 title
```

The zip contains the signed title, configuration, original icon, README,
licences and an `extract/` folder with the matching Python asset extractor.
It **never** contains `smw_assets.dat`, a ROM, saves, logs or screenshots. The
script refuses to finish if it finds any of those. Each user must make
`smw_assets.dat` from their own ROM using the instructions below before the
title can run.

## Extract the game data from your own ROM

The two game trees have slightly different asset tables, so use the matching
script. No ROM is distributed, and after extraction the ROM is not needed at
runtime.

**From a release download:** unzip the release; it contains `PPSA99451/` and
`extract/`:

```sh
cd extract
python3 restool.py -r /path/to/'Super Mario World (USA).sfc'
cp smw_assets.dat ../PPSA99451/
```

**From a source checkout, widescreen build:**

```sh
cp /path/to/'Super Mario World (USA).sfc' wide/smw.sfc
(cd wide && python3 assets/restool.py)
# wide/smw_assets.dat is now ready; the build script copies it into dist-wide/PPSA99451/
```

**From a source checkout, 4:3 build:**

```sh
cp /path/to/'Super Mario World (USA).sfc' smw/smw.sfc
(cd smw && python3 assets/restool.py)
```

The US ROM must be unheadered, 524,288 bytes, SHA-1
`6b47bb75d16514b6a476aa0c73a683a2a4c18765`.

## Install on the PS5

1. Download the latest `SuperMarioWorld-PS5-<version>.zip` from
   [Releases](https://github.com/thesmokesession-bit/smw-ps5/releases/latest)
   and unzip it (or build the title with the steps above). The release contains
   one `PPSA99451` folder and an `extract/` folder, but no game data.
2. Run the extractor as shown above and put `smw_assets.dat` in the
   `PPSA99451` folder next to `eboot.bin`.
3. Copy the whole `PPSA99451` folder to `/data/homebrew/PPSA99451` on the PS5
   (ps5upload: upload the folder, then register/launch it; the title id is
   `PPSA99451`, name "Super Mario World").
4. Launch the title. Logs are written to `smw.log` and `smw_levels.log` in the
   title folder; saves are in `saves/` beside the title.

The title uses 3840×2160/59.94 Hz (`VK_KHR_display`) on a 60 Hz 4K display.
The DualSense is player 1; the media remote is filtered out.

## Configuration

`smw.ini` is the normal game configuration. The settings that matter here:

- `[Graphics] ExtendedAspectRatio = 71` — 16:9 (71 extra pixels each side,
  398×224). Set `0` for the original 256×224 4:3 picture. Holding L1+R1 while
  the title launches flips the aspect for that run without editing the file.
- `[Graphics] NoSpriteLimits = 1` — needed by the wide-snes sprite range.
- `[GamepadMap] EnableGamepad1 = true`, `EnableGamepad2 = true`; the `Controls`
  line maps buttons to the SNES pad. Change any button name there to remap the
  controller.
- `[GamepadMap] Save = L3+R3`, `Load = L2+R2`, `VolumeUp = L3+DpadUp`,
  `VolumeDown = L3+DpadDown` — the default save-state/volume shortcuts. The
  button named last in a `+` combo is the trigger; for example save by holding
  L3 and then pressing R3. Save/load target state slot 1.
- `[General] DisableFrameDelay = 1` — the Vulkan FIFO present paces the frame.
- `[Sound] AudioSamples = 512` — the low-latency buffer. Set it to 1024 (or the
  upstream default 2048) if audio crackles on a particular setup.

## Status and known limitations

- The 512-sample audio path, rumble, save/load shortcuts and L1+R1 aspect combo
  are part of the PS5 wide build. The original 4:3 fallback tree is kept at its
  earlier feature level.
- **4K/60 is the target.** The development display is 60 Hz; the console only
  offers 59.94 Hz modes to this title. A 120 Hz mode would need a 120 Hz display
  and presentation interpolation; it is not implemented.
- The upstream snesrev self-check compares the native game to a reference SNES
  execution and may write `saves/smw-bug-*.sav` snapshots if it sees a
  divergence. These are diagnostic and do not stop play. They are not game
  saves; the save is `saves/smw.srm`.
- Widescreen support is the wide-snes implementation; other ROM revisions and
  ROM hacks are not supported. Optional separate Luigi sprites need the files
  described in `wide/luigi/README.md`, which are not included.
- Only the PS5 build path is maintained here. The upstream PC/Switch build files
  remain in the game trees but are not part of this port's test coverage.

## Credits and licences

- **snesrev/smw** — snesrev, elzo_d (LakeSnes) and contributors, MIT.
- **wide-snes-NX** — Wiredlainn, based on Vitor Vilela's *Super Mario World
  Widescreen* and snesrev/smw, MIT. Its `THIRD_PARTY_NOTICES.md` and
  `LICENSE.txt` are in `wide/`.
- **JSRF PS5 port** (jsrf-ps5) — Marice Lamain, MIT: the POSIX shim, memory
  wrappers, symbols map and linker-script pieces are adapted from it.
- **Crimson Skies PS5 recompilation** — Ned Heller / sp00nznet, MIT: the PS5
  install/title handling and Vulkan-loader shim structure come from it.
- **PS5_Burnout3** (griches, GPL-3.0) and **PS5_Vulkan** (mihawk-99,
  GPL-3.0-or-later): the PS5 build stack and RADV link recipe that the build
  scripts follow. **PacBrew SDL2** (zlib) supplies SDL2 for the console, and the
  `docker/` recipe follows the Perfect Eye PS5 build stack.
- The PS5 payload SDK's platform layer is GPL-3.0. The source in this
  repository is MIT (or the upstream MIT licence noted above), but a **compiled
  title links the GPL-3.0 platform layer and RADV, so distribute built titles
  under GPL-3.0 and provide the corresponding source**. See
  [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) and `ps5/LICENSES/`.

Super Mario World and Nintendo are trademarks and copyrights of Nintendo. This
is an unaffiliated preservation/interoperability project. No Nintendo game
data, BIOS, firmware or keys are included or supplied.
