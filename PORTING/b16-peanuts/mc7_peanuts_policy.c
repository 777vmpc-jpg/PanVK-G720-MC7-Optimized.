/* SPDX-License-Identifier: MIT
 * Narrow Peanuts compatibility defaults for our native RC4 B16.
 * The application owns resolution, scaling, aspect, frame generation and caps. */
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#include "mc7_peanuts_policy.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __ANDROID__
#include "util/log.h"
#define MC7_LOG(...) mesa_logi(__VA_ARGS__)
#else
#define MC7_LOG(...) do { fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } while (0)
#endif

/* Peanuts runs one title per game process. Read once at policy selection,
 * without getenv, logging or a mutex for each command stream. */
static bool db_queue;
bool mc7_b163_db_queue(uint64_t gpu, uint64_t cores)
{
   return gpu == 0xc8700010 && __builtin_popcountll(cores) == 7 &&
          __atomic_load_n(&db_queue, __ATOMIC_RELAXED);
}

static bool fc_visibility;
bool mc7_b162_fc_visibility(uint64_t gpu, uint64_t cores)
{
   return gpu == 0xc8700010 && __builtin_popcountll(cores) == 7 &&
          __atomic_load_n(&fc_visibility, __ATOMIC_RELAXED);
}

static bool eq(const char *s, const char *t) { return s && !strcmp(s, t); }

static bool title(const char *path, const char *id)
{
   /* Expect a real absolute Peanuts temp directory, not an arbitrary
    * substring. The title ID must be a complete path component. */
   if (!path || *path != '/' || !strstr(path, "/temp/"))
      return false;
   const char *p = path;
   while ((p = strstr(p, id))) {
      if (p > path && p[-1] == '/' &&
          (p[16] == '\0' || p[16] == '/'))
         return true;
      p += 16;
   }
   return false;
}

static void def(const char *key, const char *value)
{
   /* Never override explicit launcher or user values. */
   if (!getenv(key) && setenv(key, value, 0) == 0)
      MC7_LOG("MC7 B16.4 Peanuts: %s=%s (default)", key, value);
}

bool mc7_b16_policy_apply(void)
{
   if (eq(getenv("MC7_B16_PEANUTS"), "0"))
      return false;
   const char *rev = getenv("DM_BUILD_COMMIT");
   if (!eq(rev, "8d8214e74b60") && !eq(rev, "7ee9f0c957e9") &&
       !eq(rev, "b208b0cc8ca4"))
      return false;
   const char *raw_path = getenv("DM_TEMP");
   if (!raw_path || strlen(raw_path) >= 900)
      return false;
   char path[900], host[16];
   strcpy(path, raw_path);
   strcpy(host, rev);
   const bool fc = title(path, "0100C49025D3E000");
   const bool db = title(path, "010035F022078000") ||
                   title(path, "010051C0134F8000");
   if (!fc && !db)
      return false;

   /* Keep GPU-written texel-buffer contents visible to the host.
    * B16 has no proprietary ID9 mirror, so do not disable host GW. */
   def("DM_VK_TBUF_GW", "1");
   /* White UI/regression in later FC testing with eager dead-GPU-image sweep. */
   def("DM_VK_IMG_DEAD", "0");
   def("DM_VK_TEX_LINGER_FRESH", "1");
   def("DM_VK_IMG_PSI", "1");
   /* Native conservative start-up memory profile for 8 GB phones. */
   def("DM_VK_PSO_SLOTS", "2");
   def("DM_VK_PREWARM", "2");
   def("DM_VK_PREWARM_MEM_MB", "2048");
   def("DM_VK_PSO_PREP_MIN_AVAIL_MB", "2048");
   def("DM_VK_UPLOAD_MT", "3");
   def("DM_VK_UPLOAD_MT_MIN", "262144");
   def("DM_VK_PACE_LOG", "5000");
   /* Only the two titles captured on the exact 0.2.2.1 host. */
   if (eq(host, "b208b0cc8ca4") && (fc || title(path, "010035F022078000"))) {
      /* Keep first-use compute writes (including indirect arguments).
       * Let the user choose asynchronous graphics independently. */
      def("DM_VK_CS_ASYNC", "0");
      def("DM_VK_PSO_PREP_THREADS", "2");
      /* FC B16.1 lost the GPU during a burst of remaps. Keep retirement on
       * the original thread for this profile until validated on hardware. */
      def("DM_VK_GIVEBACK_ASYNC", fc ? "0" : "1");
      def("DM_VK_CHUNK_PASS", "0");
      if (fc) {
         /* 22,510 major faults on one long frame. Leave room for the
          * guest while moving only already eligible evictions off spikes. */
         def("DM_VK_IMG_RESERVE_MB", "1280");
         /* B16.2 flush/ring-marker trial: both FC hangs it was tried on
          * were SHAREABILITY_FAULT (0x88), fixed by the MC7 local dma-buf
          * imports in B16.4, so the trial costs time for nothing. Opt in
          * with MC7_FC_VISIBILITY=1. */
         if (eq(getenv("MC7_FC_VISIBILITY"), "1"))
            __atomic_store_n(&fc_visibility, true, __ATOMIC_RELAXED);
         def("DM_VK_PRUNE_MS", "2");
         def("DM_VK_ENC_SPIN", "40");
      } else {
         if (!eq(getenv("MC7_DB_QUEUE"), "0"))
            __atomic_store_n(&db_queue, true, __ATOMIC_RELAXED);
         /* ~10 submits/frame at the end of the capture. Do not split
          * inside a render pass, retain all guest sync boundaries. */
         def("DM_VK_CHUNK", "512");
         def("DM_VK_ENC_BATCH", "8192");
         def("DM_VK_ENC_TAIL", "32768");
      }
   }
   if (fc) {
      /* Only set a default; the app's Background pipelines setting wins. */
      def("DM_VK_PSO_ASYNC", "0");
      def("DM_VK_PREWARM_OVERLAP", "0");
      if (eq(host, "b208b0cc8ca4")) {
         def("DM_VK_CHUNK", "512");
         def("DM_VK_ENC_BATCH", "4096");
         def("DM_VK_ENC_TAIL", "16384");
      }
   }
   /* Cache namespace must not be shared with vendor ID9 or the original B16. */
   if (!getenv("DM_VK_PCACHE") && !getenv("DM_VK_PREWARM_FILE")) {
      char cache[1024];
      int n = snprintf(cache, sizeof(cache),
                       "%s/vk_pipelines-MC7-B16-peanuts-ID20.bin", path);
      if (n > 0 && (size_t)n < sizeof(cache))
         (void)setenv("DM_VK_PCACHE", cache, 0);
   }
   MC7_LOG("MC7 B16.4 Peanuts ID20: title=%s host=%s; native resolution and shader semantics retained",
           fc ? "FC" : "DB", host);
   return true;
}

bool mc7_b161_fc_guard(void)
{
   /* Robust buffer access costs shader time and 0x88 is not an out of
    * bounds access: opt in with MC7_FC_BUFFER_GUARD=1. */
   return !eq(getenv("MC7_B16_PEANUTS"), "0") &&
          eq(getenv("MC7_FC_BUFFER_GUARD"), "1") &&
          eq(getenv("DM_BUILD_COMMIT"), "b208b0cc8ca4") &&
          title(getenv("DM_TEMP"), "0100C49025D3E000");
}

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static bool applied;
void mc7_b16_policy_late(void)
{
   pthread_mutex_lock(&lock);
   if (!applied)
      applied = mc7_b16_policy_apply();
   pthread_mutex_unlock(&lock);
}

#ifdef __ANDROID__
/* The launcher may load this before setting DM_TEMP. Retried in both
 * vkCreateInstance and vkCreateDevice. */
__attribute__((constructor)) static void mc7_b16_policy_init(void)
{
   mc7_b16_policy_late();
}
#endif
