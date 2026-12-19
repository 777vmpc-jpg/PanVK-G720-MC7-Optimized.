/* SPDX-License-Identifier: MIT */
#define _POSIX_C_SOURCE 200809L
#include "mc7_peanuts_policy.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>
static void env(const char *k, const char *v)
{
   assert(setenv(k, v, 1) == 0);
}
static void check(const char *k, const char *v)
{
   assert(getenv(k) && !strcmp(getenv(k), v));
}
static void fc(void)
{
   env("DM_BUILD_COMMIT", "b208b0cc8ca4");
   env("DM_TEMP", "/data/app/temp/0100C49025D3E000");
   env("DM_RES_SCALE", "1");
   env("DM_VK_PSO_ASYNC", "2");
   assert(mc7_b16_policy_apply());
   check("DM_RES_SCALE", "1");
   check("DM_VK_PSO_ASYNC", "2");
   check("DM_VK_TBUF_GW", "1");
   check("DM_VK_IMG_DEAD", "0");
   check("DM_VK_CHUNK", "512");
   check("DM_VK_CHUNK_PASS", "0");
   check("DM_VK_CS_ASYNC", "0");
   check("DM_VK_IMG_RESERVE_MB", "1280");
   check("DM_VK_PRUNE_MS", "2");
   check("DM_VK_GIVEBACK_ASYNC", "0");
   assert(mc7_b162_fc_visibility(0xc8700010, 0x7f));
   assert(!mc7_b162_fc_visibility(0xc8700010, 0x3f));
   assert(!mc7_b162_fc_visibility(0xc8700011, 0x7f));
   assert(mc7_b161_fc_guard());
   env("MC7_FC_BUFFER_GUARD", "0");
   assert(!mc7_b161_fc_guard());
   check("DM_VK_PCACHE", "/data/app/temp/0100C49025D3E000/vk_pipelines-MC7-B16-peanuts-ID20.bin");
   assert(!getenv("DM_VK_FSR"));
   assert(!getenv("DM_VK_STRETCH"));
}
static void sparking(void)
{
   env("DM_BUILD_COMMIT", "b208b0cc8ca4");
   env("DM_TEMP", "/data/app/temp/010035F022078000");
   env("DM_VK_PSO_ASYNC", "2");
   assert(mc7_b16_policy_apply());
   assert(!mc7_b161_fc_guard());
   check("DM_VK_CHUNK", "512");
   check("DM_VK_CHUNK_PASS", "0");
   check("DM_VK_ENC_BATCH", "8192");
   check("DM_VK_ENC_TAIL", "32768");
   check("DM_VK_GIVEBACK_ASYNC", "1");
   check("DM_VK_CS_ASYNC", "0");
   check("DM_VK_PSO_ASYNC", "2");
   assert(!getenv("DM_VK_IMG_RESERVE_MB") && !getenv("DM_RES_SCALE"));
}
static void db_override(void)
{
   env("DM_BUILD_COMMIT", "b208b0cc8ca4");
   env("DM_TEMP", "/data/app/temp/010035F022078000");
   env("MC7_DB_QUEUE", "0");
   assert(mc7_b16_policy_apply());
   assert(!mc7_b163_db_queue(0xc8700010, 0x7f));
}
static void queue_bounds(void)
{
   assert(mc7_renew_threshold(false, 65536) == 65536);
   assert(mc7_renew_threshold(true, 65536) == 131072);
   assert(mc7_renew_threshold(true, 0) == 0);
   assert(mc7_renew_threshold(true, UINT64_MAX) == UINT64_MAX);
   assert(mc7_renew_threshold(true, 32768) == 32768);
   for (unsigned db = 0; db < 2; ++db) {
      const unsigned slots = mc7_queue_slots(db != 0);
      assert(slots == (db ? 8u : 4u));
      assert(slots * 64 <= 4096);
      unsigned slot = 0, retired = 0, oldest = 0;
      for (unsigned i = 0; i < 4096; i++) {
         if (retired == slots - 1) {
            assert(mc7_next_slot(slot, slots) == oldest);
            oldest = mc7_next_slot(oldest, slots);
            --retired;
         }
         const unsigned next = mc7_next_slot(slot, slots);
         assert(next < slots && next != slot);
         for (unsigned j = 0; j < retired; j++)
            assert(next != (oldest + j) % slots);
         slot = next;
         ++retired;
      }
      assert(slot == 0);
   }
}
static void fc_override(void)
{
   env("DM_TEMP", "/data/app/temp/0100C49025D3E000");
   env("DM_BUILD_COMMIT", "b208b0cc8ca4");
   env("MC7_FC_VISIBILITY", "0");
   env("DM_VK_GIVEBACK_ASYNC", "1");
   assert(mc7_b16_policy_apply());
   check("DM_VK_GIVEBACK_ASYNC", "1");
   assert(!mc7_b162_fc_visibility(0xc8700010, 0x7f));
}
static void fc_legacy(void)
{
   env("DM_TEMP", "/data/app/temp/0100C49025D3E000");
   env("DM_BUILD_COMMIT", "7ee9f0c957e9");
   assert(mc7_b16_policy_apply());
   assert(!mc7_b162_fc_visibility(0xc8700010, 0x7f));
   assert(!getenv("DM_VK_GIVEBACK_ASYNC"));
}
static void manual(void)
{
   env("DM_BUILD_COMMIT", "b208b0cc8ca4");
   env("DM_TEMP", "/data/app/temp/010035F022078000");
   env("DM_VK_CHUNK", "300");
   env("DM_VK_CHUNK_PASS", "320");
   env("DM_VK_CS_ASYNC", "1");
   env("DM_VK_GIVEBACK_ASYNC", "0");
   assert(mc7_b16_policy_apply());
   check("DM_VK_CHUNK", "300");
   check("DM_VK_CHUNK_PASS", "320");
   check("DM_VK_CS_ASYNC", "1");
   check("DM_VK_GIVEBACK_ASYNC", "0");
}
static void db(void)
{
   env("DM_BUILD_COMMIT", "7ee9f0c957e9");
   env("DM_TEMP", "/data/app/temp/010035F022078000");
   env("DM_RES_SCALE", "0.75");
   env("DM_VK_PCACHE", "/explicit.bin");
   assert(mc7_b16_policy_apply());
   check("DM_RES_SCALE", "0.75");
   check("DM_VK_PCACHE", "/explicit.bin");
   check("DM_VK_TBUF_GW", "1");
   assert(!getenv("DM_VK_CHUNK"));
}
static void kakarot(void)
{
   env("DM_BUILD_COMMIT", "8d8214e74b60");
   env("DM_TEMP", "/data/app/temp/010051C0134F8000");
   assert(mc7_b16_policy_apply());
   check("DM_VK_TBUF_GW", "1");
}
static void reject(void)
{
   env("DM_BUILD_COMMIT", "b208b0cc8ca4");
   env("DM_TEMP", "/data/app/temp/0100C49025D3E000bad");
   assert(!mc7_b16_policy_apply());
   env("DM_TEMP", "/data/app/temp/0100F2C0115B6000");
   assert(!mc7_b16_policy_apply());
   env("DM_TEMP", "/data/app/temp/0100C49025D3E000");
   env("DM_BUILD_COMMIT", "unknown");
   assert(!mc7_b16_policy_apply());
   env("DM_BUILD_COMMIT", "b208b0cc8ca4");
   env("MC7_B16_PEANUTS", "0");
   assert(!mc7_b16_policy_apply());
   assert(!getenv("DM_VK_TBUF_GW"));
}
static void late(void)
{
   env("DM_BUILD_COMMIT", "b208b0cc8ca4");
   mc7_b16_policy_late();
   assert(!getenv("DM_VK_TBUF_GW"));
   env("DM_TEMP", "/data/app/temp/010035F022078000");
   mc7_b16_policy_late();
   check("DM_VK_TBUF_GW", "1");
   env("DM_VK_TBUF_GW", "0");
   mc7_b16_policy_late();
   check("DM_VK_TBUF_GW", "0");
}
int main(void)
{
   void (*tests[])(void) = {fc, db, kakarot, reject, late, sparking, manual, fc_override, fc_legacy, db_override, queue_bounds};
   /* Isolate process-global env and once state. */
   for (unsigned i=0; i<sizeof(tests)/sizeof(tests[0]); ++i) {
      pid_t p=fork();
      assert(p>=0);
      if (!p) {
         assert(!mc7_b162_fc_visibility(0xc8700010, 0x7f));
         assert(!mc7_b163_db_queue(0xc8700010, 0x7f));
         tests[i]();
         assert(mc7_b163_db_queue(0xc8700010, 0x7f) ==
                (tests[i] == sparking || tests[i] == manual || tests[i] == late));
         assert(!mc7_b163_db_queue(0xc8700010, 0x3f));
         assert(!mc7_b163_db_queue(0xc8700011, 0x7f));
         if (tests[i] != fc)
            assert(!mc7_b162_fc_visibility(0xc8700010, 0x7f));
         _exit(0);
      }
      int status; assert(waitpid(p,&status,0)==p);
      assert(WIFEXITED(status) && WEXITSTATUS(status)==0);
   }
   puts("11 B16.4 Peanuts policy cases PASS");
}
