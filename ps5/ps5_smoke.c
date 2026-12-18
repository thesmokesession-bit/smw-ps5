/* PS5 SDL bring-up smoke test (built with -DSMW_PS5_SMOKE).
 *
 * SDL's PS5 video driver is not usable by this title (its keyboard init
 * faults), so this tests the pieces the port will keep using from SDL:
 * audio (SceAudioOut) and controllers (ScePad).  Video will go through
 * VK_KHR_display / RADV, which does not initialise SDL video. */
#ifdef SMW_PS5_SMOKE
#include <SDL.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "vk_present.h"

#define LOG(...) do { fprintf(stderr, __VA_ARGS__); fprintf(stderr, "\n"); } while (0)

void ps5_smoke(void) {
  SDL_version v;
  SDL_GetVersion(&v);
  LOG("smoke: SDL %d.%d.%d", v.major, v.minor, v.patch);
  int n = SDL_GetNumAudioDrivers();
  LOG("smoke: audio drivers (%d): %s", n, n > 0 ? SDL_GetAudioDriver(0) : "-");
  for (int i = 0; i < n; i++) LOG("smoke:   audio driver %d: %s", i, SDL_GetAudioDriver(i));

  SDL_SetHint(SDL_HINT_VIDEODRIVER, "dummy");
  if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER) != 0) {
    LOG("smoke: SDL_Init FAILED: %s", SDL_GetError());
    return;
  }
  LOG("smoke: init ok, video driver %s, audio driver %s",
      SDL_GetCurrentVideoDriver() ? SDL_GetCurrentVideoDriver() : "?",
      SDL_GetCurrentAudioDriver() ? SDL_GetCurrentAudioDriver() : "?");

  {
    SDL_Window *w = SDL_CreateWindow("dummy", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED,
                                     1280, 720, 0);
    LOG("smoke: dummy window %s", w ? "ok" : SDL_GetError());
    if (w) {
      SDL_Renderer *r = SDL_CreateRenderer(w, -1, SDL_RENDERER_SOFTWARE);
      LOG("smoke: dummy software renderer %s", r ? "ok" : SDL_GetError());
      if (r) {
        SDL_Texture *t = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, 256, 224);
        static uint32_t px[256 * 224];
        for (int y = 0; y < 224; y++) for (int x = 0; x < 256; x++) px[y*256+x] = 0xff000000u | (x << 8) | y;
        uint32_t t0 = SDL_GetTicks();
        for (int f = 0; f < 300; f++) {
          SDL_UpdateTexture(t, NULL, px, 256 * 4);
          SDL_RenderClear(r);
          SDL_RenderCopy(r, t, NULL, NULL);
          SDL_RenderPresent(r);
        }
        uint32_t t1 = SDL_GetTicks();
        LOG("smoke: dummy renderer 300 frames in %u ms", (unsigned)(t1 - t0));
        SDL_DestroyTexture(t);
        SDL_DestroyRenderer(r);
      }
      SDL_DestroyWindow(w);
    }
  }

  SDL_AudioSpec want, have;
  SDL_zero(want);
  want.freq = 44100; want.format = AUDIO_S16; want.channels = 2; want.samples = 1024;
  SDL_AudioDeviceID dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
  if (dev) {
    LOG("smoke: audio open %d Hz, %d ch, %d samples, fmt %#x", have.freq, have.channels, have.samples, have.format);
    SDL_PauseAudioDevice(dev, 0);
  } else {
    LOG("smoke: audio open FAILED: %s", SDL_GetError());
  }

  int joys = SDL_NumJoysticks();
  LOG("smoke: joysticks %d", joys);
  for (int i = 0; i < joys; i++) {
    const char *name = SDL_JoystickNameForIndex(i);
    int gc = SDL_IsGameController(i);
    LOG("smoke: joystick %d name '%s' controller=%d", i, name ? name : "?", gc);
    if (gc) {
      SDL_GameController *c = SDL_GameControllerOpen(i);
      LOG("smoke: controller %d open %s", i, c ? SDL_GameControllerName(c) : SDL_GetError());
      if (c) SDL_GameControllerClose(c);
    }
  }

  for (int i = 0; i < 120; i++) {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
      if (e.type == SDL_CONTROLLERBUTTONDOWN)
        LOG("smoke: pad button %d down", e.cbutton.button);
      if (e.type == SDL_CONTROLLERAXISMOTION)
        LOG("smoke: pad axis %d = %d", e.caxis.axis, e.caxis.value);
    }
    SDL_Delay(16);
  }
  /* Vulkan 2D presenter test: 256x224 animated test pattern at 4K for 6 s. */
  static SmwVk vk;
  if (smw_vk_present_init(&vk, 120, 1920, 1080) == 0) {
    static uint32_t fb[256 * 224];
    uint32_t t0 = SDL_GetTicks();
    int frames = 0;
    while (SDL_GetTicks() - t0 < 6000) {
      int64_t sx = (int64_t)(SDL_GetTicks() - t0) / 16 % 200;
      for (int y = 0; y < 224; y++)
        for (int x = 0; x < 256; x++) {
          uint32_t c = ((x / 32 + y / 32) & 1) ? 0xFF2040A0u : 0xFF40A0FFu;
          if (x >= sx && x < sx + 56 && y >= 80 && y < 136) c = 0xFFFFFFFFu;
          if (y == 0 || y == 223 || x == 0 || x == 255) c = 0xFF000000u;
          fb[y * 256 + x] = c;
        }
      int pr = smw_vk_present_frame(&vk, fb, 256, 224, 256 * 4, 1);
      if (pr != 0) { LOG("smoke: present returned %d (last %u)", pr, vk.last_result); break; }
      frames++;
    }
    uint32_t t1 = SDL_GetTicks();
    LOG("smoke: Vulkan presented %d frames in %u ms (%.1f fps) at %ux%u @ %u.%03u Hz",
        frames, (unsigned)(t1 - t0), (t1 > t0) ? frames * 1000.0 / (t1 - t0) : 0.0,
        vk.extent_w, vk.extent_h, vk.refresh_mhz / 1000, vk.refresh_mhz % 1000);
    smw_vk_present_destroy(&vk);
  } else {
    LOG("smoke: Vulkan presenter init FAILED");
  }

  LOG("smoke: done");
  if (dev) SDL_CloseAudioDevice(dev);
  SDL_Quit();
}
#endif
