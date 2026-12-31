#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include <SDL.h>
#ifdef _WIN32
#include "platform/win32/volume_control.h"
#include <direct.h>
#else
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#endif

#include "assets/smw_assets.h"
#include "widescreen.h"

#include "snes/ppu.h"

#include "types.h"
#include "smw_rtl.h"
#include "common_cpu_infra.h"
#include "config.h"
#include "util.h"
#include "smw_spc_player.h"

#include "snes/snes.h"
#ifdef __PROSPERO__
#include "vk_present.h"
#include "rom_extract.h"
#include "ps5_update.h"
#endif
#ifdef __SWITCH__
#include "switch_impl.h"
#endif

#include "assets/smw_assets.h"

typedef struct GamepadInfo {
  uint32 modifiers;
  SDL_JoystickID joystick_id;
  uint8 index;
  uint8 axis_buttons;
  uint16 last_cmd[kGamepadBtn_Count];
  Sint16 last_axis_x, last_axis_y;
} GamepadInfo;


static void SDLCALL AudioCallback(void *userdata, Uint8 *stream, int len);
static void LoadAssets();
static void SwitchDirectory();
static void RenderNumber(uint8 *dst, size_t pitch, int n, uint8 big);
static void OpenOneGamepad(int i);
static uint32 GetActiveControllers(void);
static void HandleVolumeAdjustment(int volume_adjustment);
static void HandleGamepadAxisInput(GamepadInfo *gi, int axis, Sint16 value);
static int RemapSdlButton(int button);
static void HandleGamepadInput(GamepadInfo *gi, int button, bool pressed);
static void HandleInput(int keyCode, int keyMod, bool pressed);
static void HandleCommand(uint32 j, bool pressed);
void OpenGLRenderer_Create(struct RendererFuncs *funcs);

bool g_debug_flag;
bool g_want_dump_memmap_flags;
bool g_new_ppu = true;
bool g_other_image = true;
struct SpcPlayer *g_spc_player;

static uint8_t g_pixels[(256 + 192) * 4 * 240];
static uint8_t g_my_pixels[(256 + 192) * 4 * 240];

int g_got_mismatch_count;

enum {
  kDefaultFullscreen = 0,
  kMaxWindowScale = 10,
  kDefaultFreq = 44100,
  kDefaultChannels = 2,
  kDefaultSamples = 2048,
};

static const char kWindowTitle[] = "SMW";
static uint32 g_win_flags = SDL_WINDOW_RESIZABLE;
static SDL_Window *g_window;

static uint8 g_paused, g_turbo, g_replay_turbo = true, g_cursor = true;
static bool g_menu_open;
static bool g_force_redraw;
static int g_menu_selection;
static struct {
  uint8 crt_filter, scanline_strength, rumble, disable_update_check, extended_aspect_ratio;
} g_menu_initial;
static uint8 g_current_window_scale;
static char s_state_toast[32];
static int s_state_toast_frames;
static uint32 g_input_state;
static bool g_display_perf;
static int g_curr_fps;
static int g_ppu_render_flags = 0;
static int g_snes_width, g_snes_height;
static int g_sdl_audio_mixer_volume = SDL_MIX_MAXVOLUME;
static struct RendererFuncs g_renderer_funcs;

static GamepadInfo g_gamepad[2];

static void UpdatePendingLoadShortcut(void);
static void CancelPendingLoadShortcut(void);
static void DrawSettingsMenu(uint8 *pixels, size_t pitch, int width, int height, int render_scale);
static void DrawStateToast(uint8 *pixels, size_t pitch, int width, int height, int render_scale);
static void TickStateToast(void);
static void MenuOpen(void);
static void MenuClose(void);
static void MenuToggle(void);
static void MenuMove(int delta);
static void MenuAdjust(int delta);

#ifdef WS_TEST_AIDS
static void DumpFrameBmp(const char *fn) {  // debug: dump the rendered frame as a BMP
  static int allowed = -1;  // screenshots only when a test file (warp.txt / input_script.txt) is present: never on hardware
  if (allowed < 0) {
    FILE *t1 = fopen("warp.txt", "rb"), *t2 = fopen("input_script.txt", "rb");
    allowed = t1 || t2;
    if (t1) fclose(t1);
    if (t2) fclose(t2);
  }
  if (!allowed) return;
  FILE *bf = fopen(fn, "wb");
  if (!bf) return;
  int w = g_snes_width, h = g_snes_height;
  uint32 hdr[14] = { 0 };
  uint8 sig[2] = { 'B', 'M' };
  uint32 rowsz = (uint32)(w * 3 + 3) & ~3u;
  hdr[0] = 54 + rowsz * h; hdr[2] = 54; hdr[3] = 40; hdr[4] = w; hdr[5] = h;
  hdr[6] = 1 | (24 << 16); hdr[9] = rowsz * h;
  fwrite(sig, 1, 2, bf); fwrite(hdr, 4, 13, bf);
  uint8 *row = (uint8 *)calloc(rowsz, 1);
  for (int y = h - 1; y >= 0; y--) {
    for (int x = 0; x < w; x++) {
      uint32 p = ((uint32 *)g_my_pixels)[y * w + x];
      row[x * 3] = p & 255; row[x * 3 + 1] = (p >> 8) & 255; row[x * 3 + 2] = (p >> 16) & 255;
    }
    fwrite(row, 1, rowsz, bf);
  }
  free(row); fclose(bf);
}

static char g_script_shot[64];
#else
static char g_script_shot[1];
static void DumpFrameBmp(const char *fn) { (void)fn; }

#endif
/* Custom Luigi (player 2), carried over from the recomp port.
 *
 * SMW draws Mario and Luigi from one player tile sheet (GFX32, in WRAM $7E:2000, $5D00
 * bytes) and tells them apart only by palette. A Lunar Magic ExGFX32 replacement sheet
 * (luigi/GFX32.bin) therefore needs no pose remapping: while it is Luigi's turn in a
 * level the sheet in WRAM is swapped for the new one, and the original is put back on
 * Mario's turn. The swap runs before each emulated frame, ahead of the NMI upload. */
enum { kLuigiSheetBase = 0x2000, kLuigiSheetSize = 0x5D00 };
static uint8 *s_luigi_sheet;
static uint8 s_mario_backup[kLuigiSheetSize];
static int s_luigi_tainted, s_luigi_force;
static const uint8 *s_luigi_gfx26;
const uint8 *WsLuigiGfx26(void) { return s_luigi_gfx26; }

static void LuigiLoad(void) {
  static const char *kPaths[] = { "luigi/GFX32.bin", "luigi_GFX32.bin", "GFX32.bin" };
  for (size_t i = 0; i < sizeof(kPaths) / sizeof(kPaths[0]) && !s_luigi_sheet; i++) {
    FILE *f = fopen(kPaths[i], "rb");
    if (!f) continue;
    uint8 *buf = (uint8 *)malloc(kLuigiSheetSize);
    size_t got = buf ? fread(buf, 1, kLuigiSheetSize + 1, f) : 0;
    fclose(f);
    if (buf && got == kLuigiSheetSize) {
      s_luigi_sheet = buf;
      printf("luigi: loaded %s\n", kPaths[i]);
    } else {
      printf("luigi: %s has %u bytes, expected %u - ignored\n", kPaths[i], (unsigned)got, (unsigned)kLuigiSheetSize);
      free(buf);
    }
  }
  {  // Yoshi sprites with the rider's arms fixed for Luigi's sheet (graphics file 0x26, 3bpp)
    FILE *gf = fopen("luigi/GFX26.bin", "rb");
    if (gf) {
      static uint8 s_gfx26[3072];
      if (fread(s_gfx26, 1, sizeof s_gfx26, gf) == sizeof s_gfx26) s_luigi_gfx26 = s_gfx26;
      fclose(gf);
    }
  }
#ifdef WS_TEST_AIDS
  FILE *t = fopen("force_luigi.txt", "rb");  // test aid: play as Luigi from the start
  if (t) { fclose(t); s_luigi_force = 1; }
#endif
}

#ifdef WS_TEST_AIDS
// Test aid: "warp.txt" next to the game holds a level number (hex). Once the overworld shows, the game jumps straight into it.
static int s_warp_pending = -1, s_warp_wait, s_warp_done, s_warp_lvl_frames;
static int s_glitch_n, s_glitch_t, s_warp_exit, s_warp_cheat, s_warp_player, s_warp_seq, s_seq_n, s_seq_t;
void IncrementSublevelsEnteredAndPrepareToLoadSublevel(void);
static uint32 s_warp_input, s_warp_dir = 0x80;  // right
static int s_warp_y;  // test aid: hold Y (run / grab) while walking
static void WarpPreFrame(void) {
  if (s_warp_pending == -1) {
    FILE *f = fopen("warp.txt", "r");
    s_warp_pending = -2;
    if (f) { unsigned v; if (fscanf(f, "%x", &v) == 1) s_warp_pending = (int)v; char dch[8]; if (fscanf(f, "%7s", dch) == 1 && (dch[0] == 'L' || dch[0] == 'l')) s_warp_dir = 0x40; else if (dch[0] == 'X') s_warp_exit = 1; else if (dch[0] == 'C') s_warp_cheat = 1; else if (dch[0] == 'P') s_warp_player = 1; else if (dch[0] == 'S') s_warp_seq = 1; else if (dch[0] == 'Y') { s_warp_seq = 1; s_warp_y = 1; } fclose(f); }
  }
  if (s_warp_done && s_warp_seq) {  // test aid: a screenshot every 6 frames after the jump, any game mode
    s_warp_input = (s_seq_t > 60 && s_seq_t < 900) ? (s_warp_dir | (s_warp_y ? 0x2 : 0)) : 0;  // walk right after the jump
    if ((++s_seq_t % 6) == 0 && s_seq_n < 150)
      snprintf(g_script_shot, sizeof g_script_shot, "sq%03d_%02x.bmp", s_seq_n++, g_ram[0x100]);
    return;
  }
  if (s_warp_done && s_warp_player) return;  // "P": just jump into the level, no scripted input or screenshots
  if (s_warp_done) {  // after the jump: hold right and take screenshots at fixed points of the level
    if (g_ram[0x100] == 0x14) {
      int f = ++s_warp_lvl_frames;
      if (s_warp_exit && f == 60) { g_ram[0x95] = 1; printf("T: forcing sublevel exit, xpos=%04x\n", *(uint16*)(g_ram+0x94)); IncrementSublevelsEnteredAndPrepareToLoadSublevel(); }
      if (f <= 8) { printf("G: f=%d gm=%02x 1a=%04x 1e=%04x 1462=%04x 1466=%04x\n", f, g_ram[0x100], *(uint16*)(g_ram+0x1A), *(uint16*)(g_ram+0x1E), *(uint16*)(g_ram+0x1462), *(uint16*)(g_ram+0x1466)); fflush(stdout); }
      if (f <= 8 && s_glitch_n < 60) snprintf(g_script_shot, sizeof g_script_shot, "gl%02d_%02x.bmp", s_glitch_n++, g_ram[0x100]);
      s_warp_input = (f > 60 && f < (s_warp_cheat ? 9000 : 900)) ? (s_warp_dir | (s_warp_cheat ? 0x400 : 0)) : 0;
      if (s_warp_cheat) {  // test aid: keep Mario alive (pits, enemies) while auto-running right
        g_ram[0x1490] = 0xFF;  // star power timer
        if (g_ram[0x71] == 9) g_ram[0x71] = 0;
        if (*(uint16*)(g_ram+0x96) > 0x180) { *(uint16*)(g_ram+0x96) = 0x80; g_ram[0x7D] = 0xA0; }
        if (f % 400 == 0) snprintf(g_script_shot, sizeof g_script_shot, "lv%d.bmp", f);
      }
      if (f % 20 == 0) { printf("D: f=%d px=%04x cam=%04x onscr=%04x state=%d flags=%02x win=%02x %02x %02x %02x %02x hdma=%02x\n", f, *(uint16*)(g_ram+0x94), *(uint16*)(g_ram+0x1A), *(uint16*)(g_ram+0x7E), g_ram[0x71], g_ram[0x77], g_ram[0x40], g_ram[0x41], g_ram[0x42], g_ram[0x43], g_ram[0x44], g_ram[0xD9F]); fflush(stdout); }
      if (f == 100) { for (int i = 0; i < 6; i++) { const uint8 *o = g_ram + 0x300 + i * 4; printf("O: %d x=%02x y=%02x t=%02x fl=%02x hi=%02x\n", i, o[0], o[1], o[2], o[3], g_ram[0x460 + i]); } fflush(stdout); }
      if (f == 2) {  // dump the level's map16 low bytes (screens 0..7, '.' = empty sky tile 0x25) for diagnostics
        FILE *df = fopen("map16_dump.txt", "w");
        if (df) {
          for (int scr = 0; scr < 8; scr++) {
            fprintf(df, "screen %d\n", scr);
            for (int y = 0; y < 27; y++) {
              for (int x = 0; x < 16; x++) {
                uint8 t = g_ram[0xC800 + scr * 0x1B0 + y * 16 + x];
                if (t == 0x25) fputs(" .", df); else fprintf(df, "%02x", t);
              }
              fputc(10, df);
            }
          }
          fclose(df);
        }
      }
      if (f == 40 || f == 200 || f == 400 || f == 600 || f == 800)
        snprintf(g_script_shot, sizeof g_script_shot, "lv%d.bmp", f);
    } else { s_warp_input = 0; if (g_ram[0x100] >= 0x10 && g_ram[0x100] <= 0x13 && s_glitch_n < 60) { printf("G: gm=%02x 1a=%04x 1e=%04x 1462=%04x 1466=%04x\n", g_ram[0x100], *(uint16*)(g_ram+0x1A), *(uint16*)(g_ram+0x1E), *(uint16*)(g_ram+0x1462), *(uint16*)(g_ram+0x1466)); fflush(stdout);  snprintf(g_script_shot, sizeof g_script_shot, "gl%02d_%02x.bmp", s_glitch_n++, g_ram[0x100]); } }
    return;
  }
  if (s_warp_pending < 0 || g_ram[0x100] != 0x0E) return;
  if (++s_warp_wait > 200) {
    g_ws_debug_level = s_warp_pending; s_warp_pending = -2; s_warp_done = 1;
    g_ram[0x100] = 0x0F;
    printf("T: warp to level %X\n", g_ws_debug_level); fflush(stdout);
  }
}

#else
static uint32 s_warp_input;
static void WarpPreFrame(void) {}


#endif
static void LuigiPreFrame(void) {
  if (!s_luigi_sheet) return;
  const int gm = g_ram[0x100];
  if (s_luigi_force && gm >= 0x0F && gm <= 0x14) g_ram[0x0DB3] = 1;  // only while a level is entered/played
  if (gm < 0x0C || gm > 0x14) return;  // the sheet region is only the player's on the overworld and while a level is loaded (the overworld portrait is drawn from it)
  if (g_ram[0x0DB3] == 1 || g_luigi_solo) {
    if (!s_luigi_tainted) { memcpy(s_mario_backup, &g_ram[kLuigiSheetBase], kLuigiSheetSize); s_luigi_tainted = 1; }
    memcpy(&g_ram[kLuigiSheetBase], s_luigi_sheet, kLuigiSheetSize);
  } else if (s_luigi_tainted) {
    memcpy(&g_ram[kLuigiSheetBase], s_mario_backup, kLuigiSheetSize);
    s_luigi_tainted = 0;
  }
}

#ifdef WS_TEST_AIDS
// Test aid: "input_script.txt" next to the game. One command per line:
//   wait N               do nothing for N frames
//   press NAME N         hold the button for N frames (a b x y l r start select up down left right)
// Lets an emulator run reach a given level without a human.
typedef struct ScriptStep { uint32 frames, mask; int cmd; } ScriptStep;
static ScriptStep g_script[512];
static char g_script_names[512][32];
static int g_script_len = -1, g_script_pos;
static uint32 g_script_left;

static uint32 ScriptedInput(void) {
  if (g_script_len < 0) {
    g_script_len = 0;
    FILE *f = fopen("input_script.txt", "r");
    if (f) {
      char line[128], name[32], name2[32], dir[8];
      unsigned n;
      while (fgets(line, sizeof line, f) && g_script_len < 512) {
        if (sscanf(line, "wait %u", &n) == 1) {
          g_script[g_script_len++] = (ScriptStep){ n, 0, 0 };
        } else if (sscanf(line, "shot %31s", name) == 1) {
          int idx = g_script_len++;
          g_script[idx] = (ScriptStep){ 1, idx ? g_script[idx - 1].mask : 0, 1000 + idx };  // keeps the previous step's buttons held
          snprintf(g_script_names[idx], 32, "%s", name);
        } else if (sscanf(line, "turbo %u", &n) == 1) {
          g_script[g_script_len++] = (ScriptStep){ 1, 0, 2000 + (int)n };
        } else if (sscanf(line, "pad %7s %31s", dir, name2) == 2) {  // host gamepad-mapping test aid
          int b = -1;
          if (!strcmp(name2, "L3")) b = kGamepadBtn_L3;
          else if (!strcmp(name2, "R3")) b = kGamepadBtn_R3;
          else if (!strcmp(name2, "L2")) b = kGamepadBtn_L2;
          else if (!strcmp(name2, "R2")) b = kGamepadBtn_R2;
          else if (!strcmp(name2, "L1")) b = kGamepadBtn_L1;
          else if (!strcmp(name2, "R1")) b = kGamepadBtn_R1;
          else if (!strcmp(name2, "Touchpad")) b = kGamepadBtn_Touchpad;
          else if (!strcmp(name2, "Start")) b = kGamepadBtn_Start;
          else if (!strcmp(name2, "A")) b = kGamepadBtn_A;
          else if (!strcmp(name2, "B")) b = kGamepadBtn_B;
          else if (!strcmp(name2, "X")) b = kGamepadBtn_X;
          else if (!strcmp(name2, "Y")) b = kGamepadBtn_Y;
          else if (!strcmp(name2, "DpadUp")) b = kGamepadBtn_DpadUp;
          else if (!strcmp(name2, "DpadDown")) b = kGamepadBtn_DpadDown;
          else if (!strcmp(name2, "DpadLeft")) b = kGamepadBtn_DpadLeft;
          else if (!strcmp(name2, "DpadRight")) b = kGamepadBtn_DpadRight;
          else if (!strcmp(name2, "Back")) b = kGamepadBtn_Back;
          if (b >= 0) {
            const int pressed = strcmp(dir, "down") == 0;
            g_script[g_script_len++] = (ScriptStep){ 1, 0, 4000 + b * 2 + pressed };
          }
        } else if (sscanf(line, "save %u", &n) == 1) {
          g_script[g_script_len++] = (ScriptStep){ 1, 0, 1 + (int)n };  // cmd = 1+slot: save
        } else if (sscanf(line, "load %u", &n) == 1) {
          g_script[g_script_len++] = (ScriptStep){ 1, 0, 100 + (int)n };  // cmd = 100+slot: load
        } else if (sscanf(line, "press %31s %u", name, &n) == 2) {
          static const struct { const char *n; uint32 m; } kBtn[] = {
            {"a", 0x100}, {"b", 0x1}, {"x", 0x200}, {"y", 0x2}, {"l", 0x400}, {"r", 0x800},
            {"start", 0x8}, {"select", 0x4}, {"right", 0x80}, {"left", 0x40}, {"down", 0x20}, {"up", 0x10} };
          uint32 m = 0;
          for (char *tok = strtok(name, "+"); tok; tok = strtok(NULL, "+"))  // "press l+r+a 4": several buttons at once
            for (size_t i = 0; i < sizeof(kBtn) / sizeof(kBtn[0]); i++)
              if (strcmp(kBtn[i].n, tok) == 0) m |= kBtn[i].m;
          g_script[g_script_len++] = (ScriptStep){ n, m, 0 };
        }
      }
      fclose(f);
      printf("input script: %d steps\n", g_script_len);
    }
    if (g_script_len) g_script_left = g_script[0].frames;
  }
  if (g_script_pos >= g_script_len)
    return 0;
  uint32 m = g_script[g_script_pos].mask;
  if (g_script[g_script_pos].cmd) {
    int c = g_script[g_script_pos].cmd;
    g_script[g_script_pos].cmd = 0;
    if (c >= 4000) {
      const int b = (c - 4000) / 2;
      HandleGamepadInput(&g_gamepad[0], b, ((c - 4000) & 1) != 0);
    } else if (c >= 2000) g_turbo = (c - 2000) != 0;
    else if (c >= 1000) snprintf(g_script_shot, sizeof g_script_shot, "%s.bmp", g_script_names[c - 1000]);
    else if (c >= 100) HandleCommand(kKeys_Load + (c - 100), true);
    else HandleCommand(kKeys_Save + (c - 1), true);
  }
  if (g_script_left == 0 || --g_script_left == 0) {
    if (++g_script_pos < g_script_len)
      g_script_left = g_script[g_script_pos].frames;
  }
  return m;
}

#else
static int g_script_len;
static uint32 ScriptedInput(void) { return 0; }


#endif
extern Snes *g_snes;

void NORETURN Die(const char *error) {
#ifndef __PROSPERO__
  SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, kWindowTitle, error, NULL);
#endif
  fprintf(stderr, "Error: %s\n", error);
  exit(1);
}

void Warning(const char *error) {
#ifndef __PROSPERO__
  SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, kWindowTitle, error, NULL);
#endif
  fprintf(stderr, "Warning: %s\n", error);
}

static GamepadInfo *GetGamepadInfo(SDL_JoystickID id) {
  return (g_gamepad[0].joystick_id == id) ? &g_gamepad[0] :
    (g_gamepad[1].joystick_id == id) ? &g_gamepad[1] : NULL;
}

void ChangeWindowScale(int scale_step) {
  if ((SDL_GetWindowFlags(g_window) & (SDL_WINDOW_FULLSCREEN_DESKTOP | SDL_WINDOW_FULLSCREEN | SDL_WINDOW_MINIMIZED | SDL_WINDOW_MAXIMIZED)) != 0)
    return;
  int screen = SDL_GetWindowDisplayIndex(g_window);
  if (screen < 0) screen = 0;
  int max_scale = kMaxWindowScale;
  SDL_Rect bounds;
  int bt = -1, bl, bb, br;
  // note this takes into effect Windows display scaling, i.e., resolution is divided by scale factor
  if (SDL_GetDisplayUsableBounds(screen, &bounds) == 0) {
    // this call may take a while before it is reported by Windows (or not at all in my testing)
    if (SDL_GetWindowBordersSize(g_window, &bt, &bl, &bb, &br) != 0) {
      // guess based on Windows 10/11 defaults
      bl = br = bb = 1;
      bt = 31;
    }
    // Allow a scale level slightly above the max that fits on screen
    int mw = (bounds.w - bl - br + g_snes_width / 4) / g_snes_width;
    int mh = (bounds.h - bt - bb + g_snes_height / 4) / g_snes_height;
    max_scale = IntMin(mw, mh);
  }
  int new_scale = IntMax(IntMin(g_current_window_scale + scale_step, max_scale), 1);
  g_current_window_scale = new_scale;
  int w = new_scale * g_snes_width;
  int h = new_scale * g_snes_height;

  //SDL_RenderSetLogicalSize(g_renderer, w, h);
  SDL_SetWindowSize(g_window, w, h);
  if (bt >= 0) {
    // Center the window on top of the mouse
    int mx, my;
    SDL_GetGlobalMouseState(&mx, &my);
    int wx = IntMax(IntMin(mx - w / 2, bounds.x + bounds.w - bl - br - w), bounds.x + bl);
    int wy = IntMax(IntMin(my - h / 2, bounds.y + bounds.h - bt - bb - h), bounds.y + bt);
    SDL_SetWindowPosition(g_window, wx, wy);
  } else {
    SDL_SetWindowPosition(g_window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
  }
}

#define RESIZE_BORDER 20
static SDL_HitTestResult HitTestCallback(SDL_Window *win, const SDL_Point *pt, void *data) {
  uint32 flags = SDL_GetWindowFlags(win);
  if ((flags & SDL_WINDOW_FULLSCREEN_DESKTOP) != 0 || (flags & SDL_WINDOW_FULLSCREEN) != 0)
    return SDL_HITTEST_NORMAL;

  if ((SDL_GetModState() & KMOD_CTRL) != 0)
    return SDL_HITTEST_DRAGGABLE;

  int w, h;
  SDL_GetWindowSize(win, &w, &h);

  if (pt->y < RESIZE_BORDER) {
    return (pt->x < RESIZE_BORDER) ? SDL_HITTEST_RESIZE_TOPLEFT :
      (pt->x >= w - RESIZE_BORDER) ? SDL_HITTEST_RESIZE_TOPRIGHT : SDL_HITTEST_RESIZE_TOP;
  } else if (pt->y >= h - RESIZE_BORDER) {
    return (pt->x < RESIZE_BORDER) ? SDL_HITTEST_RESIZE_BOTTOMLEFT :
      (pt->x >= w - RESIZE_BORDER) ? SDL_HITTEST_RESIZE_BOTTOMRIGHT : SDL_HITTEST_RESIZE_BOTTOM;
  } else {
    if (pt->x < RESIZE_BORDER) {
      return SDL_HITTEST_RESIZE_LEFT;
    } else if (pt->x >= w - RESIZE_BORDER) {
      return SDL_HITTEST_RESIZE_RIGHT;
    }
  }
  return SDL_HITTEST_NORMAL;
}

void RtlDrawPpuFrame(uint8 *pixel_buffer, size_t pitch, uint32 render_flags) {
  g_rtl_game_info->draw_ppu_frame();
  
  uint8 *ppu_pixels = g_other_image ? g_my_pixels : g_pixels;
  for (size_t y = 0, y_end = g_snes_height; y < y_end; y++) {
    uint32 *dst = (uint32 *)((uint8 *)pixel_buffer + y * pitch);
    const uint32 *src = (const uint32 *)(ppu_pixels + y * g_snes_width * 4);
    // The PPU leaves alpha at 0; a compositor that honours it (Switch layers) would show black.
    for (int x = 0; x < g_snes_width; x++)
      dst[x] = src[x] | 0xFF000000u;
  }
}

static void DrawPpuFrameWithPerf(void) {
  int render_scale = PpuGetCurrentRenderScale(g_ppu, g_ppu_render_flags);
  uint8 *pixel_buffer = 0;
  int pitch = 0;

  g_renderer_funcs.BeginDraw(g_snes_width * render_scale,
                             g_snes_height * render_scale,
                             &pixel_buffer, &pitch);
  if (g_display_perf || g_config.display_perf_title) {
    static float history[64], average;
    static int history_pos;
    uint64 before = SDL_GetPerformanceCounter();
    RtlDrawPpuFrame(pixel_buffer, pitch, g_ppu_render_flags);
    uint64 after = SDL_GetPerformanceCounter();
    float v = (double)SDL_GetPerformanceFrequency() / (after - before);
    average += v - history[history_pos];
    history[history_pos] = v;
    history_pos = (history_pos + 1) & 63;
    g_curr_fps = average * (1.0f / 64);
  } else {
    RtlDrawPpuFrame(pixel_buffer, pitch, g_ppu_render_flags);
  }
  if (g_display_perf)
    RenderNumber(pixel_buffer + pitch * render_scale, pitch, g_curr_fps, render_scale == 4);

  if (g_got_mismatch_count)
    RenderNumber(pixel_buffer + pitch * render_scale, pitch, g_got_mismatch_count, render_scale == 4);

#ifndef __PROSPERO__
  DrawStateToast(pixel_buffer, pitch, g_snes_width * render_scale,
                 g_snes_height * render_scale, render_scale);
  if (g_menu_open)
    DrawSettingsMenu(pixel_buffer, pitch, g_snes_width * render_scale,
                     g_snes_height * render_scale, render_scale);
#endif
  g_renderer_funcs.EndDraw();
}

static SDL_mutex *g_audio_mutex;
static uint8 *g_audiobuffer, *g_audiobuffer_cur, *g_audiobuffer_end;
static int g_frames_per_block;
static uint8 g_audio_channels;
static SDL_AudioDeviceID g_audio_device;

void RtlApuLock(void) {
  SDL_LockMutex(g_audio_mutex);
}

void RtlApuUnlock(void) {
  SDL_UnlockMutex(g_audio_mutex);
}

static void SDLCALL AudioCallback(void *userdata, Uint8 *stream, int len) {
  if (SDL_LockMutex(g_audio_mutex)) Die("Mutex lock failed!");
  while (len != 0) {
    if (g_audiobuffer_end - g_audiobuffer_cur == 0) {
      RtlRenderAudio((int16 *)g_audiobuffer, g_frames_per_block, g_audio_channels);
      g_audiobuffer_cur = g_audiobuffer;
      g_audiobuffer_end = g_audiobuffer + g_frames_per_block * g_audio_channels * sizeof(int16);
    }
    int n = IntMin(len, g_audiobuffer_end - g_audiobuffer_cur);
    if (g_sdl_audio_mixer_volume == SDL_MIX_MAXVOLUME) {
      memcpy(stream, g_audiobuffer_cur, n);
    } else {
      SDL_memset(stream, 0, n);
      SDL_MixAudioFormat(stream, g_audiobuffer_cur, AUDIO_S16, n, g_sdl_audio_mixer_volume);
    }
    g_audiobuffer_cur += n;
    stream += n;
    len -= n;
  }
  SDL_UnlockMutex(g_audio_mutex);
}


// State for sdl renderer
static SDL_Renderer *g_renderer;
static SDL_Texture *g_texture;
static SDL_Rect g_sdl_renderer_rect;

static bool SdlRenderer_Init(SDL_Window *window) {
  if (g_config.shader)
    fprintf(stderr, "Warning: Shaders are supported only with the OpenGL backend\n");

  SDL_Renderer *renderer = SDL_CreateRenderer(g_window, -1,
                                              g_config.output_method == kOutputMethod_SDLSoftware ? SDL_RENDERER_SOFTWARE :
                                              SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
  if (renderer == NULL) {
    printf("Failed to create renderer: %s\n", SDL_GetError());
    return false;
  }
  SDL_RendererInfo renderer_info;
  SDL_GetRendererInfo(renderer, &renderer_info);
  if (kDebugFlag) {
    printf("Supported texture formats:");
    for (Uint32 i = 0; i < renderer_info.num_texture_formats; i++)
      printf(" %s", SDL_GetPixelFormatName(renderer_info.texture_formats[i]));
    printf("\n");
  }
  g_renderer = renderer;
  if (!g_config.ignore_aspect_ratio)
    SDL_RenderSetLogicalSize(renderer, g_snes_width, g_snes_height);
  if (g_config.linear_filtering)
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "best");

  int tex_mult = 1;
  g_texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING,
                                g_snes_width * tex_mult, g_snes_height * tex_mult);
  if (g_texture == NULL) {
    printf("Failed to create texture: %s\n", SDL_GetError());
    return false;
  }
  return true;
}

static void SdlRenderer_Destroy(void) {
  SDL_DestroyTexture(g_texture);
  SDL_DestroyRenderer(g_renderer);
}

static void SdlRenderer_BeginDraw(int width, int height, uint8 **pixels, int *pitch) {
  g_sdl_renderer_rect.w = width;
  g_sdl_renderer_rect.h = height;
  if (SDL_LockTexture(g_texture, &g_sdl_renderer_rect, (void **)pixels, pitch) != 0) {
    printf("Failed to lock texture: %s\n", SDL_GetError());
    return;
  }
}

static void SdlRenderer_EndDraw(void) {
  //  uint64 before = SDL_GetPerformanceCounter();
  SDL_UnlockTexture(g_texture);
  //  uint64 after = SDL_GetPerformanceCounter();
  //  float v = (double)(after - before) / SDL_GetPerformanceFrequency();
  //  printf("%f ms\n", v * 1000);
  SDL_RenderClear(g_renderer);
  SDL_RenderCopy(g_renderer, g_texture, &g_sdl_renderer_rect, NULL);
  SDL_RenderPresent(g_renderer); // vsyncs to 60 FPS?
}

static const struct RendererFuncs kSdlRendererFuncs = {
  &SdlRenderer_Init,
  &SdlRenderer_Destroy,
  &SdlRenderer_BeginDraw,
  &SdlRenderer_EndDraw,
};

#ifdef __PROSPERO__
static SmwVk g_ps5_vk;
static uint8_t g_ps5_frame[(256 + 192) * 4 * 240];
static int g_ps5_frame_w, g_ps5_frame_h;
static uint32_t g_ps5_log_frames, g_ps5_log_ms;
static int g_ps5_last_w;
extern int __real_fflush(FILE *);

static bool Ps5Renderer_Init(SDL_Window *window) {
  (void)window;
  if (smw_vk_present_init(&g_ps5_vk, 60, 3840, 2160) != 0) {
    fprintf(stderr, "[SMW] Vulkan presenter init failed\n");
    return false;
  }
  if (g_ps5_vk.refresh_mhz > 61000 || g_ps5_vk.has_high_refresh)
    fprintf(stderr, "[SMW] display offers >60 Hz modes (selected %u.%03u Hz); the game loop is paced to 60 fps\n",
            g_ps5_vk.refresh_mhz / 1000, g_ps5_vk.refresh_mhz % 1000);
  return true;
}

static void Ps5Renderer_Destroy(void) {
  smw_vk_present_destroy(&g_ps5_vk);
}

static void Ps5Renderer_BeginDraw(int width, int height, uint8 **pixels, int *pitch) {
  if (width > (256 + 192)) width = 256 + 192;
  if (height > 240) height = 240;
  g_ps5_frame_w = width;
  g_ps5_frame_h = height;
  if (width != g_ps5_last_w) {
    fprintf(stderr, "[SMW] frame size %dx%d\n", width, height);
    g_ps5_last_w = width;
  }
  *pixels = g_ps5_frame;
  *pitch = width * 4;
}

static void Ps5ApplyCrtFilter(uint8_t *pixels, int width, int height) {
  if (g_config.crt_filter == 0)
    return;
  if (g_config.crt_filter >= 2) {
    // Soften the 398x224 image a little, as a composite/CRT look, before the
    // nearest-neighbour upscale.  One small row buffer: no full-frame copy.
    uint32_t row[448];
    for (int y = 0; y < height; y++) {
      uint32_t *src = &((uint32_t *)pixels)[y * width];
      if (width > (int)(sizeof(row) / sizeof(row[0])))
        return;
      memcpy(row, src, (size_t)width * sizeof(uint32_t));
      for (int x = 1; x + 1 < width; x++) {
        const uint32_t l = row[x - 1], c = row[x], r = row[x + 1];
        const uint32_t a = c & 0xff000000u;
        const uint32_t b = ((c & 0xffu) * 2 + (l & 0xffu) + (r & 0xffu)) >> 2;
        const uint32_t g = ((c >> 8 & 0xffu) * 2 + (l >> 8 & 0xffu) + (r >> 8 & 0xffu)) >> 2;
        const uint32_t red = ((c >> 16 & 0xffu) * 2 + (l >> 16 & 0xffu) + (r >> 16 & 0xffu)) >> 2;
        src[x] = a | b | (g << 8) | (red << 16);
      }
    }
  }
  int strength = g_config.scanline_strength;
  if (strength > 100)
    strength = 100;
  if (strength <= 0)
    return;
  uint8_t dim[256];
  for (int i = 0; i < 256; i++)
    dim[i] = (uint8_t)(i * (100 - strength) / 100);
  for (int y = 1; y < height; y += 2) {
    uint32_t *row = &((uint32_t *)pixels)[y * width];
    for (int x = 0; x < width; x++) {
      const uint32_t p = row[x];
      row[x] = (p & 0xff000000u) | dim[p & 0xffu] | (dim[p >> 8 & 0xffu] << 8) |
               (dim[p >> 16 & 0xffu] << 16);
    }
  }
}

static void Ps5Renderer_EndDraw(void) {
  Ps5ApplyCrtFilter(g_ps5_frame, g_ps5_frame_w, g_ps5_frame_h);
  DrawStateToast(g_ps5_frame, (size_t)g_ps5_frame_w * 4,
                 g_ps5_frame_w, g_ps5_frame_h, 1);
  if (g_menu_open)
    DrawSettingsMenu(g_ps5_frame, (size_t)g_ps5_frame_w * 4,
                     g_ps5_frame_w, g_ps5_frame_h, 1);
  /* Wide-snes (398x224) fills the 16:9 screen; the authentic 4:3 mode is
     letterboxed as before. */
  int aspect = g_config.extended_aspect_ratio > 0 ? 0 : 1;
  int r = smw_vk_present_frame(&g_ps5_vk, g_ps5_frame, g_ps5_frame_w, g_ps5_frame_h,
                               g_ps5_frame_w * 4, aspect);
  static int s_launch_picture_hidden;
  if (!s_launch_picture_hidden && r == 0) {
    /* pic1.dds is the shell's launch/loading picture.  It stays above the title
     * until the title hides it; without this call the art covers the game. */
    extern int sceSystemServiceHideSplashScreen(void);
    int sr = sceSystemServiceHideSplashScreen();
    s_launch_picture_hidden = 1;
    fprintf(stderr, "[SMW] launch picture hidden (0x%x)\n", (unsigned)sr);
  }
  if (r != 0 && r != -2)
    fprintf(stderr, "[SMW] Vulkan present failed: %d (last %u)\n", r, g_ps5_vk.last_result);
  g_ps5_log_frames++;
  uint32_t now = SDL_GetTicks();
  if (g_ps5_log_ms == 0) g_ps5_log_ms = now;
  if (now - g_ps5_log_ms >= 5000) {
    fprintf(stderr, "[SMW] presented %u frames in %u ms (%.2f fps) at %dx%d\n",
            g_ps5_log_frames, (unsigned)(now - g_ps5_log_ms),
            g_ps5_log_frames * 1000.0 / (double)(now - g_ps5_log_ms),
            g_ps5_frame_w, g_ps5_frame_h);
    __real_fflush(stderr);
    g_ps5_log_frames = 0;
    g_ps5_log_ms = now;
  }
}

static const struct RendererFuncs kPs5RendererFuncs = {
  &Ps5Renderer_Init,
  &Ps5Renderer_Destroy,
  &Ps5Renderer_BeginDraw,
  &Ps5Renderer_EndDraw,
};
#endif


void MkDir(const char *s) {
#if defined(_WIN32)
  _mkdir(s);
#else
  mkdir(s, 0755);
#endif
}

#ifdef __PROSPERO__
/* Hold L1+R1 while the title starts to flip the aspect ratio for this run
 * (16:9 <-> 4:3).  The saved value in smw.ini is not changed. */
static int Ps5BootAspectFlipHeld(void) {
  int held = 0;
  for (int attempt = 0; attempt < 12 && !held; attempt++) {
    SDL_GameControllerUpdate();
    int n = SDL_NumJoysticks();
    for (int i = 0; i < n && !held; i++) {
      if (!SDL_IsGameController(i)) continue;
      SDL_GameController *c = SDL_GameControllerOpen(i);
      if (!c) continue;
      const char *name = SDL_GameControllerName(c);
      if (name && strstr(name, "Remote Control")) { SDL_GameControllerClose(c); continue; }
      if (SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_LEFTSHOULDER) &&
          SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER))
        held = 1;
      SDL_GameControllerClose(c);
    }
    if (!held) SDL_Delay(16);
  }
  return held;
}

static void Ps5Rumble(Uint16 low, Uint16 high, Uint32 ms) {
  if (g_gamepad[0].joystick_id < 0) return;
  SDL_GameController *c = SDL_GameControllerFromInstanceID(g_gamepad[0].joystick_id);
  if (c) SDL_GameControllerRumble(c, low, high, ms);
}

/* A small, original-feel rumble layer: a short low pulse on landing, a stronger
 * one when Mario is hurt.  Driven by the game's own player flags, so it only
 * fires during a level.  Rumble is a PS5 build addition; the game's logic and
 * timing are untouched. */
static void Ps5UpdateRumble(void) {
  static uint8 prev_ground, prev_air, prev_hurt;
  static int have_prev;
  if (!g_config.rumble) {
    have_prev = 0;
    return;
  }
  uint8 gm = g_ram[0x100];
  if (gm < 0x10 || gm > 0x14) { have_prev = 0; return; }
  uint8 ground = g_ram[0x13EF];  /* player_on_ground_flag */
  uint8 air = g_ram[0x72];       /* player_in_air_flag */
  uint8 hurt = g_ram[0x1497];    /* timer_player_hurt */
  if (!have_prev) {
    prev_ground = ground; prev_air = air; prev_hurt = hurt; have_prev = 1;
    return;
  }
  if (!prev_ground && ground && prev_air)
    Ps5Rumble(0x3000, 0x1800, 80);
  if (!prev_hurt && hurt)
    Ps5Rumble(0x7000, 0x5000, 220);
  prev_ground = ground; prev_air = air; prev_hurt = hurt;
}
#endif

#undef main
int main(int argc, char** argv) {
#ifdef __SWITCH__
  SwitchImpl_Init();
  { FILE *lf = freopen("smw_log.txt", "w", stdout); if (lf) { setvbuf(stdout, NULL, _IOLBF, 0); dup2(fileno(stdout), 2); } }
#endif
#ifdef __PROSPERO__
  {
    static char *ps5_argv[1] = { NULL };
    argc = 0;
    argv = ps5_argv;
  }
#else
  argc--, argv++;
  if (argc < 0) {  // launched without even a program name (Switch homebrew / emulators)
    static char *no_args[1] = { NULL };
    argc = 0, argv = no_args;
  }
#endif
  const char *config_file = NULL;
  if (argc >= 2 && strcmp(argv[0], "--config") == 0) {
    config_file = argv[1];
    argc -= 2, argv += 2;
  } else {
    SwitchDirectory();
  }
  if (argc >= 1 && strcmp(argv[0], "--debug") == 0) {
    g_debug_flag = true;
    argc -= 1, argv += 1;
  }
#ifdef __PROSPERO__
  config_file = "/app0/smw.ini";
#endif
  ParseConfigFile(config_file);
  printf("T: config parsed\n");

#ifdef __PROSPERO__
  ps5_rom_extract_set_allow_hacks(g_config.allow_rom_hacks);
  ps5_rom_extract_ensure_assets();
#endif
  LoadAssets();
  LuigiLoad();
  printf("T: assets loaded\n");

  g_gamepad[0].joystick_id = g_gamepad[1].joystick_id = -1;

  if (g_config.fullscreen == 1)
    g_win_flags ^= SDL_WINDOW_FULLSCREEN_DESKTOP;
  else if (g_config.fullscreen == 2)
    g_win_flags ^= SDL_WINDOW_FULLSCREEN;

  // Window scale (1=100%, 2=200%, 3=300%, etc.)
  g_current_window_scale = (g_config.window_scale == 0) ? 2 : IntMin(g_config.window_scale, kMaxWindowScale);

  // audio_freq: Use common sampling rates (see user config file. values higher than 48000 are not supported.)
  if (g_config.audio_freq < 11025 || g_config.audio_freq > 48000)
    g_config.audio_freq = kDefaultFreq;

  // Currently, the SPC/DSP implementation only supports up to stereo.
  if (g_config.audio_channels < 1 || g_config.audio_channels > 2)
    g_config.audio_channels = kDefaultChannels;

  // audio_samples: power of 2
  if (g_config.audio_samples <= 0 || ((g_config.audio_samples & (g_config.audio_samples - 1)) != 0))
    g_config.audio_samples = kDefaultSamples;

  printf("T: pre SDL_Init\n");
  SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
#ifdef __PROSPERO__
  SDL_SetHint(SDL_HINT_VIDEODRIVER, "dummy");
#endif

  // set up SDL
  if(SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER) != 0) {
    printf("Failed to init SDL: %s\n", SDL_GetError());
    return 1;
  }

  printf("T: SDL_Init ok\n");
#ifdef __PROSPERO__
  if (Ps5BootAspectFlipHeld())
    g_config.extended_aspect_ratio = g_config.extended_aspect_ratio ? 0 : 71;
  fprintf(stderr, "[SMW] boot aspect: %s (Extra=%u)\n",
          g_config.extended_aspect_ratio ? "16:9" : "4:3",
          (unsigned)g_config.extended_aspect_ratio);
#endif
  g_ws_extra = g_config.extended_aspect_ratio;
  WsPatchTables();
  WsPatchOverworldData();
  WsWatchdogStart();
  g_snes_width = (g_config.extended_aspect_ratio * 2 + 256);
  g_snes_height = 224;// (g_config.extend_y ? 240 : 224);
  g_ppu_render_flags = g_config.new_renderer * kPpuRenderFlags_NewRenderer |
    //    g_config.enhanced_mode7 * kPpuRenderFlags_4x4Mode7 |
    g_config.extend_y * kPpuRenderFlags_Height240 |
    g_config.no_sprite_limits * kPpuRenderFlags_NoSpriteLimits;
  g_ppu_no_sprite_limit = g_config.no_sprite_limits;
  bool custom_size = g_config.window_width != 0 && g_config.window_height != 0;
  int window_width = custom_size ? g_config.window_width : g_current_window_scale * g_snes_width;
  int window_height = custom_size ? g_config.window_height : g_current_window_scale * g_snes_height;

#ifdef __PROSPERO__
  g_win_flags &= ~SDL_WINDOW_OPENGL;
  g_renderer_funcs = kPs5RendererFuncs;
#else
  if (g_config.output_method == kOutputMethod_OpenGL) {
    g_win_flags |= SDL_WINDOW_OPENGL;
    OpenGLRenderer_Create(&g_renderer_funcs);
  } else {
    g_renderer_funcs = kSdlRendererFuncs;
  }
#endif

  printf("T: pre rom read\n");
  printf("T: argc=%d argv0=%s\n", argc, argv[0] ? argv[0] : "(null)"); fflush(stdout);
  if (argv[0]) {
    size_t size;
    kRom = ReadWholeFile(argv[0], &size);
    kRom_SIZE = (uint32)size;
    if (!kRom)
      goto error_reading;
  }

  Snes *snes = SnesInit(kRom, kRom_SIZE);
  printf("T: SnesInit done\n");
  if (snes == NULL) {
error_reading:;
#ifdef __SWITCH__
    ThrowMissingROM();
#else
    char buf[256];
    snprintf(buf, sizeof(buf), "unable to load rom");
    Die(buf);
#endif
    return 1;
  }

  SDL_Window *window = SDL_CreateWindow(kWindowTitle, SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, window_width, window_height, g_win_flags);
  if(window == NULL) {
    printf("Failed to create window: %s\n", SDL_GetError());
    return 1;
  }
  g_window = window;
  printf("T: window created\n");
  SDL_SetWindowHitTest(window, HitTestCallback, NULL);

  if (!g_renderer_funcs.Initialize(window))
    return 1;
  printf("T: renderer init ok\n");

  g_audio_mutex = SDL_CreateMutex();
  if (!g_audio_mutex) Die("No mutex");

  if (g_rtl_game_info->game_id == kGameID_SMB1 ||
      g_rtl_game_info->game_id == kGameID_SMBLL)
    g_spc_player = SmasSpcPlayer_Create();
  else if (g_rtl_game_info->game_id == kGameID_SMW)
    g_spc_player = SmwSpcPlayer_Create();

  g_spc_player->initialize(g_spc_player);
  printf("T: spc init ok\n");

  bool enable_audio = true;
  if (enable_audio) {
    SDL_AudioSpec want = { 0 }, have;
    want.freq = g_config.audio_freq;
    want.format = AUDIO_S16;
    want.channels = 2;
    want.samples = g_config.audio_samples;
    want.callback = &AudioCallback;
    g_audio_device = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
    if (g_audio_device == 0) {
      printf("Failed to open audio device: %s\n", SDL_GetError());
      return 1;
    }
    g_audio_channels = 2;
    g_frames_per_block = (534 * have.freq) / 32000;
    g_audiobuffer = (uint8 *)calloc(g_frames_per_block * have.channels * sizeof(int16), 1);
  }

  PpuBeginDrawing(g_snes->ppu, g_pixels, g_snes_width * 4, 0);
  PpuBeginDrawing(g_my_ppu, g_my_pixels, g_snes_width * 4, 0);
  PpuSetExtraSideSpace(g_snes->ppu, g_config.extended_aspect_ratio);
  PpuSetExtraSideSpace(g_my_ppu, g_config.extended_aspect_ratio);

#ifdef __PROSPERO__
  MkDir("/app0");
  MkDir("/app0/saves");
  if (g_config.save_playthrough)
    MkDir("/app0/saves/playthrough");
#else
  if (g_config.save_playthrough)
    MkDir("playthrough");
  MkDir("saves");
#endif
    
  RtlReadSram();
  printf("T: sram read\n");

  for (int i = 0; i < SDL_NumJoysticks(); i++)
    OpenOneGamepad(i);

  if (g_config.autosave)
    HandleCommand(kKeys_Load + 0, true);

#ifdef __PROSPERO__
  /* Auto-updates use .zip.ed25519 (the 1.2.0 updater's .zip.sig is never
   * published, so old installs fail safely). The updater leaves its curl
   * handles open to avoid the PS5 curl_easy_cleanup hang. */
  if (!g_config.disable_update_check)
    ps5_update_start();
#endif

  bool running = true;
#ifdef __PROSPERO__
  // The SNES cadence is 60 Hz.  A console that exposes 120 Hz modes can select
  // a 59.94 Hz display mode and still present at ~120 Hz; relying on the
  // selected mode alone let the game run at double speed.  If any >60 Hz mode
  // is offered, pace the loop explicitly.  The delay below uses the same
  // target-timeline pacing as the PC build's default 60 fps loop.
  const bool force_60 = g_ps5_vk.refresh_mhz > 61000 || g_ps5_vk.has_high_refresh;
#else
  const bool force_60 = false;
#endif
  uint32 lastTick = SDL_GetTicks();
  uint32 curTick = 0;
  uint32 frameCtr = 0;
  uint8 audiopaused = true;
  bool has_bug_in_title = false;
  GamepadInfo *gi;

  while (running) {
    SDL_Event event;

    while (SDL_PollEvent(&event)) {
      switch (event.type) {
      case SDL_CONTROLLERDEVICEADDED:
        OpenOneGamepad(event.cdevice.which);
        break;
      case SDL_CONTROLLERDEVICEREMOVED:
        gi = GetGamepadInfo(event.cdevice.which);
        if (gi) {
          memset(gi, 0, sizeof(GamepadInfo));
          gi->joystick_id = -1;
        }
        break;
      case SDL_CONTROLLERAXISMOTION:
        gi = GetGamepadInfo(event.caxis.which);
        if (gi)
          HandleGamepadAxisInput(gi, event.caxis.axis, event.caxis.value);
        break;
      case SDL_CONTROLLERBUTTONDOWN:
      case SDL_CONTROLLERBUTTONUP: {
        gi = GetGamepadInfo(event.cbutton.which);
        if (gi) {
          int b = RemapSdlButton(event.cbutton.button);
          if (b >= 0)
            HandleGamepadInput(gi, b, event.type == SDL_CONTROLLERBUTTONDOWN);
        }
        break;
      }
      case SDL_MOUSEWHEEL:
        if (SDL_GetModState() & KMOD_CTRL && event.wheel.y != 0)
          ChangeWindowScale(event.wheel.y > 0 ? 1 : -1);
        break;
      case SDL_MOUSEBUTTONDOWN:
        if (event.button.button == SDL_BUTTON_LEFT && event.button.state == SDL_PRESSED && event.button.clicks == 2) {
          if ((g_win_flags & SDL_WINDOW_FULLSCREEN_DESKTOP) == 0 && (g_win_flags & SDL_WINDOW_FULLSCREEN) == 0 && SDL_GetModState() & KMOD_SHIFT) {
            g_win_flags ^= SDL_WINDOW_BORDERLESS;
            SDL_SetWindowBordered(g_window, (g_win_flags & SDL_WINDOW_BORDERLESS) == 0 ? SDL_TRUE : SDL_FALSE);
          }
        }
        break;
      case SDL_KEYDOWN:
        HandleInput(event.key.keysym.sym, event.key.keysym.mod, true);
        break;
      case SDL_KEYUP:
        HandleInput(event.key.keysym.sym, event.key.keysym.mod, false);
        break;
      case SDL_QUIT:
        running = false;
        break;
      }
    }

    TickStateToast();
    const bool frozen = g_paused || g_menu_open;
    if (frozen != audiopaused) {
      audiopaused = frozen;
      if (g_audio_device)
        SDL_PauseAudioDevice(g_audio_device, audiopaused);
    }

    if (frozen) {
      if (g_menu_open || g_force_redraw)
        DrawPpuFrameWithPerf();
      g_force_redraw = false;
      SDL_Delay(16);
      continue;
    }

    UpdatePendingLoadShortcut();

    // Clear gamepad inputs when joypad directional inputs to avoid wonkiness
    if (g_input_state & 0xf0)
      g_gamepad[0].axis_buttons = 0;
    if (g_input_state & 0xf0000)
      g_gamepad[1].axis_buttons = 0;
    uint32 inputs = g_input_state | g_gamepad[0].axis_buttons | g_gamepad[1].axis_buttons << 12;
    inputs |= ScriptedInput() | s_warp_input;
    if (s_luigi_force)  // Luigi is player 2: give him the first controller's buttons too
      inputs |= (inputs & 0xFFF) << 12;
    {  // the title/file select border art reaches 72 pixels out (WsStripeOverride): don't draw wider than that there
      int e = g_config.extended_aspect_ratio;
      static int s_title_phase;  // 1 while the title/file select screens (and their fade out) are showing
      int gm = g_ram[0x100];
      if (gm <= 0x0A) s_title_phase = 1; else if (gm != 0x0B) s_title_phase = 0;
      if (e > 72 && s_title_phase) e = 72;
      PpuSetExtraSideCur(g_snes->ppu, e);
      PpuSetExtraSideCur(g_my_ppu, e);
      static int s_hud_on;  // status bar to the corners while a level is played (and through its exit fade)
      if (gm >= 0x10 && gm <= 0x14) s_hud_on = 1; else if (gm != 0x0B && gm != 0x0F) s_hud_on = 0;  // 0x0B/0x0F: level exit and sublevel (pipe) fades keep the state
      PpuSetHudSplit(s_hud_on ? 40 : 0, 56, 184);
    }
    {  // session log: deaths and level exits (smw_levels.log)
      static uint8 prev_state = 0xFF, prev_gm = 0xFF;
      uint8 st = g_ram[0x71], gm = g_ram[0x100];
      if (gm == 0x14 && st == 9 && prev_state != 9)
        WsLogf("Mario died: player_x=%04x y=%04x ow_level=%02x time=%d%d%d", *(uint16*)(g_ram+0x94), *(uint16*)(g_ram+0x96), g_ram[0x13BF], g_ram[0xF31], g_ram[0xF32], g_ram[0xF33]);
      if (gm != prev_gm && (gm == 0x0B || gm == 0x0F || gm == 0x16 || gm == 0x0E))
        WsLogf("game mode -> %02x (level %02x)", gm, g_ram[0x13BF]);
      prev_state = st; prev_gm = gm;
    }
    if (g_ram[0x100] <= 7 && g_luigi_set) WsLuigiFileSet(0);  // back at the title: the Mario files again
    WarpPreFrame();
    LuigiPreFrame();
    uint8 is_replay = RtlRunFrame(inputs | GetActiveControllers());
#ifdef __PROSPERO__
    Ps5UpdateRumble();
#endif

    frameCtr++;
    WsWatchSprites();
    if (frameCtr % 600 == 0) WsLogFlush();
    g_ws_wd_frame = (int)frameCtr; g_ws_wd_mode = g_ram[0x100];
    if (g_ws_reset_request) { g_ws_reset_request = 0; RtlReset(1); }  // THE END -> Start -> title screen, save kept
    if ((frameCtr % 1800) == 301 && g_script_len > 0) DumpFrameBmp("shot_auto.bmp");  // test aid only (writes a file: lag on the Switch)
    if (g_script_shot[0]) { DumpFrameBmp(g_script_shot); g_script_shot[0] = 0; }
    if ((frameCtr % 120) == 1 && g_script_len > 0) {  // debug heartbeat, only when driven by a test script
      uint32 nz = 0;
      for (size_t i = 0; i < (size_t)g_snes_width * g_snes_height; i++) nz += ((uint32 *)g_my_pixels)[i] != 0;
      printf("F: frame=%u gm=%02X nonzero_px=%u w=%d\n", (unsigned)frameCtr, g_ram[0x100], nz, g_snes_width);
      fflush(stdout);
    }
    g_snes->disableRender = (g_turbo ^ (is_replay & g_replay_turbo)) && (frameCtr & (g_turbo ? 0xf : 0x7f)) != 0;

    if (!g_snes->disableRender)
      DrawPpuFrameWithPerf();

    bool want_bug_in_title = (g_got_mismatch_count != 0);
    if (want_bug_in_title != has_bug_in_title) {
      has_bug_in_title = want_bug_in_title;
      char title[60];
      if (want_bug_in_title) {
        snprintf(title, sizeof(title), "%s | BUG FOUND!", kWindowTitle);
        SDL_SetWindowTitle(g_window, title);
      } else {
        SDL_SetWindowTitle(g_window, kWindowTitle);
      }
    }

    // if vsync isn't working, delay manually
    curTick = SDL_GetTicks();

    if (!g_snes->disableRender && (!g_config.disable_frame_delay || force_60)) {
      static const uint8 delays[3] = { 17, 17, 16 }; // 60 fps
      lastTick += delays[frameCtr % 3];

      if (lastTick > curTick) {
        uint32 delta = lastTick - curTick;
        if (delta > 500) {
          lastTick = curTick - 500;
          delta = 500;
        }
        //        printf("Sleeping %d\n", delta);
        SDL_Delay(delta);
      } else if (curTick - lastTick > 500) {
        lastTick = curTick;
      }
    }
  }

  if (g_menu_open)
    MenuClose();
  if (g_config.autosave)
    HandleCommand(kKeys_Save + 0, true);

  // clean sdl
  SDL_PauseAudioDevice(g_audio_device, 1);
  SDL_CloseAudioDevice(g_audio_device);
  SDL_DestroyMutex(g_audio_mutex);
  free(g_audiobuffer);

  g_renderer_funcs.Destroy();

#ifdef __SWITCH__
  SwitchImpl_Exit();
#endif

  SDL_DestroyWindow(window);
  SDL_Quit();
  return 0;
}

static void RenderDigit(uint8 *dst, size_t pitch, int digit, uint32 color, bool big) {
  static const uint8 kFont[] = {
    0x1c, 0x36, 0x63, 0x63, 0x63, 0x63, 0x63, 0x63, 0x36, 0x1c,
    0x18, 0x1c, 0x1e, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x7e,
    0x3e, 0x63, 0x60, 0x30, 0x18, 0x0c, 0x06, 0x03, 0x63, 0x7f,
    0x3e, 0x63, 0x60, 0x60, 0x3c, 0x60, 0x60, 0x60, 0x63, 0x3e,
    0x30, 0x38, 0x3c, 0x36, 0x33, 0x7f, 0x30, 0x30, 0x30, 0x78,
    0x7f, 0x03, 0x03, 0x03, 0x3f, 0x60, 0x60, 0x60, 0x63, 0x3e,
    0x1c, 0x06, 0x03, 0x03, 0x3f, 0x63, 0x63, 0x63, 0x63, 0x3e,
    0x7f, 0x63, 0x60, 0x60, 0x30, 0x18, 0x0c, 0x0c, 0x0c, 0x0c,
    0x3e, 0x63, 0x63, 0x63, 0x3e, 0x63, 0x63, 0x63, 0x63, 0x3e,
    0x3e, 0x63, 0x63, 0x63, 0x7e, 0x60, 0x60, 0x60, 0x30, 0x1e,
  };
  const uint8 *p = kFont + digit * 10;
  if (!big) {
    for (int y = 0; y < 10; y++, dst += pitch) {
      int v = *p++;
      for (int x = 0; v; x++, v >>= 1) {
        if (v & 1)
          ((uint32 *)dst)[x] = color;
      }
    }
  } else {
    for (int y = 0; y < 10; y++, dst += pitch * 2) {
      int v = *p++;
      for (int x = 0; v; x++, v >>= 1) {
        if (v & 1) {
          ((uint32 *)dst)[x * 2 + 1] = ((uint32 *)dst)[x * 2] = color;
          ((uint32 *)(dst + pitch))[x * 2 + 1] = ((uint32 *)(dst + pitch))[x * 2] = color;
        }
      }
    }
  }
}


static void RenderNumber(uint8 *dst, size_t pitch, int n, uint8 big) {
  char buf[32], *s;
  int i;
  sprintf(buf, "%d", n);
  for (s = buf, i = 2 * 4; *s; s++, i += 8 * 4)
    RenderDigit(dst + ((pitch + i + 4) << big), pitch, *s - '0', 0x404040, big);
  for (s = buf, i = 2 * 4; *s; s++, i += 8 * 4)
    RenderDigit(dst + (i << big), pitch, *s - '0', 0xffffff, big);
}


enum {
  kSettings_CrtFilter,
  kSettings_ScanlineStrength,
  kSettings_Rumble,
  kSettings_DisableUpdateCheck,
  kSettings_AspectRatio,
  kSettings_SaveState,
  kSettings_LoadState,
  kSettings_RowCount,
};

static const char *const kSettingsLabels[kSettings_RowCount] = {
  "CRT FILTER",
  "SCANLINE STRENGTH",
  "RUMBLE",
  "AUTO-UPDATES (NEXT LAUNCH)",
  "ASPECT (NEXT LAUNCH)",
  "SAVE STATE 1",
  "LOAD STATE 1",
};

/* 5x7 font for the settings overlay.  Characters are stored in the same order
 * as kMenuGlyphChars; each byte is one row, with bit 4 as the left column. */
static const char kMenuGlyphChars[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789:-./()+";
static const uint8 kMenuGlyphs[][7] = {
  {0x00,0x00,0x00,0x00,0x00,0x00,0x00}, // space
  {0x0E,0x11,0x11,0x1F,0x11,0x11,0x11}, // A
  {0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E}, // B
  {0x0E,0x11,0x10,0x10,0x10,0x11,0x0E}, // C
  {0x1E,0x11,0x11,0x11,0x11,0x11,0x1E}, // D
  {0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F}, // E
  {0x1F,0x10,0x10,0x1E,0x10,0x10,0x10}, // F
  {0x0E,0x11,0x10,0x17,0x11,0x11,0x0E}, // G
  {0x11,0x11,0x11,0x1F,0x11,0x11,0x11}, // H
  {0x0E,0x04,0x04,0x04,0x04,0x04,0x0E}, // I
  {0x07,0x02,0x02,0x02,0x02,0x12,0x0C}, // J
  {0x11,0x12,0x14,0x18,0x14,0x12,0x11}, // K
  {0x10,0x10,0x10,0x10,0x10,0x10,0x1F}, // L
  {0x11,0x1B,0x15,0x15,0x11,0x11,0x11}, // M
  {0x11,0x11,0x19,0x15,0x13,0x11,0x11}, // N
  {0x0E,0x11,0x11,0x11,0x11,0x11,0x0E}, // O
  {0x1E,0x11,0x11,0x1E,0x10,0x10,0x10}, // P
  {0x0E,0x11,0x11,0x11,0x15,0x12,0x0D}, // Q
  {0x1E,0x11,0x11,0x1E,0x14,0x12,0x11}, // R
  {0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E}, // S
  {0x1F,0x04,0x04,0x04,0x04,0x04,0x04}, // T
  {0x11,0x11,0x11,0x11,0x11,0x11,0x0E}, // U
  {0x11,0x11,0x11,0x11,0x11,0x0A,0x04}, // V
  {0x11,0x11,0x11,0x15,0x15,0x1B,0x11}, // W
  {0x11,0x11,0x0A,0x04,0x0A,0x11,0x11}, // X
  {0x11,0x11,0x0A,0x04,0x04,0x04,0x04}, // Y
  {0x1F,0x01,0x02,0x04,0x08,0x10,0x1F}, // Z
  {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E}, // 0
  {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E}, // 1
  {0x0E,0x11,0x01,0x02,0x04,0x08,0x1F}, // 2
  {0x1F,0x02,0x04,0x02,0x01,0x11,0x0E}, // 3
  {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02}, // 4
  {0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E}, // 5
  {0x06,0x08,0x10,0x1E,0x11,0x11,0x0E}, // 6
  {0x1F,0x01,0x02,0x04,0x08,0x08,0x08}, // 7
  {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E}, // 8
  {0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C}, // 9
  {0x00,0x06,0x06,0x00,0x06,0x06,0x00}, // :
  {0x00,0x00,0x00,0x1F,0x00,0x00,0x00}, // -
  {0x00,0x00,0x00,0x00,0x00,0x06,0x06}, // .
  {0x01,0x01,0x02,0x04,0x08,0x10,0x10}, // /
  {0x02,0x04,0x08,0x08,0x08,0x04,0x02}, // (
  {0x08,0x04,0x02,0x02,0x02,0x04,0x08}, // )
  {0x00,0x04,0x04,0x1F,0x04,0x04,0x00}, // +
};

static void MenuFillRect(uint8 *pixels, size_t pitch, int width, int height,
                         int x, int y, int w, int h, uint32 color, unsigned alpha) {
  if (!pixels || w <= 0 || h <= 0)
    return;
  if (x < 0) { w += x; x = 0; }
  if (y < 0) { h += y; y = 0; }
  if (x + w > width) w = width - x;
  if (y + h > height) h = height - y;
  if (w <= 0 || h <= 0)
    return;
  const uint32 cr = (color >> 16) & 0xffu, cg = (color >> 8) & 0xffu, cb = color & 0xffu;
  for (int yy = y; yy < y + h; yy++) {
    uint32 *dst = (uint32 *)(pixels + (size_t)yy * pitch);
    for (int xx = x; xx < x + w; xx++) {
      if (alpha >= 255) {
        dst[xx] = 0xFF000000u | (color & 0xffffffu);
      } else {
        const uint32 p = dst[xx];
        const unsigned dr = (p >> 16) & 0xffu, dg = (p >> 8) & 0xffu, db = p & 0xffu;
        const unsigned nr = (dr * (255 - alpha) + cr * alpha) / 255;
        const unsigned ng = (dg * (255 - alpha) + cg * alpha) / 255;
        const unsigned nb = (db * (255 - alpha) + cb * alpha) / 255;
        dst[xx] = 0xFF000000u | (nr << 16) | (ng << 8) | nb;
      }
    }
  }
}

static int MenuTextWidth(const char *text, int scale) {
  return (int)strlen(text) * 6 * scale;
}

static void MenuTextDraw(uint8 *pixels, size_t pitch, int width, int height,
                         int x, int y, int scale, const char *text, uint32 color) {
  for (; *text; text++) {
    char c = *text;
    if (c >= 'a' && c <= 'z')
      c = (char)(c - 'a' + 'A');
    const char *p = strchr(kMenuGlyphChars, c);
    const uint8 *rows = kMenuGlyphs[0];
    if (p && p != kMenuGlyphChars + sizeof(kMenuGlyphChars) - 1)
      rows = kMenuGlyphs[p - kMenuGlyphChars];
    for (int row = 0; row < 7; row++) {
      const uint8 bits = rows[row];
      for (int col = 0; col < 5; col++) {
        if (bits & (1u << (4 - col)))
          MenuFillRect(pixels, pitch, width, height,
                       x + col * scale, y + row * scale, scale, scale, color, 255);
      }
    }
    x += 6 * scale;
  }
}

static void MenuTextOutlined(uint8 *pixels, size_t pitch, int width, int height,
                             int x, int y, int scale, const char *text, uint32 color,
                             int shadow) {
  MenuTextDraw(pixels, pitch, width, height, x + shadow, y + shadow, scale, text, 0x000000);
  MenuTextDraw(pixels, pitch, width, height, x, y, scale, text, color);
}

static void ShowStateToast(const char *text) {
  snprintf(s_state_toast, sizeof s_state_toast, "%s", text);
  s_state_toast_frames = 90;  // about 1.5 seconds at 60 Hz
}

static void TickStateToast(void) {
  if (s_state_toast_frames > 0)
    s_state_toast_frames--;
}

static void DrawStateToast(uint8 *pixels, size_t pitch, int width, int height,
                           int render_scale) {
  if (!pixels || width <= 0 || height <= 0 || s_state_toast_frames <= 0 ||
      s_state_toast[0] == 0)
    return;
  const int s = render_scale > 0 ? render_scale : 1;
  const int game_w = width / s;
  const int ui = game_w >= 320 ? 2 : 1;
  const int font = ui * s;
  const int pad = 4 * s;
  const int text_w = MenuTextWidth(s_state_toast, font);
  const int box_w = text_w + pad * 2;
  const int box_h = 7 * font + pad * 2;
  const int x = (width - box_w) / 2;
  const int y = 8 * s;
  MenuFillRect(pixels, pitch, width, height, x - 2 * s, y - 2 * s,
               box_w + 4 * s, box_h + 4 * s, 0xD8B66A, 255);
  MenuFillRect(pixels, pitch, width, height, x, y, box_w, box_h,
               0x0B1524, 238);
  MenuTextOutlined(pixels, pitch, width, height, x + pad, y + pad, font,
                   s_state_toast, 0xFFF1A0, s);
}

static void MenuResetGamepadCommands(void) {
  g_input_state = 0;
  for (int i = 0; i < 2; i++) {
    memset(g_gamepad[i].last_cmd, 0, sizeof(g_gamepad[i].last_cmd));
    g_gamepad[i].axis_buttons = 0;
  }
}

static void MenuOpen(void) {
  if (g_menu_open)
    return;
  g_menu_open = true;
  g_menu_selection = 0;
  g_menu_initial.crt_filter = g_config.crt_filter;
  g_menu_initial.scanline_strength = g_config.scanline_strength;
  g_menu_initial.rumble = g_config.rumble ? 1 : 0;
  g_menu_initial.disable_update_check = g_config.disable_update_check ? 1 : 0;
  g_menu_initial.extended_aspect_ratio = g_config.extended_aspect_ratio;
  MenuResetGamepadCommands();
  CancelPendingLoadShortcut();
#ifdef __PROSPERO__
  Ps5Rumble(0, 0, 0);
#endif
  fprintf(stderr, "[SMW] settings menu opened\n");
}

static void MenuClose(void) {
  if (!g_menu_open)
    return;
  unsigned mask = 0;
  if (g_config.crt_filter != g_menu_initial.crt_filter)
    mask |= kConfigSave_CrtFilter;
  if (g_config.scanline_strength != g_menu_initial.scanline_strength)
    mask |= kConfigSave_ScanlineStrength;
  if ((g_config.rumble ? 1 : 0) != g_menu_initial.rumble)
    mask |= kConfigSave_Rumble;
  if ((g_config.disable_update_check ? 1 : 0) != g_menu_initial.disable_update_check)
    mask |= kConfigSave_DisableUpdateCheck;
  if (g_config.extended_aspect_ratio != g_menu_initial.extended_aspect_ratio)
    mask |= kConfigSave_AspectRatio;
  if (mask && !ConfigSaveMenuSettings(mask))
    fprintf(stderr, "[SMW] settings menu: could not save smw.ini\n");
  g_menu_open = false;
  MenuResetGamepadCommands();
  if (g_paused)  // clear the overlay even though the host pause skips drawing
    g_force_redraw = true;
  fprintf(stderr, "[SMW] settings menu closed\n");
}

static void MenuToggle(void) {
  if (g_menu_open)
    MenuClose();
  else
    MenuOpen();
}

static void MenuMove(int delta) {
  g_menu_selection = (g_menu_selection + delta + kSettings_RowCount) % kSettings_RowCount;
}

static void MenuAdjust(int delta) {
  switch (g_menu_selection) {
  case kSettings_CrtFilter: {
    int v = g_config.crt_filter;
    if (v > 2)
      v = 0;
    v = (v + (delta < 0 ? 2 : 1)) % 3;
    g_config.crt_filter = (uint8)v;
    break;
  }
  case kSettings_ScanlineStrength: {
    int v = g_config.scanline_strength;
    if (v > 100)
      v = 100;
    v += delta * 5;
    if (v < 0) v = 0;
    if (v > 100) v = 100;
    g_config.scanline_strength = (uint8)v;
    break;
  }
  case kSettings_Rumble:
    g_config.rumble = !g_config.rumble;
#ifdef __PROSPERO__
    if (!g_config.rumble)
      Ps5Rumble(0, 0, 0);
#endif
    break;
  case kSettings_DisableUpdateCheck:
    g_config.disable_update_check = !g_config.disable_update_check;
    break;
  case kSettings_AspectRatio:
    g_config.extended_aspect_ratio = g_config.extended_aspect_ratio ? 0 : 71;
    break;
  case kSettings_SaveState:
    HandleCommand(kKeys_Save, true);
    MenuClose();
    break;
  case kSettings_LoadState:
    HandleCommand(kKeys_Load, true);
    MenuClose();
    break;
  }
}

static const char *MenuValue(int row, char *buf, size_t size) {
  switch (row) {
  case kSettings_CrtFilter: {
    static const char *const names[] = { "OFF", "SCANLINES", "SOFT CRT" };
    unsigned v = g_config.crt_filter;
    return names[v > 2 ? 2 : v];
  }
  case kSettings_ScanlineStrength:
    snprintf(buf, size, "%u/100", (unsigned)(g_config.scanline_strength > 100 ? 100 : g_config.scanline_strength));
    return buf;
  case kSettings_Rumble:
    return g_config.rumble ? "ON" : "OFF";
  case kSettings_DisableUpdateCheck:
    return g_config.disable_update_check ? "OFF" : "ON";
  case kSettings_AspectRatio:
    return g_config.extended_aspect_ratio ? "16:9" : "4:3";
  case kSettings_SaveState:
  case kSettings_LoadState:
    return "";
  }
  return "";
}

static void DrawSettingsMenu(uint8 *pixels, size_t pitch, int width, int height,
                             int render_scale) {
  if (!g_menu_open || !pixels || width <= 0 || height <= 0)
    return;
  const int s = render_scale > 0 ? render_scale : 1;
  const int game_w = width / s;
  const int ui = game_w >= 320 ? 2 : 1;
  const int font = ui * s;
  const int help = s;
  const int row_step = 7 * font + 4 * s;
  const int help_step = 7 * help + 2 * s;
  const int pad = 8 * s, gap_title = 6 * s, gap_help = 6 * s;
  const int panel_h = pad + 7 * font + gap_title + kSettings_RowCount * row_step +
                      gap_help + 2 * help_step + pad;
  const int margin = 8 * s;
  const int panel_w = width - 2 * margin;
  const int panel_x = margin;
  int panel_y = (height - panel_h) / 2;
  if (panel_y < 0)
    panel_y = 0;
  MenuFillRect(pixels, pitch, width, height, 0, 0, width, height, 0x000000, 96);
  MenuFillRect(pixels, pitch, width, height, panel_x - 2 * s, panel_y - 2 * s,
               panel_w + 4 * s, panel_h + 4 * s, 0xD8B66A, 255);
  MenuFillRect(pixels, pitch, width, height, panel_x, panel_y, panel_w, panel_h,
               0x0B1524, 238);
  const int left = panel_x + 10 * s;
  const int right = panel_x + panel_w - 10 * s;
  int y = panel_y + pad;
  const int title_w = MenuTextWidth("SETTINGS", font);
  MenuTextOutlined(pixels, pitch, width, height, panel_x + (panel_w - title_w) / 2, y,
                   font, "SETTINGS", 0xFFFFFF, s);
  y += 7 * font + gap_title;
  for (int r = 0; r < kSettings_RowCount; r++) {
    char value_buf[32];
    const char *value = MenuValue(r, value_buf, sizeof value_buf);
    const bool selected = r == g_menu_selection;
    if (selected)
      MenuFillRect(pixels, pitch, width, height, left - 3 * s, y - 2 * s,
                   (right - left) + 6 * s, row_step - 2 * s, 0x2A4B7E, 235);
    const uint32 label_color = selected ? 0xFFFFFF : 0xDCDCDC;
    const uint32 value_color = selected ? 0xFFF1A0 : 0xFFD86A;
    MenuTextOutlined(pixels, pitch, width, height, left + 2 * s, y, font,
                     kSettingsLabels[r], label_color, s);
    MenuTextOutlined(pixels, pitch, width, height, right - MenuTextWidth(value, font), y,
                     font, value, value_color, s);
    y += row_step;
  }
  y += gap_help - (row_step - 7 * font);
  MenuTextOutlined(pixels, pitch, width, height, left, y, help,
                   "UP/DOWN SELECT   LEFT/RIGHT CHANGE", 0xB8CCE8, s);
  y += help_step;
  MenuTextOutlined(pixels, pitch, width, height, left, y, help,
                   "CROSS CHANGE/RUN   CIRCLE SAVE/CLOSE", 0xB8CCE8, s);
}

static void HandleCommand(uint32 j, bool pressed) {
  static const uint8 kKbdRemap[] = { 4, 5, 6, 7, 2, 3, 8, 0, 9, 1, 10, 11 };
  if (j < kKeys_Controls)
    return;

  if (j <= kKeys_Controls_Last) {
    uint32 m = 1 << kKbdRemap[j - kKeys_Controls];
    g_input_state = pressed ? (g_input_state | m) : (g_input_state & ~m);
    return;
  }

  if (j <= kKeys_ControlsP2_Last) {
    uint32 m = 0x1000 << kKbdRemap[j - kKeys_ControlsP2];
    g_input_state = pressed ? (g_input_state | m) : (g_input_state & ~m);
    return;
  }

  if (j == kKeys_Turbo) {
    g_turbo = pressed;
    return;
  }

  if (!pressed)
    return;
  if (j <= kKeys_Load_Last) {
    const int slot = j - kKeys_Load;
    char msg[32];
    if (RtlSaveLoad(kSaveLoad_Load, slot))
      snprintf(msg, sizeof msg, "STATE %d LOADED", slot + 1);
    else
      snprintf(msg, sizeof msg, "LOAD FAILED");
    ShowStateToast(msg);
  } else if (j <= kKeys_Save_Last) {
    const int slot = j - kKeys_Save;
    char msg[32];
    if (RtlSaveLoad(kSaveLoad_Save, slot))
      snprintf(msg, sizeof msg, "STATE %d SAVED", slot + 1);
    else
      snprintf(msg, sizeof msg, "SAVE FAILED");
    ShowStateToast(msg);
  } else if (j <= kKeys_Replay_Last) {
    RtlSaveLoad(kSaveLoad_Replay, j - kKeys_Replay);
  } else if (j <= kKeys_LoadRef_Last) {
    RtlSaveLoad(kSaveLoad_Load, 256 + j - kKeys_LoadRef);
  } else if (j <= kKeys_ReplayRef_Last) {
    RtlSaveLoad(kSaveLoad_Replay, 256 + j - kKeys_ReplayRef);
  } else {
    switch (j) {
    case kKeys_CheatLife: RtlCheat('w'); break;
    case kKeys_CheatJump: RtlCheat('q'); break;
    case kKeys_ToggleWhichFrame:
      g_other_image = !g_other_image;
      printf("Image=%d\n", g_other_image);
      break;
    case kKeys_ClearKeyLog: RtlClearKeyLog(); break;
    case kKeys_StopReplay: RtlStopReplay(); break;
    case kKeys_Fullscreen:
      g_win_flags ^= SDL_WINDOW_FULLSCREEN_DESKTOP;
      SDL_SetWindowFullscreen(g_window, g_win_flags & SDL_WINDOW_FULLSCREEN_DESKTOP);
      g_cursor = !g_cursor;
      SDL_ShowCursor(g_cursor);
      break;
    case kKeys_Reset:
      RtlReset(1);
      break;
    case kKeys_Pause: g_paused = !g_paused; break;
    case kKeys_PauseDimmed:
      g_paused = !g_paused;
      // SDL_RenderPresent may not be called more than once per frame.
      // Seems to work on Windows still. Temporary measure until it's fixed.
#ifdef _WIN32
      if (g_paused) {
        SDL_SetRenderDrawBlendMode(g_renderer, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(g_renderer, 0, 0, 0, 159);
        SDL_RenderFillRect(g_renderer, NULL);
        SDL_RenderPresent(g_renderer);
      }
#endif
      break;
    case kKeys_ReplayTurbo: g_replay_turbo = !g_replay_turbo; break;
    case kKeys_WindowBigger: ChangeWindowScale(1); break;
    case kKeys_WindowSmaller: ChangeWindowScale(-1); break;
    case kKeys_DisplayPerf: g_display_perf ^= 1; break;
    case kKeys_ToggleRenderer:
      g_ppu_render_flags ^= kPpuRenderFlags_NewRenderer; 
      printf("New renderer = %x\n", g_ppu_render_flags & kPpuRenderFlags_NewRenderer);
      g_new_ppu = (g_ppu_render_flags & kPpuRenderFlags_NewRenderer) != 0;
      break;
    case kKeys_VolumeUp:
    case kKeys_VolumeDown: HandleVolumeAdjustment(j == kKeys_VolumeUp ? 1 : -1); break;
    case kKeys_Menu: MenuToggle(); break;
    default: assert(0);
    }
  }
}

static void HandleInput(int keyCode, int keyMod, bool pressed) {
  int j = FindCmdForSdlKey(keyCode, (SDL_Keymod)keyMod);
  if (g_menu_open) {
    if (!pressed)
      return;
    if (j == kKeys_Menu || keyCode == SDLK_ESCAPE) {
      MenuClose();
      return;
    }
    switch (keyCode) {
    case SDLK_UP: case SDLK_w: MenuMove(-1); break;
    case SDLK_DOWN: case SDLK_s: MenuMove(1); break;
    case SDLK_LEFT: case SDLK_a: MenuAdjust(-1); break;
    case SDLK_RIGHT: case SDLK_d: MenuAdjust(1); break;
    case SDLK_RETURN: case SDLK_KP_ENTER: case SDLK_SPACE: MenuAdjust(1); break;
    case SDLK_BACKSPACE: MenuClose(); break;
    default: break;
    }
    return;
  }
  if (j != 0)
    HandleCommand(j, pressed);
}

static uint32 GetActiveControllers() {
  uint32 ctrl = g_config.has_keyboard_controls;
  ctrl |= g_gamepad[0].joystick_id != -1 ? 1 : 0;
  ctrl |= g_gamepad[1].joystick_id != -1 ? 2 : 0;
  return ctrl << 30;
}

static void OpenOneGamepad(int i) {
  if (SDL_IsGameController(i)) {
    SDL_GameController *controller = SDL_GameControllerOpen(i);
    if (!controller) {
      fprintf(stderr, "Could not open gamepad %d: %s\n", i, SDL_GetError());
      return;
    }

    const char *controller_name = SDL_GameControllerName(controller);
    if (controller_name && strstr(controller_name, "Remote Control")) {
      fprintf(stderr, "[SMW] ignoring media remote joystick %d '%s'\n", i, controller_name);
      SDL_GameControllerClose(controller);
      return;
    }

    uint32 joystick_id = SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(controller));
    if (GetGamepadInfo(joystick_id))
      return;

    uint8 scan_order[3] = { 0, (uint8)SDL_GameControllerGetPlayerIndex(controller), 1 };

    int found_idx = -1;
    for (int i = 0; i < 3; i++) {
      uint8 j = scan_order[i];
      if (j < 2 && g_config.enable_gamepad[j] && (i == 0 || g_gamepad[j].joystick_id == -1)) {
        found_idx = j;
        break;
      }
    }

    fprintf(stderr, "[SMW] joystick %d '%s' instance %u player_index %d -> player %d\n",
            i, SDL_GameControllerName(controller), (unsigned)joystick_id,
            SDL_GameControllerGetPlayerIndex(controller), found_idx + 1);
    printf("Found controller '%s' assigning to player %d\n", SDL_GameControllerName(controller), found_idx + 1);
    if (found_idx >= 0) {
      GamepadInfo *gi = &g_gamepad[found_idx];
      memset(gi, 0, sizeof(GamepadInfo));
      gi->index = found_idx;
      gi->joystick_id = joystick_id;
    }
  }
}

static int RemapSdlButton(int button) {
  switch (button) {
  case SDL_CONTROLLER_BUTTON_A: return kGamepadBtn_A;
  case SDL_CONTROLLER_BUTTON_B: return kGamepadBtn_B;
  case SDL_CONTROLLER_BUTTON_X: return kGamepadBtn_X;
  case SDL_CONTROLLER_BUTTON_Y: return kGamepadBtn_Y;
  case SDL_CONTROLLER_BUTTON_BACK: return kGamepadBtn_Back;
#if defined(__PROSPERO__)
  case SDL_CONTROLLER_BUTTON_TOUCHPAD: return kGamepadBtn_Touchpad;
#endif
  case SDL_CONTROLLER_BUTTON_GUIDE: return kGamepadBtn_Guide;
  case SDL_CONTROLLER_BUTTON_START: return kGamepadBtn_Start;
  case SDL_CONTROLLER_BUTTON_LEFTSTICK: return kGamepadBtn_L3;
  case SDL_CONTROLLER_BUTTON_RIGHTSTICK: return kGamepadBtn_R3;
  case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: return kGamepadBtn_L1;
  case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: return kGamepadBtn_R1;
  case SDL_CONTROLLER_BUTTON_DPAD_UP: return kGamepadBtn_DpadUp;
  case SDL_CONTROLLER_BUTTON_DPAD_DOWN: return kGamepadBtn_DpadDown;
  case SDL_CONTROLLER_BUTTON_DPAD_LEFT: return kGamepadBtn_DpadLeft;
  case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: return kGamepadBtn_DpadRight;
  default: return -1;
  }
}

static bool IsLoadShortcut(uint32 cmd) {
  return (cmd >= kKeys_Load && cmd <= kKeys_Load_Last) ||
         (cmd >= kKeys_LoadRef && cmd <= kKeys_LoadRef_Last);
}

// A load-state shortcut must stay held for half a second.  L2+R2 is easy to
// hit by accident; a tap now does nothing.  This applies to old smw.ini files
// that still map Load to L2+R2 as well as the new L3+L2 default.
static struct {
  bool active;
  uint8 gamepad;
  SDL_JoystickID joystick;
  uint32 mask, cmd;
  int frames;
} s_pending_load;

static void CancelPendingLoadShortcut(void) {
  s_pending_load.active = false;
}

static void QueueLoadShortcut(GamepadInfo *gi, uint32 cmd) {
  s_pending_load.active = true;
  s_pending_load.gamepad = gi->index;
  s_pending_load.joystick = gi->joystick_id;
  s_pending_load.mask = gi->modifiers;
  s_pending_load.cmd = cmd;
  s_pending_load.frames = 30;
  ShowStateToast("HOLD TO LOAD");
}

static void UpdatePendingLoadShortcut(void) {
  if (!s_pending_load.active)
    return;
  if (s_pending_load.gamepad >= 2) {
    s_pending_load.active = false;
    return;
  }
  GamepadInfo *gi = &g_gamepad[s_pending_load.gamepad];
  if (gi->joystick_id != s_pending_load.joystick ||
      (gi->modifiers & s_pending_load.mask) != s_pending_load.mask) {
    s_pending_load.active = false;
    return;
  }
  if (--s_pending_load.frames <= 0) {
    const uint32 cmd = s_pending_load.cmd;
    s_pending_load.active = false;
    fprintf(stderr, "[SMW] gamepad load shortcut held\n");
    HandleCommand(cmd, true);
  }
}

static void HandleGamepadInput(GamepadInfo *gi, int button, bool pressed) {
  if (!!(gi->modifiers & (1 << button)) == pressed)
    return;
  gi->modifiers ^= 1 << button;
  if (g_menu_open) {
    if (!pressed)
      return;
    const uint32 cmd = FindCmdForGamepadButton(button + gi->index * kGamepadBtn_Count, gi->modifiers);
    if (cmd == kKeys_Menu) {
      MenuClose();
      return;
    }
    switch (button) {
    case kGamepadBtn_DpadUp: MenuMove(-1); break;
    case kGamepadBtn_DpadDown: MenuMove(1); break;
    case kGamepadBtn_DpadLeft: MenuAdjust(-1); break;
    case kGamepadBtn_DpadRight: MenuAdjust(1); break;
    case kGamepadBtn_A: MenuAdjust(1); break;
    case kGamepadBtn_B: case kGamepadBtn_Start: case kGamepadBtn_Back: MenuClose(); break;
    default: break;
    }
    return;
  }
  if (pressed)
    gi->last_cmd[button] = FindCmdForGamepadButton(button + gi->index * kGamepadBtn_Count, gi->modifiers);
  if (gi->last_cmd[button] != 0) {
    uint32 cmd = gi->last_cmd[button];
    if (pressed && ((cmd >= kKeys_Load && cmd <= kKeys_Save_Last) ||
                    cmd == kKeys_VolumeUp || cmd == kKeys_VolumeDown))
      fprintf(stderr, "[SMW] gamepad command %u\n", cmd);
    if (pressed && IsLoadShortcut(cmd)) {
      QueueLoadShortcut(gi, cmd);
      return;
    }
    HandleCommand(cmd, pressed);
  }
}

static void HandleVolumeAdjustment(int volume_adjustment) {
#if SYSTEM_VOLUME_MIXER_AVAILABLE
  int current_volume = GetApplicationVolume();
  int new_volume = IntMin(IntMax(0, current_volume + volume_adjustment * 5), 100);
  SetApplicationVolume(new_volume);
  printf("[System Volume]=%i\n", new_volume);
#else
  g_sdl_audio_mixer_volume = IntMin(IntMax(0, g_sdl_audio_mixer_volume + volume_adjustment * (SDL_MIX_MAXVOLUME >> 4)), SDL_MIX_MAXVOLUME);
  printf("[SDL mixer volume]=%i\n", g_sdl_audio_mixer_volume);
#endif
}

// Approximates atan2(y, x) normalized to the [0,4) range
// with a maximum error of 0.1620 degrees
// normalized_atan(x) ~ (b x + x^2) / (1 + 2 b x + x^2)
static float ApproximateAtan2(float y, float x) {
  uint32 sign_mask = 0x80000000;
  float b = 0.596227f;
  // Extract the sign bits
  uint32 ux_s = sign_mask & *(uint32 *)&x;
  uint32 uy_s = sign_mask & *(uint32 *)&y;
  // Determine the quadrant offset
  float q = (float)((~ux_s & uy_s) >> 29 | ux_s >> 30);
  // Calculate the arctangent in the first quadrant
  float bxy_a = b * x * y;
  if (bxy_a < 0.0f) bxy_a = -bxy_a;  // avoid fabs
  float num = bxy_a + y * y;
  float atan_1q = num / (x * x + bxy_a + num + 0.000001f);
  // Translate it to the proper quadrant
  uint32_t uatan_2q = (ux_s ^ uy_s) | *(uint32 *)&atan_1q;
  return q + *(float *)&uatan_2q;
}

static void HandleGamepadAxisInput(GamepadInfo *gi, int axis, Sint16 value) {
  if (axis == SDL_CONTROLLER_AXIS_LEFTX || axis == SDL_CONTROLLER_AXIS_LEFTY) {
    *(axis == SDL_CONTROLLER_AXIS_LEFTX ? &gi->last_axis_x : &gi->last_axis_y) = value;
    int buttons = 0;
    if (gi->last_axis_x * gi->last_axis_x + gi->last_axis_y * gi->last_axis_y >= 10000 * 10000) {
      // in the non deadzone part, divide the circle into eight 45 degree
      // segments rotated by 22.5 degrees that control which direction to move.
      // todo: do this without floats?
      static const uint8 kSegmentToButtons[8] = {
        1 << 4,           // 0 = up
        1 << 4 | 1 << 7,  // 1 = up, right
        1 << 7,           // 2 = right
        1 << 7 | 1 << 5,  // 3 = right, down
        1 << 5,           // 4 = down
        1 << 5 | 1 << 6,  // 5 = down, left
        1 << 6,           // 6 = left
        1 << 6 | 1 << 4,  // 7 = left, up
      };
      uint8 angle = (uint8)(int)(ApproximateAtan2(gi->last_axis_y, gi->last_axis_x) * 64.0f + 0.5f);
      buttons = kSegmentToButtons[(uint8)(angle + 16 + 64) >> 5];
    }
    gi->axis_buttons = buttons;
  } else if ((axis == SDL_CONTROLLER_AXIS_TRIGGERLEFT || axis == SDL_CONTROLLER_AXIS_TRIGGERRIGHT)) {
    if (value < 12000 || value >= 16000)  // hysteresis
      HandleGamepadInput(gi, axis == SDL_CONTROLLER_AXIS_TRIGGERLEFT ? kGamepadBtn_L2 : kGamepadBtn_R2, value >= 12000);
  }
}

const uint8 *g_asset_ptrs[kNumberOfAssets];
uint32 g_asset_sizes[kNumberOfAssets];

static bool VerifyAssetsFile(const uint8 *data, size_t length) {
  static const char kAssetsSig[] = { kAssets_Sig };
  if (length < 16 + 32 + 32 + 8 + kNumberOfAssets * 4 ||
    memcmp(data, kAssetsSig, 48) != 0 ||
    *(uint32 *)(data + 80) != kNumberOfAssets)
    return false;
  return true;
}

static const char *kAssetFileCandidates[] = {
#ifdef __PROSPERO__
  "/app0/smw_assets.dat",
#endif
  "smw_assets.dat",
  "assets/smw_assets.dat"
};

static void LoadAssets() {
  size_t length = 0;
  uint8 *data = NULL;
  for (int i = 0; i < (int)(sizeof(kAssetFileCandidates) / sizeof(kAssetFileCandidates[0])) && data == NULL; i++)
    data = ReadWholeFile(kAssetFileCandidates[i], &length);

  if (!data) {
    size_t bps_length, bps_src_length;
    uint8 *bps, *bps_src;

    bps = ReadWholeFile("smw_assets.bps", &bps_length);
    if (!bps)
#ifdef __PROSPERO__
      Die("Failed to read smw_assets.dat. Put your US Super Mario World ROM in /app0/rom/ (for example smw.sfc) and launch again.");
#else
      Die("Failed to read smw_assets.dat. Please see the README for information about how you get this file.");
#endif
    
    bps_src = ReadWholeFile("smw.sfc", &bps_src_length);
    if (!bps_src)
      Die("Missing file: smw.sfc");
    if (bps_src_length != 524288)
      Die("smw.sfc needs to be the unheadered ROM");

    data = ApplyBps(bps_src, bps_src_length, bps, bps_length, &length);
    if (!data)
      Die("Unable to apply smw_assets.bps");
  }

  if (!VerifyAssetsFile(data, length))
    Die("Mismatching assets file - Please re run 'python assets/restool.py'");
    
  uint32 offset = 88 + kNumberOfAssets * 4 + *(uint32 *)(data + 84);

  for (size_t i = 0; i < kNumberOfAssets; i++) {
    uint32 size = *(uint32 *)(data + 88 + i * 4);
    offset = (offset + 3) & ~3;
    if ((uint64)offset + size > length)
      Die("Assets file corruption");
    g_asset_sizes[i] = size;
    g_asset_ptrs[i] = data + offset;
    offset += size;
  }
}

MemBlk FindInAssetArray(int asset, int idx) {
  return FindIndexInMemblk((MemBlk) { g_asset_ptrs[asset], g_asset_sizes[asset] }, idx);
}

const uint8 *FindPtrInAsset(int asset, uint32 addr) {
  return FindAddrInMemblk((MemBlk){g_asset_ptrs[asset], g_asset_sizes[asset]}, addr);
}

// Go some steps up and find smw.ini
static void SwitchDirectory(void) {
  char buf[4096];
  if (!getcwd(buf, sizeof(buf) - 32))
    return;
  size_t pos = strlen(buf);

  for (int step = 0; pos != 0 && step < 3; step++) {
    memcpy(buf + pos, "/smw.ini", 9);
    FILE *f = fopen(buf, "rb");
    if (f) {
      fclose(f);
      buf[pos] = 0;
      if (step != 0) {
        printf("Found smw.ini in %s\n", buf);
        int err = chdir(buf);
        (void)err;
      }
      return;
    }
    pos--;
    while (pos != 0 && buf[pos] != '/' && buf[pos] != '\\')
      pos--;
  }
}
