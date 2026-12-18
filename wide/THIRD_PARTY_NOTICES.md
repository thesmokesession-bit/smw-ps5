# Third party notices

This port stands on other people's work. Their code and ideas are used under their own licenses.

| Component | Author | License / note |
|---|---|---|
| Super Mario World native reimplementation ([snesrev/smw](https://github.com/snesrev/smw)) | snesrev and contributors (Nintendo Switch platform layer: Lywx and contributors) | MIT, see `LICENSE.txt` |
| LakeSnes (PPU, DSP, SPC pieces, [elzo-d/LakeSnes](https://github.com/elzo-d/LakeSnes)) | elzo_d | MIT, see `LICENSE.txt` |
| `third_party/stb` | Sean Barrett | public domain / MIT |
| `third_party/gl_core` | generated OpenGL loader | see the file headers |
| SDL2 | Sam Lantinga and contributors | zlib license (linked at build time through devkitPro's `switch-sdl2`) |
| devkitPro / libnx | devkitPro, fincs, SciresM, ... | build toolchain, linked at build time |
| *Super Mario World Widescreen* (wide-snes) | Vitor Vilela & friends | ideas, game-side behaviour and the Lunar Magic edited level layouts were ported by hand into C; the patch itself is not included |
| bsnes-hd widescreen model | DerKoun and bsnes authors | used as the reference for how the widescreen picture is drawn; no bsnes-hd code is included |
| Separate Luigi GFX / Fixed Yoshi arms | Bensalot, DiscoTheBat, Smallhacker; the author of the arms fix | optional, not included; see `luigi/README.md` |

Super Mario World is a trademark and copyright of Nintendo. This project does not contain or distribute any of Nintendo's game data.
