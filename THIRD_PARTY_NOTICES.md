# Third-party notices

This repository is a PS5 port that combines several existing open-source
projects. Files written for this port are MIT (see `LICENSE`); third-party files
keep their own licences.

## Game sources

- [snesrev/smw](https://github.com/snesrev/smw) — MIT, Copyright (c) 2023
  snesrev, Copyright (c) 2021 elzo_d. Full text: `smw/LICENSE.txt`.
  The reimplementation uses LakeSnes's PPU/DSP code and other third-party
  pieces; see `smw/THIRD_PARTY_NOTICES.md` (if present) and the file headers.
- [wide-snes-NX](https://gitlab.com/wiredlainn/wide-snes-NX) — MIT, Copyright
  (c) 2023 snesrev, Copyright (c) 2021 elzo_d (fork by Wiredlainn). Full text:
  `wide/LICENSE.txt`; credits: `wide/THIRD_PARTY_NOTICES.md`.
  The widescreen game logic is based on Vitor Vilela's *Super Mario World
  Widescreen* project, and it contains some level-layout tables derived from the
  game; no ROM, graphics or audio files are included.

## PS5 platform layer

- **jsrf-ps5** (github.com/Marice/jsrf-ps5) — MIT, Copyright (c) 2026 Marice
  Lamain. `ps5/ps5-posix.c`, `ps5/ps5-libc.c`, the linker-script pieces and the
  symbols map are adapted from it. Full text:
  `ps5/LICENSES/jsrf-ps5-MIT.txt`.
- **Crimson Skies PS5 recompilation** (github.com/sp00nznet/crimsonskies-recomp)
  — MIT, Copyright (c) 2026 Ned Heller / sp00nznet. The PS5 support/POSIX layer
  and Vulkan-loader shim (`ps5/ps5-vk.c`, `ps5/ps5-vk.h`) are adapted from it.
  Full text: `ps5/LICENSES/crimsonskies-recomp-MIT.txt`.
- The remaining `ps5/` files (build scripts, `ps5_support.c`, `vk_present.c`,
  `ps5_smoke.c`) were written for this port and are offered under the
  top-level MIT licence.

## Build stack (not included in this repository)

The build uses the following components on the build machine; their licence
texts are included where they are redistributed with compiled titles.

- **PS5 payload SDK and platform layer** — GPL-3.0. A compiled title links this
  platform layer and must be distributed under GPL-3.0 with corresponding
  source. Text: `ps5/LICENSES/GPL-3.0.txt`.
- **PS5_Vulkan / RADV / Mesa** (github.com/mihawk-99/PS5_Vulkan) — the PS5
  Vulkan/RADV project; GPL-3.0-or-later for the project, with Mesa/RADV and its
  components under their own MIT and other licences. The static RADV archive is
  linked into a built title; see that project's licence files.
- **PS5_Burnout3** (github.com/griches/PS5_Burnout3) — GPL-3.0; the PS5 build
  recipe and link layout follow it. Text: `ps5/LICENSES/PS5_Burnout3-GPL-3.0.txt`.
- **PacBrew** (github.com/ps5-payload-dev/pacbrew-repo) — the PS5 sysroot;
  **SDL2** (zlib, `ps5/LICENSES/Zlib.txt`), SDL2_gfx, etc., built for the
  console.
- **ps5-native-tool** and the SDK toolchain from PS5_Vulkan — used to convert
  and sign the ELF; not included here.
- **PacBrew networking libraries** — linked statically into the wide title for
  the signed auto-updater: **libcurl 8.18.0** (MIT; `ps5/LICENSES/curl-COPYING.txt`),
  **OpenSSL** (Apache-2.0; `ps5/LICENSES/openssl-LICENSE.txt`), **libpsl**
  (MIT; `ps5/LICENSES/libpsl-COPYING.txt`), **zstd** (BSD/GPLv2;
  `ps5/LICENSES/zstd-LICENSE.txt`), and **zlib/minizip** (zlib;
  `ps5/LICENSES/Zlib.txt`). The bundled `cacert.pem` is the Mozilla CA bundle
  distributed with curl.
- The build image recipe in `docker/` follows the **Perfect Eye** PS5 build
  stack (github.com/thesmokesession-bit/perfect-eye, docker/ and build.sh) and
  the Crimson Skies PS5 build environment; it only fetches and builds the
  public tools above.

## Game content

Super Mario World is a trademark and copyright of Nintendo. This repository does
not contain or distribute any Nintendo ROM, extracted game data, audio, BIOS,
firmware, decryption keys or other game files. The Nintendo artwork included
is the 512×512 home-screen icon supplied for the title and the README hero
image in `docs/hero.jpg`. Users supply their own legally obtained ROM. The wide
PS5 title builds its asset file from that ROM on the console; the Python
extractor remains for development and for the 4:3 fallback.
