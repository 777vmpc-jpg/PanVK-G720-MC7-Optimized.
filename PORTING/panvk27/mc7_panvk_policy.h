/* SPDX-License-Identifier: MIT
 *
 * MC7 PanVK27 G720: the Peanuts Native host profile of MC7 b23, set when the
 * driver library is loaded (before the host reads it; the b23 bridge set it
 * at HAL open and at device creation).
 *
 * Derived from b23 on the portable hosts
 * (Native 0.2.1 8d8214e74b60, 0.2.2 7ee9f0c957e9, 0.2.2.1 b208b0cc8ca4) for
 * FC 27, DRAGON BALL Sparking! ZERO, Hogwarts Legacy, The Witcher 3 and TOTK,
 * and b23's generic part for every title. Only switches the host itself
 * reads are set. Left out, because they belong to the Arm driver or to the
 * bridge itself: DM_VK_MALI_*, MC7_* bridge switches (NaN guards, texel
 * atomics, ultrawide), texture conversions, the FC 20:9 camera plan and the
 * bridge's replay-thread affinity. The pipeline cache gets a PanVK file of
 * its own, so b23's file is never read or replaced.
 *
 * "forced" entries replace a launcher value exactly where b23 did; all the
 * others never replace a launcher, Extra environment or user value.
 * b27 tunes submission splits and image lifetimes for b208b0cc8ca4 FC only.
 * Nothing is set outside a Peanuts title process (DM_TEMP).
 */
#pragma once

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MC7_PVK_TITLE_FC       "/0100C49025D3E000"
#define MC7_PVK_TITLE_DB       "/010035F022078000"
#define MC7_PVK_TITLE_HOGWARTS "/0100F7E00C70E000"
#define MC7_PVK_TITLE_W3       "/01003D100E9C6000"
#define MC7_PVK_TITLE_TOTK     "/0100F2C0115B6000"
#define MC7_PVK_TITLE_DS2      "/0100AD80208A8000"

#define MC7_PVK_MAX_SET 64

struct mc7_pvk_entry {
   const char *key;
   char value[24];  /* the value in effect after the policy (cut for the log) */
   bool changed;    /* false: the value already given was kept */
};

struct mc7_pvk_policy {
   bool peanuts;    /* DM_TEMP names a title directory */
   bool host021, host022, portable;
   bool fc, db, hogwarts, w3, totk, ds2;
   unsigned avail_mib, total_mib;
   int sdk;
   unsigned n;
   struct mc7_pvk_entry e[MC7_PVK_MAX_SET];
};

/* Same test as the bridge's p1_title(): DM_TEMP holds "/<16 hex digits>"
 * followed by the end or a slash. */
static inline bool
mc7_pvk_title(const char *id)
{
   const char *temp = getenv("DM_TEMP");
   const char *p = temp ? strstr(temp, id) : NULL;
   return p && (p[17] == '\0' || p[17] == '/');
}

/* Exact release revisions only, as the bridge's p1_host_021/022(). */
static inline bool
mc7_pvk_host_021(const char *build)
{
   return build && !strcmp(build, "8d8214e74b60");
}

static inline bool
mc7_pvk_host_022(const char *build)
{
   return build && (!strcmp(build, "7ee9f0c957e9") || !strcmp(build, "b208b0cc8ca4"));
}

static inline bool
mc7_pvk_is(const char *name, const char *value)
{
   const char *v = getenv(name);
   return v && !strcmp(v, value);
}

static inline bool
mc7_pvk_off(const char *name)
{
   return mc7_pvk_is(name, "0");
}

static inline void
mc7_pvk_note(struct mc7_pvk_policy *p, const char *key, bool changed)
{
   for (unsigned i = 0; i < p->n; i++) {
      if (!strcmp(p->e[i].key, key)) {
         const char *v = getenv(key);
         snprintf(p->e[i].value, sizeof(p->e[i].value), "%s", v ? v : "");
         p->e[i].changed |= changed;
         return;
      }
   }
   if (p->n >= MC7_PVK_MAX_SET)
      return;
   const char *v = getenv(key);
   p->e[p->n].key = key;
   snprintf(p->e[p->n].value, sizeof(p->e[p->n].value), "%s", v ? v : "");
   p->e[p->n].changed = changed;
   p->n++;
}

/* setenv(key, value, force) with a record for the log. */
#ifdef MC7_PVK_HOST_DRAW_DEFAULTS
/* The host's own draw path: these b23 switches assumed the b23 Arm vendor bridge (its
 * texel-buffer mirrors among them), so a PanVK driver leaves them to the host. */
static inline bool
mc7_pvk_host_draw_key(const char *key)
{
   static const char *const keys[] = {
      "DM_VK_SB_GW", "DM_VK_TBUF_GW", "DM_VK_CLASSIC_RP", "DM_VK_GAR_MEMO",
      "DM_VK_UBM_HASH", "DM_VK_GMEM_BYPASS", "DM_VK_TEX_RETYPE", "DM_VK_IMG_RETYPE",
      "DM_VK_DRV_MEMO", "DM_VK_DRV_STAMP", "DM_VK_TEX_MEMO",
   };
   for (unsigned i = 0; i < sizeof(keys) / sizeof(keys[0]); i++)
      if (!strcmp(key, keys[i]))
         return true;
   return false;
}
#endif

static inline void
mc7_pvk_set(struct mc7_pvk_policy *p, const char *key, const char *value, bool force)
{
#ifdef MC7_PVK_HOST_DRAW_DEFAULTS
   if (mc7_pvk_host_draw_key(key))
      return;
#endif
   const char *old = getenv(key);
   bool changed = false;
   if ((force || !old) && (!old || strcmp(old, value)))
      changed = !setenv(key, value, 1);
   mc7_pvk_note(p, key, changed);
}

/* b23 mc7_alt021_start(): an unset, or numeric and above two, worker count
 * becomes two; zero, one, two and anything else given stay. */
static inline void
mc7_pvk_cap_two(struct mc7_pvk_policy *p, const char *key)
{
   const char *s = getenv(key);
   char *end = NULL;
   long n = s ? strtol(s, &end, 10) : 0;
   if (!s || (end != s && !*end && n > 2))
      mc7_pvk_set(p, key, "2", true);
}

/* avail_mib: MemAvailable, total_mib: MemTotal (MiB; 0 when unknown),
 * sdk: Android API level. */
static inline void
mc7_pvk_apply_with(struct mc7_pvk_policy *p, unsigned avail_mib, unsigned total_mib, int sdk)
{
   memset(p, 0, sizeof(*p));
   const char *temp = getenv("DM_TEMP");
   if (!temp || temp[0] != '/')
      return;
   p->peanuts = true;
   p->avail_mib = avail_mib;
   p->total_mib = total_mib;
   p->sdk = sdk;
   const char *build = getenv("DM_BUILD_COMMIT");
   p->host021 = mc7_pvk_host_021(build);
   p->host022 = mc7_pvk_host_022(build);
   p->portable = p->host021 || p->host022;
   const bool fc = p->fc = mc7_pvk_title(MC7_PVK_TITLE_FC);
   const bool db = p->db = mc7_pvk_title(MC7_PVK_TITLE_DB);
   const bool hog = p->hogwarts = mc7_pvk_title(MC7_PVK_TITLE_HOGWARTS);
   const bool w3 = p->w3 = mc7_pvk_title(MC7_PVK_TITLE_W3);
   const bool totk = p->totk = mc7_pvk_title(MC7_PVK_TITLE_TOTK);
   const bool ds2 = p->ds2 = mc7_pvk_title(MC7_PVK_TITLE_DS2);
   const bool portable = p->portable;
   const bool host022 = p->host022;
   bool fc27_pacing = false;
#ifdef MC7_PVK_HOST_DRAW_DEFAULTS
   fc27_pacing = fc && build && !strcmp(build, "b208b0cc8ca4") &&
                 !mc7_pvk_off("MC7_FC_FRAME");
#endif
   /* b23 p1_021_profile(), mc7_w5_witcher(), mc7_w6_witcher(), MC7_BOOST. */
   const bool profile = portable && (fc || totk || hog || db);
   const bool w5 = portable && w3 && !mc7_pvk_off("MC7_WITCHER_W5");
   const bool w6 = w5 && !mc7_pvk_off("MC7_WITCHER_W6");
   const bool boost = !mc7_pvk_off("MC7_BOOST");

   /* 1. b23 mc7_cv6_performance() (HAL open). */
   if (portable && (fc || db || w3 || hog)) {
      if (w3 || hog) {
         /* B7 native detail: original resolution and all mips. */
         const char *s = getenv("DM_RES_SCALE");
         const bool ss = s && (!strcmp(s, "1.25") || !strcmp(s, "1.5") || !strcmp(s, "2"));
         if (!ss)
            mc7_pvk_set(p, "DM_RES_SCALE", "1", true);
         mc7_pvk_set(p, "DM_VK_TEX_SOFT", "0", true);
         /* B8 (the host part). */
         mc7_pvk_set(p, "DM_VK_POOL_FB", "1", false);
         mc7_pvk_set(p, "DM_VK_TABLE_PREMAKE", "1", false);
      }
      if (fc || db || hog)
         mc7_pvk_set(p, "DM_VK_GIVEBACK_ASYNC", "1", false);
      if (fc) {
         mc7_pvk_set(p, "DM_VK_POOL_FB", "1", false);
         mc7_pvk_set(p, "DM_VK_TABLE_PREMAKE", "1", false);
         mc7_pvk_set(p, "DM_VK_PRUNE_MS", "2", false);
         if (host022) {
            /* B23: no walk of the texel-buffer index on every draw (~35 us a
             * draw on 0.2.2.1 against ~7 on 0.2.1); its marks have no reader
             * while DM_VK_TBUF_GW=0. MC7_TBUF_GW=1 keeps the default. */
            const char *tgw = getenv("MC7_TBUF_GW");
            if (!(tgw && *tgw && strcmp(tgw, "0")))
               mc7_pvk_set(p, "DM_VK_SB_GW", "0", false);
            mc7_pvk_set(p, "DM_VK_GAR_MEMO", "0", false);
            mc7_pvk_set(p, "DM_VK_UBM_HASH", "0", false);
            mc7_pvk_set(p, "DM_VK_GMEM_BYPASS", "0", false);
         }
      }
      mc7_pvk_set(p, "DM_VK_VIN_SKIP", "1", false);
      mc7_pvk_set(p, "DM_VK_VB_FILTER", "1", false);
      mc7_pvk_set(p, "DM_VK_DYN_FILTER", "1", false);
      mc7_pvk_set(p, "DM_VK_DRV_MEMO", "1", false);
      mc7_pvk_set(p, "DM_VK_DRV_STAMP", "1", false);
      mc7_pvk_set(p, "DM_VK_TEX_MEMO", "1", false);
      mc7_pvk_set(p, "DM_VK_PASS_KEEP", "1", false);
      mc7_pvk_set(p, "DM_VK_BAR_KEEP", "1", false);
      /* FC match samples cluster around 400 draws. Avoid splitting off a
       * tiny tail at 384. Retain overlap on heavier scenes and let a long
       * tile pass run a little further before a forced store and reload. */
      if (fc27_pacing) {
         mc7_pvk_set(p, "DM_VK_CHUNK", "512", false);
         mc7_pvk_set(p, "DM_VK_CHUNK_PASS", "640", false);
         /* b208 compares layout, binding metadata and descriptor contents.
          * PanVK keeps unmodified slots across pushes in the same set. */
         mc7_pvk_set(p, "DM_VK_PUSH_DELTA", "1", false);
         /* Identical CPU pages only. The host excludes pending GPU writes. */
         mc7_pvk_set(p, "DM_VK_REUP_SAME", "1", false);
      }
#ifndef MC7_PVK_HOST_DRAW_DEFAULTS
      mc7_pvk_set(p, "DM_VK_CHUNK_PASS", "0", false);
#endif
      mc7_pvk_set(p, "DM_VK_UPLOAD_MT", host022 ? "3" : "5", false);
      mc7_pvk_set(p, "DM_VK_UPLOAD_MT_MIN", host022 ? "262144" : "131072", false);
      mc7_pvk_set(p, "DM_THERMAL_CAP", "1", false);
   }

   /* 2. b23 mc7_w5_witcher_defaults() (the host part). */
   if (w5) {
      mc7_pvk_set(p, "DM_VK_STRETCH", "0", true);
      mc7_pvk_set(p, "DM_VK_PICTURE_ASPECT", "16:9", true);
      mc7_pvk_set(p, "DM_VK_IMG_DEAD", "0", false);
      mc7_pvk_set(p, "DM_VK_IMG_RESERVE_MB", "1024", false);
      mc7_pvk_set(p, "DM_VK_EAGER_TEX", "1", false);
      mc7_pvk_set(p, "DM_VK_POOL_FB", "1", false);
      if (boost) {
         mc7_pvk_set(p, "DM_VK_ADPF", "1", false);
         mc7_pvk_set(p, "DM_VK_ADPF_GPU", "1", false);
         mc7_pvk_set(p, "DM_VK_ADPF_SPAN", "100", false);
         if (w6) {
            mc7_pvk_set(p, "DM_VK_GPU_FLOOR", "100", false);
            mc7_pvk_set(p, "DM_VK_GPU_FLOOR_VIA", "adpf", false);
            mc7_pvk_set(p, "DM_VK_GPU_FLOOR_ADPF", "1", false);
            mc7_pvk_set(p, "DM_VK_GPU_FLOOR_PERIOD", "0", false);
         }
      }
      mc7_pvk_set(p, "DM_THERMAL_CAP", "1", false);
   }

   /* 3. b23 mc7_alt021_start(): startup compile workers and memory floor. */
   if (portable && (profile || w5) && !mc7_pvk_off("MC7_ALT021_PERF")) {
      mc7_pvk_set(p, "DM_VK_PSO_SLOTS", avail_mib && avail_mib < 2048u ? "1" : "2", false);
      const char *floor = hog ? "2560" : "2048";
      mc7_pvk_set(p, "DM_VK_PREWARM_MEM_MB", floor, false);
      mc7_pvk_set(p, "DM_VK_PSO_PREP_MIN_AVAIL_MB", floor, false);
      if (fc || w5 || hog)
         mc7_pvk_cap_two(p, "DM_VK_PREWARM");
      if (hog)
         mc7_pvk_cap_two(p, "DM_VK_PSO_PREP_THREADS");
      /* b23 kept its pipeline cache in its own file (B10). PanVK gets its
       * own too, so neither driver reads or replaces the other's. */
      if (!getenv("DM_VK_PCACHE") && !getenv("DM_VK_PREWARM_FILE")) {
         char cache[1024];
         int n = snprintf(cache, sizeof(cache), "%s/vk_pipelines-MC7_panvk27-g720.bin", temp);
         if (n > 0 && (size_t)n < sizeof(cache))
            mc7_pvk_set(p, "DM_VK_PCACHE", cache, false);
      }
   }

   /* 4. b23 mc7_performance_defaults() (device creation). */
   /* 4a. mc7_peanut_gpt_apply_defaults(), the host part. */
   if (total_mib > 0 && total_mib <= 9216u) {
      mc7_pvk_set(p, "DM_MEM_FILEBACK", "1", false);
      mc7_pvk_set(p, "DM_MEM_FILEBACK_KINDS", fc ? "shader" : "shader,texture", fc);
   }
   const char *crp = getenv("MC7_CLASSIC_RP");
   mc7_pvk_set(p, "DM_VK_CLASSIC_RP", crp && *crp ? crp : (hog ? "0" : "1"), true);
   const char *tgw = getenv("MC7_TBUF_GW");
   mc7_pvk_set(p, "DM_VK_TBUF_GW", tgw && *tgw ? tgw : ((hog || ds2) ? "1" : "0"), true);
   if (fc)
      mc7_pvk_set(p, "DM_VK_PSO_ASYNC", "0", true);
   mc7_pvk_set(p, "PN_LOCK_SPIN", "50", false);
   mc7_pvk_set(p, "DM_VK_GPU_FLOOR", "1", false);
   mc7_pvk_set(p, "DM_VK_GPU_FLOOR_ADPF", "1", false);
   mc7_pvk_set(p, "DM_VK_ADPF", "1", false);
   mc7_pvk_set(p, "DM_VK_ADPF_GPU", "1", false);
   mc7_pvk_set(p, "DM_VK_ADPF_PIPELINE", "1", false);
   mc7_pvk_set(p, "DM_VK_ADPF_SPAN", "100", false);
   mc7_pvk_set(p, "DM_VK_ENC_SPIN", "25", false);
   if (!build || !*build)
      return;
   /* The rest of b23's device-creation profile exists for the portable
    * hosts only (the user's 0.2.2.1 among them); others keep 4a. */
   if (!portable)
      return;

   /* 4b. ADPF work reports and the GPU floor. */
   const bool p55 = !mc7_pvk_off("MC7_ADPF_TITLES") && profile && (db || hog);
   const bool frame_work = boost && ((profile && fc) || (profile && totk) || p55 || w5);
   if (frame_work && p55) {
      mc7_pvk_set(p, "DM_VK_GPU_FLOOR", "1", true);
      mc7_pvk_set(p, "DM_VK_GPU_FLOOR_ADPF", "1", true);
      mc7_pvk_set(p, "DM_VK_ADPF", "1", true);
      mc7_pvk_set(p, "DM_VK_ADPF_GPU", "1", true);
      mc7_pvk_set(p, "DM_VK_ADPF_SPAN", "100", true);
      mc7_pvk_set(p, "DM_VK_REPLAY_NICE", "-8", false);
   }
   if (frame_work) {
      mc7_pvk_set(p, "DM_VK_ADPF", "1", false);
      mc7_pvk_set(p, "DM_VK_ADPF_GPU", "1", false);
      mc7_pvk_set(p, "DM_VK_ADPF_SPAN", "100", false);
      mc7_pvk_set(p, "DM_VK_GPU_FLOOR_PERIOD", "0", false);
   }
   /* 4c. b23's compatibility branch (these hosts are not "reviewed"). */
   if (!mc7_pvk_is("MC7_POWER_PROFILE", "performance") && !p55 && !(boost && w6) &&
       !(boost && fc)) {
      mc7_pvk_set(p, "DM_VK_GPU_FLOOR", "0", true);
      mc7_pvk_set(p, "DM_VK_GPU_FLOOR_ADPF", "0", true);
      if (!frame_work)
         mc7_pvk_set(p, "DM_VK_ADPF_SPAN", "0", true);
   }
   mc7_pvk_set(p, "DM_THERMAL_CAP", "1", false);
   mc7_pvk_set(p, "DM_VK_PACE_LOG", "5000", false);
   if (boost && fc) {
      mc7_pvk_set(p, "DM_VK_GPU_FLOOR", "1", true);
      mc7_pvk_set(p, "DM_VK_GPU_FLOOR_ADPF", "1", true);
      mc7_pvk_set(p, "DM_VK_GPU_FLOOR_VIA", "adpf", true);
      mc7_pvk_set(p, "DM_VK_GPU_FLOOR_PERIOD", "0", false);
   }

   /* 4d. b23 p38_fc_defaults(): FC frame and memory profile. */
   if (fc && !mc7_pvk_off("MC7_FC_FRAME")) {
      /* b208b0cc8ca4 disables the recent-working-set guard and PSI
       * policy under a pinned limit. Let it account for the actual BC
       * allocations and protect fresh textures. The sweep of superseded
        * GPU-written images (DM_VK_IMG_DEAD) stays off: with it on, the
        * b27 test showed white UI panels and a corrupted scene on entering
        * a match. DM_VK_IMG_DEAD=1 in Extra environment turns it back on.
        * Other hosts retain P49. */
      if (fc27_pacing) {
         mc7_pvk_set(p, "DM_VK_IMG_PSI", "1", false);
         mc7_pvk_set(p, "DM_VK_IMG_DEAD", "0", false);
         mc7_pvk_set(p, "DM_VK_TEX_LINGER_FRESH", "1", false);
      }
      if (!getenv("DM_VK_IMG_LIMIT_MB")) {
         const char *il = getenv("MC7_IMG_LIMIT_MB");
         if (!il || !*il)
            il = fc27_pacing ? "0" : "1600";
         if (strcmp(il, "0"))
            mc7_pvk_set(p, "DM_VK_IMG_LIMIT_MB", il, true);
      }
      mc7_pvk_set(p, "DM_VK_ADPF", "1", false);
      mc7_pvk_set(p, "DM_VK_ADPF_PIPELINE", "1", false);
      mc7_pvk_set(p, "DM_VK_ADPF_GPU", "1", false);
      mc7_pvk_set(p, "DM_VK_TEX_RETYPE", "1", false);
      mc7_pvk_set(p, "DM_VK_IMG_RETYPE", "1", false);
      mc7_pvk_set(p, "DM_VK_PACE_LOG", "5000", false);
      mc7_pvk_set(p, "DM_THERMAL_CAP", "1", false);
      /* mc7_b2_fc_budget(avail, Android 17, portable host). */
      const bool a17 = sdk >= 37;
      const char *reserve, *batch, *inflight, *prewarm;
      if (a17) {
         if (avail_mib < 3584u) {
            reserve = "1536"; batch = "16"; inflight = "32"; prewarm = "1024";
         } else {
            reserve = "1152"; batch = "24"; inflight = "48"; prewarm = "3072";
         }
      } else if (!avail_mib || avail_mib < 1536u) {
         reserve = "1024"; batch = "16"; inflight = "32"; prewarm = "1024";
      } else if (avail_mib < 3584u) {
         reserve = "1024"; batch = "16"; inflight = "48"; prewarm = "2048";
      } else {
         reserve = "896"; batch = "24"; inflight = "64"; prewarm = "3072";
      }
      mc7_pvk_set(p, "DM_VK_IMG_RESERVE_MB", reserve, false);
      mc7_pvk_set(p, "DM_VK_UPLOAD_BATCH_MB", batch, false);
      mc7_pvk_set(p, "DM_VK_UPLOAD_INFLIGHT_MB", inflight, false);
      mc7_pvk_set(p, "DM_VK_PREWARM_MAX", prewarm, false);
      mc7_pvk_set(p, "DM_VK_PREWARM", "2", false);
      mc7_pvk_set(p, "DM_VK_PSO_SLOTS", "2", false);
      mc7_pvk_set(p, "DM_VK_PREWARM_OVERLAP", "0", false);
      /* Feed the encoder earlier when replay is contending with present. */
      mc7_pvk_set(p, "DM_VK_ENC_BATCH", fc27_pacing ? "4096" : "8192", !fc27_pacing);
      mc7_pvk_set(p, "DM_VK_ENC_TAIL", fc27_pacing ? "16384" : "32768", !fc27_pacing);
      if (mc7_pvk_is("MC7_FC_CROWD_TEST", "1")) {
         mc7_pvk_set(p, "DM_VK_BAR_KEEP", "0", false);
         mc7_pvk_set(p, "DM_VK_GPUPROF", "600", false);
      }
      mc7_pvk_set(p, "DM_VK_TEX_MEMO", mc7_pvk_is("MC7_FC_CROWD_MEMO_OFF", "1") ? "0" : "1", false);
   }

   /* 4e. b23 p58_wide_upload() and p59_gpu_prof(). */
   if (profile && !mc7_pvk_off("MC7_UPLOAD_WIDE") && (fc || db || hog)) {
      const char *mt = getenv("MC7_UPLOAD_MT"), *mn = getenv("MC7_UPLOAD_MT_MIN");
      const bool stock = fc || host022;
      mc7_pvk_set(p, "DM_VK_UPLOAD_MT", mt && *mt ? mt : (stock ? "3" : "5"), true);
      mc7_pvk_set(p, "DM_VK_UPLOAD_MT_MIN", mn && *mn ? mn : (stock ? "262144" : "131072"), true);
   }
   const char *prof = getenv("MC7_GPU_PROF");
   if (profile && prof && atoi(prof) > 0 && (fc || db || hog))
      mc7_pvk_set(p, "DM_VK_GPUPROF", prof, false);
}
