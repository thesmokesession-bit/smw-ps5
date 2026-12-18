Super Mario World (wide-snes-NX) - Nintendo Switch

The SD card layout of the game is  sd:/switch/smw/  :

  smw.nro          from the release zip (not stored in this repository)
  smw.ini          the file next to this one, edit to taste
  smw.sfc          YOUR Super Mario World (USA) ROM, renamed to smw.sfc
                   SHA-1 6b47bb75d16514b6a476aa0c73a683a2a4c18765, 524288 bytes, no copier header
  smw_assets.dat   generated on a PC from that ROM:  python assets/restool.py   (or extract_assets.bat)
  luigi/           optional Luigi graphics, see luigi/README.md in the repository

The game creates a saves/ folder here and writes smw_levels.log (overwritten every session).
