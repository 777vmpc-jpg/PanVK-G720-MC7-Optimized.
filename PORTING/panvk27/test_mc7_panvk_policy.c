/* SPDX-License-Identifier: MIT
 * Host test of mc7_panvk_policy.h against the b23 bridge code (the header
 * policies it shares) and against the values the b23 bridge logged for
 * FC 27 on Native 0.2.2.1 (SDK 37, 3421 MiB available, 8 GB device).
 * cc -std=c11 -D_GNU_SOURCE -Wall -Wextra -Werror -I../vendor-wrapper -I. */
#include <assert.h>
#include <stdio.h>
#include "mc7_p1_host.h"
#include "mc7_peanut_gpt.h"
#include "mc7_panvk_policy.h"

static const char *const keys[] = {
   "DM_RES_SCALE", "DM_VK_TEX_SOFT", "DM_VK_POOL_FB", "DM_VK_TABLE_PREMAKE",
   "DM_VK_GIVEBACK_ASYNC", "DM_VK_PRUNE_MS", "DM_VK_SB_GW", "DM_VK_GAR_MEMO",
   "DM_VK_UBM_HASH", "DM_VK_GMEM_BYPASS", "DM_VK_VIN_SKIP", "DM_VK_VB_FILTER",
   "DM_VK_DYN_FILTER", "DM_VK_DRV_MEMO", "DM_VK_DRV_STAMP", "DM_VK_TEX_MEMO",
   "DM_VK_PASS_KEEP", "DM_VK_BAR_KEEP", "DM_VK_CHUNK_PASS", "DM_VK_UPLOAD_MT",
   "DM_VK_UPLOAD_MT_MIN", "DM_THERMAL_CAP", "DM_VK_STRETCH", "DM_VK_PICTURE_ASPECT",
   "DM_VK_IMG_DEAD", "DM_VK_IMG_RESERVE_MB", "DM_VK_EAGER_TEX", "DM_VK_ADPF",
   "DM_VK_ADPF_GPU", "DM_VK_ADPF_SPAN", "DM_VK_GPU_FLOOR", "DM_VK_GPU_FLOOR_VIA",
   "DM_VK_GPU_FLOOR_ADPF", "DM_VK_GPU_FLOOR_PERIOD", "DM_VK_PSO_SLOTS",
   "DM_VK_PREWARM_MEM_MB", "DM_VK_PSO_PREP_MIN_AVAIL_MB", "DM_VK_PREWARM",
   "DM_VK_PSO_PREP_THREADS", "DM_VK_PCACHE", "DM_VK_PREWARM_FILE", "DM_MEM_FILEBACK",
   "DM_MEM_FILEBACK_KINDS", "DM_VK_CLASSIC_RP", "DM_VK_TBUF_GW", "DM_VK_PSO_ASYNC",
   "PN_LOCK_SPIN", "DM_VK_ADPF_PIPELINE", "DM_VK_ENC_SPIN", "DM_VK_REPLAY_NICE",
   "DM_VK_PACE_LOG", "DM_VK_IMG_LIMIT_MB", "DM_VK_TEX_RETYPE", "DM_VK_IMG_RETYPE",
   "DM_VK_UPLOAD_BATCH_MB", "DM_VK_UPLOAD_INFLIGHT_MB", "DM_VK_PREWARM_MAX",
   "DM_VK_PREWARM_OVERLAP", "DM_VK_ENC_BATCH", "DM_VK_ENC_TAIL", "DM_VK_GPUPROF",
   /* bridge or fork switches: reset only */
   "MC7_NAN_KEEP", "MC7_NAN_BITS", "MC7_NAN_GUARD", "MC7_NAN_HOLD", "MC7_TBUF_ATOMIC",
   "MC7_AUTO_20_9", "MC7_UW", "MC7_SERIAL_DISPATCH", "DM_VK_MALI_STAGING",
   "DM_VK_MALI_HOST_CACHED", "DM_VK_MALI_READBACK_OPT", "DM_VK_MALI_UPLOAD_OPT",
   "DM_VK_MALI_ARCH_OPT", "DM_VK_WB_MALI_SYNC", "DM_DIRTY_CHUNK", "DM_VK_MALI_SW_CACHE",
   "DM_VK_MALI_PASS_DUP_NULL", "DM_VK_MALI_CLIP_EMU", "DM_VK_MALI_BC_DECODE",
   "DM_VK_MALI_BC_ALIAS", "DM_VK_MALI_TEX_OUTPUT",
   /* user switches the tests set */
   "MC7_TBUF_GW", "MC7_CLASSIC_RP", "MC7_POWER_PROFILE", "MC7_BOOST",
   "MC7_ALT021_PERF", "MC7_IMG_LIMIT_MB", "MC7_UPLOAD_MT", "MC7_WITCHER_W5",
};
#define NKEYS (sizeof(keys) / sizeof(keys[0]))

/* Keys the bridge sets for itself or for the Mali fork only. */
static bool
bridge_only(const char *k)
{
   return !strncmp(k, "MC7_", 4) || !strncmp(k, "DM_VK_MALI_", 11) ||
          !strcmp(k, "DM_VK_WB_MALI_SYNC") || !strcmp(k, "DM_DIRTY_CHUNK") ||
          !strcmp(k, "DM_VK_PCACHE");
}

/* Keys the device-creation stage of b23 (static in the bridge, ported in
 * stage 4b-4e) may force later; checked against logged values instead. */
static bool
late(const char *k)
{
   static const char *const l[] = {
      "DM_VK_GPU_FLOOR", "DM_VK_GPU_FLOOR_ADPF", "DM_VK_ADPF", "DM_VK_ADPF_GPU",
      "DM_VK_ADPF_SPAN", "DM_VK_GPU_FLOOR_VIA", "DM_VK_IMG_LIMIT_MB", "DM_VK_ENC_BATCH",
      "DM_VK_ENC_TAIL", "DM_VK_UPLOAD_MT", "DM_VK_UPLOAD_MT_MIN",
   };
   for (unsigned i = 0; i < sizeof(l) / sizeof(l[0]); i++)
      if (!strcmp(l[i], k))
         return true;
   return false;
}

static void
reset(const char *temp, const char *build)
{
   for (unsigned i = 0; i < NKEYS; i++)
      assert(!unsetenv(keys[i]));
   if (temp)
      assert(!setenv("DM_TEMP", temp, 1));
   else
      assert(!unsetenv("DM_TEMP"));
   if (build)
      assert(!setenv("DM_BUILD_COMMIT", build, 1));
   else
      assert(!unsetenv("DM_BUILD_COMMIT"));
}

static bool
eq(const char *k, const char *v)
{
   const char *e = getenv(k);
   if (!v)
      return !e;
   return e && !strcmp(e, v);
}

static void
expect(const char *k, const char *v)
{
   if (!eq(k, v)) {
      fprintf(stderr, "%s=%s, expected %s (DM_TEMP=%s DM_BUILD_COMMIT=%s)\n", k,
              getenv(k) ? getenv(k) : "(unset)", v ? v : "(unset)", getenv("DM_TEMP"),
              getenv("DM_BUILD_COMMIT") ? getenv("DM_BUILD_COMMIT") : "(unset)");
      assert(0);
   }
}

int
main(void)
{
   const char *hosts[] = {"8d8214e74b60", "7ee9f0c957e9", "b208b0cc8ca4"};
   const char *titles[] = {"/t/0100C49025D3E000", "/t/010035F022078000", "/t/0100F7E00C70E000",
                           "/t/01003D100E9C6000", "/t/0100F2C0115B6000", "/t/0000000000000000"};
   const unsigned avail = 3421, total = 15000; /* above 9 GiB: no file-back */
   struct mc7_pvk_policy p;

   /* Predicates: same as the bridge's. */
   const char *builds[] = {"8d8214e74b60", "7ee9f0c957e9", "b208b0cc8ca4", "b208b0cc8ca5",
                           "b208b0cc8ca", "663e598b3c93", ""};
   for (unsigned i = 0; i < sizeof(builds) / sizeof(builds[0]); i++) {
      assert(mc7_pvk_host_021(builds[i]) == p1_host_021(builds[i]));
      assert(mc7_pvk_host_022(builds[i]) == p1_host_022(builds[i]));
   }
   assert(!mc7_pvk_host_022(NULL) && !mc7_pvk_host_021(NULL));
   const char *temps[] = {"/a/0100C49025D3E000", "/a/0100C49025D3E000/x", "/a/0100C49025D3E0001",
                          "/a/x0100C49025D3E000", "0100C49025D3E000"};
   for (unsigned i = 0; i < sizeof(temps) / sizeof(temps[0]); i++) {
      assert(!setenv("DM_TEMP", temps[i], 1));
      assert(mc7_pvk_title(MC7_PVK_TITLE_FC) == p1_title("/0100C49025D3E000"));
   }

   /* Outside a title process nothing is set. */
   reset(NULL, "b208b0cc8ca4");
   mc7_pvk_apply_with(&p, avail, total, 37);
   assert(!p.peanuts && p.n == 0 && !getenv("PN_LOCK_SPIN"));
   reset("relative/0100C49025D3E000", "b208b0cc8ca4");
   mc7_pvk_apply_with(&p, avail, total, 37);
   assert(!p.peanuts && p.n == 0);

   /* Against the b23 code the bridge runs at HAL open, then its
    * peanut_gpt defaults at device creation: same values for every host key
    * the later, forced stage does not touch. */
   for (unsigned h = 0; h < 3; h++) {
      for (unsigned t = 0; t < 6; t++) {
         char ref[NKEYS][128];
         bool set[NKEYS];
         reset(titles[t], hosts[h]);
         (void)mc7_cv6_performance(hosts[h]);
         (void)mc7_w5_witcher_defaults(hosts[h]);
         (void)mc7_alt021_start(hosts[h], avail);
         mc7_peanut_gpt_apply_defaults(false);
         for (unsigned k = 0; k < NKEYS; k++) {
            const char *v = getenv(keys[k]);
            set[k] = v != NULL;
            snprintf(ref[k], sizeof(ref[k]), "%s", v ? v : "");
         }
         reset(titles[t], hosts[h]);
         mc7_pvk_apply_with(&p, avail, total, 37);
         assert(p.peanuts && p.portable);
         for (unsigned k = 0; k < NKEYS; k++) {
            if (bridge_only(keys[k]) || late(keys[k]))
               continue;
            if (set[k])
               expect(keys[k], ref[k]);
         }
         /* The policy's own additions on these hosts. */
         assert(eq("DM_VK_PCACHE", NULL) == (t == 5));
         if (t != 5)
            assert(strstr(getenv("DM_VK_PCACHE"), "vk_pipelines-MC7_panvk27-g720.bin"));
         assert(!getenv("DM_VK_MALI_BC_DECODE") && !getenv("MC7_NAN_HOLD"));
      }
   }

   /* FC 27 on 0.2.2.1 with the b23 log's inputs: the values b23 logged
    * (P38, P40, P49, P58, CV2P11, CV2P15, "ArbitrateLock spin: up to 50"). */
   reset("/t/0100C49025D3E000", "b208b0cc8ca4");
   assert(!setenv("DM_VK_PSO_ASYNC", "2", 1)); /* the launcher's */
   mc7_pvk_apply_with(&p, 3421, 7600, 37);
   expect("DM_VK_SB_GW", "0");
   expect("DM_VK_GAR_MEMO", "0");
   expect("DM_VK_UBM_HASH", "0");
   expect("DM_VK_GMEM_BYPASS", "0");
   expect("DM_VK_TBUF_GW", "0");
   expect("DM_VK_CLASSIC_RP", "1");
   expect("DM_VK_PSO_ASYNC", "0");
   expect("PN_LOCK_SPIN", "50");
   expect("DM_VK_IMG_RESERVE_MB", "1536");
   expect("DM_VK_UPLOAD_BATCH_MB", "16");
   expect("DM_VK_UPLOAD_INFLIGHT_MB", "32");
   expect("DM_VK_PREWARM_MAX", "1024");
   expect("DM_VK_TEX_MEMO", "1");
   expect("DM_VK_ENC_BATCH", "8192");
   expect("DM_VK_ENC_TAIL", "32768");
   expect("DM_VK_PRUNE_MS", "2");
   expect("DM_VK_TABLE_PREMAKE", "1");
   expect("DM_VK_POOL_FB", "1");
   expect("DM_VK_BAR_KEEP", "1");
   expect("DM_VK_CHUNK_PASS", "0");
   expect("DM_VK_GIVEBACK_ASYNC", "1");
   expect("DM_VK_VIN_SKIP", "1");
   expect("DM_VK_DRV_STAMP", "1");
   expect("DM_VK_UPLOAD_MT", "3");
   expect("DM_VK_UPLOAD_MT_MIN", "262144");
   expect("DM_VK_IMG_LIMIT_MB", "1600");
   expect("DM_VK_ADPF_SPAN", "100");
   expect("DM_VK_GPU_FLOOR_PERIOD", "0");
   expect("DM_VK_GPU_FLOOR", "1");
   expect("DM_VK_GPU_FLOOR_VIA", "adpf");
   expect("DM_VK_ADPF_PIPELINE", "1");
   expect("DM_VK_TEX_RETYPE", "1");
   expect("DM_VK_IMG_RETYPE", "1");
   expect("DM_VK_PSO_SLOTS", "2");
   expect("DM_VK_PREWARM", "2");
   expect("DM_MEM_FILEBACK", "1");
   expect("DM_MEM_FILEBACK_KINDS", "shader");
   expect("DM_THERMAL_CAP", "1");
   assert(p.fc && p.host022 && !p.host021);

   /* A launcher or user value stays, except where b23 forced it. */
   reset("/t/0100C49025D3E000", "b208b0cc8ca4");
   assert(!setenv("DM_VK_SB_GW", "1", 1) && !setenv("DM_VK_ENC_SPIN", "10", 1));
   assert(!setenv("DM_VK_CLASSIC_RP", "0", 1) && !setenv("DM_VK_UPLOAD_MT", "6", 1));
   mc7_pvk_apply_with(&p, avail, total, 37);
   expect("DM_VK_SB_GW", "1");
   expect("DM_VK_ENC_SPIN", "10");
   expect("DM_VK_CLASSIC_RP", "1");
   expect("DM_VK_UPLOAD_MT", "3");
   reset("/t/0100C49025D3E000", "b208b0cc8ca4");
   assert(!setenv("MC7_CLASSIC_RP", "0", 1) && !setenv("MC7_UPLOAD_MT", "4", 1));
   mc7_pvk_apply_with(&p, avail, total, 37);
   expect("DM_VK_CLASSIC_RP", "0");
   expect("DM_VK_UPLOAD_MT", "4");

   /* Texel-buffer write-back asked for: no SB_GW, TBUF_GW as asked. */
   reset("/t/0100C49025D3E000", "b208b0cc8ca4");
   assert(!setenv("MC7_TBUF_GW", "1", 1));
   mc7_pvk_apply_with(&p, avail, total, 37);
   expect("DM_VK_TBUF_GW", "1");
   expect("DM_VK_SB_GW", NULL);
   expect("DM_VK_GAR_MEMO", "0");
   reset("/t/0100C49025D3E000", "b208b0cc8ca4");
   assert(!setenv("MC7_TBUF_GW", "0", 1));
   mc7_pvk_apply_with(&p, avail, total, 37);
   expect("DM_VK_SB_GW", "0");

   /* FC on 0.2.1: B5 as is, no 0.2.2 switches. */
   reset("/t/0100C49025D3E000", "8d8214e74b60");
   mc7_pvk_apply_with(&p, avail, total, 37);
   expect("DM_VK_SB_GW", NULL);
   expect("DM_VK_GAR_MEMO", NULL);
   expect("DM_VK_UPLOAD_MT", "3");
   expect("DM_VK_UPLOAD_MT_MIN", "262144");
   expect("DM_VK_PSO_ASYNC", "0");

   /* Hogwarts: dynamic rendering, write-back on, two compilers, floor. */
   reset("/t/0100F7E00C70E000", "b208b0cc8ca4");
   mc7_pvk_apply_with(&p, avail, total, 37);
   expect("DM_VK_CLASSIC_RP", "0");
   expect("DM_VK_TBUF_GW", "1");
   expect("DM_VK_PSO_ASYNC", NULL);
   expect("DM_VK_PSO_PREP_THREADS", "2");
   expect("DM_VK_PREWARM_MEM_MB", "2560");
   expect("DM_VK_REPLAY_NICE", "-8");
   expect("DM_VK_GPU_FLOOR", "1");
   expect("DM_RES_SCALE", "1");
   expect("DM_VK_SB_GW", NULL);

   /* TOTK on 0.2.2.1: b23's balanced floor off, frame span kept. */
   reset("/t/0100F2C0115B6000", "b208b0cc8ca4");
   mc7_pvk_apply_with(&p, avail, total, 37);
   expect("DM_VK_GPU_FLOOR", "0");
   expect("DM_VK_GPU_FLOOR_ADPF", "0");
   expect("DM_VK_ADPF_SPAN", "100");
   reset("/t/0100F2C0115B6000", "b208b0cc8ca4");
   assert(!setenv("MC7_POWER_PROFILE", "performance", 1));
   mc7_pvk_apply_with(&p, avail, total, 37);
   expect("DM_VK_GPU_FLOOR", "1");

   /* The Witcher 3: 16:9 picture, floor 100 through ADPF. */
   reset("/t/01003D100E9C6000", "b208b0cc8ca4");
   mc7_pvk_apply_with(&p, avail, total, 37);
   expect("DM_VK_PICTURE_ASPECT", "16:9");
   expect("DM_VK_STRETCH", "0");
   expect("DM_VK_GPU_FLOOR", "100");
   expect("DM_VK_IMG_RESERVE_MB", "1024");

   /* Unknown host: the generic part only. */
   reset("/t/0100C49025D3E000", "b208b0cc8ca5");
   mc7_pvk_apply_with(&p, avail, total, 37);
   expect("PN_LOCK_SPIN", "50");
   expect("DM_VK_TBUF_GW", "0");
   expect("DM_VK_PSO_ASYNC", "0");
   expect("DM_VK_SB_GW", NULL);
   expect("DM_VK_ENC_BATCH", NULL);
   expect("DM_VK_PCACHE", NULL);
   assert(!p.portable);

   /* A given pipeline cache file is kept. */
   reset("/t/0100C49025D3E000", "b208b0cc8ca4");
   assert(!setenv("DM_VK_PCACHE", "/x/mine.bin", 1));
   mc7_pvk_apply_with(&p, avail, total, 37);
   expect("DM_VK_PCACHE", "/x/mine.bin");

   /* The record fits and marks kept values. */
   reset("/t/0100C49025D3E000", "b208b0cc8ca4");
   assert(!setenv("DM_VK_ENC_SPIN", "10", 1));
   mc7_pvk_apply_with(&p, avail, 7600, 37);
   assert(p.n > 30 && p.n < MC7_PVK_MAX_SET);
   bool seen = false;
   for (unsigned i = 0; i < p.n; i++) {
      for (unsigned j = 0; j < i; j++)
         assert(strcmp(p.e[i].key, p.e[j].key));
      if (!strcmp(p.e[i].key, "DM_VK_ENC_SPIN")) {
         assert(!p.e[i].changed && !strcmp(p.e[i].value, "10"));
         seen = true;
      }
   }
   assert(seen);

   puts("MC7 PanVK27 policy: b23 host profile, user values and title gates PASS");
   return 0;
}
