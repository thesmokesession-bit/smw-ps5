#include <stdlib.h>
#include <stdio.h>
#include <stdarg.h>
#include <time.h>
#include "consts.h"
#include "funcs.h"
#include "smw_rtl.h"
#include "variables.h"
#include "widescreen.h"
#include "types.h"

int g_ws_extra;
int g_ws_reset_request;  // set by the game (THE END screen), handled by the main loop
int g_ws_debug_level = -1;
uint8 g_ws_xwide[22];  // one per sprite slot (SPR_NS)
uint8 g_ws_ext_x9;
uint8 g_ws_mx9;

// wide-snes level_render.asm, horz_customizer ($05D923). `level` is the 16-bit level number (r14w).
void WsLevelScrollCustomize(uint16 level) {
  // ghost house bonus: no horizontal scrolling
  flag_layer1_horiz_scroll_level_setting = (level == 0xFA) ? 0 : 1;

  // top secret area, big boo fight, yoshi's house: start with layer 1 at 0x0100 and keep the camera there
  if (level == 0x03 || level == 0xE4 || level == 0x104) {
    mirror_current_layer1_xpos = 0x100;
    flag_layer1_horiz_scroll_level_setting = 0;
  }
  // wendy, lemmy, cloud sublevel: layer 1 at 0x0400, camera fixed
  if (level == 0xD3 || level == 0x1F2 || level == 0x1C9) {
    mirror_current_layer1_xpos = 0x400;
    flag_layer1_horiz_scroll_level_setting = 0;
  }
}

void WsSmokeSet(uint8 j, uint16 x, uint16 y) {
  smoke_spr_xpos_lo[j] = x, smoke_spr_xpos_hi[j] = x >> 8;
  smoke_spr_ypos_lo[j] = y, smoke_spr_ypos_hi[j] = y >> 8;
}

// Session log (smw_levels.log next to the game): overwritten every session, buffered and flushed at most every
// few seconds so SD card writes never cause frame hitches.
static FILE *g_ws_log_file;
static int g_ws_log_dirty;
void WsLogFlush(void) {  // called every ~10 s from the main loop
  if (g_ws_log_dirty && g_ws_log_file) { fflush(g_ws_log_file); g_ws_log_dirty = 0; }
}
void WsLogf(const char *fmt, ...) {
  static FILE *f;
  static int tried;
  static long written;
  if (!f && !tried) {
    tried = 1;
    f = fopen(SMW_PATH_PREFIX "smw_levels.log", "w");
    g_ws_log_file = f;
    if (f) { static char buf[16384]; setvbuf(f, buf, _IOFBF, sizeof buf); fprintf(f, "---- session start ----\n"); }
  }
  if (!f || written > 200000)
    return;
  written += 80;
  fprintf(f, "[%lu] ", (unsigned long)time(NULL) % 100000);
  va_list ap;
  va_start(ap, fmt);
  vfprintf(f, fmt, ap);
  va_end(ap);
  fputc(10, f);
  g_ws_log_dirty = 1;
  if (!strncmp(fmt, "BAD", 3) || !strncmp(fmt, "LoadLevel", 9) || !strncmp(fmt, "game mode", 9) || !strncmp(fmt, "Mario died", 10)) { fflush(f); g_ws_log_dirty = 0; }  // rare events: always reach the card
}
uint8 g_spr[64 * SPR_NS];

// ---- extra sprite slots: private OAM for the slots above the original 12 ----
OamEnt *g_oam_alt;
unsigned char *g_size_alt;
static OamEnt g_scratch_oam[SPR_NS - SPR_NS_ORIG][128];
static unsigned char g_scratch_size[SPR_NS - SPR_NS_ORIG][128];
static unsigned char g_scratch_used[SPR_NS - SPR_NS_ORIG];

void WsBeginExtraSlot(int slot) {
  int e = slot - SPR_NS_ORIG;
  g_scratch_used[e] = 0;
  g_oam_alt = g_scratch_oam[e];
  g_size_alt = g_scratch_size[e];
  if (spr_current_status[slot]) {
    for (int i = 0; i < 128; i++)
      g_scratch_oam[e][i].ypos = 0xF0;
    memset(g_scratch_size[e], 0, 128);
    g_scratch_used[e] = 1;
  }
}

void WsEndExtraSlot(int slot) {
  g_oam_alt = 0;
  g_size_alt = 0;
  if (!spr_current_status[slot - SPR_NS_ORIG + 0] && 0)
    return;
}

// Extra tiles for code that is not a sprite slot (wide background pieces): up to 128 tiles are kept in their own pool and
// merged into free OAM entries by WsPackExtraSpriteOam together with the extra slots' tiles. n = 0..127, x9 = 9th x bit.
static OamEnt g_xo_oam[128];
static unsigned char g_xo_size[128];
static int g_xo_used;
void WsExtraOamBegin(void) {
  for (int i = 0; i < 128; i++)
    g_xo_oam[i].ypos = 0xF0;
  g_xo_used = 1;
}
void WsExtraOamPut(int n, uint8 x, uint8 x9, uint8 y, uint8 tile, uint8 prop) {
  OamEnt *o = &g_xo_oam[n & 127];
  o->xpos = x, o->ypos = y, o->charnum = tile, o->flags = prop;
  g_xo_size[n & 127] = 2 | (x9 & 1);
}

// Merge the scratch tiles into free (y = F0) entries of the real OAM, lowest priority end first.
void WsPackExtraSpriteOam(void) {
  OamEnt *real = (OamEnt *)(g_ram + 0x200);
  unsigned char *rsize = g_ram + 0x420;
  int dest = 127;  // OAM entry number (0..127); entries 64..127 are the sprite half
  if (g_xo_used) {
    g_xo_used = 0;
    for (int i = 0; i < 128; i++) {
      if (g_xo_oam[i].ypos == 0xF0)
        continue;
      while (dest >= 0 && real[dest].ypos != 0xF0)
        dest--;
      if (dest < 0)
        break;
      real[dest] = g_xo_oam[i];
      rsize[dest] = g_xo_size[i];
      dest--;
    }
  }
  for (int e = SPR_NS - SPR_NS_ORIG - 1; e >= 0; e--) {
    if (!g_scratch_used[e])
      continue;
    g_scratch_used[e] = 0;
    // walk the tiles from the last to the first: they get the free entries from the end, so the first tile ends up with the highest
    // priority like in the original OAM (Yoshi's head is drawn over his body when he turns)
    for (int i = 127; i >= 64; i--) {
      if (g_scratch_oam[e][i].ypos == 0xF0)
        continue;
      while (dest >= 0 && real[dest].ypos != 0xF0)
        dest--;
      if (dest < 0)
        return;  // OAM full: the remaining tiles are dropped
      real[dest] = g_scratch_oam[e][i];
      rsize[dest] = g_scratch_size[e][i];
      dest--;
    }
  }
}

// ---- player data that the original save file does not hold: lives, coins, power-up, Yoshi, item box and bonus stars of
// both players, per save file (saves/smw_players.bin). Written whenever the game saves, restored when a game starts.
uint8 g_luigi_solo;
typedef struct { uint8 valid, lives[2], coins[2], power[2], yoshi[2], item[2], stars[2]; } WsPlayerRec;
static WsPlayerRec s_prec[3];
static int s_prec_loaded;
static const uint32 kPlayersMagic = 0x50574D55;
static void WsPlayersRead(void) {
  if (s_prec_loaded) return;
  s_prec_loaded = 1;
  FILE *f = fopen(SMW_PATH_PREFIX "saves/smw_players.bin", "rb");
  if (!f) return;
  uint32 m = 0;
  if (fread(&m, 4, 1, f) == 1 && m == kPlayersMagic) {
    if (fread(s_prec, sizeof s_prec, 1, f) != 1) memset(s_prec, 0, sizeof s_prec);
  }
  fclose(f);
}
static void WsPlayersWrite(void) {
  FILE *f = fopen(SMW_PATH_PREFIX "saves/smw_players.bin", "wb");
  if (!f) return;
  fwrite(&kPlayersMagic, 4, 1, f);
  fwrite(s_prec, sizeof s_prec, 1, f);
  fclose(f);
}
void WsPlayersErase(int slot) {
  if (slot < 0 || slot > 2) return;
  WsPlayersRead();
  memset(&s_prec[slot], 0, sizeof(WsPlayerRec));
  WsPlayersWrite();
}
void WsPlayersSave(int slot) {
  if (slot < 0 || slot > 2) return;
  WsPlayersRead();
  WsPlayerRec *r = &s_prec[slot];
  uint8 lives[2] = { players_lives[0], players_lives[1] }, coins[2] = { players_coins[0], players_coins[1] },
        power[2] = { players_power_up[0], players_power_up[1] }, yoshi[2] = { players_has_yoshi[0], players_has_yoshi[1] },
        item[2] = { players_item_box[0], players_item_box[1] };
  int c = player_current_character & 1;
  lives[c] = player_current_life_count, coins[c] = player_current_coin_count, power[c] = player_current_power_up,
  item[c] = player_current_item_box;
  int n = flag_two_player_game ? 2 : 1;  // a 1 player game keeps whatever was stored for player 2
  for (int i = 0; i < n; i++) {
    r->lives[i] = lives[i], r->coins[i] = coins[i], r->power[i] = power[i], r->yoshi[i] = yoshi[i], r->item[i] = item[i];
  }
  r->stars[0] = player_mario_bonus_stars;
  if (n == 2) r->stars[1] = player_luigi_bonus_stars;
  if (!r->valid && n == 1) r->lives[1] = 4;
  r->valid = 1;
  WsPlayersWrite();
}
void WsPlayersLoad(int slot) {
  if (slot < 0 || slot > 2) return;
  WsPlayersRead();
  WsPlayerRec *r = &s_prec[slot];
  if (!r->valid) return;
  int n = flag_two_player_game ? 2 : 1;
  for (int i = 0; i < n; i++) {
    players_lives[i] = r->lives[i] > 98 ? 4 : r->lives[i];
    players_coins[i] = r->coins[i] > 99 ? 0 : r->coins[i];
    players_power_up[i] = r->power[i] > 3 ? 0 : r->power[i];
    players_has_yoshi[i] = r->yoshi[i];
    players_item_box[i] = r->item[i] > 4 ? 0 : r->item[i];
  }
  player_current_life_count = players_lives[0];
  player_current_coin_count = players_coins[0];
  player_current_power_up = players_power_up[0];
  player_current_item_box = players_item_box[0];
  player_mario_bonus_stars = r->stars[0];
  if (n == 2) player_luigi_bonus_stars = r->stars[1];
}

// ---- Luigi: holding L + R on the file select screen (the same three save files) shows LUIGI A/B/C and starts a Luigi game.
uint8 g_luigi_set;
int WsLuigiFileSet(int want) {  // returns 1 when the choice changed
  want = want != 0;
  if (want == g_luigi_set) return 0;
  g_luigi_set = want;
  return 1;
}
// MARIO -> LUIGI in the file select text (stripe image: tile, property pairs of the title screen font)
void WsLuigiLabels(void) {
  if (!g_luigi_set) return;
  static const uint8 kMario[10] = { 0x76, 0x31, 0x71, 0x31, 0x74, 0x31, 0x82, 0x30, 0x83, 0x30 },
                     kLuigi[10] = { 0x70, 0x31, 0x7B, 0x30, 0x82, 0x30, 0x75, 0x31, 0x82, 0x30 };
  for (int i = 0; i + 10 <= 204; i++)
    if (memcmp(&stripe_image_upload_data[i], kMario, 10) == 0)
      memcpy(&stripe_image_upload_data[i], kLuigi, 10);
}


// Logs every shell (Koopa shell) that appears in a sprite slot, with Mario's position: for tracking down stray shells.
void WsWatchSprites(void) {
  static uint8 prev[SPR_NS];
  if (g_ram[0x100] != 0x14) { memset(prev, 0, sizeof prev); return; }
  for (int i = 0; i < SPR_NS; i++) {
    uint8 st = spr_current_status[i];
    if (st && !prev[i] && spr_spriteid[i] >= 4 && spr_spriteid[i] <= 7)
      WsLogf("shell/koopa appeared: slot %d id %02x status %02x at x=%04x y=%04x; mario x=%04x y=%04x carrying=%02x camera x=%04x", i, spr_spriteid[i], st,
             GetSprXPos(i), GetSprYPos(i), *(uint16 *)(g_ram + 0x94), *(uint16 *)(g_ram + 0x96), g_ram[0x148F], mirror_current_layer1_xpos);
    prev[i] = st;
  }
}



// Lunar Magic "extended" main entrance (kLm5DE00 bit 5 of wide-snes' base ROM, see LmHook_ExpandLvlHdr): the start position has a
// 16 pixel precision instead of the 16 fixed slots of the original level tables. Four of the levels wide-snes edited use it
// (the second area of Morton's castle among them); reading their start from the original format put Mario inside a block.
bool WsLmExtendedStart(uint16 level, uint16 *x, uint16 *y) {
  static const struct { uint16 level; uint8 y_hi; } kExt[] = { { 0x0E7, 0 }, { 0x0FA, 1 }, { 0x1CE, 0 }, { 0x1DF, 1 } };
  if (g_ws_extra == 0)
    return false;
  for (size_t i = 0; i < sizeof(kExt) / sizeof(kExt[0]); i++) {
    if (kExt[i].level != level)
      continue;
    uint8 t0 = WsLevelInfo(0, level, 0), t1 = WsLevelInfo(1, level, 0);  // overridden in the table above
    *x = (uint8)(16 * t1) & 0x70;
    *y = kExt[i].y_hi << 8 | (uint8)(16 * t0);
    return true;
  }
  return false;
}

// Freeze watchdog: a thread notices when the main loop stops advancing (an infinite loop in some routine) and writes what the game was
// doing to the log, so a hang on the console can be diagnosed from smw_levels.log.
#include <SDL.h>
volatile int g_ws_wd_frame, g_ws_wd_sprite = -1, g_ws_wd_slot = -1, g_ws_wd_mode;
static int WsWatchdogThread(void *arg) {
  (void)arg;
  int last = -1, stalled = 0;
  for (;;) {
    SDL_Delay(1000);
    int f = g_ws_wd_frame;
    if (f == last) {
      if (++stalled == 3) {
        WsLogf("STALL: main loop stopped at frame %d, game mode %02x, last sprite id %02x in slot %d", f, g_ws_wd_mode, g_ws_wd_sprite, g_ws_wd_slot);
        WsLogFlush();
      }
    } else stalled = 0;
    last = f;
  }
  return 0;
}
void WsWatchdogStart(void) { SDL_CreateThread(WsWatchdogThread, "wswatchdog", NULL); }
