#pragma once

#ifdef __cplusplus
extern "C" {
#endif

/* Build /app0/smw_assets.dat from a ROM when the asset file is missing. */
void ps5_rom_extract_ensure_assets(void);

/* Lower-level helper: validate one ROM file and write the asset file to an
 * arbitrary path. Returns 0 on success, -1 on failure. */
int ps5_rom_extract_assets_from_rom(const char *rom_path, const char *assets_path);

/* Experimental: accept a non-vanilla 512 KiB US-base ROM and try the same asset
 * recipe.  Only hacks that keep the vanilla asset layout can work. */
void ps5_rom_extract_set_allow_hacks(int allow);

#ifdef __cplusplus
}
#endif
