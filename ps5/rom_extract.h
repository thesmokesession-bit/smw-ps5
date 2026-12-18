#pragma once

#ifdef __cplusplus
extern "C" {
#endif

/* Build /app0/smw_assets.dat from a ROM when the asset file is missing. */
void ps5_rom_extract_ensure_assets(void);

/* Lower-level helper: validate one ROM file and write the asset file to an
 * arbitrary path. Returns 0 on success, -1 on failure. */
int ps5_rom_extract_assets_from_rom(const char *rom_path, const char *assets_path);

#ifdef __cplusplus
}
#endif
