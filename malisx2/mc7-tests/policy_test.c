/* SPDX-License-Identifier: MIT */
#define _POSIX_C_SOURCE 200809L
#define MALI_POLICY_TEST 1
#include "../src/vk/mali_peanuts_policy.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>
static void env(const char *k, const char *v) { assert(setenv(k, v, 1) == 0); }
static void check(const char *k, const char *v) { assert(getenv(k) && !strcmp(getenv(k), v)); }
static void clear(void)
{
   const char *k[] = {"DM_BUILD_COMMIT","DM_TEMP","DM_VK_CHUNK","DM_VK_ENC_BATCH","DM_VK_GIVEBACK_ASYNC",
                      "DM_VK_IMG_RESERVE_MB","DM_VK_PSO_ASYNC","DM_VK_PCACHE","DM_VK_CS_ASYNC","DM_RES_SCALE"};
   for (unsigned i = 0; i < sizeof k / sizeof *k; i++) unsetenv(k[i]);
}
int main(void)
{
   clear();
   assert(!mali_peanuts_policy_apply());                     /* no host, no title */
   env("DM_BUILD_COMMIT", "b208b0cc8ca4");
   env("DM_TEMP", "/data/app/temp/0100C49025D3E000x");
   assert(!mali_peanuts_policy_apply());                     /* not a whole path component */
   env("DM_TEMP", "/data/app/temp/0100C49025D3E000");
   env("DM_RES_SCALE", "1"); env("DM_VK_PSO_ASYNC", "2");
   assert(mali_peanuts_policy_apply());
   check("DM_RES_SCALE", "1"); check("DM_VK_PSO_ASYNC", "2"); /* explicit values win */
   check("DM_VK_CHUNK", "512"); check("DM_VK_ENC_BATCH", "4096");
   check("DM_VK_GIVEBACK_ASYNC", "0"); check("DM_VK_IMG_RESERVE_MB", "1280");
   check("DM_VK_PCACHE", "/data/app/temp/0100C49025D3E000/vk_pipelines-MC7-malisx2.bin");
   clear();
   env("DM_BUILD_COMMIT", "b208b0cc8ca4");
   env("DM_TEMP", "/data/app/temp/010035F022078000");
   assert(mali_peanuts_policy_apply());
   check("DM_VK_ENC_BATCH", "8192"); check("DM_VK_GIVEBACK_ASYNC", "1");
   assert(!getenv("DM_VK_IMG_RESERVE_MB") && !getenv("DM_RES_SCALE"));
   clear();
   env("DM_BUILD_COMMIT", "deadbeef0000");                   /* another host build: untouched */
   env("DM_TEMP", "/data/app/temp/0100C49025D3E000");
   assert(!mali_peanuts_policy_apply() && !getenv("DM_VK_CHUNK"));
   clear();
   env("DM_BUILD_COMMIT", "b208b0cc8ca4"); env("DM_TEMP", "/data/app/temp/0100C49025D3E000");
   env("MC7_PEANUTS_POLICY", "0");
   assert(!mali_peanuts_policy_apply() && !getenv("DM_VK_CHUNK"));
   return 0;
}
