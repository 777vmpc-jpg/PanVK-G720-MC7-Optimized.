/* SPDX-License-Identifier: MIT
 * Peanuts Native defaults for malisx2 on the Mali-G720 MC7: the host
 * settings that gave FC about 56 fps and Sparking ZERO about 59 fps in the
 * B16.2 captures of the same host (b208b0cc8ca4), set before the host reads
 * them. The application owns resolution, scaling, aspect and frame caps:
 * nothing here changes them. */
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#include "mali_peanuts_policy.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef MALI_POLICY_TEST
#define POLICY_LOG(...) do { fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } while (0)
#else
#include "util/log.h"
#define POLICY_LOG(...) mesa_logi(__VA_ARGS__)
#endif

static bool eq(const char *s, const char *t) { return s && !strcmp(s, t); }

/* The title ID must be a whole component of an absolute Peanuts temp path. */
static bool title(const char *path, const char *id)
{
   if (!path || *path != '/' || !strstr(path, "/temp/"))
      return false;
   for (const char *p = path; (p = strstr(p, id)); p += 16)
      if (p > path && p[-1] == '/' && (p[16] == '\0' || p[16] == '/'))
         return true;
   return false;
}

static void def(const char *key, const char *value)
{
   if (!getenv(key) && setenv(key, value, 0) == 0)
      POLICY_LOG("MC7 malisx2 Peanuts: %s=%s (default)", key, value);
}

bool mali_peanuts_policy_apply(void)
{
   if (eq(getenv("MC7_PEANUTS_POLICY"), "0"))
      return false;
   const char *rev = getenv("DM_BUILD_COMMIT");
   if (!eq(rev, "8d8214e74b60") && !eq(rev, "7ee9f0c957e9") && !eq(rev, "b208b0cc8ca4"))
      return false;
   const char *raw = getenv("DM_TEMP");
   if (!raw || strlen(raw) >= 900)
      return false;
   char path[900];
   strcpy(path, raw);
   const bool native = eq(rev, "b208b0cc8ca4");
   const bool fc = title(path, "0100C49025D3E000");
   const bool db = title(path, "010035F022078000") || title(path, "010051C0134F8000");
   if (!fc && !db)
      return false;

   def("DM_VK_TBUF_GW", "1");
   def("DM_VK_IMG_DEAD", "0");
   def("DM_VK_TEX_LINGER_FRESH", "1");
   def("DM_VK_IMG_PSI", "1");
   /* Conservative start-up memory profile for 8 GB phones. */
   def("DM_VK_PSO_SLOTS", "2");
   def("DM_VK_PREWARM", "2");
   def("DM_VK_PREWARM_MEM_MB", "2048");
   def("DM_VK_PSO_PREP_MIN_AVAIL_MB", "2048");
   def("DM_VK_UPLOAD_MT", "3");
   def("DM_VK_UPLOAD_MT_MIN", "262144");
   def("DM_VK_PACE_LOG", "5000");
   if (native) {
      def("DM_VK_CS_ASYNC", "0");
      def("DM_VK_PSO_PREP_THREADS", "2");
      def("DM_VK_GIVEBACK_ASYNC", fc ? "0" : "1");
      def("DM_VK_CHUNK_PASS", "0");
      if (fc) {
         def("DM_VK_IMG_RESERVE_MB", "1280");
         def("DM_VK_PRUNE_MS", "2");
         def("DM_VK_ENC_SPIN", "40");
         def("DM_VK_CHUNK", "512");
         def("DM_VK_ENC_BATCH", "4096");
         def("DM_VK_ENC_TAIL", "16384");
      } else {
         def("DM_VK_CHUNK", "512");
         def("DM_VK_ENC_BATCH", "8192");
         def("DM_VK_ENC_TAIL", "32768");
      }
   }
   if (fc) {
      def("DM_VK_PSO_ASYNC", "0");
      def("DM_VK_PREWARM_OVERLAP", "0");
   }
   /* A cache namespace of its own: the shaders are this driver's. */
   if (!getenv("DM_VK_PCACHE") && !getenv("DM_VK_PREWARM_FILE")) {
      char cache[1024];
      int n = snprintf(cache, sizeof(cache), "%s/vk_pipelines-MC7-malisx2.bin", path);
      if (n > 0 && (size_t)n < sizeof(cache))
         (void)setenv("DM_VK_PCACHE", cache, 0);
   }
   POLICY_LOG("MC7 malisx2 Peanuts: title=%s host=%s; native resolution and shader semantics retained",
              fc ? "FC" : "DB", rev);
   return true;
}

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static bool applied;
void mali_peanuts_policy_late(void)
{
   pthread_mutex_lock(&lock);
   if (!applied)
      applied = mali_peanuts_policy_apply();
   pthread_mutex_unlock(&lock);
}

#if defined(__ANDROID__) && !defined(MALI_POLICY_TEST)
__attribute__((constructor)) static void mali_peanuts_policy_init(void)
{
   mali_peanuts_policy_late();
}
#endif
