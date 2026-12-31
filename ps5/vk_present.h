/* Minimal Vulkan 2D presenter for the PS5 build: a CPU ARGB8888 frame is
 * uploaded and nearest-neighbour scaled to a 4K (or display-native)
 * VK_KHR_display swapchain.  No shaders, no render passes: clear + blit. */
#ifndef SMW_VK_PRESENT_H
#define SMW_VK_PRESENT_H
#include <stdint.h>

typedef struct SmwVk {
  void *instance, *phys, *dev, *queue, *surface, *swapchain;
  void *images[8]; void *done[8]; void *acquired; void *fence; void *cmd; void *pool;
  void *src_img, *src_mem, *staging_buf, *staging_mem;
  uint32_t family, n_images, format, extent_w, extent_h, refresh_mhz;
  uint32_t has_high_refresh;  /* any offered mode is above 60 Hz */
  uint32_t max_w, max_h, staging_size;
  int ready;
  uint32_t last_result;
} SmwVk;

/* Initialise instance, physical device, VK_KHR_display surface + swapchain,
 * source image and staging buffer.  want_hz: 0 = highest offered refresh,
 * else prefer a mode near this refresh at the chosen resolution. */
int smw_vk_present_init(SmwVk *v, uint32_t want_hz, uint32_t want_w, uint32_t want_h);
/* Upload a width x height ARGB8888 frame (row pitch in bytes) and present it.
 * aspect: 0 = fill the screen, 1 = 4:3 fit, 2 = 8:7 fit (SNES pixel aspect). */
int smw_vk_present_frame(SmwVk *v, const void *pixels, int width, int height,
                         int pitch, int aspect);
void smw_vk_present_destroy(SmwVk *v);

#endif
