#!/usr/bin/env python3
"""R99 MC7: bounded diagnostic sampling and conservative upload memory profile."""
from pathlib import Path
import sys

root = Path(sys.argv[1])
def edit(rel, pairs):
    p = root / rel
    s = p.read_text()
    for old, new in pairs:
        if s.count(old) != 1:
            raise SystemExit(f"R99 anchor mismatch {rel}: {old[:120]!r} ({s.count(old)})")
        s = s.replace(old, new, 1)
    p.write_text(s)

header = r'''
#ifndef MC7_R99_DIAG_H
#define MC7_R99_DIAG_H
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include "util/log.h"

struct mc7_r99_stats {
   uint64_t last, count, sum_a, sum_b, sum_c, max_a, max_b, max_c;
   uint64_t errors;
};

static inline bool
mc7_r99_enabled(void)
{
   const char *v = getenv("PANVK_MC7_DIAG");
   return !v || strcmp(v, "0");
}

static inline uint64_t
mc7_r99_now(void)
{
   struct timespec t;
   if (clock_gettime(CLOCK_MONOTONIC, &t))
      return 0;
   return (uint64_t)t.tv_sec * 1000000 + t.tv_nsec / 1000;
}

static inline int
mc7_r99_open(void)
{
   char path[512], pkg[256] = {0};
   const long pid = (long)getpid();
   const int flags = O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC | O_NOFOLLOW;
   snprintf(path, sizeof(path), "/storage/emulated/0/Download/MC7-R99-%ld.log", pid);
   int fd = open(path, flags, 0600);
   if (fd >= 0)
      return fd;
   fd = open("/proc/self/cmdline", O_RDONLY | O_CLOEXEC);
   if (fd < 0)
      return -1;
   ssize_t n = read(fd, pkg, sizeof(pkg) - 1);
   close(fd);
   if (n <= 0)
      return -1;
   pkg[n] = 0;
   char *colon = strchr(pkg, ':');
   if (colon)
      *colon = 0;
   if (!pkg[0] || !strchr(pkg, '.') || strstr(pkg, ".."))
      return -1;
   for (const char *c = pkg; *c; c++)
      if (!((*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z') ||
            (*c >= '0' && *c <= '9') || *c == '_' || *c == '.'))
         return -1;
   snprintf(path, sizeof(path), "/storage/emulated/0/Android/data/%s/files/MC7-R99-%ld.log", pkg, pid);
   return open(path, flags, 0600);
}

static inline void
mc7_r99_record(struct mc7_r99_stats *s, const char *stage,
               uint64_t a, uint64_t b, uint64_t c, bool failed,
               uint64_t now)
{
   if (!now)
      return;
   s->count++;
   s->errors += failed;
   s->sum_a += a; s->sum_b += b; s->sum_c += c;
   if (a > s->max_a) s->max_a = a;
   if (b > s->max_b) s->max_b = b;
   if (c > s->max_c) s->max_c = c;
   if (s->last && now - s->last < 2000000)
      return;
   struct rusage ru = {0};
   getrusage(RUSAGE_SELF, &ru);
   char line[512];
   int n = snprintf(line, sizeof(line),
      "MC7 R99 stage=%s monotonic_us=%llu samples=%llu errors=%llu "
      "a_avg_us=%llu a_max_us=%llu b_avg_us=%llu b_max_us=%llu "
      "c_avg_us=%llu c_max_us=%llu process_majflt=%ld process_minflt=%ld maxrss_kib=%ld\n",
      stage, (unsigned long long)now, (unsigned long long)s->count,
      (unsigned long long)s->errors,
      (unsigned long long)(s->sum_a / s->count), (unsigned long long)s->max_a,
      (unsigned long long)(s->sum_b / s->count), (unsigned long long)s->max_b,
      (unsigned long long)(s->sum_c / s->count), (unsigned long long)s->max_c,
      ru.ru_majflt, ru.ru_minflt, ru.ru_maxrss);
   if (n > 0 && (size_t)n < sizeof(line)) {
      mesa_logi("%s", line);
      int fd = mc7_r99_open();
      if (fd >= 0) {
         struct stat st;
         if (!fstat(fd, &st) && S_ISREG(st.st_mode) && st.st_size < 2097152) {
            ssize_t written = write(fd, line, (size_t)n);
            (void)written;
         }
         close(fd);
      }
   }
   *s = (struct mc7_r99_stats){ .last = now };
}
#endif
'''
p = root / "src/util/mc7_r99_diag.h"
if p.exists():
    raise SystemExit("R99 diagnostic header already exists")
p.write_text(header.lstrip())

q = "src/panfrost/vulkan/csf/panvk_vX_gpu_queue.c"
p = root / q
s = p.read_text()
i = s.index("#include ")
p.write_text(s[:i] + '#include "util/mc7_r99_diag.h"\n' + s[i:])
edit(q, [
    ('''   // struct pandecode_context''',
     '''   const bool mc7_diag = mc7 && mc7_r99_enabled();
   const uint64_t mc7_start = mc7_diag ? mc7_r99_now() : 0;
   static _Thread_local struct mc7_r99_stats mc7_stats;

   // struct pandecode_context'''),
    ('''   pan_kmod_flush_bo_map_syncs(dev->kmod.dev);

   /* The imported-memory list''',
     '''   const uint64_t mc7_before_map = mc7_diag ? mc7_r99_now() : 0;
   pan_kmod_flush_bo_map_syncs(dev->kmod.dev);
   const uint64_t mc7_after_map = mc7_diag ? mc7_r99_now() : 0;

   /* The imported-memory list'''),
    ('''      kbase_gpu_wmb();
   }

   uint32_t touched = 0;''',
     '''      kbase_gpu_wmb();
   }

   if (mc7_diag) {
      uint64_t end = mc7_r99_now();
      if (mc7_start && mc7_before_map >= mc7_start &&
          mc7_after_map >= mc7_before_map && end >= mc7_after_map)
         mc7_r99_record(&mc7_stats, "submit-prep_wait_map_import",
                        mc7_before_map - mc7_start,
                        mc7_after_map - mc7_before_map,
                        end - mc7_after_map, false, end);
   }

   uint32_t touched = 0;'''),
])
q = "src/vulkan/runtime/vk_android.c"
p = root / q
s = p.read_text()
i = s.index("#include ")
p.write_text(s[:i] + '#include "util/mc7_r99_diag.h"\n' + s[i:])
edit(q, [
    ('''      result = device->dispatch_table.QueueWaitIdle(_queue);
      if (result != VK_SUCCESS)
         return result;
      *pNativeFenceFd = -1;''',
     '''      const bool mc7_diag = mc7_r99_enabled();
      const uint64_t mc7_idle_start = mc7_diag ? mc7_r99_now() : 0;
      result = device->dispatch_table.QueueWaitIdle(_queue);
      if (mc7_diag) {
         static _Thread_local struct mc7_r99_stats mc7_present_stats;
         const uint64_t end = mc7_r99_now();
         if (mc7_idle_start && end >= mc7_idle_start)
            mc7_r99_record(&mc7_present_stats, "android_release_idle",
                           end - mc7_idle_start, 0, 0, result != VK_SUCCESS, end);
      }
      if (result != VK_SUCCESS)
         return result;
      *pNativeFenceFd = -1;'''),
])
edit("src/panfrost/vulkan/panvk_physical_device.c", [
    ('setenv("DM_VK_UPLOAD_INFLIGHT_MB", "64", 1);',
     'setenv("DM_VK_UPLOAD_INFLIGHT_MB", "32", 1);'),
    ('setenv("DM_VK_PREWARM_MEM_MB", "2048", 0);',
     'setenv("DM_VK_PREWARM_MEM_MB", "1024", 0);'),
    ('MC7 R98 bounded performance profile:', 'MC7 R99 bounded memory and diagnostics profile:'),
])
print("R99: MC7 queue/present timing, process faults/RSS, 32 MiB inflight upload, 1024 MiB default prewarm memory; R97/R98 sync retained")
