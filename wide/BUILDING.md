# Building wide-snes-NX

Please prepare the required files and install the dependencies for your OS first. This project is a fork of [snesrev/smw](https://github.com/snesrev/smw); the build steps are the same, with the additions below.

# Requirements:
  * The original Super Mario World (USA) rom, SHA-1 `6b47bb75d16514b6a476aa0c73a683a2a4c18765`, renamed to `smw.sfc` (see the README for the exact dump)
  * `libsdl2-dev` (The installation for this will be different for each compiler.)
  * This repository: `git clone https://gitlab.com/wiredlainn/wide-snes-NX`
  * [Python](https://www.python.org/) (During installation, make sure to check the "Add to PATH")
  
 For Linux/MacOS you must install these for your desired OS:
 * Ubuntu/Debian: `sudo apt install libsdl2-dev`
 * Fedora Linux: `sudo dnf in sdl2-devel`
 * Arch Linux: `sudo pacman -S sdl2`
 * macOS: `brew install sdl2`

# Windows

## Building with Tiny C Compiler

 Dependencies and requirements:
 * You'll need [TCC](https://github.com/FitzRoyX/tinycc/releases/download/tcc_20230519/tcc_20230519.zip) and [SDL2](https://github.com/libsdl-org/SDL/releases/download/release-2.28.1/SDL2-devel-2.28.1-VC.zip) in order to compile using TCC.

1. Rename your obtaind Super Mario World rom to `smw.sfc` and place it in the root folder.
2. Unzip both TCC and SDL2 and place them in `third_party` folder.
3. Double click `run_with_tcc.bat`
4. Wait for it to compile and the game will automatically boot-up.

# More advanced methods

## Building with MSYS2

Dependencies and requirements:

  * The `libsdl2-dev` library
  * [MSYS2](https://www.msys2.org)
  
Note: *Make sure you're using MINGW64 and you're in `smw` folder in the terminal.*

1. Install MSYS2 on your machine.
2. Place the copy of your rom in the main directory.
3. Install the necessary dependencies and SDL2 by inputting this command in MSYS2 terminal:

```sh
pacman -S mingw-w64-x86_64-SDL2 && pacman -S make && pacman -S mingw-w64-x86_64-gcc
```
4. Type `sdl2-config --cflags`, it should output:
```sh
-IC:/msys64/mingw64/include/SDL2 -Dmain=SDL_main
```
5. After that type `sdl2-config --libs`, should output:
```sh
-LC:/msys64/mingw64/lib -lmingw32 -mwindows -lSDL2main -lSDL2
```

After you've done installing everything, in the terminal, type `make`
In order to speed up the compilation, type `make -j16`

## Building with Visual Studio

Dependencies and requirements:
 * The `libsdl2-dev` library, which is automatically installed with NuGet.
 * [Visual Studio Community 2022](https://visualstudio.microsoft.com)

Download VS installer. On installer prompt, make sure you're on "Workloads" and check `Desktop Development with C++` this will install the necessary deps for compilation.

1. Open `smw.sln` solution.
2. Change the build target from `Debug` to `Release`
3. Build the solution.


# Running SMB1 and SMBLL

Dependencies and requirements:

  * Super Mario All-Stars rom (US version and not + Mario World)
  * `zstandard`

1. Rename your obtained rom to `smas.sfc` and place it inside the `other` folder.
2. To install `zstandard` make sure you've installed Python and added to PATH. Open up CMD and type `pip install zstandard` to install the required dep.
3. In the `other` folder drag and drop your renamed rom into `extract.py` or by typing `extract.py` in the command line to extract the necessary files.
4. Move `smb1.sfc` and `smbll.sfc` to root folder.
5. Before running the games, make sure to recompile or else they won't boot up.
6. Drag your desired game to `smw.exe` in order to run.

 
# Linux/MacOS

Open the terminal and CD to your SM root folder:
```sh
make
```

For more advanced usage:
```sh
make -j$(nproc) # run on all core
make clean all  # clear gen+obj and rebuild
CC=clang make   # specify compiler
```

# Nintendo Switch

  Dependencies and requirements:
  * [devkitPro](https://github.com/devkitPro/installer) with the `switch-dev`, `switch-sdl2`, `switch-tools` and `pkg-config` packages
  * Python 3 (to make `smw_assets.dat` from your rom)

1. Install devkitPro. On Windows use the msys2 shell that comes with it (`mingw64.exe` inside the `msys2` folder of the devkitPro install), not a separate MSYS2.
2. Install the packages: `pacman -S git switch-dev switch-sdl2 switch-tools pkg-config`
3. `cd src/platform/switch` from the root of this repository.
4. Run `make`. This creates `smw.nro` with the name, author, version and icon set in the `Makefile` (`APP_TITLE`, `APP_AUTHOR`, `APP_VERSION`, `icon.jpg`).
5. Put `smw.nro`, `smw.ini` (the one in `switch/smw/`), your `smw.sfc` and `smw_assets.dat` (and the optional `luigi` folder) together in `sd:/switch/smw/`. Do not commit the `.nro`: it is published as a release asset.

The test helpers in `src/main.c` (warp, scripted input, screenshots) are only compiled with `-DWS_TEST_AIDS`; the normal build does not contain them. Pass `DEFINES=-DWS_TEST_AIDS` to `make` if you want them for debugging.
