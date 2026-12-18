/* FullDex: from PokeDaisy 1.7.2-beta.1 (linux/hw_vk.c), GNU GPL v3. */
/* A Vulkan context for a libretro core that draws with Vulkan (the 3DS core, Azahar's), read back into the host's own
 * frame texture as hw_frame does for Dolphin's OpenGL: the menu, the status bar and the library stay as they are.
 *
 * The Vulkan library is loaded, never linked: MoltenVK beside the app on a Mac (its Frameworks folder: Metal under
 * Vulkan's names), the system's loader elsewhere (libvulkan.so.1, vulkan-1.dll). The core picks and makes the device
 * through its negotiation interface; this host makes the instance, hands the core the interface, and after each frame
 * copies the image the core set into a buffer it can read. Azahar submits its own work under lock_queue / unlock_queue
 * and sets an image in SHADER_READ_ONLY layout with no semaphores; the copy goes on the same queue after it, so the
 * queue's order is the only wait needed. docs/plans/macos-port.md's phase 2. */
#define VK_NO_PROTOTYPES
#include "hw_vk.h"

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "libretro_vulkan.h"

/* FullDex: its messages into FullDex's log (hwvk_log_file), else stderr */
FILE *hwvk_log_file = NULL;
static FILE *hwvk_out(void) { if (hwvk_log_file) fflush(hwvk_log_file); return hwvk_log_file ? hwvk_log_file : stderr; }
#ifdef _WIN32
#include "win32_dl.h"
#else
#include <dlfcn.h>
#endif

static void *lib;
static PFN_vkGetInstanceProcAddr gipa;
static VkInstance instance;
static VkPhysicalDevice gpu;
static VkDevice device;
static VkQueue queue;
static uint32_t queueFamily;
static struct retro_hw_render_callback render;
static const struct retro_hw_render_context_negotiation_interface_vulkan *negotiation;
static struct retro_hw_render_interface_vulkan iface;
static bool started, coreDevice;
static SDL_mutex *queueLock;

// The image the core set for this frame, and what it asked to have waited on / submitted / signalled with it.
static struct retro_vulkan_image image;
static bool haveImage;
static VkSemaphore waitSems[8];
static uint32_t waitSemN;
static VkCommandBuffer coreCmds[8];
static uint32_t coreCmdN;
static VkSemaphore signalSem;

// The read back.
static VkCommandPool pool;
static VkCommandBuffer cmd;
static VkFence fence;
static VkBuffer buffer;
static VkDeviceMemory memory;
static VkDeviceSize bufferSize;
static void *mapped;
static uint32_t *pixels;
static size_t pixelsCap;

#define VKFN(name) static PFN_##name p_##name
VKFN(vkCreateInstance);
VKFN(vkEnumerateInstanceExtensionProperties);
VKFN(vkDestroyInstance);
VKFN(vkEnumeratePhysicalDevices);
VKFN(vkGetPhysicalDeviceProperties);
VKFN(vkGetPhysicalDeviceQueueFamilyProperties);
VKFN(vkGetPhysicalDeviceMemoryProperties);
VKFN(vkCreateDevice);
VKFN(vkDestroyDevice);
VKFN(vkGetDeviceProcAddr);
VKFN(vkGetDeviceQueue);
VKFN(vkDeviceWaitIdle);
VKFN(vkCreateCommandPool);
VKFN(vkDestroyCommandPool);
VKFN(vkAllocateCommandBuffers);
VKFN(vkBeginCommandBuffer);
VKFN(vkEndCommandBuffer);
VKFN(vkResetCommandBuffer);
VKFN(vkCmdPipelineBarrier);
VKFN(vkCmdCopyImageToBuffer);
VKFN(vkQueueSubmit);
VKFN(vkCreateFence);
VKFN(vkDestroyFence);
VKFN(vkWaitForFences);
VKFN(vkResetFences);
VKFN(vkCreateBuffer);
VKFN(vkDestroyBuffer);
VKFN(vkGetBufferMemoryRequirements);
VKFN(vkAllocateMemory);
VKFN(vkFreeMemory);
VKFN(vkBindBufferMemory);
VKFN(vkMapMemory);
VKFN(vkUnmapMemory);

static void *lib_open(const char *dir) {
  char path[4096];
  const char *env = getenv("POCKET_VULKAN_LIB");
  if (env && *env)
    return dlopen(env, RTLD_NOW | RTLD_LOCAL);
#if defined(__APPLE__)
  static const char *const names[] = {"libMoltenVK.dylib", "libvulkan.1.dylib"};
#elif defined(_WIN32)
  static const char *const names[] = {"vulkan-1.dll"};
#else
  static const char *const names[] = {"libvulkan.so.1", "libvulkan.so"};
#endif
  for (size_t i = 0; i < sizeof names / sizeof *names; i++) {
    void *h = NULL;
    if (dir && *dir) {
      snprintf(path, sizeof path, "%s/%s", dir, names[i]);
      h = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    }
    if (!h)
      h = dlopen(names[i], RTLD_NOW | RTLD_LOCAL);
    if (h)
      return h;
  }
  return NULL;
}

bool hwvk_load(const char *libDir) {
  if (gipa)
    return true;
  lib = lib_open(libDir);
  if (!lib) {
    fprintf(hwvk_out(), "Vulkan: no Vulkan library\n");
    return false;
  }
  void *p = dlsym(lib, "vkGetInstanceProcAddr");
  memcpy(&gipa, &p, sizeof p);
  if (!gipa) {
    fprintf(hwvk_out(), "Vulkan: no vkGetInstanceProcAddr\n");
    dlclose(lib);
    lib = NULL;
    return false;
  }
  return true;
}

bool hwvk_set_render(struct retro_hw_render_callback *cb, const char *libDir) {
  if (!cb || cb->context_type != RETRO_HW_CONTEXT_VULKAN || !hwvk_load(libDir))
    return false;
  render = *cb;
  // The core reads frames as images, never through a GL framebuffer.
  cb->get_current_framebuffer = NULL;
  cb->get_proc_address = NULL;
  return true;
}

void hwvk_set_negotiation(const void *iface_) {
  const struct retro_hw_render_context_negotiation_interface_vulkan *n = iface_;
  negotiation = n && n->interface_type == RETRO_HW_RENDER_CONTEXT_NEGOTIATION_INTERFACE_VULKAN ? n : NULL;
}

// ---- the interface the core calls ----
static void set_image(void *handle, const struct retro_vulkan_image *img, uint32_t n, const VkSemaphore *sems,
                      uint32_t srcFamily) {
  (void)handle;
  (void)srcFamily;
  if (!img) {
    haveImage = false;
    return;
  }
  image = *img;
  haveImage = true;
  waitSemN = 0;
  for (uint32_t i = 0; i < n && sems && waitSemN < 8; i++)
    waitSems[waitSemN++] = sems[i];
}
static uint32_t get_sync_index(void *handle) {
  (void)handle;
  return 0; // every frame is read back before the next starts: one set of resources is enough
}
static uint32_t get_sync_index_mask(void *handle) {
  (void)handle;
  return 1;
}
static void set_command_buffers(void *handle, uint32_t n, const VkCommandBuffer *cmds) {
  (void)handle;
  coreCmdN = 0;
  for (uint32_t i = 0; i < n && cmds && coreCmdN < 8; i++)
    coreCmds[coreCmdN++] = cmds[i];
}
static void wait_sync_index(void *handle) {
  (void)handle; // nothing of the last frame is still running: hwvk_frame waited for it
}
static void lock_queue(void *handle) {
  (void)handle;
  SDL_LockMutex(queueLock);
}
static void unlock_queue(void *handle) {
  (void)handle;
  SDL_UnlockMutex(queueLock);
}
static void set_signal_semaphore(void *handle, VkSemaphore sem) {
  (void)handle;
  signalSem = sem;
}

#define LOADI(name) (p_##name = (PFN_##name)gipa(instance, #name))
#define LOADD(name) (p_##name = (PFN_##name)p_vkGetDeviceProcAddr(device, #name))

static bool has_ext(const VkExtensionProperties *list, uint32_t n, const char *name) {
  for (uint32_t i = 0; i < n; i++)
    if (!strcmp(list[i].extensionName, name))
      return true;
  return false;
}

static bool make_instance(void) {
  LOADI(vkCreateInstance);
  LOADI(vkEnumerateInstanceExtensionProperties);
  if (!p_vkCreateInstance || !p_vkEnumerateInstanceExtensionProperties)
    return false;
  VkApplicationInfo app = {VK_STRUCTURE_TYPE_APPLICATION_INFO, NULL, "PokeDaisy", 1, "PokeDaisy", 1, VK_API_VERSION_1_1};
  const VkApplicationInfo *coreApp = negotiation && negotiation->get_application_info ? negotiation->get_application_info() : NULL;
  if (coreApp) {
    app = *coreApp;
    if (app.apiVersion < VK_API_VERSION_1_1)
      app.apiVersion = VK_API_VERSION_1_1;
    /* FullDex: a desktop instance at 1.3 where the driver has it, so the core's 1.2 functions (timeline semaphores)
       come through the instance */
    if (getenv("FULLDEX_VK_API11") == NULL)
      app.apiVersion = VK_API_VERSION_1_3;
  }
  uint32_t n = 0;
  p_vkEnumerateInstanceExtensionProperties(NULL, &n, NULL);
  VkExtensionProperties *exts = calloc(n ? n : 1, sizeof *exts);
  if (!exts)
    return false;
  p_vkEnumerateInstanceExtensionProperties(NULL, &n, exts);
  const char *want[4];
  uint32_t wantN = 0;
  VkInstanceCreateFlags flags = 0;
  // Through the Khronos loader on a Mac, MoltenVK is a portability driver the loader hides unless asked for.
  if (has_ext(exts, n, "VK_KHR_portability_enumeration")) {
    want[wantN++] = "VK_KHR_portability_enumeration";
    flags |= 0x00000001; // VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR
  }
  if (has_ext(exts, n, VK_KHR_GET_PHYSICAL_DEVICE_PROPERTIES_2_EXTENSION_NAME))
    want[wantN++] = VK_KHR_GET_PHYSICAL_DEVICE_PROPERTIES_2_EXTENSION_NAME;
  free(exts);
  VkInstanceCreateInfo info = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, NULL, flags, &app, 0, NULL, wantN, want};
  VkResult r = p_vkCreateInstance(&info, NULL, &instance);
  if (r != VK_SUCCESS) {
    fprintf(hwvk_out(), "Vulkan: vkCreateInstance %d\n", (int)r);
    instance = VK_NULL_HANDLE;
    return false;
  }
  LOADI(vkDestroyInstance);
  LOADI(vkEnumeratePhysicalDevices);
  LOADI(vkGetPhysicalDeviceProperties);
  LOADI(vkGetPhysicalDeviceQueueFamilyProperties);
  LOADI(vkGetPhysicalDeviceMemoryProperties);
  LOADI(vkCreateDevice);
  LOADI(vkGetDeviceProcAddr);
  return p_vkEnumeratePhysicalDevices && p_vkGetPhysicalDeviceProperties && p_vkGetPhysicalDeviceQueueFamilyProperties &&
         p_vkGetPhysicalDeviceMemoryProperties && p_vkCreateDevice && p_vkGetDeviceProcAddr && p_vkDestroyInstance;
}

static bool pick_gpu(void) {
  uint32_t n = 0;
  if (p_vkEnumeratePhysicalDevices(instance, &n, NULL) != VK_SUCCESS || !n) {
    fprintf(hwvk_out(), "Vulkan: no GPU\n");
    return false;
  }
  VkPhysicalDevice list[8];
  if (n > 8)
    n = 8;
  p_vkEnumeratePhysicalDevices(instance, &n, list);
  // A discrete GPU, then an integrated one, then whatever is first (a software one last).
  int best = -1, bestRank = -1;
  for (uint32_t i = 0; i < n; i++) {
    VkPhysicalDeviceProperties props;
    p_vkGetPhysicalDeviceProperties(list[i], &props);
    int rank = props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU     ? 3
               : props.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? 2
               : props.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU            ? 0
                                                                            : 1;
    if (rank > bestRank) {
      best = (int)i;
      bestRank = rank;
    }
  }
  gpu = list[best];
  VkPhysicalDeviceProperties props;
  p_vkGetPhysicalDeviceProperties(gpu, &props);
  // VK_VERSION_*, not VK_API_VERSION_*: the TrimUI SDK's Vulkan header is 1.1.86, before those.
  fprintf(hwvk_out(), "Vulkan: %s (API %u.%u)\n", props.deviceName, VK_VERSION_MAJOR(props.apiVersion),
          VK_VERSION_MINOR(props.apiVersion));
  return true;
}

// The core didn't make a device: one graphics queue, the swapchain extension off (nothing is presented here).
static bool own_device(void) {
  uint32_t n = 0;
  p_vkGetPhysicalDeviceQueueFamilyProperties(gpu, &n, NULL);
  VkQueueFamilyProperties fams[16];
  if (n > 16)
    n = 16;
  p_vkGetPhysicalDeviceQueueFamilyProperties(gpu, &n, fams);
  uint32_t fam = UINT32_MAX;
  for (uint32_t i = 0; i < n && fam == UINT32_MAX; i++)
    if ((fams[i].queueFlags & (VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT)) == (VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT))
      fam = i;
  if (fam == UINT32_MAX)
    return false;
  float prio = 1.0f;
  VkDeviceQueueCreateInfo q = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, NULL, 0, fam, 1, &prio};
  VkDeviceCreateInfo info = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, NULL, 0, 1, &q, 0, NULL, 0, NULL, NULL};
  if (p_vkCreateDevice(gpu, &info, NULL, &device) != VK_SUCCESS)
    return false;
  queueFamily = fam;
  PFN_vkGetDeviceQueue getQueue = (PFN_vkGetDeviceQueue)p_vkGetDeviceProcAddr(device, "vkGetDeviceQueue");
  getQueue(device, fam, 0, &queue);
  return true;
}

static bool device_functions(void) {
  LOADD(vkGetDeviceQueue);
  LOADD(vkDestroyDevice);
  LOADD(vkDeviceWaitIdle);
  LOADD(vkCreateCommandPool);
  LOADD(vkDestroyCommandPool);
  LOADD(vkAllocateCommandBuffers);
  LOADD(vkBeginCommandBuffer);
  LOADD(vkEndCommandBuffer);
  LOADD(vkResetCommandBuffer);
  LOADD(vkCmdPipelineBarrier);
  LOADD(vkCmdCopyImageToBuffer);
  LOADD(vkQueueSubmit);
  LOADD(vkCreateFence);
  LOADD(vkDestroyFence);
  LOADD(vkWaitForFences);
  LOADD(vkResetFences);
  LOADD(vkCreateBuffer);
  LOADD(vkDestroyBuffer);
  LOADD(vkGetBufferMemoryRequirements);
  LOADD(vkAllocateMemory);
  LOADD(vkFreeMemory);
  LOADD(vkBindBufferMemory);
  LOADD(vkMapMemory);
  LOADD(vkUnmapMemory);
  return p_vkDestroyDevice && p_vkDeviceWaitIdle && p_vkCreateCommandPool && p_vkDestroyCommandPool &&
         p_vkAllocateCommandBuffers && p_vkBeginCommandBuffer && p_vkEndCommandBuffer && p_vkResetCommandBuffer &&
         p_vkCmdPipelineBarrier && p_vkCmdCopyImageToBuffer && p_vkQueueSubmit && p_vkCreateFence && p_vkDestroyFence &&
         p_vkWaitForFences && p_vkResetFences && p_vkCreateBuffer && p_vkDestroyBuffer && p_vkGetBufferMemoryRequirements &&
         p_vkAllocateMemory && p_vkFreeMemory && p_vkBindBufferMemory && p_vkMapMemory && p_vkUnmapMemory;
}

bool hwvk_start(void) {
  if (started)
    return true;
  if (!gipa || !render.context_reset)
    return false;
  if (!queueLock)
    queueLock = SDL_CreateMutex();
  if (!make_instance() || !pick_gpu())
    goto fail;
  coreDevice = false;
  if (negotiation && negotiation->create_device) {
    struct retro_vulkan_context ctx;
    memset(&ctx, 0, sizeof ctx);
    if (negotiation->create_device(&ctx, instance, gpu, VK_NULL_HANDLE, gipa, NULL, 0, NULL, 0, NULL)) {
      gpu = ctx.gpu;
      device = ctx.device;
      queue = ctx.queue;
      queueFamily = ctx.queue_family_index;
      coreDevice = true;
    }
  }
  if (!coreDevice && !own_device()) {
    fprintf(hwvk_out(), "Vulkan: no device\n");
    goto fail;
  }
  if (!device_functions())
    goto fail;
  VkCommandPoolCreateInfo poolInfo = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, NULL,
                                      VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, queueFamily};
  VkFenceCreateInfo fenceInfo = {VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, NULL, 0};
  if (p_vkCreateCommandPool(device, &poolInfo, NULL, &pool) != VK_SUCCESS ||
      p_vkCreateFence(device, &fenceInfo, NULL, &fence) != VK_SUCCESS)
    goto fail;
  VkCommandBufferAllocateInfo alloc = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, NULL, pool,
                                       VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1};
  if (p_vkAllocateCommandBuffers(device, &alloc, &cmd) != VK_SUCCESS)
    goto fail;

  memset(&iface, 0, sizeof iface);
  iface.interface_type = RETRO_HW_RENDER_INTERFACE_VULKAN;
  iface.interface_version = RETRO_HW_RENDER_INTERFACE_VULKAN_VERSION;
  iface.handle = &iface;
  iface.instance = instance;
  iface.gpu = gpu;
  iface.device = device;
  iface.get_device_proc_addr = p_vkGetDeviceProcAddr;
  iface.get_instance_proc_addr = gipa;
  iface.queue = queue;
  iface.queue_index = queueFamily;
  iface.set_image = set_image;
  iface.get_sync_index = get_sync_index;
  iface.get_sync_index_mask = get_sync_index_mask;
  iface.set_command_buffers = set_command_buffers;
  iface.wait_sync_index = wait_sync_index;
  iface.lock_queue = lock_queue;
  iface.unlock_queue = unlock_queue;
  iface.set_signal_semaphore = set_signal_semaphore;
  started = true;
  haveImage = false;
  render.context_reset();
  fprintf(hwvk_out(), "Vulkan: ready\n");
  return true;
fail:
  hwvk_stop();
  return false;
}

const void *hwvk_interface(void) { return started ? &iface : NULL; }
bool hwvk_on(void) { return started; }

static uint32_t memory_type(uint32_t bits, VkMemoryPropertyFlags want) {
  VkPhysicalDeviceMemoryProperties props;
  p_vkGetPhysicalDeviceMemoryProperties(gpu, &props);
  for (uint32_t i = 0; i < props.memoryTypeCount; i++)
    if ((bits & (1u << i)) && (props.memoryTypes[i].propertyFlags & want) == want)
      return i;
  return UINT32_MAX;
}

static bool readback_buffer(VkDeviceSize size) {
  if (buffer && size <= bufferSize)
    return true;
  if (buffer) {
    p_vkUnmapMemory(device, memory);
    p_vkDestroyBuffer(device, buffer, NULL);
    p_vkFreeMemory(device, memory, NULL);
    buffer = VK_NULL_HANDLE;
    memory = VK_NULL_HANDLE;
    mapped = NULL;
  }
  VkBufferCreateInfo info = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, NULL, 0, size, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                             VK_SHARING_MODE_EXCLUSIVE, 0, NULL};
  if (p_vkCreateBuffer(device, &info, NULL, &buffer) != VK_SUCCESS)
    return false;
  VkMemoryRequirements req;
  p_vkGetBufferMemoryRequirements(device, buffer, &req);
  // Cached host memory reads fastest; coherent is all that's needed.
  uint32_t type = memory_type(req.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT |
                                                      VK_MEMORY_PROPERTY_HOST_CACHED_BIT);
  if (type == UINT32_MAX)
    type = memory_type(req.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
  VkMemoryAllocateInfo alloc = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, NULL, req.size, type};
  if (type == UINT32_MAX || p_vkAllocateMemory(device, &alloc, NULL, &memory) != VK_SUCCESS ||
      p_vkBindBufferMemory(device, buffer, memory, 0) != VK_SUCCESS ||
      p_vkMapMemory(device, memory, 0, VK_WHOLE_SIZE, 0, &mapped) != VK_SUCCESS) {
    fprintf(hwvk_out(), "Vulkan: no read back memory\n");
    return false;
  }
  bufferSize = size;
  return true;
}

const uint32_t *hwvk_frame(unsigned w, unsigned h) {
  if (!started || !haveImage || !w || !h)
    return NULL;
  if (!readback_buffer((VkDeviceSize)w * h * 4))
    return NULL;
  const VkImage img = image.create_info.image;
  const VkImageLayout layout = image.image_layout;
  VkImageSubresourceRange range = image.create_info.subresourceRange;
  range.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
  range.levelCount = 1;
  range.layerCount = 1;

  p_vkResetCommandBuffer(cmd, 0);
  VkCommandBufferBeginInfo begin = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, NULL,
                                    VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT, NULL};
  p_vkBeginCommandBuffer(cmd, &begin);
  VkImageMemoryBarrier toSrc = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, NULL,
                                VK_ACCESS_MEMORY_WRITE_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_SHADER_WRITE_BIT |
                                    VK_ACCESS_TRANSFER_WRITE_BIT,
                                VK_ACCESS_TRANSFER_READ_BIT, layout, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                                VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, img, range};
  p_vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, NULL, 0, NULL, 1,
                         &toSrc);
  VkBufferImageCopy region = {0, 0, 0, {VK_IMAGE_ASPECT_COLOR_BIT, range.baseMipLevel, range.baseArrayLayer, 1},
                              {0, 0, 0}, {w, h, 1}};
  p_vkCmdCopyImageToBuffer(cmd, img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, buffer, 1, &region);
  VkImageMemoryBarrier back = toSrc;
  back.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
  back.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
  back.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
  back.newLayout = layout;
  p_vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, NULL, 0, NULL, 1,
                         &back);
  p_vkEndCommandBuffer(cmd);

  VkCommandBuffer all[9];
  uint32_t allN = 0;
  for (uint32_t i = 0; i < coreCmdN; i++)
    all[allN++] = coreCmds[i];
  all[allN++] = cmd;
  VkPipelineStageFlags stages[8];
  for (uint32_t i = 0; i < waitSemN; i++)
    stages[i] = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
  VkSubmitInfo submit = {VK_STRUCTURE_TYPE_SUBMIT_INFO, NULL, waitSemN, waitSems, stages, allN, all,
                         signalSem ? 1u : 0u, signalSem ? &signalSem : NULL};
  SDL_LockMutex(queueLock);
  VkResult r = p_vkQueueSubmit(queue, 1, &submit, fence);
  SDL_UnlockMutex(queueLock);
  coreCmdN = 0;
  waitSemN = 0;
  signalSem = VK_NULL_HANDLE;
  if (r != VK_SUCCESS) {
    fprintf(hwvk_out(), "Vulkan: submit %d\n", (int)r);
    return NULL;
  }
  p_vkWaitForFences(device, 1, &fence, VK_TRUE, UINT64_MAX);
  p_vkResetFences(device, 1, &fence);

  const size_t n = (size_t)w * h;
  if (n > pixelsCap) {
    uint32_t *grown = realloc(pixels, n * sizeof *pixels);
    if (!grown)
      return NULL;
    pixels = grown;
    pixelsCap = n;
  }
  const uint32_t *src = mapped;
  const VkFormat fmt = image.create_info.format;
  if (fmt == VK_FORMAT_B8G8R8A8_UNORM || fmt == VK_FORMAT_B8G8R8A8_SRGB) {
    memcpy(pixels, src, n * 4); // already the host's XRGB8888 in memory order
  } else {
    // RGBA in memory: red and blue trade places.
    for (size_t i = 0; i < n; i++) {
      const uint32_t p = src[i];
      pixels[i] = (p & 0xFF00FF00u) | (p & 0xFFu) << 16 | (p >> 16 & 0xFFu);
    }
  }
  return pixels;
}

void hwvk_stop(void) {
  if (started && render.context_destroy)
    render.context_destroy();
  if (device && p_vkDeviceWaitIdle)
    p_vkDeviceWaitIdle(device);
  if (negotiation && negotiation->destroy_device && coreDevice)
    negotiation->destroy_device();
  if (device) {
    if (buffer) {
      p_vkUnmapMemory(device, memory);
      p_vkDestroyBuffer(device, buffer, NULL);
      p_vkFreeMemory(device, memory, NULL);
    }
    if (fence)
      p_vkDestroyFence(device, fence, NULL);
    if (pool)
      p_vkDestroyCommandPool(device, pool, NULL);
    if (p_vkDestroyDevice)
      p_vkDestroyDevice(device, NULL);
  }
  if (instance && p_vkDestroyInstance)
    p_vkDestroyInstance(instance, NULL);
  buffer = VK_NULL_HANDLE;
  memory = VK_NULL_HANDLE;
  mapped = NULL;
  bufferSize = 0;
  fence = VK_NULL_HANDLE;
  pool = VK_NULL_HANDLE;
  cmd = VK_NULL_HANDLE;
  device = VK_NULL_HANDLE;
  instance = VK_NULL_HANDLE;
  gpu = VK_NULL_HANDLE;
  started = coreDevice = haveImage = false;
  negotiation = NULL;
  memset(&render, 0, sizeof render);
  free(pixels);
  pixels = NULL;
  pixelsCap = 0;
}
