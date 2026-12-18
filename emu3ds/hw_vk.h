/* FullDex: from PokeDaisy 1.7.2-beta.1 (linux/hw_vk.h), GNU GPL v3. */
/* A Vulkan context for a libretro core that draws with Vulkan, read back into the host's frame (hw_vk.c). Built with
 * POCKET_VULKAN (Vulkan's headers found at configure time); the Vulkan library itself is loaded when a core asks. */
#ifndef PD_HW_VK_H
#define PD_HW_VK_H

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "libretro.h"

/* The Vulkan library loaded (libDir first, then the system's): false = this machine can't give a core Vulkan. */
bool hwvk_load(const char *libDir);
/* RETRO_ENVIRONMENT_SET_HW_RENDER for a RETRO_HW_CONTEXT_VULKAN request: kept for hwvk_start. */
bool hwvk_set_render(struct retro_hw_render_callback *cb, const char *libDir);
/* RETRO_ENVIRONMENT_SET_HW_RENDER_CONTEXT_NEGOTIATION_INTERFACE: the core makes the device. */
void hwvk_set_negotiation(const void *iface);
/* After retro_load_game: the instance and device made, then the core's context_reset. */
bool hwvk_start(void);
/* RETRO_ENVIRONMENT_GET_HW_RENDER_INTERFACE's answer (NULL before hwvk_start). */
const void *hwvk_interface(void);
bool hwvk_on(void);
/* The image the core set this frame, read back as XRGB8888, w x h, tightly packed (NULL: nothing to show). */
const uint32_t *hwvk_frame(unsigned w, unsigned h);
/* context_destroy, then everything this side made. */
void hwvk_stop(void);
/* FullDex: where its messages go (NULL: stderr). */
extern FILE *hwvk_log_file;

#endif
