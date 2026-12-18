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
  smw.ini              game configuration (ExtendedAspectRatio = 71 for 16:9)
  smw_assets.dat       REQUIRED: extracted from your own US SMW ROM
  smw.log              the title's log (written on the console)
  smw_levels.log       session log (levels/deaths) written beside the title

Install:
  copy this folder to /data/homebrew/PPSA99451 on the PS5, then launch
  "Super Mario World" from the home screen (or register it with ps5upload).

The ROM is needed once, on the build machine, to make smw_assets.dat:
  python3 assets/restool.py      (in the wide/ source tree, with smw.sfc there)
For the US unheadered ROM, SHA-1 6B47BB75D16514B6A476AA0C73A683A2A4C18765.
No game data is included in the repository or supplied with the title.

Display:
  VK_KHR_display at 3840x2160, the highest refresh the console offers (59.94
  Hz on a 60 Hz TV). The 398x224 frame is scaled uniformly to fill a 16:9
  screen: no stretching and no side bars. Set ExtendedAspectRatio = 0 in
  smw.ini for the original 4:3 picture (then the 256x224 area is pillarboxed).

Controllers:
  The DualSense is player 1. The PS5 media remote ("PS5 Remote Control") is
  ignored. EnableGamepad1/2 = true in smw.ini.

Credits:
  snesrev/smw (MIT) by snesrev and contributors; the widescreen engine and
  game changes by Wiredlainn's wide-snes-NX, based on Vitor Vilela's
  Super Mario World Widescreen; PS5 platform layer and Vulkan presenter
  from this project. See the wide/ source tree for the full notices.
