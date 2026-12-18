# PS5 build environment

The build scripts run inside a Linux image tagged `rush2-ps5-build`. This
directory contains the recipe for that image, adapted from the Crimson Skies /
Perfect Eye PS5 Vulkan/SDL homebrew stack.

```sh
docker build --build-arg JOBS=3 -t rush2-ps5-build docker/
```

The first build takes roughly 45–75 minutes and produces a 5–6 GB image. It
fetches public sources and pins them:

- **PS5_Vulkan** at `5b5e4fc2d80f` (Mihawk's RADV/Mesa port and payload SDK fork;
  the scripts pin Mesa and the SDK revision from it)
- **PS5 payload SDK** v0.42 + platform-layer fork
- **PacBrew** v0.40.2 (SDL2 2.30.12 and the console sysroot)
- RADV/Mesa built as `libvulkan_radeon.ps5.a`
- `ps5-native-tool` and `runtime/libc.prx`

It installs them at the paths the build scripts expect:

- `RADV_ROOT=/opt/ps5/PS5_Vulkan`
- `PACBREW=/opt/pacbrew/user/homebrew`

Then, from the repository root:

```sh
docker run --rm -v "$PWD:$PWD" -w "$PWD" rush2-ps5-build bash ps5/build-wide.sh
docker run --rm -v "$PWD:$PWD" -w "$PWD" rush2-ps5-build bash ps5/build-ps5.sh
```

The Dockerfile is based on the PS5_Vulkan and Perfect Eye build recipes; the
source itself is not included. See `THIRD_PARTY_NOTICES.md` and
`ps5/LICENSES/` for the licences of the tools it installs. In particular, the
PS5 payload SDK platform layer is GPL-3.0, so built titles are GPL-3.0 works.
