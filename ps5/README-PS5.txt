Super Mario World - native PS5 port (PPSA99451) - 4:3 fallback
==============================================================

A native C port of Super Mario World (snesrev/smw), built for a jailbroken PS5
with the Payload SDK, PacBrew SDL2 (audio + controllers) and PS5_Vulkan/RADV
(VK_KHR_display output at 4K). This is the original 4:3 build; the 16:9
widescreen build is the current target.

Files in this folder:
  eboot.bin            the signed PS5 title
  sce_sys/param.json   title metadata (title id PPSA99451)
  sce_sys/icon0.png    home-screen icon
  sce_module/libc.prx  the SDK's libc module
  smw.ini              game configuration
  smw_assets.dat       REQUIRED: extracted from your own US SMW ROM
  licenses/            licence texts for this title
  smw.log              the title's log (written on the console)

Install:
  copy this folder to /data/homebrew/PPSA99451 on the PS5, then launch
  "Super Mario World" from the home screen (or register it with ps5upload).

The ROM is needed once, on a PC, to make smw_assets.dat:
  cp /path/to/smw.sfc smw/smw.sfc
  (cd smw && python3 assets/restool.py)
  copy smw/smw_assets.dat into this title folder.
For the US unheadered ROM, SHA-1 6B47BB75D16514B6A476AA0C73A683A2A4C18765.
No ROM or extracted game data is included in the repository or supplied with
the title; the only game artwork included is the 512x512 home-screen icon.

Display:
  VK_KHR_display at 3840x2160 (the highest mode this console offered), with the
  256x224 PPU frame blitted there by nearest-neighbour scaling, 4:3 fit. The
  wide build is the one that fills a 16:9 screen with extra level instead.
  The tested console/display was 60 Hz; 120 Hz is not implemented.

Audio and controllers:
  - The audio buffer is 512 samples (set AudioSamples = 1024 in smw.ini if it
    crackles on a particular setup).
  - DualSense is player 1; the PS5 media remote is ignored.
  - Select is the DualSense touchpad click by default (the fifth entry of the
    Controls line is `Touchpad`).
  - Save/load state shortcut: press L3 then R3 to save slot 1, L2 then R2 to
    load it. Hold L3 and press DpadUp/DpadDown for volume. These are editable
    under [GamepadMap] in smw.ini; the Controls line remaps the pad.

Log: /data/homebrew/PPSA99451/smw.log (also visible over ps5upload).
