#!/usr/bin/env python3
"""MC7 B16.2: RC4 adaptations from our Build 23. Expect the pinned RC4 tree."""
from pathlib import Path
p = Path("source/work/mesa/src/util/disk_cache_os.c")
s = p.read_text()
marker = "/* Determine path for cache based on the first defined name"
if s.count(marker) != 1:
    raise SystemExit("disk cache function anchor changed")
helper = r"""
#if DETECT_OS_ANDROID
/* Android's passwd/home can be /data, which is not writable by apps.
 * Only select an existing cache directory belonging to this UID.
 * Process names with a :service suffix share the package directory. */
static bool
panvk_android_private_cache(char *out, size_t out_size)
{
   const uid_t uid = getuid();
   const unsigned app_id = (unsigned)uid % 100000u;
   if (app_id < 10000u || app_id > 19999u)
      return false;

   char package[256];
   int fd = open("/proc/self/cmdline", O_RDONLY | O_CLOEXEC);
   if (fd < 0)
      return false;
   ssize_t n = read(fd, package, sizeof(package));
   close(fd);
   if (n <= 0 || !memchr(package, '\0', (size_t)n))
      return false;
   char *suffix = strchr(package, ':');
   if (suffix)
      *suffix = '\0';

   if (!package[0] || !strchr(package, '.') ||
       package[0] == '.' || strstr(package, "..") ||
       package[strlen(package) - 1] == '.')
      return false;
   for (const char *q = package; *q; q++) {
      if (!((*q >= 'a' && *q <= 'z') ||
            (*q >= 'A' && *q <= 'Z') ||
            (*q >= '0' && *q <= '9') ||
            *q == '_' || *q == '.'))
         return false;
   }

   const int len = snprintf(out, out_size, "/data/user/%u/%s/cache",
                            (unsigned)uid / 100000u, package);
   if (len <= 0 || (size_t)len >= out_size)
      return false;
   struct stat st;
   return stat(out, &st) == 0 && S_ISDIR(st.st_mode) &&
          st.st_uid == uid && access(out, W_OK | X_OK) == 0;
}
#endif

"""
s = s.replace(marker, helper + marker, 1)
home = '   if (!path) {\n      const char *home = os_get_option("HOME");'
if s.count(home) != 1:
    raise SystemExit("disk cache HOME anchor changed")
fallback = r"""
#if DETECT_OS_ANDROID
   if (!path) {
      char app_cache[512];
      if (panvk_android_private_cache(app_cache, sizeof(app_cache))) {
         path = concatenate_and_mkdir(mem_ctx, app_cache, cache_dir_name,
                                      mkdir);
         if (!path)
            return NULL;
         if (mkdir)
            fprintf(stderr, "MESA: Android private shader cache: %s\n", path);
      }
   }
#endif

"""
s = s.replace(home, fallback + home, 1)
default = "   bool disable_by_default = true;"
if s.count(default) != 1:
    raise SystemExit("disk cache default anchor changed")
s = s.replace(default, default + r"""
#if DETECT_OS_ANDROID
   char app_cache[512];
   if (panvk_android_private_cache(app_cache, sizeof(app_cache)))
      disable_by_default = false;
#endif
""", 1)
p.write_text(s)

root = Path("source/work/mesa/src/panfrost/vulkan")
p = root / "csf/panvk_queue.h"
s = p.read_text()
old = "#define PANVK_KBASE_HEAP_TERM_MAX 16"
if s.count(old) != 1:
    raise SystemExit("Heap TERM backlog anchor changed")
p.write_text(s.replace(old, "#define PANVK_KBASE_HEAP_TERM_MAX 4", 1))
# Avoid introducing the upstream unsynchronized static option caches.
p = root / "panvk_cmd_pool.c"
s = p.read_text()
old = """   static int v = -1;
   if (v < 0) {
      const char *e = getenv("PANVK_CMD_POOL_TRIM");
      v = !(e && e[0] == '0');
   }
   return v;"""
if s.count(old) != 1:
    raise SystemExit("Command pool trim option anchor changed")
p.write_text(s.replace(old, """   const char *e = getenv("PANVK_CMD_POOL_TRIM");
   return !(e && e[0] == '0');""", 1))
p = root / "panvk_mempool.c"
s = p.read_text()
old = """   static int full = -1;
   if (full < 0) {
      const char *e = getenv("PANVK_POOL_FLUSH_FULL");
      full = e && e[0] == '1';
   }"""
if s.count(old) != 1:
    raise SystemExit("Pool flush option anchor changed")
p.write_text(s.replace(old, """   const char *e = getenv("PANVK_POOL_FLUSH_FULL");
   const bool full = e && e[0] == '1';""", 1))

p = root / "panvk_vX_shader.c"
s = p.read_text()
start = s.index("panvk_per_arch(create_depth_bounds_fs)(")
old = "const struct vk_pipeline_robustness_state rs = {0};"
pos = s.find(old, start)
if pos < 0 or pos - start > 12000:
    raise SystemExit("Depth bounds shader robustness source needs reconciliation")
new = """const struct vk_pipeline_robustness_state rs = {
      .images = VK_PIPELINE_ROBUSTNESS_IMAGE_BEHAVIOR_DISABLED_EXT,
      .storage_buffers = VK_PIPELINE_ROBUSTNESS_BUFFER_BEHAVIOR_DISABLED_EXT,
      .uniform_buffers = VK_PIPELINE_ROBUSTNESS_BUFFER_BEHAVIOR_DISABLED_EXT,
      .vertex_inputs = VK_PIPELINE_ROBUSTNESS_BUFFER_BEHAVIOR_DISABLED_EXT,
   };"""
p.write_text(s[:pos] + new + s[pos + len(old):])

# Preserve warnings, errors and the first few successful mappings. On these
# captures every import otherwise writes two messages to persistent storage.
p = root.parent / "lib/kmod/kbase_kmod.c"
s = p.read_text()
start = s.index('   mesa_logi("kbase_kmod_bo_alloc_dmabuf: succeeded for')
end = s.index('   return &kbase_bo->base;', start)
block = s[start:end]
if block.count("mesa_logi(") != 2 or block.count(";") != 2 or "import flags=" not in block:
    raise SystemExit("Unexpected import diagnostics")
s = s[:start] + """   static unsigned mc7_imports;
   unsigned mc7_n = __atomic_add_fetch(&mc7_imports, 1, __ATOMIC_RELAXED);
   if (mc7_n <= 4 || !(mc7_n & 255u)) {
""" + "".join("   " + line + "\n" for line in block.splitlines()) + "   }\n" + s[end:]
p.write_text(s)

# Peanuts 0.2.2.1 passes Features2 first and disables robustBufferAccess.
# Use a local copy for FC only. Other chains, other platforms and other
# titles pass through without changes. No modification of caller memory.
p = root / "panvk_physical_device.c"
s = p.read_text()
anchor = "   panvk_arch_dispatch_ret(arch, create_device, result, physical_device,"
if s.count(anchor) != 1:
    raise SystemExit("Unexpected device dispatch")
guard = """#ifdef __ANDROID__
   VkDeviceCreateInfo mc7_ci;
   VkPhysicalDeviceFeatures2 mc7_features;
   const VkPhysicalDeviceFeatures2 *mc7_head = pCreateInfo->pNext;
   if (arch == 12 && physical_device->kmod.dev->props.gpu_id == 0xc8700010 &&
       __builtin_popcountll(physical_device->kmod.dev->props.shader_present) == 7 &&
       mc7_b161_fc_guard() && !pCreateInfo->pEnabledFeatures && mc7_head &&
       mc7_head->sType == VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2 &&
       !mc7_head->features.robustBufferAccess) {
      mc7_ci = *pCreateInfo;
      mc7_features = *mc7_head;
      mc7_features.features.robustBufferAccess = VK_TRUE;
      mc7_ci.pNext = &mc7_features;
      pCreateInfo = &mc7_ci;
      mesa_logi("MC7 B16.2 FC: robust buffer access enabled");
   }
#endif

"""
s = s.replace(anchor, guard + anchor, 1)
s = s.replace('#include "mc7_peanuts_policy.h"', '#include "mc7_peanuts_policy.h"\n#include "util/log.h"', 1)
p.write_text(s)

# Use the Kbase conservative flush path for FC application command streams.
# The init stream uses NULL wait_seqnos. Emit only the existing pre/post
# CALL markers. Leave per-draw instrumentation and completion rules alone.
p = root / "csf/panvk_vX_gpu_queue.c"
s = p.read_text()
inc = '#include "panvk_physical_device.h"'
if s.count(inc) != 1:
    raise SystemExit("Missing queue includes")
s = s.replace(inc, inc + '\n#include "../mc7_peanuts_policy.h"', 1)
start = s.index("kbase_subqueue_emit_job(struct panvk_gpu_queue *queue,")
end = s.index("   cs_end(&b);", start)
job = s[start:end]
anchor = "   uint64_t target_seqno = subq->kbase.emitted_jobs + 1;"
diag = "if (PANVK_DEBUG(KBASE_DIAG)) {"
if job.count(anchor) != 1 or job.count(diag) != 3 or "cs_move32_to(&b, val32, flush_id);" not in job:
    raise SystemExit("Unexpected Kbase job layout")
guard = """
   bool mc7_visible = false;
#ifdef __ANDROID__
   if (wait_seqnos && stream_size &&
       mc7_b162_fc_visibility(gpu_id, dev->kmod.dev->props.shader_present)) {
      mc7_visible = true;
      flush_id = 0;
      static unsigned reported;
      if (!__atomic_load_n(&reported, __ATOMIC_RELAXED) &&
          !__atomic_exchange_n(&reported, 1u, __ATOMIC_RELAXED))
         mesa_logi("MC7 B16.2 FC: conservative Kbase flush and ring markers");
   }
#endif
"""
job = job.replace(anchor, anchor + guard, 1)
job = job.replace(diag, "if (mc7_visible || PANVK_DEBUG(KBASE_DIAG)) {", 2)
p.write_text(s[:start] + job + s[end:])
