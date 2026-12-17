#!/usr/bin/env python3
"""Add the MC7 b31 changes to the pinned SyaVK source (v0.0.2-ahb-plain-20261204).

usage: apply.py <SyaVK checkout>

The pinned Mesa 27.0.0-devel PanVK for kbase (G720 in its model table, BC emulation, plain AHB
buffers) is the input. The overlay:

MC7 policy and log
- copies panvk_mc7_policy.c, panvk_mc7_devinfo.c, panvk_mc7_policy.h and mc7_panvk_policy.h into
  src/panfrost/vulkan and lists the two sources in its meson.build; the Peanuts host profile is
  applied at vkCreateInstance and vkCreateDevice and the GPU facts go to the MC7 log.

G720 MC7 in the kbase backend (b27)
- dma-bufs are imported inner shareable first (mc7_kbase_import.h, lib/kmod): SyaVK's
  COHERENT_SYSTEM import took GPU_SHAREABILITY_FAULT (0x88) in the b26 log;
- a device-local memory type of its own, so ordinary images do not each become a placed dma-buf;
- host-visible memory of devices with memoryMapPlaced is a dma-buf, so placed maps work.

Submit path and presentation (b28)
- one cache clean+invalidate per queue and submission, a sync file only when one is exported,
  a transfer that keeps the CSF group and sequence, a zeroed sync pool (the b25 base);
- the frame pacing SyaVK turns on by default is off: it sleeps inside vkQueuePresentKHR (10-20 ms
  in the b26 log) while Peanuts paces its own presents;
- swapchain gralloc buffers on MediaTek Mali arch 12+ ask for CPU write usage too, so the
  allocator cannot return a compressed buffer;
- upstream Mesa fixes this base lacks, from wonderkast02/panvk-g720-kbase-csf PR 14 (patches/):
  the timestamp query copy barrier, descriptor copies, the CS function size and others.

Memory and texture uploads (b29, from the b28 log of FC 27)
- BC2 and BC3 ride on ASTC 4x4 instead of an RGBA8 carrier (a quarter of the memory and of the
  texture reads); the BC3 carrier was 393 of the 1486 MiB of images. The exact-block cases of the
  BC1/BC2/BC3 transcoders come from mali-panvk (patches/mc7-*). PANVK_BC3_RGBA8=1: old carrier;
- the two barriers around every BC transcode wait for compute work only and no longer take in
  the host domain (they drained the GPU and cleaned the L2 twice per uploaded texture);
  PANVK_BC_WIDE_BARRIER=1: old barriers;
- the MC7 log's image reports carry the system's MemAvailable, and the GPU facts line the BC
  carriers.

Every anchor must occur exactly once and every patch must apply; nothing is written otherwise.
"""
import pathlib
import shutil
import subprocess
import sys

PIN = "187d67e5ded4ad37e6d0657deb5f1327dccaa35c"  # SyaVK v0.0.2-ahb-plain-20261204
HERE = pathlib.Path(__file__).resolve().parent
VK = pathlib.Path("src/panfrost/vulkan")
PATCHES = sorted((HERE / "patches").glob("*.patch"))
COPIED = ("panvk_mc7_crowd.c", "mc7_bc_regions.h", "mc7_bc_views.h", "mc7_cache_dir.h", "panvk_mc7_policy.c", "panvk_mc7_devinfo.c", "panvk_mc7_policy.h", "mc7_panvk_policy.h")

MEM_ALLOC_OLD = """\
      const bool shareable = can_be_exported;
"""

MEM_ALLOC_NEW = """\
      /* MC7 MT6899: kbase picks the address of every mapping of its own fd and refuses
       * MAP_FIXED, so host-visible memory the application may map at an address of its choice
       * (VK_EXT_map_memory_placed, Peanuts' guest memory) is a dma-buf from the system heap,
       * whose mappings may be placed. Only for devices that enabled the feature. */
      const bool shareable =
         can_be_exported ||
         (device->vk.enabled_features.memoryMapPlaced &&
          (type->propertyFlags & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) &&
          pan_kmod_dev_is_kbase(device->kmod.dev) &&
          kbase_kmod_supports_dmabuf(device->kmod.dev));
"""

MEM_INCLUDE_OLD = '#include "panvk_device_memory.h"\n'
MEM_INCLUDE_NEW = '#include "panvk_device_memory.h"\n#include "kmod/kbase_kmod.h"\n'

CREATE_DEVICE_OLD = """\
   panvk_arch_dispatch_ret(arch, create_device, result, physical_device,
                           pCreateInfo, pAllocator, pDevice);

   return result;
}
"""

CREATE_DEVICE_NEW = """\
   /* MC7: the Peanuts host profile, if vkCreateInstance did not apply it. */
   panvk_mc7_policy_late("vkCreateDevice");
   panvk_arch_dispatch_ret(arch, create_device, result, physical_device,
                           pCreateInfo, pAllocator, pDevice);
   if (result == VK_SUCCESS) {
      panvk_mc7_policy_device(physical_device, panvk_device_from_handle(*pDevice));
      panvk_mc7_crowd_install(panvk_device_from_handle(*pDevice));
   }

   return result;
}
"""

CREATE_INSTANCE_OLD = """\
   panvk_debug_init();
   pan_trace_init();
"""

CREATE_INSTANCE_NEW = """\
   /* MC7: the Peanuts host profile once the title's environment exists (panvk_mc7_policy.c),
    * before PanVK reads its own options. */
   panvk_mc7_policy_late("vkCreateInstance");
   panvk_debug_init();
   pan_trace_init();
"""

INCLUDE_OLD = '#include "panvk_physical_device.h"\n'
INCLUDE_NEW = '#include "panvk_physical_device.h"\n#include "panvk_mc7_policy.h"\n'

KBASE = "../lib/kmod/kbase_kmod.c"
KBASE_HEADER = "../lib/kmod/kbase_kmod.h"

MC7_ID = """\
/* The MT6899 G720 MC7 reported by both FC runs. Keep revision bits free. */
static inline bool
mc7_is_g720(uint64_t gpu_id, unsigned variant, uint64_t shaders)
{
   return (gpu_id >> 16) == 0xc870 && variant == 4 && shaders == 0x150055;
}

"""

TYPE_OLD = "   device->memory.type_count = 0;\n"
TYPE_NEW = TYPE_OLD + """\
   /* Give device-only allocations their own first match. PanVK's remaining
    * types are all host-visible or lazy. Without this type every ordinary
    * optimal image goes through the placed dma-buf path. The extra entry
    * shares heap 0, so no additional memory budget is advertised. */
   if (pan_kmod_dev_is_kbase(device->kmod.dev) &&
       mc7_is_g720(device->kmod.dev->props.gpu_id, device->kmod.dev->props.gpu_variant,
                   device->kmod.dev->props.shader_present)) {
      static_assert(ARRAY_SIZE(device->memory.types) >= 4, "MC7 memory types");
      device->memory.types[device->memory.type_count++] = (VkMemoryType) {
         .propertyFlags = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
         .heapIndex = 0,
      };
   }
"""

OWN_OLD = """\
   union kbase_ioctl_mem_import req = {
      .in = {
         .flags = import_flags,
         .phandle = (uintptr_t)&import_fd,
         .type = BASE_MEM_IMPORT_TYPE_UMM,
      },
   };
   if (pan_kmod_ioctl(dev->fd, KBASE_IOCTL_MEM_IMPORT, &req)) {
"""
OWN_NEW = """\
   union kbase_ioctl_mem_import req;
   const bool mc7 = mc7_is_g720(dev->props.gpu_id, dev->props.gpu_variant,
                                dev->props.shader_present);
   if (mc7_import(dev->fd, &import_fd, import_flags, mc7, &req)) {
"""

EXT_OLD = """\
   /* CPU and GPU read/write, SAME_VA. Not COHERENT_LOCAL: that is a property of memory kbase
    * allocates, and an import is the exporter's. */
   int dmabuf = fd;
   union kbase_ioctl_mem_import req;
   memset(&req, 0, sizeof(req));
   req.in.flags = 0xfull | BASE_MEM_SAME_VA;
   req.in.phandle = (uint64_t)(uintptr_t)&dmabuf;
   req.in.type = BASE_MEM_IMPORT_TYPE_UMM;
   static bool import_40;
   int ret = pan_kmod_ioctl(dev->fd, import_40 ? KBASE_IOCTL_MEM_IMPORT_40
                                                : KBASE_IOCTL_MEM_IMPORT, &req);
   if (ret && errno == ENOTTY && !import_40) {
      ret = pan_kmod_ioctl(dev->fd, KBASE_IOCTL_MEM_IMPORT_40, &req);
      if (!ret)
         import_40 = true;
   }
"""
EXT_NEW = """\
   /* Foreign imports use the anchor only. Their lifetime must not be
    * confused with a driver-owned dma-buf's paired CPU/GPU mappings. */
   bo->imported = false;
   bo->dmabuf_fd = -1;
   bo->cpu_mapping = NULL;
   bo->gpu_mapping = NULL;
   int dmabuf = fd;
   union kbase_ioctl_mem_import req;
   const bool mc7 = mc7_is_g720(dev->props.gpu_id, dev->props.gpu_variant,
                                dev->props.shader_present);
   int ret = mc7_import(dev->fd, &dmabuf, 0xfull | BASE_MEM_SAME_VA, mc7, &req);
"""

# ---- kbase: submit path of the b25 base ------------------------------------------------------

KMOD_STRUCT_OLD = """\
   /* Exports still waiting on the GPU, oldest first (see kbase_csf_fence_watchdog). */
   struct kbase_csf_export exports[KBASE_CSF_MAX_EXPORTS];
   unsigned nr_exports;
};
"""

KMOD_STRUCT_NEW = """\
   /* Exports still waiting on the GPU, oldest first (see kbase_csf_fence_watchdog). */
   struct kbase_csf_export exports[KBASE_CSF_MAX_EXPORTS];
   unsigned nr_exports;
   /* KBASE_CSF_FLUSH_EVERY_CALL=1: clean+invalidate before every CALL, not once per queue. */
   bool flush_every_call;
};
"""

KMOD_INIT_OLD = """\
   list_inithead(&c->groups);
   kdev->csfq = c;
   return true;
"""

KMOD_INIT_NEW = """\
   list_inithead(&c->groups);
   c->flush_every_call = debug_get_bool_option("KBASE_CSF_FLUSH_EVERY_CALL", false);
   kdev->csfq = c;
   return true;
"""

KMOD_SUBMIT_OLD = """\
   /* The rings are only written from here, one submission at a time per group: the caller
    * (a vk_queue) serialises submissions. */
   for (unsigned i = 0; i < nr_calls; i++) {
      if (!calls[i].size)
         continue;
      struct kbase_csf_ring *r = &g->ring[calls[i].queue];
      if (!kbase_csf_ring_reserve(g, r, 6 * 8))
         return 0;
      kbase_csf_emit(r, cs_ins(CS_OP_MOVE32, V << 48));
      kbase_csf_emit(r, cs_ins(CS_OP_FLUSH_CACHE2,
                               (V << 40) | (2u << 8) | (3u << 4) | 3u)); /* clean+inv, slot 0 */
      kbase_csf_emit(r, cs_ins(CS_OP_MOVE48, (A << 48) | calls[i].addr));
      kbase_csf_emit(r, cs_ins(CS_OP_MOVE32, (V << 48) | calls[i].size));
      kbase_csf_emit(r, cs_ins(CS_OP_WAIT, 1ull << 16));
      kbase_csf_emit(r, cs_ins(CS_OP_CALL, (A << 40) | (V << 32)));
   }
"""

KMOD_SUBMIT_NEW = """\
   /* The rings are only written from here, one submission at a time per group: the caller
    * (a vk_queue) serialises submissions. Every CPU write happened before this submit, so one
    * clean+invalidate (and its WAIT) per queue, ahead of that queue's first CALL, covers all of
    * them; what one CALL needs from an earlier one is the command stream's own barrier. A
    * clean+invalidate before every CALL cost the G720 MC7 about 1.8x the GPU time of the same
    * frames (b26 against b25). */
   uint32_t flushed_queues = 0;
   for (unsigned i = 0; i < nr_calls; i++) {
      if (!calls[i].size)
         continue;
      struct kbase_csf_ring *r = &g->ring[calls[i].queue];
      const bool flush =
         c->flush_every_call || !(flushed_queues & BITFIELD_BIT(calls[i].queue));
      if (!kbase_csf_ring_reserve(g, r, (flush ? 6 : 3) * 8))
         return 0;
      if (flush) {
         flushed_queues |= BITFIELD_BIT(calls[i].queue);
         kbase_csf_emit(r, cs_ins(CS_OP_MOVE32, V << 48));
         kbase_csf_emit(r, cs_ins(CS_OP_FLUSH_CACHE2,
                                  (V << 40) | (2u << 8) | (3u << 4) | 3u)); /* clean+inv, slot 0 */
      }
      kbase_csf_emit(r, cs_ins(CS_OP_MOVE48, (A << 48) | calls[i].addr));
      kbase_csf_emit(r, cs_ins(CS_OP_MOVE32, (V << 48) | calls[i].size));
      if (flush)
         kbase_csf_emit(r, cs_ins(CS_OP_WAIT, 1ull << 16));
      kbase_csf_emit(r, cs_ins(CS_OP_CALL, (A << 40) | (V << 32)));
   }
"""

KMOD_LAZY_OLD = """\
#define KS_SYNC_IOC_MERGE _IOWR('>', 3, struct ks_sync_merge_data)

int
pan_kmod_kbase_sync_merged_fd(const uint32_t *handles, unsigned count)
"""

KMOD_LAZY_NEW = """\
#define KS_SYNC_IOC_MERGE _IOWR('>', 3, struct ks_sync_merge_data)

/* Called with ks_lock held. A CSF submission gets no sync file when it is submitted: the KCPU
 * fence behind one costs two ioctls and a kernel fence, and most signals are only ever waited on
 * by the same group, on the GPU. Make one when something has to leave as a sync file. Lock order
 * is ks_lock, then the CSF lock; the completion thread signals without holding the latter. */
static void
ks_lazy_fence(struct ks_obj *o)
{
   if (o->state != KS_SUBMITTED || o->fd >= 0 || !o->csf_group)
      return;
   o->fd = pan_kmod_kbase_csf_fence_fd((struct pan_kmod_kbase_csf_group *)o->csf_group,
                                       o->csf_seq);
}

int
pan_kmod_kbase_sync_merged_fd(const uint32_t *handles, unsigned count)
"""

KMOD_MERGED_OLD = """\
      if (o && o->state == KS_SIGNALED)
         continue;
      if (!o || o->state != KS_SUBMITTED || o->fd < 0) {
"""

KMOD_MERGED_NEW = """\
      if (o && o->state == KS_SIGNALED)
         continue;
      if (o)
         ks_lazy_fence(o);
      if (!o || o->state != KS_SUBMITTED || o->fd < 0) {
"""

KMOD_TRANSFER_OLD = """\
      ks_set_state(d, s->state, s->fd >= 0 ? dup(s->fd) : -1);
      d->external = s->external;
"""

KMOD_TRANSFER_NEW = """\
      ks_set_state(d, s->state, s->fd >= 0 ? dup(s->fd) : -1);
      d->external = s->external;
      d->csf_group = s->csf_group;
      d->csf_seq = s->csf_seq;
"""

KMOD_EXPORT_OLD = """\
   if (o && o->state == KS_SUBMITTED) {
      if (o->fd >= 0) {
         /* The GPU is still at it: hand out the fence-trigger sync file. */
"""

KMOD_EXPORT_NEW = """\
   if (o && o->state == KS_SUBMITTED) {
      ks_lazy_fence(o);
      if (o->fd >= 0) {
         /* The GPU is still at it: hand out the fence-trigger sync file. */
"""

KMOD_DESTROY_OLD = """\
   c->nr_exports = keep;
   pthread_mutex_unlock(&c->lock);
"""

KMOD_DESTROY_NEW = """\
   c->nr_exports = keep;
   pthread_mutex_unlock(&c->lock);

   /* A sync object still naming the group would make its sync file from freed rings. */
   pthread_mutex_lock(&ks_lock);
   for (uint32_t i = 0; i < ks_cap; i++) {
      if (ks_objs[i].csf_group == g)
         ks_objs[i].csf_group = NULL;
   }
   pthread_mutex_unlock(&ks_lock);
"""

# ---- PanVK CSF queue -------------------------------------------------------------------------

QUEUE_SEQNO_OLD = """\
                        struct panvk_cs_sync64, syncobj) {
      syncobj->seqno = 1;
   }
"""

QUEUE_SEQNO_NEW = """\
                        struct panvk_cs_sync64, syncobj) {
      *syncobj = (struct panvk_cs_sync64){.seqno = 1};
   }
"""

QUEUE_ZERO_OLD = """\
                          "Failed to allocate subqueue sync objects");

   result = init_render_desc_ringbuf(queue);
"""

QUEUE_ZERO_NEW = """\
                          "Failed to allocate subqueue sync objects");

   /* The sync pool hands back memory it had before: a stale error word made finish_cs report
    * a CS fault and lose the queue (mali-panvk PR 24, Mali-G615). */
   memset(panvk_priv_mem_host_addr(queue->syncobjs), 0, alloc_info.size);

   result = init_render_desc_ringbuf(queue);
"""

QUEUE_FENCE_OLD = """\
      pan_kmod_kbase_sync_attach_csf(handles, vk_submit->signal_count, queue->kbase_group, seq);
      const int fd = pan_kmod_kbase_csf_fence_fd(queue->kbase_group, seq);
      if (fd >= 0) {
         pan_kmod_kbase_sync_attach_fd(handles, vk_submit->signal_count, fd);
         close(fd);
      }
"""

QUEUE_FENCE_NEW = """\
      /* The sync file is made only if one is exported (ks_lazy_fence). */
      pan_kmod_kbase_sync_attach_csf(handles, vk_submit->signal_count, queue->kbase_group, seq);
"""

# ---- frame pacing off ------------------------------------------------------------------------

PACING_OLD = """\
   if (!debug_get_bool_option("PANVK_PACING", true))
      return VK_SUCCESS;
"""

PACING_NEW = """\
   /* MC7: off unless PANVK_PACING=1. The hook sleeps inside vkQueuePresentKHR to even out the
    * intervals (10-20 ms in the b26 log, against 1 ms without it), while the Peanuts host
    * paces its own presents and holds a lock across the call. */
   if (!debug_get_bool_option("PANVK_PACING", false))
      return VK_SUCCESS;
"""

# ---- plain swapchain buffers -----------------------------------------------------------------

ANDROID_INCLUDE_OLD = """\
#include "kmod/kbase_kmod.h"

#include <errno.h>
#include <poll.h>
"""

ANDROID_INCLUDE_NEW = """\
#include "kmod/kbase_kmod.h"
#include "panvk_mc7_policy.h"

#include <errno.h>
#include <inttypes.h>
#include <poll.h>
#include <stdio.h>
"""

ANDROID_HELPER_OLD = """\
VKAPI_ATTR VkResult VKAPI_CALL
panvk_GetSwapchainGrallocUsageANDROID(VkDevice device, VkFormat format,
"""

ANDROID_HELPER_NEW = """\
/* MC7 G720 (MediaTek, Mali arch 12+, Android 13+): the allocator can hand back a compressed
 * buffer for a screen-size GPU render + composer buffer even with NO_AFBC (SyaVK measured it
 * for AHardwareBuffer colour attachments, and asks for CPU write usage there: no compressed
 * layout can serve it). The swapchain buffers get the same hint, so the display reads the plain
 * layout this driver writes. MC7_PANVK_NO_PLAIN_GRALLOC=1 leaves it out. */
#define MC7_GRALLOC_CPU_WRITE_RARELY 0x20u /* GRALLOC_USAGE_SW_WRITE_RARELY */

static bool
panvk_android_swapchain_plain(VkDevice device)
{
   static int plain = -1;
   if (plain >= 0)
      return plain;

   VK_FROM_HANDLE(panvk_device, dev, device);
   struct panvk_physical_device *phys_dev = to_panvk_physical_device(dev->vk.physical);
   bool on = pan_arch(phys_dev->kmod.dev->props.gpu_id) >= 12 &&
             !getenv("MC7_PANVK_NO_PLAIN_GRALLOC");
   if (on) {
      char v[PROP_VALUE_MAX] = {0};
      bool mediatek =
         (__system_property_get("ro.soc.manufacturer", v) > 0 &&
          !strncasecmp(v, "mediatek", 8)) ||
         (__system_property_get("ro.board.platform", v) > 0 && !strncasecmp(v, "mt", 2)) ||
         (__system_property_get("ro.hardware", v) > 0 && !strncasecmp(v, "mt", 2));
      char sdk[PROP_VALUE_MAX] = {0};
      const long level = __system_property_get("ro.build.version.sdk", sdk) > 0
                            ? strtol(sdk, NULL, 10) : 0;
      on = mediatek && level >= 33;
   }
   plain = on;
   return plain;
}

static void
panvk_android_note_swapchain_usage(VkFormat format, VkImageUsageFlags image_usage,
                                   uint64_t consumer, uint64_t producer, bool plain)
{
   char line[200];
   snprintf(line, sizeof(line),
            "swapchain gralloc usage: format %d image 0x%x consumer 0x%" PRIx64
            " producer 0x%" PRIx64 " plain_hint %d",
            (int)format, (unsigned)image_usage, consumer, producer, (int)plain);
   panvk_mc7_policy_note(line);
}

VKAPI_ATTR VkResult VKAPI_CALL
panvk_GetSwapchainGrallocUsageANDROID(VkDevice device, VkFormat format,
"""

ANDROID_V1_OLD = """\
   if (result == VK_SUCCESS && panvk_android_is_kbase(device))
      *grallocUsage |= MALI_GRALLOC_USAGE_NO_AFBC | GRALLOC_USAGE_HW_COMPOSER;
   return result;
"""

ANDROID_V1_NEW = """\
   if (result == VK_SUCCESS && panvk_android_is_kbase(device)) {
      *grallocUsage |= MALI_GRALLOC_USAGE_NO_AFBC | GRALLOC_USAGE_HW_COMPOSER;
      const bool plain = panvk_android_swapchain_plain(device);
      if (plain)
         *grallocUsage |= MC7_GRALLOC_CPU_WRITE_RARELY;
      panvk_android_note_swapchain_usage(format, imageUsage, (uint32_t)*grallocUsage,
                                         (uint32_t)*grallocUsage, plain);
   }
   return result;
"""

ANDROID_V2_OLD = """\
   if (result == VK_SUCCESS && panvk_android_is_kbase(device)) {
      *grallocProducerUsage |= MALI_GRALLOC_USAGE_NO_AFBC;
      *grallocConsumerUsage |= GRALLOC_USAGE_HW_COMPOSER;
   }
   return result;
"""

ANDROID_V2_NEW = """\
   if (result == VK_SUCCESS && panvk_android_is_kbase(device)) {
      *grallocProducerUsage |= MALI_GRALLOC_USAGE_NO_AFBC;
      *grallocConsumerUsage |= GRALLOC_USAGE_HW_COMPOSER;
      const bool plain = panvk_android_swapchain_plain(device);
      if (plain)
         *grallocProducerUsage |= MC7_GRALLOC_CPU_WRITE_RARELY;
      panvk_android_note_swapchain_usage(format, imageUsage, *grallocConsumerUsage,
                                         *grallocProducerUsage, plain);
   }
   return result;
"""

BC_OPTION_OLD = """\
DEBUG_GET_ONCE_BOOL_OPTION(no_bc_emu, "PANVK_NO_BC_EMU", false)
"""

BC_OPTION_NEW = """\
DEBUG_GET_ONCE_BOOL_OPTION(no_bc_emu, "PANVK_NO_BC_EMU", false)
DEBUG_GET_ONCE_BOOL_OPTION(bc3_rgba8, "PANVK_BC3_RGBA8", false)
"""

BC_COMMENT_OLD = """\
   /* BC7 has a dedicated ASTC encoder. Use the existing carrier as a fallback where ASTC LDR is
    * unavailable. BC2/BC3 keep RGBA8 because their independent alpha needs a different encoder. */
   switch (format) {
"""

BC_COMMENT_NEW = """\
   /* BC7 has a dedicated ASTC encoder. Use the existing carrier as a fallback where ASTC LDR is
    * unavailable. BC2/BC3 ride on ASTC 4x4 as well (astc_from_bc23: the colour half on one plane
    * of the block, the alpha on the other): an RGBA8 carrier is four times the size of the blocks
    * it came from, and 393 of the 1486 MiB of images in the b28 log were BC3's. Texture reads
    * cost a quarter of the bytes. PANVK_BC3_RGBA8=1 brings the RGBA8 carrier back. */
   const bool bc23_astc = has_astc && !debug_get_option_bc3_rgba8();
   switch (format) {
"""

BC_CASE_OLD = """\
   case VK_FORMAT_BC2_UNORM_BLOCK:
   case VK_FORMAT_BC3_UNORM_BLOCK:
      return all ? VK_FORMAT_R8G8B8A8_UNORM : VK_FORMAT_UNDEFINED;
   case VK_FORMAT_BC2_SRGB_BLOCK:
   case VK_FORMAT_BC3_SRGB_BLOCK:
      return all ? VK_FORMAT_R8G8B8A8_SRGB : VK_FORMAT_UNDEFINED;
"""

BC_CASE_NEW = """\
   case VK_FORMAT_BC2_UNORM_BLOCK:
   case VK_FORMAT_BC3_UNORM_BLOCK:
      return !all ? VK_FORMAT_UNDEFINED
             : bc23_astc ? VK_FORMAT_ASTC_4x4_UNORM_BLOCK : VK_FORMAT_R8G8B8A8_UNORM;
   case VK_FORMAT_BC2_SRGB_BLOCK:
   case VK_FORMAT_BC3_SRGB_BLOCK:
      return !all ? VK_FORMAT_UNDEFINED
             : bc23_astc ? VK_FORMAT_ASTC_4x4_SRGB_BLOCK : VK_FORMAT_R8G8B8A8_SRGB;
"""

META_INCLUDE_OLD = """\
#include "panvk_tracepoints.h"
"""

META_INCLUDE_NEW = """\
#include "panvk_tracepoints.h"
#include "util/u_debug.h"
"""

META_BARRIER_OLD = """\
static void
bc_emu_barrier(struct panvk_cmd_buffer *cmdbuf)
{
   const VkMemoryBarrier2 barrier = {
      .sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2,
      .srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
      .srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT,
      .dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
      .dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT,
   };
"""

META_BARRIER_NEW = """\
DEBUG_GET_ONCE_BOOL_OPTION(bc_wide_barrier, "PANVK_BC_WIDE_BARRIER", false)

/* The two barriers of a transcode: before it (release == false), the copy's writes into plane 0
 * before the transcoder reads them; after it (release == true), the new plane 1 before anything
 * samples it.
 *
 * Both were ALL_COMMANDS to ALL_COMMANDS with MEMORY_READ and MEMORY_WRITE. On CSF that makes the
 * three subqueues wait for one another, so every uploaded texture drained the GPU twice, and as
 * MEMORY_READ takes in the host domain it also cleaned the L2 and the load/store caches of every
 * subqueue, twice. The b28 log has frames of the match with 20 to 60 uploads at 50 to 110 ms of
 * GPU time, against 15 to 20 ms without.
 *
 * The copy and the transcoder are both compute dispatches (a copy into an AFBC image goes through
 * the graphics pipeline, and keeps the wide scope), and to the application the transcode is part
 * of the copy: its own barriers name the copy stage, which covers the compute subqueue. So the
 * first barrier makes compute wait for compute and invalidates the texture caches, and the second
 * lets later work of any subqueue wait for compute, with no host access in either.
 * PANVK_BC_WIDE_BARRIER=1 brings the old barriers back. */
static void
bc_emu_barrier(struct panvk_cmd_buffer *cmdbuf, bool gfx_copy, bool release)
{
   const bool wide = debug_get_option_bc_wide_barrier() || (gfx_copy && !release);
   const VkMemoryBarrier2 barrier = wide ? (VkMemoryBarrier2){
      .sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2,
      .srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
      .srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT,
      .dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
      .dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT,
   } : (VkMemoryBarrier2){
      .sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2,
      .srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
      .srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
      .dstStageMask = release ? VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT |
                                VK_PIPELINE_STAGE_2_ALL_GRAPHICS_BIT
                              : VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
      .dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_READ_BIT |
                       VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
   };
"""

META_PRE_OLD = """\
   /* The copy's writes, whichever pipeline made them, before the transcoder reads plane 0. */
   bc_emu_barrier(cmdbuf);
"""

META_PRE_NEW = """\
   /* The copy's writes, whichever pipeline made them, before the transcoder reads plane 0. */
   bc_emu_barrier(cmdbuf, copy_to_image_use_gfx_pipeline(img), false);
"""

META_POST_OLD = """\
   /* The new plane 1 before anything samples it. */
   bc_emu_barrier(cmdbuf);
"""

META_POST_NEW = """\
   /* The new plane 1 before anything samples it. */
   bc_emu_barrier(cmdbuf, false, true);
"""

STATS_OLD = """\
      fprintf(out, "images %" PRId64 " MiB, heap %" PRIu64 " MiB\\n",
              image_stats_total >> 20,
              (uint64_t)p_atomic_read(&phys_dev->memory.budget->heap_used) >> 20);
"""

STATS_NEW = """\
      fprintf(out, "images %" PRId64 " MiB, heap %" PRIu64 " MiB, avail %" PRId64 " MiB\\n",
              image_stats_total >> 20,
              (uint64_t)p_atomic_read(&phys_dev->memory.budget->heap_used) >> 20,
              panvk_mem_available_mib());
"""

STATS_FN_OLD = """\
static simple_mtx_t image_stats_lock = SIMPLE_MTX_INITIALIZER;
"""

STATS_FN_NEW = """\
/* MemAvailable of /proc/meminfo in MiB, -1 when it cannot be read: how close the system is to
 * paging while the images grow. */
static int64_t
panvk_mem_available_mib(void)
{
   FILE *f = fopen("/proc/meminfo", "r");
   if (!f)
      return -1;

   char line[128];
   long long kib = -1;
   while (fgets(line, sizeof(line), f)) {
      if (sscanf(line, "MemAvailable: %lld kB", &kib) == 1)
         break;
   }
   fclose(f);
   return kib < 0 ? -1 : (int64_t)(kib >> 10);
}

static simple_mtx_t image_stats_lock = SIMPLE_MTX_INITIALIZER;
"""


EDITS_B28 = [
    (KBASE_HEADER, "struct pan_kmod_dev;\n", MC7_ID + "struct pan_kmod_dev;\n"),
    (KBASE, "static struct pan_kmod_bo *\nkbase_kmod_bo_import_dmabuf(",
     '#include "mc7_kbase_import.h"\n\nstatic struct pan_kmod_bo *\nkbase_kmod_bo_import_dmabuf('),
    (KBASE, OWN_OLD, OWN_NEW),
    (KBASE, EXT_OLD, EXT_NEW),
    ("panvk_physical_device.c", TYPE_OLD, TYPE_NEW),
    ("meson.build", "  'panvk_bc_emu.c',\n",
     "  'panvk_bc_emu.c',\n  'panvk_mc7_crowd.c',\n  'panvk_mc7_devinfo.c',\n  'panvk_mc7_policy.c',\n"),
    ("panvk_instance.c", INCLUDE_OLD, INCLUDE_NEW),
    ("panvk_instance.c", CREATE_INSTANCE_OLD, CREATE_INSTANCE_NEW),
    ("panvk_physical_device.c", INCLUDE_OLD, INCLUDE_NEW),
    ("panvk_physical_device.c", CREATE_DEVICE_OLD, CREATE_DEVICE_NEW),
    ("panvk_device_memory.c", MEM_INCLUDE_OLD, MEM_INCLUDE_NEW),
    ("panvk_device_memory.c", MEM_ALLOC_OLD, MEM_ALLOC_NEW),
    ("../lib/kmod/kbase_kmod.c", KMOD_STRUCT_OLD, KMOD_STRUCT_NEW),
    ("../lib/kmod/kbase_kmod.c", KMOD_INIT_OLD, KMOD_INIT_NEW),
    ("../lib/kmod/kbase_kmod.c", KMOD_SUBMIT_OLD, KMOD_SUBMIT_NEW),
    ("../lib/kmod/kbase_kmod.c", KMOD_LAZY_OLD, KMOD_LAZY_NEW),
    ("../lib/kmod/kbase_kmod.c", KMOD_MERGED_OLD, KMOD_MERGED_NEW),
    ("../lib/kmod/kbase_kmod.c", KMOD_TRANSFER_OLD, KMOD_TRANSFER_NEW),
    ("../lib/kmod/kbase_kmod.c", KMOD_EXPORT_OLD, KMOD_EXPORT_NEW),
    ("../lib/kmod/kbase_kmod.c", KMOD_DESTROY_OLD, KMOD_DESTROY_NEW),
    ("csf/panvk_vX_gpu_queue.c", QUEUE_SEQNO_OLD, QUEUE_SEQNO_NEW),
    ("csf/panvk_vX_gpu_queue.c", QUEUE_ZERO_OLD, QUEUE_ZERO_NEW),
    ("csf/panvk_vX_gpu_queue.c", QUEUE_FENCE_OLD, QUEUE_FENCE_NEW),
    ("panvk_frame_pacing.c", PACING_OLD, PACING_NEW),
    ("panvk_android.c", ANDROID_INCLUDE_OLD, ANDROID_INCLUDE_NEW),
    ("panvk_android.c", ANDROID_HELPER_OLD, ANDROID_HELPER_NEW),
    ("panvk_android.c", ANDROID_V1_OLD, ANDROID_V1_NEW),
    ("panvk_android.c", ANDROID_V2_OLD, ANDROID_V2_NEW),
]

EDITS_B29 = [
    ("panvk_bc_emu.c", BC_OPTION_OLD, BC_OPTION_NEW),
    ("panvk_bc_emu.c", BC_COMMENT_OLD, BC_COMMENT_NEW),
    ("panvk_bc_emu.c", BC_CASE_OLD, BC_CASE_NEW),
    ("panvk_vX_cmd_meta.c", META_INCLUDE_OLD, META_INCLUDE_NEW),
    ("panvk_vX_cmd_meta.c", META_BARRIER_OLD, META_BARRIER_NEW),
    ("panvk_vX_cmd_meta.c", META_PRE_OLD, META_PRE_NEW),
    ("panvk_vX_cmd_meta.c", META_POST_OLD, META_POST_NEW),
    ("panvk_image.c", STATS_FN_OLD, STATS_FN_NEW),
    ("panvk_image.c", STATS_OLD, STATS_NEW),
]

BC_LOOP = """\
   for (uint32_t i = 0; i < region_count; i++) {
      const struct bc_emu_region *r = &regions[i];
"""
BC_COMPACT = """\
   bool buffers_bound = false;
   struct mc7_bc_view_cache view_cache = {0};
   VkImageView last_load = VK_NULL_HANDLE, last_store = VK_NULL_HANDLE;
   for (uint32_t i = 0; i < region_count; i++) {
      struct bc_emu_region batch = regions[i];
      if (!is_3d && !astc6) {
         while (i + 1 < region_count && mc7_bc_join(&batch, &regions[i + 1]))
            ++i;
      }
      const struct bc_emu_region *r = &batch;
"""
BC_BIND = """\
      disp->CmdPushDescriptorSetKHR(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, layout, 0,
                                    ARRAY_SIZE(writes), writes);
"""
BC_BIND_IMAGES = """\
      /* Bind the three constant buffers once per transcode. Only the two
       * views change with the mip level, array layer or region. */
      if (!buffers_bound || load_view != last_load || store_view != last_store) {
         disp->CmdPushDescriptorSetKHR(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, layout, 0,
                                       buffers_bound ? 2 : ARRAY_SIZE(writes), writes);
         buffers_bound = true;
         last_load = load_view;
         last_store = store_view;
      }
"""
EDITS_B30 = [
    ("panvk_vX_cmd_meta.c", "static void\nbc_emu_transcode(",
     '#include "mc7_bc_regions.h"\n#include "mc7_bc_views.h"\n\nstatic void\nbc_emu_transcode('),
    ("panvk_vX_cmd_meta.c", BC_LOOP, BC_COMPACT),
    ("panvk_vX_cmd_meta.c", BC_BIND, BC_BIND_IMAGES),
]

# b31: cache immutable meta views for a recording, not mutable texture contents.
VIEW_CREATE_OLD = r"""      const VkImageViewUsageCreateInfo load_usage = {
         .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_USAGE_CREATE_INFO,
         .usage = VK_IMAGE_USAGE_SAMPLED_BIT,
      };
      VkImageViewCreateInfo vi = {
         .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
         .pNext = &load_usage,
         .flags = VK_IMAGE_VIEW_CREATE_DRIVER_INTERNAL_BIT_MESA,
         .image = panvk_image_to_handle(img),
         .viewType = is_3d ? VK_IMAGE_VIEW_TYPE_3D : VK_IMAGE_VIEW_TYPE_2D_ARRAY,
         .format = panvk_bc_emu_load_format(format),
         .subresourceRange =
            {
               .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
               .baseMipLevel = r->sub.mipLevel,
               .levelCount = 1,
               .baseArrayLayer = is_3d ? 0 : r->sub.baseArrayLayer,
               .layerCount = is_3d ? 1 : layers,
            },
      };
      VkImageView load_view, store_view;
      result = vk_meta_create_image_view(&cmdbuf->vk, &dev->meta, &vi, &load_view);
      if (result != VK_SUCCESS)
         break;

      const VkImageViewUsageCreateInfo store_usage = {
         .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_USAGE_CREATE_INFO,
         .usage = VK_IMAGE_USAGE_STORAGE_BIT,
      };
      vi.pNext = &store_usage;
      vi.format = panvk_bc_emu_store_format(to_panvk_physical_device(dev->vk.physical), format);
      vi.subresourceRange.aspectMask = VK_IMAGE_ASPECT_PLANE_1_BIT;
      result = vk_meta_create_image_view(&cmdbuf->vk, &dev->meta, &vi, &store_view);
      if (result != VK_SUCCESS)
         break;

"""
VIEW_CREATE_NEW = r"""      const struct mc7_bc_view_key key = {r->sub.mipLevel,
         is_3d ? 0 : r->sub.baseArrayLayer, is_3d ? 1 : layers};
      VkImageView load_view, store_view;
      if (!mc7_bc_view_lookup(&view_cache, key, &load_view, &store_view)) {
         const VkImageViewUsageCreateInfo load_usage = {
            .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_USAGE_CREATE_INFO,
            .usage = VK_IMAGE_USAGE_SAMPLED_BIT,
         };
         VkImageViewCreateInfo vi = {
            .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
            .pNext = &load_usage,
            .flags = VK_IMAGE_VIEW_CREATE_DRIVER_INTERNAL_BIT_MESA,
            .image = panvk_image_to_handle(img),
            .viewType = is_3d ? VK_IMAGE_VIEW_TYPE_3D : VK_IMAGE_VIEW_TYPE_2D_ARRAY,
            .format = panvk_bc_emu_load_format(format),
            .subresourceRange =
               {
                  .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
                  .baseMipLevel = r->sub.mipLevel,
                  .levelCount = 1,
                  .baseArrayLayer = is_3d ? 0 : r->sub.baseArrayLayer,
                  .layerCount = is_3d ? 1 : layers,
               },
         };
         result = vk_meta_create_image_view(&cmdbuf->vk, &dev->meta, &vi, &load_view);
         if (result != VK_SUCCESS)
            break;

         const VkImageViewUsageCreateInfo store_usage = {
            .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_USAGE_CREATE_INFO,
            .usage = VK_IMAGE_USAGE_STORAGE_BIT,
         };
         vi.pNext = &store_usage;
         vi.format = panvk_bc_emu_store_format(to_panvk_physical_device(dev->vk.physical), format);
         vi.subresourceRange.aspectMask = VK_IMAGE_ASPECT_PLANE_1_BIT;
         result = vk_meta_create_image_view(&cmdbuf->vk, &dev->meta, &vi, &store_view);
         if (result != VK_SUCCESS)
            break;

         mc7_bc_view_insert(&view_cache, key, load_view, store_view);
      }

"""
CACHE_INCLUDE_OLD = '#include <dlfcn.h>\n'
CACHE_INCLUDE_NEW = '#include <dlfcn.h>\n#include "mc7_cache_dir.h"\n'
CACHE_PATH_OLD = '   char dir[512] = {0};\n   const char *home = getenv("HOME");\n'
CACHE_PATH_NEW = r"""   char dir[512] = {0};
   /* Prefer persistent app-private storage over ephemeral launcher directories.
    * An explicit Mesa cache directory still wins in disk_cache_create(). */
   if (mc7_android_cache_dir(dir, sizeof(dir))) {
      disk_cache_set_default_dir(dir);
      panvk_mc7_policy_note("shader_cache=app_private_persistent");
      return;
   }
   dir[0] = '\0';
   const char *home = getenv("HOME");
"""
EDITS_B31 = [
    ("panvk_vX_cmd_meta.c", VIEW_CREATE_OLD, VIEW_CREATE_NEW),
    ("panvk_physical_device.c", CACHE_INCLUDE_OLD, CACHE_INCLUDE_NEW),
    ("panvk_physical_device.c", CACHE_PATH_OLD, CACHE_PATH_NEW),
]

EDITS = EDITS_B28 + EDITS_B29 + EDITS_B30 + EDITS_B31


def git_apply(tree, patch, check):
    cmd = ["git", "apply", "-p1", "--whitespace=nowarn"] + (["--check"] if check else [])
    r = subprocess.run(cmd + [str(patch)], cwd=tree, capture_output=True, text=True)
    return r.returncode == 0, r.stderr.strip()


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    tree = pathlib.Path(sys.argv[1]).resolve()
    if (tree / ".git").exists():
        head = subprocess.run(["git", "-C", str(tree), "rev-parse", "HEAD"], check=True,
                              capture_output=True, text=True).stdout.strip()
        if head != PIN:
            sys.exit("error: SyaVK is at %s, expected the pinned %s" % (head, PIN))
    elif (tree / "VERSION").read_text().strip() != "27.0.0-devel":
        sys.exit("error: not a SyaVK v0.0.2 tree")
    vk = tree / VK
    copies = {name: name for name in COPIED}
    copies["../lib/kmod/mc7_kbase_import.h"] = "mc7_kbase_import.h"
    copies["mc7_tbuf_mirror.h"] = "../vendor-wrapper/mc7_tbuf_mirror.h"
    for name in copies:
        if (vk / name).exists():
            sys.exit("error: %s already exists in the tree" % name)

    texts = {}
    for name, old, new in EDITS:
        text = texts.get(name)
        if text is None:
            text = (vk / name).read_text()
        if text.count(old) != 1:
            sys.exit("error: an anchor occurs %d times in %s, expected once:\n%s"
                     % (text.count(old), VK / name, old))
        texts[name] = text.replace(old, new)

    for patch in PATCHES:
        ok, err = git_apply(tree, patch, True)
        if not ok:
            sys.exit("error: %s does not apply:\n%s" % (patch.name, err))

    for name, source in copies.items():
        shutil.copyfile(HERE / source, vk / name)
    ok, err = git_apply(tree, HERE / "crowd.patch", False)
    if not ok:
        sys.exit("error: P47 adaptation failed: " + err)
    for name, text in texts.items():
        (vk / name).write_text(text)
    for patch in PATCHES:
        ok, err = git_apply(tree, patch, False)
        if not ok:
            sys.exit("error: %s failed to apply after its check passed:\n%s" % (patch.name, err))
    print("MC7 b31 changes added to SyaVK %s (%d edits in %d files, %d files copied, %d patches)"
          % (PIN[:12], len(EDITS), len(texts), len(copies), len(PATCHES)))


if __name__ == "__main__":
    main()
