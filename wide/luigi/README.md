# Luigi graphics (optional)

The game works without anything in this folder: Luigi then uses Mario's graphics with a palette swap. If you want Luigi to have his own sprites (and a Yoshi whose rider's arms match them), build two files from **your own ROM** and two third-party patches. They are never distributed here because they contain Nintendo's graphics.

## What you need
- `smw.sfc`: the original Super Mario World (USA) ROM, SHA-1 `6b47bb75d16514b6a476aa0c73a683a2a4c18765` (see the main README).
- Two BPS patches (not included, download them yourself):
  - **Super Mario World Separated Player Sprites.bps**: the *Separate Luigi GFX* resource by Bensalot, DiscoTheBat & Smallhacker ([SMWCentral](https://www.smwcentral.net/?p=section&a=details&id=26117)).
  - **Super Mario World Separated Player Sprites + Fixed Yoshi arms.bps**: the same patch with the Yoshi rider arms fixed.
- [Python 3](https://www.python.org/).

## Build
From the root of the repository:

```
python tools/make_luigi_gfx.py smw.sfc "Super Mario World Separated Player Sprites.bps" "Super Mario World Separated Player Sprites + Fixed Yoshi arms.bps"
```

This writes
- `luigi/GFX32.bin`: Luigi's player sheet (23,808 bytes),
- `luigi/GFX26.bin`: the Yoshi sprite graphics with the rider arms fixed (3,072 bytes), used only while Luigi is the player.

On the Switch copy the whole `luigi` folder next to `smw.nro` (`sd:/switch/smw/luigi/`). The game says `luigi: loaded luigi/GFX32.bin` in `smw_log.txt` when it finds the sheet.

The SD card zip of each release already contains these two files, so you only need this tool if you want to rebuild them yourself.
