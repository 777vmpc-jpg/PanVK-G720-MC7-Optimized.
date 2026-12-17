/* SPDX-License-Identifier: GPL-3.0-or-later
 * MC7 b30. Reuse the B114 P47/P53 mirror on the Peanuts FC replay stream.
 * Expose wrappers through the application device lookup only. Internal
 * Mesa meta operations keep the unmodified command function pointers.
 */
#include <stdarg.h>
#include <time.h>
#include <vulkan/vulkan.h>
#include "mc7_panvk_policy.h"
#include "panvk_mc7_policy.h"
#ifndef MC7_CROWD_TEST
#include "kmod/kbase_kmod.h"
#include "panvk_device.h"
#include "panvk_physical_device.h"
#endif

static bool
mc7_crowd_image(const VkImageCreateInfo *ci)
{
   /* Peanuts vka_tex format 0x2e is RGBA32F (16 bytes per texel). */
   const VkImageUsageFlags required = VK_IMAGE_USAGE_TRANSFER_DST_BIT |
                                      VK_IMAGE_USAGE_SAMPLED_BIT;
   return ci->format == VK_FORMAT_R32G32B32A32_SFLOAT &&
          (ci->usage & required) == required && ci->extent.depth == 1 &&
          (ci->extent.height == 34 || ci->extent.height == 14);
}

static bool
nx_compat_mode(void)
{
   return mc7_pvk_is("DM_BUILD_COMMIT", "b208b0cc8ca4") &&
          !mc7_pvk_off("MC7_PANVK_POLICY") && !mc7_pvk_off("MC7_FC_FRAME");
}

static void
mc7_log_crowd(const char *fmt, ...)
{
   if (strstr(fmt, "%p"))
      return;
   char line[480];
   va_list args;
   va_start(args, fmt);
   vsnprintf(line, sizeof(line), fmt, args);
   va_end(args);
   panvk_mc7_policy_note(line);
}

static void mc7_forget_pool(void);

/* Loaded up front, before any buffer recording can run. */
static PFN_vkVoidFunction
r56_cached_proc(VkDevice dev, const char *name)
{
   (void)dev;
   (void)name;
   return NULL;
}
#define LOGI(...) mc7_log_crowd(__VA_ARGS__)
#define p1_title mc7_pvk_title
#include "mc7_tbuf_mirror.h"
#undef p1_title
#undef LOGI

/* Called under mc7_tm_mu. A pool can be unmapped and replaced at the exact
 * same guest address. Retain live image handles and discard all proofs. */
static void
mc7_forget_pool(void)
{
   mc7_tm_nrecent = mc7_tm_ndst = mc7_tm_nkn = 0;
   memset(mc7_tm_recent, 0, sizeof(mc7_tm_recent));
   for (unsigned i = 0; i < mc7_tm_nimg; i++) {
      struct mc7_tm_img *im = &mc7_tm_imgs[i];
      im->base = im->cand = NULL;
      im->sbuf = im->soff = im->sn = 0;
      im->nr = im->next = im->nsp = 0;
      im->weak = im->weakbad = im->skip = im->tries = 0;
   }
   atomic_store(&mc7_tm_dirty, 0);
}

static pthread_mutex_t owner_lock = PTHREAD_MUTEX_INITIALIZER;
static VkDevice owner;
static PFN_vkGetDeviceProcAddr native_lookup;
static PFN_vkDestroyDevice native_destroy;
static PFN_vkCreateBuffer native_create_buffer;

static VKAPI_ATTR VkResult VKAPI_CALL
crowd_create_buffer(VkDevice dev, const VkBufferCreateInfo *ci,
                    const VkAllocationCallbacks *alloc, VkBuffer *buf)
{
   VkResult result = native_create_buffer(dev, ci, alloc, buf);
   if (result == VK_SUCCESS && (ci->usage & VK_BUFFER_USAGE_TRANSFER_SRC_BIT)) {
      pthread_mutex_lock(&mc7_tm_mu);
      struct mc7_tm_buf *entry = mc7_tm_buf_put((uint64_t)(uintptr_t)*buf);
      if (entry)
         entry->size = ci->size;
      pthread_mutex_unlock(&mc7_tm_mu);
   }
   return result;
}

static VKAPI_ATTR void VKAPI_CALL
crowd_destroy_device(VkDevice dev, const VkAllocationCallbacks *alloc)
{
   pthread_mutex_lock(&owner_lock);
   pthread_mutex_lock(&mc7_tm_mu);
   mc7_tm_nimg = 0;
   mc7_forget_pool();
   memset(mc7_tm_mem_tab, 0, sizeof(mc7_tm_mem_tab));
   memset(mc7_tm_buf_tab, 0, sizeof(mc7_tm_buf_tab));
   mc7_tm_mem_count = mc7_tm_buf_count = 0;
   mc7_tm_dev = VK_NULL_HANDLE;
   atomic_store(&mc7_tm_state, -1);
   pthread_mutex_unlock(&mc7_tm_mu);
   PFN_vkDestroyDevice destroy = native_destroy;
   owner = VK_NULL_HANDLE;
   pthread_mutex_unlock(&owner_lock);
   destroy(dev, alloc);
}

struct crowd_proc {
   const char *name;
   PFN_vkVoidFunction wrapped;
};
#define MC7_PROC(name) {"vk" #name, NULL}
static struct crowd_proc procs[] = {
   MC7_PROC(AllocateMemory), MC7_PROC(FreeMemory),
   MC7_PROC(MapMemory), MC7_PROC(MapMemory2), MC7_PROC(MapMemory2KHR),
   MC7_PROC(UnmapMemory), MC7_PROC(UnmapMemory2), MC7_PROC(UnmapMemory2KHR),
   MC7_PROC(BindBufferMemory), MC7_PROC(BindBufferMemory2), MC7_PROC(BindBufferMemory2KHR),
   MC7_PROC(CreateImage), MC7_PROC(DestroyImage), MC7_PROC(DestroyBuffer),
   MC7_PROC(CmdCopyBuffer), MC7_PROC(CmdCopyBuffer2), MC7_PROC(CmdCopyBuffer2KHR),
   MC7_PROC(CmdFillBuffer), MC7_PROC(CmdUpdateBuffer), MC7_PROC(CmdCopyBufferToImage),
   MC7_PROC(CmdPipelineBarrier), MC7_PROC(CmdBeginRendering), MC7_PROC(CmdBeginRenderingKHR),
   MC7_PROC(CmdBeginRenderPass), MC7_PROC(CmdBeginRenderPass2), MC7_PROC(CmdBeginRenderPass2KHR)
};
#undef MC7_PROC
#define MC7_NPROCS (sizeof(procs) / sizeof(procs[0]))

static VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL
crowd_lookup(VkDevice dev, const char *name)
{
   if (!name)
      return NULL;
   if (!strcmp(name, "vkCreateBuffer"))
      return (PFN_vkVoidFunction)crowd_create_buffer;
   for (size_t i = 0; i < MC7_NPROCS; ++i)
      if (!strcmp(name, procs[i].name))
         return procs[i].wrapped;
   return native_lookup(dev, name);
}

static void
mc7_install_procs(VkDevice handle, PFN_vkGetDeviceProcAddr *get_proc,
                  PFN_vkDestroyDevice *destroy)
{
   if (!nx_compat_mode() || !mc7_pvk_title(MC7_PVK_TITLE_FC) ||
       mc7_pvk_off("MC7_TBUF_MIRROR") || !*get_proc || !*destroy)
      return;

   pthread_mutex_lock(&owner_lock);
   if (owner || !mc7_tm_on())
      goto out;
   native_lookup = *get_proc;
   native_destroy = *destroy;
   native_create_buffer = (PFN_vkCreateBuffer)native_lookup(handle, "vkCreateBuffer");
   if (!native_create_buffer || !native_lookup(handle, "vkCmdPipelineBarrier") ||
       !native_lookup(handle, "vkCmdCopyBufferToImage"))
      goto out;

   /* Resolve aliases once. No writes to the table from concurrent lookups.
    * Unsupported extensions stay NULL, exactly as in PanVK. */
   for (size_t i = 0; i < MC7_NPROCS; ++i) {
      const char *name = procs[i].name;
      procs[i].wrapped = mc7_tm_wrap(name, native_lookup(handle, name));
   }

   owner = handle;
   *destroy = crowd_destroy_device;
   *get_proc = crowd_lookup;
   panvk_mc7_policy_note("MC7 FC P47/P53 active, RGBA32F rows 34/14");
out:
   pthread_mutex_unlock(&owner_lock);
}

#ifndef MC7_CROWD_TEST
void
panvk_mc7_crowd_install(struct panvk_device *dev)
{
   const struct pan_kmod_dev_props *p = &dev->kmod.dev->props;
   if (!dev->vk.enabled_features.memoryMapPlaced ||
       !pan_kmod_dev_is_kbase(dev->kmod.dev) ||
       !mc7_is_g720(p->gpu_id, p->gpu_variant, p->shader_present))
      return;
   mc7_install_procs(panvk_device_to_handle(dev), &dev->vk.dispatch_table.GetDeviceProcAddr,
                     &dev->vk.dispatch_table.DestroyDevice);
}
#endif
