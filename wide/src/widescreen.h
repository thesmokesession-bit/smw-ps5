#pragma once
#include "types.h"

// Widescreen support, ported from Vitor Vilela's "wide-snes" patch (see D:\Claude\wide-snes-master).
// g_ws_extra = number of extra pixels drawn on each side of the original 256x224 picture
// (0 = authentic 4:3). It is the equivalent of !extra_columns in the patch.
extern int g_ws_extra;
bool WsLevelOverride(uint16 level, const uint8 **l1, const uint8 **l2, uint8 *l2_flags);
extern int g_ws_debug_level;  // test aid: level to jump into on the next LoadLevel (-1 = none)

// Level-specific scroll set-up, called from LoadLevel() (wide-snes level_render.asm: horz_customizer).
void WsLevelScrollCustomize(uint16 level);

// wide-snes sprite_wide_flag_table: sprite is outside the original 4:3 view (it becomes the OAM x high bit)
extern uint8 g_ws_xwide[22];  // one per sprite slot (SPR_NS)
// New value of the $15A0 off-screen flag: sprite is outside the widened view. rel = sprite x - camera x.
static inline uint8 WsSpriteXOffscreen(uint16 rel) {
  return !((int16)rel >= -g_ws_extra - 16 && (int16)rel < 256 + g_ws_extra);
}
// wide-snes adjust_offscreen: 16-bit despawn distances (hi:lo) grow by g_ws_extra away from the screen.
static inline void WsAdjustOffscreen(uint8 *lo, uint8 *hi, int n) {
  for (int i = 0; i < n; i++) {
    int v = lo[i] | hi[i] << 8;
    v += (v >= 0x8000) ? -g_ws_extra : g_ws_extra;
    lo[i] = v & 0xFF, hi[i] = (v >> 8) & 0xFF;
  }
}
// Called once after g_ws_extra is known: widen the game's hard-coded 4:3 ranges.
void WsPatchTables_01(void);
void WsPatchTables_02(void);
void WsPatchTables_03(void);
void WsPatchTables_04(void);
void WsOwPlayerX9(int first_idx, uint8 oam_offset, int16 base_x16);
static inline void WsPatchTables(void) { WsPatchTables_01(); WsPatchTables_02(); WsPatchTables_03(); WsPatchTables_04(); }

// Extended sprites (wide-snes level_extended_sprites.asm): screen-relative x as a signed 16-bit value,
// and the widened keep window. margin is 0 for most sprites, 16 for the ones the patch gives slack.
#ifdef ext_spr_xpos_hi
static inline int16 WsExtRel(uint8 k) {
  return (int16)((ext_spr_xpos_hi[k] << 8 | ext_spr_xpos_lo[k]) - mirror_current_layer1_xpos);
}
static inline bool WsInView(int16 rel, int margin) {
  return rel >= -g_ws_extra - margin && rel < 256 + g_ws_extra + margin;
}
// Minor extended sprites (wide-snes level_minor_extended_sprites.asm): 16-bit x ($1808 + $18EA).
// True if inside [-extra-16, 256+extra+16); leaves the OAM x high bit in g_ws_mx9.
extern uint8 g_ws_mx9;
static inline bool WsMextInViewRel(int16 rel, int margin) {
  g_ws_mx9 = (rel >> 8) & 1;
  return rel >= -g_ws_extra - margin && rel < 256 + g_ws_extra + margin;
}
static inline bool WsMextInView(uint8 k) {
  return WsMextInViewRel((int16)(PAIR16(mextspr_xpos_hi[k], mextspr_xpos_lo[k]) - mirror_current_layer1_xpos), 16);
}
// Smoke sprites (wide-snes smoke_position.asm): 16-bit positions
static inline int16 WsSmokeRel(uint8 k) {
  return (int16)(PAIR16(smoke_spr_xpos_hi[k], smoke_spr_xpos_lo[k]) - mirror_current_layer1_xpos);
}
static inline bool WsSmokeXView(uint8 k) { return WsMextInViewRel(WsSmokeRel(k), 16); }
static inline bool WsSmokeYOff(uint8 k) {
  return (uint16)(PAIR16(smoke_spr_ypos_hi[k], smoke_spr_ypos_lo[k]) - mirror_current_layer1_ypos) >= 0xE0;
}
#endif
// x high bit that the generic extended sprite draw leaves for its callers (wide-snes: x9 | 2)
extern uint8 g_ws_ext_x9;

// wide-snes level_shooters.asm: shooter fires only if it is inside the widened view minus 16 pixels
static inline bool WsShooterInView(int16 rel) {
  return rel >= -g_ws_extra + 16 && rel < 256 + g_ws_extra - 16 + 1;
}

// Sets the 16-bit position of a freshly spawned smoke sprite.
void WsSmokeSet(uint8 j, uint16 x, uint16 y);

const uint8 *WsStripeOverride(int slot);

// wide-snes windowing_effects.asm: window HDMA values use bsnes-hd's "stretched" 512px system (x = 2 * value - 128).
// Converts an x relative to the (4:3) screen into the window register value that is centred there.
static inline uint8 WsWindowCenter(int x) {
  if (!g_ws_extra)
    return (uint8)x;
  int a = x + 0x80;
  if (a < 0) a = 0;
  if (a > 0x1FE) a = 0x1FE;
  return (uint8)((a >> 1) + (a & 1));
}

uint8 WsLevelInfo(int tbl, uint16 level, uint8 orig);

const uint8 *WsSpriteOverride(uint16 level);

void WsLogf(const char *fmt, ...);
extern volatile int g_ws_wd_frame, g_ws_wd_sprite, g_ws_wd_slot, g_ws_wd_mode;
void WsWatchdogStart(void);
void WsPatchOverworldData(void);
extern int g_ws_reset_request;
void WsLogFlush(void);
void WsWatchSprites(void);
bool WsLmExtendedStart(uint16 level, uint16 *x, uint16 *y);
void WsExtraOamBegin(void);
void WsExtraOamPut(int n, uint8 x, uint8 x9, uint8 y, uint8 tile, uint8 prop);
extern uint8 g_luigi_solo, g_luigi_set;
int WsLuigiFileSet(int want);
void WsLuigiLabels(void);
const uint8 *WsLuigiGfx26(void);
void WsPlayersSave(int slot);
void WsPlayersLoad(int slot);
void WsPlayersErase(int slot);
uint8 WsSecondaryEntrance(int table, uint16 j, const uint8 *asset, int asset_size);

void WsClearPendingSprites(void);
void WsRetryPendingSprites(void);

void WsBeginExtraSlot(int slot);
void WsEndExtraSlot(int slot);
void WsPackExtraSpriteOam(void);
