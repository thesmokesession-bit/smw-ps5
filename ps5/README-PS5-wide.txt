Super Mario World - native PS5 port (PPSA99451) - 16:9 widescreen
==================================================================

A native C port of Super Mario World (snesrev/smw) with the wide-snes 16:9
widescreen implementation (wide-snes-NX by Wiredlainn, based on Vitor
Vilela's Super Mario World Widescreen), built for a jailbroken PS5 with the
Payload SDK, PacBrew SDL2 (audio + controllers) and PS5_Vulkan/RADV
(VK_KHR_display at 4K).

The game renders a 398x224 frame instead of 256x224: the extra columns show
more of the level instead of stretching the 4:3 picture. Levels, the title
screen and the overworld are widescreen; the in-level status bar is anchored
to the corners. Gameplay, physics, levels and saves are unchanged.

Files in this folder:
  eboot.bin            the signed PS5 title
  sce_sys/param.json   title metadata (title id PPSA99451)
  sce_sys/icon0.png    home-screen icon
  sce_module/libc.prx  the SDK's libc module
  smw.ini              game configuration
  smw_assets.dat       REQUIRED: extracted from your own US SMW ROM
  licenses/            licence texts for this title
  smw.log              the title's log (written on the console)
  smw_levels.log       session log (levels/deaths) written beside the title

Install:
  The release zip (SuperMarioWorld-PS5-<version>.zip) contains this PPSA99451
  folder and an extract/ folder with the Python asset extractor. Copy this
  folder to /data/homebrew/PPSA99451 on the PS5 after making smw_assets.dat,
  then launch "Super Mario World" from the home screen (or register it with
  ps5upload). The PS5 build does not include smw_assets.dat; make it first.

The ROM is needed once, on a PC with Python 3, to make smw_assets.dat from
your own US ROM. From the unzipped release:
  cd extract
  python3 restool.py -r /path/to/'Super Mario World (USA).sfc'
  cp smw_assets.dat ../PPSA99451/
From a source checkout, the equivalent is:
  cp /path/to/smw.sfc wide/smw.sfc
  (cd wide && python3 assets/restool.py)
  cp wide/smw_assets.dat dist-wide/PPSA99451/smw_assets.dat
For the US unheadered ROM, SHA-1 6B47BB75D16514B6A476AA0C73A683A2A4C18765.
No ROM or extracted game data is included in the repository, the release or
this title; the only game artwork included is the 512x512 home-screen icon.

Display and configuration:
  - 16:9 widescreen: ExtendedAspectRatio = 71 (398x224). The frame fills a
    16:9 TV at 4K/60 (the console offers 59.94 Hz; the target TV is 60 Hz).
  - 4:3: ExtendedAspectRatio = 0, or hold L1+R1 while launching to flip the
    aspect for that run (16:9 <-> 4:3). The saved setting does not change.
  - Audio buffer is 512 samples (lower latency than the upstream 1024). If a
    particular PS5/audio setup crackles, set AudioSamples = 1024 in smw.ini.
  - DualSense is player 1; the PS5 media remote ("PS5 Remote Control") is
    ignored. EnableGamepad1/2 = true.
  - Save/load state shortcut: press down L3 then R3 to save state slot 1;
    press L2 then R2 to load state slot 1. Hold L3 and press DpadUp/DpadDown
    for volume up/down. These are editable under [GamepadMap] in smw.ini.
  - Rumble: a short low pulse when Mario lands, a stronger one when hurt.

Source and releases: https://github.com/thesmokesession-bit/smw-ps5

Credits:
  snesrev/smw (MIT) by snesrev and contributors; the widescreen engine and
  game changes by Wiredlainn's wide-snes-NX, based on Vitor Vilela's
  Super Mario World Widescreen; PS5 platform layer and Vulkan presenter
  from this project. See licenses/ for the full notices.
