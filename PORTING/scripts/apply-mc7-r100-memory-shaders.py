#!/usr/bin/env python3
"""MC7 R100: conservative pool reuse/trim and persistent shader-cache defaults.
Inspired by public csf-v11 220/226/231; no patent claims implemented verbatim.
"""
from pathlib import Path
import re
import sys

root = Path(sys.argv[1])
def edit(rel, old, new):
    p = root / rel
    s = p.read_text()
    if s.count(old) != 1:
        raise SystemExit(f"R100 anchor {rel}: {old[:100]!r}, count={s.count(old)}")
    p.write_text(s.replace(old, new, 1))

base = "src/panfrost/vulkan/"
h = root / (base + "panvk_cmd_pool.h")
fields = re.findall(r"^\s*struct panvk_bo_pool (\w+);", h.read_text(), re.M)
required = {"cs_bo_pool", "desc_bo_pool", "varying_bo_pool", "tls_bo_pool", "tls_big_bo_pool"}
if not required.issubset(fields) or not set(fields).issubset(required | {"gs_bo_pool"}) or len(fields) != len(set(fields)):
    raise SystemExit(f"R100 unexpected pool fields: {fields}")
n = len(fields)
edit(base + "panvk_cmd_pool.h",
     "   struct list_head push_sets;",
     f"""   struct list_head push_sets;
   /* R100: recent high-water mark of returned BOs; no pending BO is freed. */
   struct {{
      unsigned cur[{n}], prev[{n}], resets;
   }} mc7_trim;""")
edit(base + "panvk_cmd_pool.c",
     '#include "panvk_cmd_pool.h"',
     '#include <stdlib.h>\n#include <stdio.h>\n#include <string.h>\n#include "util/log.h"\n#include "panvk_cmd_pool.h"')
edit(base + "panvk_cmd_pool.c",
     "pool = vk_alloc2(&device->vk.alloc, pAllocator, sizeof(*pool), 8,",
     "pool = vk_zalloc2(&device->vk.alloc, pAllocator, sizeof(*pool), 8,")
p = root / (base + "panvk_cmd_pool.c")
s = p.read_text()
marker = "VKAPI_ATTR VkResult VKAPI_CALL\npanvk_ResetCommandPool("
if s.count(marker) != 1 or "panvk_TrimCommandPool(" in s:
    raise SystemExit("R100: unexpected pool reset/trim implementation")
a, b = s.split(marker, 1)
old = """   const bool release_resources =
      (flags & VK_COMMAND_POOL_RESET_RELEASE_RESOURCES_BIT) != 0;
   if (release_resources) {
      panvk_bo_pool_cleanup(&pool->tls_big_bo_pool);
   }

   return vk_common_ResetCommandPool(_device, commandPool, flags);"""
if b.count(old) != 1:
    raise SystemExit("R100: reset body differs from expected baseline")
helpers = r'''
/* Public PanVK csf-v11/220, /226 and /231 motivate keeping a recent
 * reuse high-water mark. This port does not depend on the 223 accounting
 * ABI and only frees buffers already returned to a free list. */
static bool
mc7_r100_pool_trim(struct panvk_device *dev)
{
   const char *e = getenv("PANVK_MC7_POOL_TRIM");
   return (!e || strcmp(e, "0")) &&
      dev->kmod.dev->props.gpu_id == 0xc8700010 &&
      __builtin_popcountll(dev->kmod.dev->props.shader_present) == 7;
}

#define MC7_R100_POOLS @COUNT@
static void
mc7_r100_pools(struct panvk_cmd_pool *pool,
               struct panvk_bo_pool *out[MC7_R100_POOLS])
{
@FIELDS@
}

/* R101: sample memory only every 32 resets; unavailable data is not
 * treated as pressure. Never reclaim BOs that are still referenced. */
static bool
mc7_r101_memory_pressure(void)
{
   FILE *f = fopen("/proc/meminfo", "r");
   if (!f)
      return false;
   char line[128];
   unsigned long kib = 0;
   bool low = false;
   while (fgets(line, sizeof(line), f)) {
      if (sscanf(line, "MemAvailable: %lu kB", &kib) == 1) {
         low = kib < 1024ul * 1024ul;
         break;
      }
   }
   fclose(f);
   return low;
}

static unsigned
mc7_r100_free_count(struct panvk_bo_pool *pool)
{
   return list_length(&pool->free_bos);
}

static uint64_t
mc7_r100_trim_to(struct panvk_bo_pool *pool, unsigned count, unsigned keep)
{
   uint64_t bytes = 0;
   while (count > keep && !list_is_empty(&pool->free_bos)) {
      struct panvk_priv_bo *bo =
         list_last_entry(&pool->free_bos, struct panvk_priv_bo, node);
      bytes += pan_kmod_bo_size(bo->bo);
      list_del(&bo->node);
      panvk_priv_bo_unref(bo);
      count--;
   }
   return bytes;
}

static void
mc7_r100_release_free(struct panvk_cmd_pool *pool)
{
   struct panvk_bo_pool *pools[MC7_R100_POOLS];
   mc7_r100_pools(pool, pools);
   uint64_t bytes = 0;
   for (unsigned i = 0; i < MC7_R100_POOLS; i++)
      bytes += mc7_r100_trim_to(pools[i], mc7_r100_free_count(pools[i]), 0);
   memset(&pool->mc7_trim, 0, sizeof(pool->mc7_trim));
   if (bytes)
      mesa_logi("MC7 R100 explicit command pool trim bytes=%llu",
                (unsigned long long)bytes);
}
'''.replace("@COUNT@", str(n)).replace("@FIELDS@", "\n".join(
    f"   out[{i}] = &pool->{field};" for i, field in enumerate(fields)))
new = r'''
   VK_FROM_HANDLE(panvk_device, device, _device);
   const bool release_resources =
      (flags & VK_COMMAND_POOL_RESET_RELEASE_RESOURCES_BIT) != 0;
   if (!mc7_r100_pool_trim(device)) {
      if (release_resources)
         panvk_bo_pool_cleanup(&pool->tls_big_bo_pool);
      return vk_common_ResetCommandPool(_device, commandPool, flags);
   }

   struct panvk_bo_pool *pools[MC7_R100_POOLS];
   unsigned before[MC7_R100_POOLS] = {0};
   mc7_r100_pools(pool, pools);
   if (!release_resources)
      for (unsigned i = 0; i < MC7_R100_POOLS; i++)
         before[i] = mc7_r100_free_count(pools[i]);

   VkResult result = vk_common_ResetCommandPool(_device, commandPool, flags);
   if (result != VK_SUCCESS)
      return result;
   if (release_resources) {
      mc7_r100_release_free(pool);
      return result;
   }

   /* No steady-state free/reallocate cycle. Retain the peak of two
    * 128-reset windows and trim only at their boundary. */
   const unsigned resets = ++pool->mc7_trim.resets;
   const bool pressure = (resets % 32 == 0) && mc7_r101_memory_pressure();
   const bool boundary = pressure || resets >= 128;
   uint64_t trimmed = 0;
   for (unsigned i = 0; i < MC7_R100_POOLS; i++) {
      const unsigned after = mc7_r100_free_count(pools[i]);
      const unsigned returned = after > before[i] ? after - before[i] : 0;
      pool->mc7_trim.cur[i] = MAX2(pool->mc7_trim.cur[i], returned);
      if (boundary) {
         const unsigned peak = MAX2(pool->mc7_trim.cur[i], pool->mc7_trim.prev[i]);
         /* Keep additional headroom to avoid reallocation on larger frames. */
         const uint64_t keep = (uint64_t)peak + (pressure ? 2 : MAX2(peak / 2, 4));
         if (keep < after)
            trimmed += mc7_r100_trim_to(pools[i], after, (unsigned)keep);
         pool->mc7_trim.prev[i] = pool->mc7_trim.cur[i];
         pool->mc7_trim.cur[i] = 0;
      }
   }
   if (boundary) {
      pool->mc7_trim.resets = 0;
      if (trimmed)
         mesa_logi("MC7 R100 hysteresis trim bytes=%llu",
                   (unsigned long long)trimmed);
   }
   return result;'''.lstrip("\n")
p.write_text(a + helpers + "\n" + marker + b.replace(old, new, 1))
# Honour explicit Vulkan trim without touching pending command-buffer BOs.
with p.open("a") as out:
    out.write(r'''

VKAPI_ATTR void VKAPI_CALL
panvk_TrimCommandPool(VkDevice _device, VkCommandPool commandPool,
                      VkCommandPoolTrimFlags flags)
{
   VK_FROM_HANDLE(panvk_cmd_pool, pool, commandPool);
   VK_FROM_HANDLE(panvk_device, device, _device);
   vk_common_TrimCommandPool(_device, commandPool, flags);
   if (mc7_r100_pool_trim(device))
      mc7_r100_release_free(pool);
}
''')

# Keep the R99 raw-block correctness path and all synchronization guards.
# The existing 204 Android directory discovery is retained.
edit(base + "panvk_physical_device.c",
     '      setenv("DM_VK_PREWARM_MEM_MB", "1024", 0);',
     '''      setenv("DM_VK_PREWARM_MEM_MB", "1024", 0);
      /* Preserve explicit app cache configuration; cache is not shared
       * between incompatible compiler builds. */
      setenv("MESA_SHADER_CACHE_DISABLE", "false", 0);
      /* R101: existing host optimization switches, without enabling the
       * previously failing async/encoder/GPL paths. Host checks still apply. */
      setenv("DM_VK_DYN_FILTER", "1", 0);
      setenv("DM_VK_VB_FILTER", "1", 0);
      setenv("DM_VK_DRV_MEMO", "1", 0);
      setenv("DM_VK_VIN_SKIP", "1", 0);
      setenv("DM_VK_PSO_PREFETCH", "1", 0);
      setenv("DM_VK_PREWARM_SEED", "1", 0);
      setenv("DM_VK_ADPF", "1", 0);
      setenv("DM_VK_ADPF_GPU", "1", 0);
      /* Ask the existing host session to use the API 36 graphics mode.
       * The host falls back to a plain session if Android rejects it. */
      setenv("DM_VK_ADPF_PIPELINE", "1", 0);
      setenv("DM_VK_REPLAY_NICE", "-8", 0);
      setenv("DM_VK_UPLOAD_MT_MIN", "1048576", 0);
      setenv("MESA_SHADER_CACHE_MAX_SIZE", "1G", 0);
      setenv("DM_VK_PCACHE_SAVE_S", "180", 0);
      setenv("MESA_SHADER_CACHE_SHOW_STATS", "false", 0);
      /* Mesa-DB bounds on-disk usage and avoids one file per cache entry.
       * Honour explicitly selected single-file and database modes. */
      if (!getenv("MESA_DISK_CACHE_SINGLE_FILE"))
         setenv("MESA_DISK_CACHE_DATABASE", "1", 0);''')
# Make thread attribution and stage meaning explicit without adding per-submit I/O.
diag = "src/util/mc7_r99_diag.h"
edit(diag, "MC7 R99 stage=%s monotonic_us=%llu samples=%llu errors=%llu ",
     "MC7 R101 stage=%s tid=%ld monotonic_us=%llu samples=%llu errors=%llu ")
edit(diag, "stage, (unsigned long long)now, (unsigned long long)s->count,",
     "stage, (long)gettid(), (unsigned long long)now, (unsigned long long)s->count,")
p = root / diag
p.write_text(p.read_text().replace("MC7-R99-%ld.log", "MC7-R101-%ld.log"))
print(f"R100: {n} reusable command BO pools, two 128-reset windows, cache defaults, thread-tagged diagnostics")
