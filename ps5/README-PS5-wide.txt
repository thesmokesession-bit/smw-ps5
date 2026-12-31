Super Mario World - native PS5 port (PPSA99451) - version 1.7.1
================================================================

A native C port of Super Mario World (snesrev/smw) with the wide-snes 16:9
widescreen implementation (wide-snes-NX by Wiredlainn, based on Vitor
Vilela's Super Mario World Widescreen), built for a jailbroken PS5 with the
Payload SDK, PacBrew SDL2 (audio + controllers) and PS5_Vulkan/RADV
(VK_KHR_display at 4K).

The game code runs compiled for the PS5's x86-64 CPU. The SNES CPU and PPU are
not emulated at runtime. Video goes through a purpose-built Vulkan presenter;
audio and controllers use SDL2's PS5 drivers.

FEATURES
  - Native execution: no SNES CPU/PPU emulation; the game logic is the
    snesrev/smw C reimplementation compiled for PS5.
  - 4K output at 60 fps: 3840x2160 at 59.94 Hz (VK_KHR_display), with the
    398x224 frame nearest-neighbor scaled to 4K. 60 fps is the target; 120 fps
    is not implemented. The presenter asks for a 59.94 Hz mode; if the console
    exposes any >60 Hz mode, the game loop applies explicit 60 fps pacing.
  - 16:9 widescreen without stretching: 398x224 instead of 256x224 (+71 pixels
    per side), showing more of the level. Title, overworld and levels are
    widescreen; the in-level status bar is anchored to the corners.
  - Custom PS5 home-screen art: a 512x512 tile plus 3840x2160 BC7 selection and
    launch backgrounds. The launch splash is dismissed after the first frame.
  - Widescreen engine extras: 22 sprite slots instead of 12, larger OAM and
    wider spawn ranges. Optional Luigi mode and optional separate Luigi
    graphics are supported; the optional graphics files are not included.
  - DualSense support: the DualSense is player 1; the PS5 media remote is
    ignored. Controls and shortcuts are remappable in smw.ini.
  - Rumble: a short low pulse when Mario lands, a stronger one when hurt. It
    can be toggled in the in-game settings menu.
  - In-game settings menu: hold L3 and press Touchpad (or press M on a
    keyboard) to open. D-pad selects; left/right or Cross changes a setting or
    runs Save State 1/Load State 1; Circle saves and closes. Options: CRT
    filter, scanline strength, rumble, auto-updates, aspect ratio (both next
    launch), Save State 1 and Load State 1.
  - Save states: press L3 and R3 (either order) to save slot 1. To load, press
    L3 and L2 (either order) and hold both for about half a second (a tap is
    ignored). A "STATE 1 SAVED" / "HOLD TO LOAD" banner confirms the shortcut.
    Volume: press L3 and Dpad Up/Down.
  - Audio: 512-sample buffer for low latency; volume shortcuts. Set
    AudioSamples to 1024 (or 2048) if a setup crackles.
  - Saves: original 2 KB SRAM at saves/smw.srm, plus the wide-snes per-save
    player data at saves/smw_players.bin; save states also live under saves/.
  - Aspect ratio: ExtendedAspectRatio = 71 (16:9) or 0 (4:3), hold L1+R1 while
    launching to flip it for one run, or change it for the next launch in the
    settings menu.
  - CRT-style options: smw.ini [Graphics] CrtFilter = 1 for scanlines, 2 for
    scanlines plus a soft horizontal blend; ScanlineStrength = 0..100. The
    filter is applied to the 398x224 frame before the 4K upscale. Both are
    available live in the settings menu.
  - Automatic asset build: put your own US ROM in rom/ and the title builds
    smw_assets.dat on first launch. No PC or Python is needed to install this
    release.
  - Experimental ROM hacks: [General] AllowRomHacks = 1 lets the asset builder
    try a non-vanilla 512 KiB US-base ROM. The hack must keep the vanilla
    asset layout; code/data changes elsewhere will not work. Off by default.
  - Signed GitHub auto-updates: 1.5.0 introduced the fixed updater; 1.5.1
    added the home-screen tile and 1.7.0 the background. At each start it checks
    the latest release, verifies the ZIP with Ed25519 and installs the title for
    the next start.
    User files are preserved. The old 1.2.0 updater's .zip.sig is never
    published, so it stops safely; releases use .zip.ed25519.
  - 4:3 fallback source exists in the repository (smw/), but this title is the
    16:9 wide build.

UPDATES AND SIGNING
  Auto-updates are active since 1.5.0. At each start the title asks GitHub for the
  latest release; if it is newer, it downloads the ZIP and .zip.ed25519
  signature, verifies the Ed25519 signature, and installs the title for the
  next start. smw.ini, rom/, saves/, smw_assets.dat and logs are preserved.
  Auto-updates are on by default; the settings menu has an Auto-updates switch
  (next launch), or set [General] DisableUpdateCheck = 0/1 in smw.ini.
  Version 1.5.0 is the first release with the fixed updater re-enabled.
  Versions 1.2.0, 1.3.0 and 1.4.0 need a manual install of 1.7.1. The 1.2.0
  updater looks for the old .zip.sig asset; new releases never publish it, so
  it stops safely. Versions 1.3.0/1.4.0 had automatic downloads paused.
  A config carried over from 1.3.0/1.4.0 may still say DisableUpdateCheck = 1;
  change it or use the menu.
  Version 1.5.1 introduced the new home-screen icon and 1.7.0 adds the 4K
  selection/launch backgrounds. The auto-update replaces the title-folder art,
  but the PS5 can cache home-screen art; re-register the title after updating to
  refresh the tile and background. The title hides the launch splash after its
  first frame so pic1.dds does not stay over the game.
  The release is signed with Ed25519; 1.7.1's detached signature is
  SuperMarioWorld-PS5-1.7.1.zip.ed25519 (not .zip.sig), checked against
  docs/smw-update-key.pub. The updater leaves its curl handles open because
  curl_easy_cleanup can wait forever on a PS5 TLS connection (the Frequency and
  Perfect Eye PS5 updaters use the same rule).

REQUIREMENTS
  - A jailbroken PS5 with a homebrew loader that can run a signed eboot.bin
    from /data/homebrew. Tested on firmware 13.60 with kstuff and
    ShadowMountPlus, using ps5upload/elfldr to copy and register the title.
  - A way to write to /data/homebrew (ps5upload, FTP or your installer).
  - A DualSense or other SDL-compatible controller.
  - A 4K 60 Hz display for the target mode (1440p/1080p modes are also offered
    when available).
  - Internet access for the signed GitHub update check (optional; the game runs
    normally when offline).
  - Your own US Super Mario World ROM: unheadered, exactly 524,288 bytes,
    SHA-1 6B47BB75D16514B6A476AA0C73A683A2A4C18765. A .smc with the usual
    512-byte copier header is also accepted. The ROM is not included.
    Experimental: set [General] AllowRomHacks = 1 in smw.ini and delete
    smw_assets.dat to try a US-base ROM hack; only hacks that fit the vanilla
    asset layout can work.
  - No Python is needed for the release. Python 3 is only for building the
    4:3 fallback from source or for manual extraction.

FILES IN THIS FOLDER
  eboot.bin            the signed PS5 title
  cacert.pem           CA bundle for the updater's HTTPS connection
  sce_sys/param.json   title metadata (title id PPSA99451, version 1.7.1)
  sce_sys/icon0.png    home-screen icon
  sce_sys/pic0.dds     home-screen selection background (3840x2160 BC7)
  sce_sys/pic1.dds     launch/loading background (3840x2160 BC7)
  sce_module/libc.prx  the SDK's libc module
  smw.ini              game configuration
  rom/README.txt       where to put your ROM; the ROM goes next to it
  licenses/            licence texts for this title
  smw_assets.dat       built automatically from rom/ on first launch
  smw.log              the title's log (written on the console)
  smw_levels.log       session log (levels/deaths) written beside the title

INSTALL
  1. Unzip the release. You get the PPSA99451 folder.
  2. Put your US ROM in PPSA99451/rom/. Recommended: rom/smw.sfc. An .smc
     with the usual 512-byte copier header is also accepted (smw.smc and the
     common Super Mario World (USA) names are checked). A zipped ROM is not
     read; unzip it first.
  3. Copy the whole PPSA99451 folder to /data/homebrew/PPSA99451 on the PS5.
     Do not copy only its contents into /data/homebrew.
  4. Register/refresh the title with your loader (ps5upload: register the title
     folder after uploading), then launch "Super Mario World" from the home
     screen.
  5. On the FIRST launch the title finds the ROM, checks its SHA-1, writes
     smw_assets.dat next to eboot.bin, and then starts. The screen may be black
     for a moment while it builds. The log reports:
       [SMW] building smw_assets.dat from /app0/rom/smw.sfc
       [SMW] wrote /app0/smw_assets.dat
     Later launches use the built smw_assets.dat and start immediately. The ROM
     can be removed after the first build, or kept so the title can rebuild.
     To force a rebuild, delete smw_assets.dat and launch again. If no ROM is
     present when you delete it, put the ROM back before launching.
  6. To update from 1.1.1, 1.2.0, 1.3.0 or 1.4.0, install 1.7.1 by hand:
     replace the title files but keep rom/ and saves/. The release does not
     include smw_assets.dat, so the next launch can rebuild it from your ROM.
     Back up saves/ first. After that, 1.5.0 and later check GitHub at each start and
     installs a newer signed release for the next launch. If your old smw.ini
     says DisableUpdateCheck = 1, turn Auto-updates on in the settings menu or
     change it to 0. New releases use .zip.ed25519; no .zip.sig is published, so
     the old 1.2.0 updater stops safely.

  If the title will not start: check that rom/ contains your unheadered US ROM
  (or .smc with header), that the path is exactly /data/homebrew/PPSA99451, and
  read smw.log. The title checks the US SHA-1 and rejects other regions and
  ROM hacks unless [General] AllowRomHacks = 1 is set (experimental; delete
  smw_assets.dat to force a rebuild from the hack).

CONTROLS
  Standard SNES controls: D-pad move, B jump, A spin jump, Y run/hold item,
  Start pause. The physical mapping is the Controls line in smw.ini:
    DpadUp, DpadDown, DpadLeft, DpadRight, Touchpad, Start, B, A, Y, X, Lb, Rb
  This is the SNES order Up, Down, Left, Right, Select, Start, B, A, Y, X, L,
  R, using SDL controller button names. Change the names to remap the pad.
  Select defaults to the touchpad click (Touchpad, the fifth entry). Back
  (Create) is still accepted if you prefer it. An smw.ini carried over from
  1.1.0 or earlier still says Back until you change that entry.
  Shortcuts:
    Save state slot 1: L3+R3 (either order)
    Load state slot 1: L3+L2 (either order), hold both for about 0.5 s
    Volume up/down:   L3+DpadUp/DpadDown (either order)
    Settings menu:    L3+Touchpad (keyboard: M); Save State 1/Load State 1 are
                      also in the menu
  Two-button "+" combinations work in either order. If an smw.ini has no
  Save/Load/Volume gamepad mappings they are filled in with these defaults; an
  old Load=L2+R2 mapping keeps working and L3+L2 is added. In the settings
  menu, D-pad (or arrow keys) selects, left/right (or A/D) or Cross (Enter)
  changes or runs Save State 1/Load State 1, and Circle (Start/Escape) saves
  and closes. Shortcut mappings, EnableGamepad1/2 and the Controls line are
  all in smw.ini.

CONFIGURATION (smw.ini)
  [Graphics] ExtendedAspectRatio = 71   16:9; 0 = 4:3
  [Graphics] NoSpriteLimits = 1         required by the wide-snes engine
  [Graphics] CrtFilter = 0             0 off; 1 scanlines; 2 scanlines + soft blend
  [Graphics] ScanlineStrength = 45     0..100 darkening of alternate lines
  [Sound]    AudioSamples = 512         low latency; use 1024/2048 if crackling
  [General]  DisableFrameDelay = 1      FIFO at 60 Hz; high-refresh auto-paced
  [General]  DisableUpdateCheck = 0     0 = check at each start; 1 = off
  [General]  AllowRomHacks = 0          experimental non-vanilla asset build
  [General]  Rumble = 1                 controller rumble; toggle in the menu
  [KeyMap]   Menu = M                   keyboard settings-menu key
  [GamepadMap] EnableGamepad1/2 = true; Controls = ...; Save = L3+R3;
               Load = L3+L2 (hold about 0.5 s); VolumeUp/Down = L3+DpadUp/Down;
               Menu = L3+Touchpad.
  Hold L1+R1 while launching to flip the aspect for that run without editing
  the file. The in-game settings menu (or [General] Rumble) edits the above
  values and writes the changed ones back to smw.ini when it closes. Aspect
  and Auto-updates changes from the menu apply on the next launch.

DISPLAY
  The title offers VK_KHR_display modes at 3840x2160, 2560x1440 and 1920x1080
  at 59.94 Hz on the tested console. It selects 3840x2160 when available and
  asks for 60 Hz. If the console exposes any >60 Hz mode, the game loop applies
  explicit 60 fps pacing, because some 120 Hz-capable configurations presented
  at ~120 Hz while a 59.94 Hz mode was selected. The target is 4K/60; 120 Hz is
  not implemented. The 398x224
  game frame is scaled to the output with nearest-neighbor filtering; it is
  not native 4K artwork. CrtFilter optionally adds scanlines/soft blending
  before that upscale.

SAVES AND LOGS
  Saves and save states: /data/homebrew/PPSA99451/saves/
    smw.srm            original 2 KB SRAM save
    smw_players.bin    wide-snes per-save player data
    save1.sav          save-state slot 1 (created with L3+R3)
  Save-state files made by builds before 1.3.0 may load with a broken PPU;
  make new state files with this build.
  Logs: /data/homebrew/PPSA99451/smw.log and smw_levels.log. smw.log includes
  startup, asset-build, frame-rate and controller messages; smw_levels.log
  records deaths and level exits.
  The upstream self-check may write saves/smw-bug-*.sav diagnostics; they are
  not the normal save and can be deleted.

KNOWN LIMITATIONS
  - No 120 fps / 4K120 mode; 60 fps is the cap, including on 120 Hz displays.
    The loop explicitly applies 60 fps pacing whenever any >60 Hz mode is offered.
  - US ROM default; experimental ROM-hack extraction is opt-in with
    AllowRomHacks = 1 and only works for hacks that keep the vanilla asset
    layout. Other regions and modified game code are not supported.
  - The 4:3 fallback source tree (smw/) does not have the auto-extraction or
    the newer wide-build-only features; it still requires the Python extractor
    on a PC.
  - Optional separate Luigi artwork is not included.
  - The first launch can show a black screen briefly while the assets are
    built; progress is in smw.log.
  - Widescreen coverage is the wide-snes implementation and not every rare
    visual edge case has been play-tested; report reproducible issues.
  - Auto-updates need a manual bridge to 1.7.1. Versions 1.2.0, 1.3.0 and
    1.4.0 do not update themselves safely: 1.2.0 expects the old .zip.sig
    (never published for new releases), and 1.3.0/1.4.0 had automatic downloads
    paused. Install 1.7.1 manually; later releases use .zip.ed25519 and update
    themselves.
  - A homebrew loader is required; this is not a retail/PKG install.

SOURCE AND RELEASES
  https://github.com/thesmokesession-bit/smw-ps5

CREDITS
  snesrev/smw (MIT) by snesrev and contributors; the widescreen engine and
  game changes by Wiredlainn's wide-snes-NX, based on Vitor Vilela's
  Super Mario World Widescreen; PS5 platform layer and Vulkan presenter from
  this project; JSRF PS5 / Crimson Skies / PS5_Burnout3 / PS5_Vulkan /
  PacBrew / Perfect Eye build-stack components. See licenses/ for the full
  notices, including the GPL-3.0 PS5 SDK platform layer and the Nintendo
  artwork notice for the title icon and home-screen backgrounds.

No ROM, smw_assets.dat, or other extracted game data is included with this
title. You must supply your own legally obtained US ROM. The title builds its
asset file from that ROM on the console.
