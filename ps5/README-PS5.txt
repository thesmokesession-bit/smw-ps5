Super Mario World - native PS5 port (PPSA99451)
================================================

A native C port of Super Mario World (snesrev/smw) built for a jailbroken PS5
with the Payload SDK, PacBrew SDL2 (audio + controllers) and PS5_Vulkan/RADV
(VK_KHR_display output at 4K).

Files in this folder:
  eboot.bin            the signed PS5 title
  sce_sys/param.json   title metadata (title id PPSA99451)
  sce_sys/icon0.png    home-screen icon
  sce_module/libc.prx  the SDK's libc module
  smw.ini              game configuration
  smw_assets.dat       REQUIRED: extracted from your own US SMW ROM
  smw.log              the title's log (written on the console)

Install:
  copy this folder to /data/homebrew/PPSA99451 on the PS5, then launch
  "Super Mario World" from the home screen (or register it with ps5upload).

The ROM is needed once, on the build machine, to make smw_assets.dat:
  python3 assets/restool.py      (in the smw/ source tree, with smw.sfc placed there)
For the US unheadered ROM, SHA-1 6B47BB75D16514B6A476AA0C73A683A2A4C18765.
No game data is included in the repository or supplied with the title.

Display:
  The title initialises VK_KHR_display at 3840x2160 (the highest refresh the
  console offers) and blits the 256x224 PPU frame there with nearest-neighbour
  scaling, 4:3 fit.
  If the console only offers 59.940 Hz, check
  Settings > Screen and Video > Video Output > Enable 120 Hz Output and that
  the TV/HDMI input supports 4K 120 Hz.

Log: /data/homebrew/PPSA99451/smw.log (also visible over ps5upload).
