/* SPDX-License-Identifier: MIT
 *
 * MC7 PanVK27 G720: one line of GPU facts in the MC7 log when the game's device is made, as
 * the kernel reports them to PanVK: the shader cores, the thread and task limits that size each
 * compute dispatch's workgroup memory, the compressed texture formats of the texture unit and
 * the BC emulation path PanVK takes from them, the tiler heap and whether placed maps are on.
 * Numbers only.
 */
#include <inttypes.h>
#include <stdio.h>

#include "kmod/kbase_kmod.h"
#include "panvk_bc_emu.h"
#include "panvk_device.h"
#include "panvk_mc7_policy.h"
#include "panvk_physical_device.h"

#include "pan_props.h"

void
panvk_mc7_policy_device(const struct panvk_physical_device *pdev,
                        const struct panvk_device *dev)
{
   if (!pdev || !pdev->kmod.dev)
      return;

   const struct pan_kmod_dev_props *props = &pdev->kmod.dev->props;
   const enum panvk_bc_emu_profile bc = panvk_bc_emu_profile(pdev);
   const char *bc_name = bc == PANVK_BC_EMU_NONE ? "none" :
                         bc == PANVK_BC_EMU_BC47 ? "bc4-bc7" : "all";
   const VkFormat bc3 = panvk_bc_emu_carrier(pdev, VK_FORMAT_BC3_UNORM_BLOCK);
   const VkFormat bc7 = panvk_bc_emu_carrier(pdev, VK_FORMAT_BC7_UNORM_BLOCK);
   const char *bc3_name = bc3 == VK_FORMAT_UNDEFINED ? "none" :
                          bc3 == VK_FORMAT_ASTC_4x4_UNORM_BLOCK ? "astc4x4" :
                          bc3 == VK_FORMAT_R8G8B8A8_UNORM ? "rgba8" : "other";
   const char *bc7_name = bc7 == VK_FORMAT_UNDEFINED ? "none" :
                          bc7 == VK_FORMAT_ASTC_6x6_UNORM_BLOCK ? "astc6x6" :
                          bc7 == VK_FORMAT_ASTC_4x4_UNORM_BLOCK ? "astc4x4" :
                          bc7 == VK_FORMAT_R8G8B8A8_UNORM ? "rgba8" : "other";
   char line[640];

   snprintf(line, sizeof(line),
            "gpu id=0x%" PRIx64 " variant=%u cores=%u core_id_range=%u "
            "shader_present=0x%" PRIx64 " compute_mask=0x%" PRIx64 " fragment_mask=0x%" PRIx64,
            props->gpu_id, props->gpu_variant, pan_query_core_count(props),
            pan_query_core_id_range(props), props->shader_present, pdev->compute_core_mask,
            pdev->fragment_core_mask);
   panvk_mc7_policy_note(line);

   snprintf(line, sizeof(line),
            "gpu threads/core=%u tasks/core=%u threads/wg=%u tls/core=%u "
            "texture=0x%08x,0x%08x,0x%08x,0x%08x compressed=0x%08x afbc=0x%08x bc_emu=%s "
            "bc3=%s bc7=%s",
            props->max_threads_per_core, (unsigned)props->max_tasks_per_core,
            props->max_threads_per_wg, pan_query_thread_tls_alloc(props),
            props->texture_features[0], props->texture_features[1], props->texture_features[2],
            props->texture_features[3], pan_query_compressed_formats(props),
            props->afbc_features, bc_name, bc3_name, bc7_name);
   panvk_mc7_policy_note(line);

   snprintf(line, sizeof(line),
            "gpu tiler chunk_kib=%u initial=%u max=%u heap_mib=%" PRIu64 " placed_maps=%d",
            pdev->csf.tiler.chunk_size >> 10, pdev->csf.tiler.initial_chunks,
            pdev->csf.tiler.max_chunks,
            pdev->memory.heap_count ? pdev->memory.heaps[0].size >> 20 : 0,
            dev ? (int)dev->vk.enabled_features.memoryMapPlaced : -1);
   panvk_mc7_policy_note(line);

   snprintf(line, sizeof(line), "memory types=%u first_flags=0x%x gpu_only_first=%d",
            pdev->memory.type_count, (unsigned)pdev->memory.types[0].propertyFlags,
            (int)(pdev->memory.types[0].propertyFlags == VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT));
   panvk_mc7_policy_note(line);

   snprintf(line, sizeof(line),
            "gpu supported_bo_flags=0x%x dma_heap=%d frame_pacing=%d",
            (unsigned)props->supported_bo_flags,
            pdev->kmod.dev ? (int)kbase_kmod_supports_dmabuf(pdev->kmod.dev) : -1,
            dev ? (int)(dev->frame_pacing != NULL) : -1);
   panvk_mc7_policy_note(line);
}
