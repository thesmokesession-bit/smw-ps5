/* Minimal Vulkan 2D presenter for the PS5 Super Mario World port.
 *
 * The PPU produces a 256x224 (or wider) 32-bit ARGB frame on the CPU.  This
 * uploads it to a texture and blits it into a VK_KHR_display swapchain with
 * nearest filtering: no render pass, no shaders, no vertex buffers.  The
 * display mode is picked at 3840x2160 (the highest refresh unless asked). */
#include <vulkan/vulkan.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "vk_present.h"

#define MAXW 1024
#define MAXH 1024
#define MAX_IMAGES 8

static int has_ext(const VkExtensionProperties *e, uint32_t n, const char *name) {
  for (uint32_t i = 0; i < n; i++) if (!strcmp(e[i].extensionName, name)) return 1;
  return 0;
}

static int memtype(VkPhysicalDevice phys, uint32_t bits, VkMemoryPropertyFlags want, uint32_t *out) {
  VkPhysicalDeviceMemoryProperties mp;
  vkGetPhysicalDeviceMemoryProperties(phys, &mp);
  for (uint32_t i = 0; i < mp.memoryTypeCount; i++)
    if ((bits & (1u << i)) && (mp.memoryTypes[i].propertyFlags & want) == want) { *out = i; return 1; }
  return 0;
}

static void barrier(VkCommandBuffer cmd, VkImage img, VkImageLayout from, VkImageLayout to,
                    VkAccessFlags src_a, VkAccessFlags dst_a) {
  VkImageMemoryBarrier b;
  memset(&b, 0, sizeof b);
  b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
  b.srcAccessMask = src_a; b.dstAccessMask = dst_a;
  b.oldLayout = from; b.newLayout = to;
  b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  b.image = img;
  b.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
  b.subresourceRange.levelCount = 1; b.subresourceRange.layerCount = 1;
  vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                       0, 0, NULL, 0, NULL, 1, &b);
}

int smw_vk_present_init(SmwVk *v, uint32_t want_hz, uint32_t want_w, uint32_t want_h) {
  memset(v, 0, sizeof *v);
  VkApplicationInfo app; memset(&app, 0, sizeof app);
  app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
  app.pApplicationName = "SMW native PS5";
  app.apiVersion = VK_API_VERSION_1_1;

  VkExtensionProperties ie[128]; uint32_t nie = 128;
  if (vkEnumerateInstanceExtensionProperties(NULL, &nie, ie) < 0) nie = 0;
  const char *iext[4]; uint32_t nie_en = 0;
  if (has_ext(ie, nie, VK_KHR_SURFACE_EXTENSION_NAME)) iext[nie_en++] = VK_KHR_SURFACE_EXTENSION_NAME;
  if (has_ext(ie, nie, VK_KHR_DISPLAY_EXTENSION_NAME)) iext[nie_en++] = VK_KHR_DISPLAY_EXTENSION_NAME;
  VkInstanceCreateInfo ici; memset(&ici, 0, sizeof ici);
  ici.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
  ici.pApplicationInfo = &app;
  ici.enabledExtensionCount = nie_en;
  ici.ppEnabledExtensionNames = iext;
  VkResult r = vkCreateInstance(&ici, NULL, (VkInstance *)&v->instance);
  if (r != VK_SUCCESS) { fprintf(stderr, "[SMW-VK] vkCreateInstance %d\n", r); return -1; }

  uint32_t np = 8; VkPhysicalDevice devs[8];
  if (vkEnumeratePhysicalDevices((VkInstance)v->instance, &np, devs) < 0 || !np) {
    fprintf(stderr, "[SMW-VK] no Vulkan physical device\n"); return -1;
  }
  VkPhysicalDevice phys = devs[0];
  v->phys = phys;
  VkPhysicalDeviceProperties props; vkGetPhysicalDeviceProperties(phys, &props);
  fprintf(stderr, "[SMW-VK] device: %s (Vulkan %u.%u.%u)\n", props.deviceName,
          VK_VERSION_MAJOR(props.apiVersion), VK_VERSION_MINOR(props.apiVersion), VK_VERSION_PATCH(props.apiVersion));

  /* display + mode */
  uint32_t nd = 8; VkDisplayPropertiesKHR dp[8];
  if (vkGetPhysicalDeviceDisplayPropertiesKHR(phys, &nd, dp) < 0 || !nd) {
    fprintf(stderr, "[SMW-VK] no display\n"); return -1;
  }
  VkDisplayKHR disp = dp[0].display;
  uint32_t nm = 64; VkDisplayModePropertiesKHR mp[64];
  if (vkGetDisplayModePropertiesKHR(phys, disp, &nm, mp) < 0 || !nm) {
    fprintf(stderr, "[SMW-VK] no display modes\n"); return -1;
  }
  v->has_high_refresh = 0;
  for (uint32_t i = 0; i < nm; i++)
    if (mp[i].parameters.refreshRate > 61000) { v->has_high_refresh = 1; break; }
  if (!want_w || !want_h) { want_w = 3840; want_h = 2160; }
  fprintf(stderr, "[SMW-VK] display modes (%u):", nm);
  for (uint32_t i = 0; i < nm; i++)
    fprintf(stderr, " %ux%u@%u.%03u", mp[i].parameters.visibleRegion.width,
            mp[i].parameters.visibleRegion.height, mp[i].parameters.refreshRate / 1000,
            mp[i].parameters.refreshRate % 1000);
  fprintf(stderr, "\n");
  int best = -1; uint64_t best_area = 0; uint32_t best_hz = 0; int best_exact = 0;
  for (uint32_t i = 0; i < nm; i++) {
    VkExtent2D e = mp[i].parameters.visibleRegion;
    uint32_t hz = mp[i].parameters.refreshRate;
    int exact = e.width == want_w && e.height == want_h;
    uint64_t area = (uint64_t)e.width * e.height;
    int better = 0;
    if (best < 0) better = 1;
    else if (exact != best_exact) better = exact > best_exact;
    else if (want_hz) {
      int d_new = (int)hz - (int)(want_hz * 1000);
      int d_best = (int)best_hz - (int)(want_hz * 1000);
      if (d_new < 0) d_new = -d_new;
      if (d_best < 0) d_best = -d_best;
      if (d_new != d_best) better = d_new < d_best;
      else if (area != best_area) better = area > best_area;
    } else if (area != best_area) better = area > best_area;
    else if (hz > best_hz) better = 1;
    if (better) { best = (int)i; best_area = area; best_hz = hz; best_exact = exact; }
  }
  if (best < 0) { best = 0; best_hz = mp[0].parameters.refreshRate; }
  VkExtent2D mode_ext = mp[best].parameters.visibleRegion;
  fprintf(stderr, "[SMW-VK] display mode %ux%u @ %u.%03u Hz (of %u modes)\n",
          mode_ext.width, mode_ext.height, best_hz / 1000, best_hz % 1000, nm);

  uint32_t npl = 8; VkDisplayPlanePropertiesKHR pp[8];
  if (vkGetPhysicalDeviceDisplayPlanePropertiesKHR(phys, &npl, pp) < 0) return -1;
  int plane = -1;
  for (uint32_t i = 0; i < npl && plane < 0; i++) {
    uint32_t ns = 4; VkDisplayKHR sup[4];
    if (vkGetDisplayPlaneSupportedDisplaysKHR(phys, i, &ns, sup) < 0) continue;
    for (uint32_t k = 0; k < ns; k++) if (sup[k] == disp) { plane = (int)i; break; }
  }
  if (plane < 0) { fprintf(stderr, "[SMW-VK] no display plane\n"); return -1; }

  VkDisplaySurfaceCreateInfoKHR ds; memset(&ds, 0, sizeof ds);
  ds.sType = VK_STRUCTURE_TYPE_DISPLAY_SURFACE_CREATE_INFO_KHR;
  ds.displayMode = mp[best].displayMode;
  ds.planeIndex = (uint32_t)plane;
  ds.planeStackIndex = pp[plane].currentStackIndex;
  ds.transform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;
  ds.globalAlpha = 1.0f;
  ds.alphaMode = VK_DISPLAY_PLANE_ALPHA_OPAQUE_BIT_KHR;
  ds.imageExtent = mode_ext;
  r = vkCreateDisplayPlaneSurfaceKHR((VkInstance)v->instance, &ds, NULL, (VkSurfaceKHR *)&v->surface);
  if (r != VK_SUCCESS) { fprintf(stderr, "[SMW-VK] vkCreateDisplayPlaneSurfaceKHR %d\n", r); return -1; }

  /* queue family with graphics + present */
  uint32_t qn = 0; vkGetPhysicalDeviceQueueFamilyProperties(phys, &qn, NULL);
  if (qn > 32) qn = 32;
  VkQueueFamilyProperties qf[32]; vkGetPhysicalDeviceQueueFamilyProperties(phys, &qn, qf);
  int fam = -1;
  for (uint32_t i = 0; i < qn; i++) {
    VkBool32 sup = VK_FALSE;
    if (!(qf[i].queueFlags & VK_QUEUE_GRAPHICS_BIT)) continue;
    vkGetPhysicalDeviceSurfaceSupportKHR(phys, i, (VkSurfaceKHR)v->surface, &sup);
    if (sup) { fam = (int)i; break; }
  }
  if (fam < 0) { fprintf(stderr, "[SMW-VK] no graphics+present queue\n"); return -1; }
  v->family = (uint32_t)fam;

  VkExtensionProperties de[512]; uint32_t nde = 512;
  if (vkEnumerateDeviceExtensionProperties(phys, NULL, &nde, de) < 0) nde = 0;
  if (!has_ext(de, nde, VK_KHR_SWAPCHAIN_EXTENSION_NAME)) {
    fprintf(stderr, "[SMW-VK] no VK_KHR_swapchain\n"); return -1;
  }
  float prio = 1.0f;
  VkDeviceQueueCreateInfo qci; memset(&qci, 0, sizeof qci);
  qci.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
  qci.queueFamilyIndex = (uint32_t)fam; qci.queueCount = 1; qci.pQueuePriorities = &prio;
  const char *dext[] = { VK_KHR_SWAPCHAIN_EXTENSION_NAME };
  VkDeviceCreateInfo dci; memset(&dci, 0, sizeof dci);
  dci.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
  dci.queueCreateInfoCount = 1; dci.pQueueCreateInfos = &qci;
  dci.enabledExtensionCount = 1; dci.ppEnabledExtensionNames = dext;
  r = vkCreateDevice(phys, &dci, NULL, (VkDevice *)&v->dev);
  if (r != VK_SUCCESS) { fprintf(stderr, "[SMW-VK] vkCreateDevice %d\n", r); return -1; }
  vkGetDeviceQueue((VkDevice)v->dev, (uint32_t)fam, 0, (VkQueue *)&v->queue);

  VkCommandPoolCreateInfo pci; memset(&pci, 0, sizeof pci);
  pci.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
  pci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
  pci.queueFamilyIndex = (uint32_t)fam;
  r = vkCreateCommandPool((VkDevice)v->dev, &pci, NULL, (VkCommandPool *)&v->pool);
  if (r != VK_SUCCESS) return -1;

  VkSurfaceCapabilitiesKHR caps;
  vkGetPhysicalDeviceSurfaceCapabilitiesKHR(phys, (VkSurfaceKHR)v->surface, &caps);
  VkExtent2D ext = caps.currentExtent;
  if (ext.width == 0xFFFFFFFFu) { ext.width = mode_ext.width; ext.height = mode_ext.height; }

  VkSurfaceFormatKHR fmts[32]; uint32_t nf = 32;
  vkGetPhysicalDeviceSurfaceFormatsKHR(phys, (VkSurfaceKHR)v->surface, &nf, fmts);
  VkSurfaceFormatKHR sf = nf ? fmts[0] : (VkSurfaceFormatKHR){VK_FORMAT_B8G8R8A8_UNORM, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR};
  for (uint32_t i = 0; i < nf; i++) {
    if (fmts[i].format == VK_FORMAT_B8G8R8A8_UNORM || fmts[i].format == VK_FORMAT_R8G8B8A8_UNORM) { sf = fmts[i]; break; }
  }
  uint32_t count = caps.minImageCount + 1;
  if (caps.maxImageCount && count > caps.maxImageCount) count = caps.maxImageCount;
  if (count > MAX_IMAGES) count = MAX_IMAGES;

  VkSwapchainCreateInfoKHR si; memset(&si, 0, sizeof si);
  si.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
  si.surface = (VkSurfaceKHR)v->surface;
  si.minImageCount = count;
  si.imageFormat = sf.format; si.imageColorSpace = sf.colorSpace;
  si.imageExtent = ext; si.imageArrayLayers = 1;
  si.imageUsage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
  si.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
  si.preTransform = (caps.supportedTransforms & VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR)
                  ? VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR : caps.currentTransform;
  si.compositeAlpha = (caps.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR)
                    ? VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR
                    : (VkCompositeAlphaFlagBitsKHR)(caps.supportedCompositeAlpha & (uint32_t)-(int32_t)caps.supportedCompositeAlpha);
  si.presentMode = VK_PRESENT_MODE_FIFO_KHR;
  si.clipped = VK_TRUE;
  r = vkCreateSwapchainKHR((VkDevice)v->dev, &si, NULL, (VkSwapchainKHR *)&v->swapchain);
  if (r != VK_SUCCESS) { fprintf(stderr, "[SMW-VK] vkCreateSwapchainKHR %d\n", r); return -1; }
  v->format = sf.format; v->extent_w = ext.width; v->extent_h = ext.height; v->refresh_mhz = best_hz;
  v->n_images = MAX_IMAGES;
  r = vkGetSwapchainImagesKHR((VkDevice)v->dev, (VkSwapchainKHR)v->swapchain, &v->n_images, (VkImage *)v->images);
  if (r != VK_SUCCESS) return -1;
  fprintf(stderr, "[SMW-VK] swapchain %ux%u, %u images, format %d\n", ext.width, ext.height, v->n_images, sf.format);

  VkSemaphoreCreateInfo sci; memset(&sci, 0, sizeof sci);
  sci.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
  VkFenceCreateInfo fci; memset(&fci, 0, sizeof fci);
  fci.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO; fci.flags = VK_FENCE_CREATE_SIGNALED_BIT;
  if (vkCreateSemaphore((VkDevice)v->dev, &sci, NULL, (VkSemaphore *)&v->acquired) != VK_SUCCESS) return -1;
  if (vkCreateFence((VkDevice)v->dev, &fci, NULL, (VkFence *)&v->fence) != VK_SUCCESS) return -1;
  for (uint32_t i = 0; i < v->n_images; i++)
    if (vkCreateSemaphore((VkDevice)v->dev, &sci, NULL, (VkSemaphore *)&v->done[i]) != VK_SUCCESS) return -1;
  VkCommandBufferAllocateInfo cai; memset(&cai, 0, sizeof cai);
  cai.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
  cai.commandPool = (VkCommandPool)v->pool; cai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY; cai.commandBufferCount = 1;
  if (vkAllocateCommandBuffers((VkDevice)v->dev, &cai, (VkCommandBuffer *)&v->cmd) != VK_SUCCESS) return -1;

  /* source image */
  VkImageCreateInfo ici2; memset(&ici2, 0, sizeof ici2);
  ici2.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
  ici2.imageType = VK_IMAGE_TYPE_2D; ici2.format = VK_FORMAT_B8G8R8A8_UNORM;
  ici2.extent.width = MAXW; ici2.extent.height = MAXH; ici2.extent.depth = 1;
  ici2.mipLevels = 1; ici2.arrayLayers = 1; ici2.samples = VK_SAMPLE_COUNT_1_BIT;
  ici2.tiling = VK_IMAGE_TILING_OPTIMAL;
  ici2.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
  ici2.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
  r = vkCreateImage((VkDevice)v->dev, &ici2, NULL, (VkImage *)&v->src_img);
  if (r != VK_SUCCESS) { fprintf(stderr, "[SMW-VK] src image %d\n", r); return -1; }
  VkMemoryRequirements mr; vkGetImageMemoryRequirements((VkDevice)v->dev, (VkImage)v->src_img, &mr);
  uint32_t mt = 0;
  if (!memtype(phys, mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, &mt)) return -1;
  VkMemoryAllocateInfo mai; memset(&mai, 0, sizeof mai);
  mai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO; mai.allocationSize = mr.size; mai.memoryTypeIndex = mt;
  if (vkAllocateMemory((VkDevice)v->dev, &mai, NULL, (VkDeviceMemory *)&v->src_mem) != VK_SUCCESS) return -1;
  if (vkBindImageMemory((VkDevice)v->dev, (VkImage)v->src_img, (VkDeviceMemory)v->src_mem, 0) != VK_SUCCESS) return -1;

  /* staging buffer */
  v->staging_size = MAXW * MAXH * 4;
  VkBufferCreateInfo bci; memset(&bci, 0, sizeof bci);
  bci.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
  bci.size = v->staging_size; bci.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT; bci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
  if (vkCreateBuffer((VkDevice)v->dev, &bci, NULL, (VkBuffer *)&v->staging_buf) != VK_SUCCESS) return -1;
  vkGetBufferMemoryRequirements((VkDevice)v->dev, (VkBuffer)v->staging_buf, &mr);
  if (!memtype(phys, mr.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, &mt)) return -1;
  mai.allocationSize = mr.size; mai.memoryTypeIndex = mt;
  if (vkAllocateMemory((VkDevice)v->dev, &mai, NULL, (VkDeviceMemory *)&v->staging_mem) != VK_SUCCESS) return -1;
  if (vkBindBufferMemory((VkDevice)v->dev, (VkBuffer)v->staging_buf, (VkDeviceMemory)v->staging_mem, 0) != VK_SUCCESS) return -1;

  v->max_w = MAXW; v->max_h = MAXH; v->ready = 1;
  fprintf(stderr, "[SMW-VK] presenter ready\n");
  return 0;
}

int smw_vk_present_frame(SmwVk *v, const void *pixels, int width, int height, int pitch, int aspect) {
  if (!v->ready || width <= 0 || height <= 0 || (uint32_t)width > v->max_w || (uint32_t)height > v->max_h)
    return -1;
  VkResult r = vkWaitForFences((VkDevice)v->dev, 1, (VkFence *)&v->fence, VK_TRUE, UINT64_MAX);
  if (r != VK_SUCCESS) return -1;
  uint32_t idx = 0;
  r = vkAcquireNextImageKHR((VkDevice)v->dev, (VkSwapchainKHR)v->swapchain, UINT64_MAX,
                            (VkSemaphore)v->acquired, VK_NULL_HANDLE, &idx);
  if (r == VK_ERROR_OUT_OF_DATE_KHR || r == VK_SUBOPTIMAL_KHR) { v->last_result = (uint32_t)r; return -2; }
  if (r != VK_SUCCESS) { v->last_result = (uint32_t)r; return -1; }

  /* upload rows to the staging buffer */
  uint8_t *map = NULL;
  if (vkMapMemory((VkDevice)v->dev, (VkDeviceMemory)v->staging_mem, 0, (VkDeviceSize)width * height * 4, 0, (void **)&map) != VK_SUCCESS)
    return -1;
  for (int y = 0; y < height; y++)
    memcpy(map + (size_t)y * width * 4, (const uint8_t *)pixels + (size_t)y * pitch, (size_t)width * 4);
  vkUnmapMemory((VkDevice)v->dev, (VkDeviceMemory)v->staging_mem);

  VkCommandBuffer cmd = (VkCommandBuffer)v->cmd;
  vkResetCommandBuffer(cmd, 0);
  VkCommandBufferBeginInfo bi; memset(&bi, 0, sizeof bi);
  bi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
  bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  vkBeginCommandBuffer(cmd, &bi);

  barrier(cmd, (VkImage)v->src_img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
          0, VK_ACCESS_TRANSFER_WRITE_BIT);
  VkBufferImageCopy reg; memset(&reg, 0, sizeof reg);
  reg.bufferRowLength = (uint32_t)width; reg.bufferImageHeight = (uint32_t)height;
  reg.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
  reg.imageSubresource.layerCount = 1;
  reg.imageExtent.width = (uint32_t)width; reg.imageExtent.height = (uint32_t)height; reg.imageExtent.depth = 1;
  vkCmdCopyBufferToImage(cmd, (VkBuffer)v->staging_buf, (VkImage)v->src_img,
                         VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &reg);
  barrier(cmd, (VkImage)v->src_img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
          VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT);

  VkImage dst = (VkImage)v->images[idx];
  barrier(cmd, dst, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
          0, VK_ACCESS_TRANSFER_WRITE_BIT);
  VkClearColorValue black; memset(&black, 0, sizeof black); black.float32[3] = 1.0f;
  VkImageSubresourceRange rng = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
  vkCmdClearColorImage(cmd, dst, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &black, 1, &rng);
  barrier(cmd, dst, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
          VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_TRANSFER_WRITE_BIT);

  /* destination rect */
  int32_t dx = 0, dy = 0, dw = (int32_t)v->extent_w, dh = (int32_t)v->extent_h;
  if (aspect == 1) { /* 4:3 */
    dh = (int32_t)v->extent_h; dw = dh * 4 / 3;
    if (dw > (int32_t)v->extent_w) { dw = (int32_t)v->extent_w; dh = dw * 3 / 4; }
    dx = ((int32_t)v->extent_w - dw) / 2; dy = ((int32_t)v->extent_h - dh) / 2;
  } else if (aspect == 2) { /* 8:7 (square SNES pixels) */
    int32_t h1 = (int32_t)v->extent_h, w1 = h1 * 8 / 7;
    if (w1 > (int32_t)v->extent_w) { w1 = (int32_t)v->extent_w; h1 = w1 * 7 / 8; }
    dw = w1; dh = h1; dx = ((int32_t)v->extent_w - dw) / 2; dy = ((int32_t)v->extent_h - dh) / 2;
  }
  VkImageBlit bl; memset(&bl, 0, sizeof bl);
  bl.srcSubresource.aspectMask = bl.dstSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
  bl.srcSubresource.layerCount = bl.dstSubresource.layerCount = 1;
  bl.srcOffsets[1].x = width; bl.srcOffsets[1].y = height; bl.srcOffsets[1].z = 1;
  bl.dstOffsets[0].x = dx; bl.dstOffsets[0].y = dy; bl.dstOffsets[0].z = 0;
  bl.dstOffsets[1].x = dx + dw; bl.dstOffsets[1].y = dy + dh; bl.dstOffsets[1].z = 1;
  vkCmdBlitImage(cmd, (VkImage)v->src_img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, dst,
                 VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &bl, VK_FILTER_NEAREST);
  barrier(cmd, dst, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
          VK_ACCESS_TRANSFER_WRITE_BIT, 0);
  vkEndCommandBuffer(cmd);

  VkPipelineStageFlags ws = VK_PIPELINE_STAGE_TRANSFER_BIT;
  VkSubmitInfo si; memset(&si, 0, sizeof si);
  si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
  si.waitSemaphoreCount = 1; si.pWaitSemaphores = (VkSemaphore *)&v->acquired; si.pWaitDstStageMask = &ws;
  si.commandBufferCount = 1; si.pCommandBuffers = &cmd;
  si.signalSemaphoreCount = 1; si.pSignalSemaphores = (VkSemaphore *)&v->done[idx];
  vkResetFences((VkDevice)v->dev, 1, (VkFence *)&v->fence);
  r = vkQueueSubmit((VkQueue)v->queue, 1, &si, (VkFence)v->fence);
  if (r != VK_SUCCESS) { v->last_result = (uint32_t)r; return -1; }

  VkPresentInfoKHR pi; memset(&pi, 0, sizeof pi);
  pi.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
  pi.waitSemaphoreCount = 1; pi.pWaitSemaphores = (VkSemaphore *)&v->done[idx];
  pi.swapchainCount = 1; pi.pSwapchains = (VkSwapchainKHR *)&v->swapchain; pi.pImageIndices = &idx;
  r = vkQueuePresentKHR((VkQueue)v->queue, &pi);
  v->last_result = (uint32_t)r;
  if (r == VK_ERROR_OUT_OF_DATE_KHR || r == VK_SUBOPTIMAL_KHR) return -2;
  return r == VK_SUCCESS ? 0 : -1;
}

void smw_vk_present_destroy(SmwVk *v) {
  if (!v->ready) return;
  vkDeviceWaitIdle((VkDevice)v->dev);
  v->ready = 0;
}
