/* SPDX-License-Identifier: MIT
 * Exercise production options, plus the kbase import code with a mock ioctl.
 */
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#define MC7_PVK_HOST_DRAW_DEFAULTS 1
#include "mc7_panvk_policy.h"

#define KBASE_IOCTL_MEM_IMPORT 24
#define KBASE_IOCTL_MEM_IMPORT_40 40
#define BASE_MEM_IMPORT_TYPE_UMM 2
#define BASE_MEM_COHERENT_SYSTEM (1ull << 10)
#define BASE_MEM_COHERENT_LOCAL (1ull << 11)
#define BASE_MEM_SAME_VA (1ull << 13)
#define BASE_MEM_IMPORT_SHARED (1ull << 18)
#define p_atomic_xchg(p, n) __atomic_exchange_n(p,n,__ATOMIC_SEQ_CST)
#define mesa_logw(...) ((void)0)
union kbase_ioctl_mem_import {
   struct { uint64_t flags, phandle; uint32_t type, padding; } in;
   uint8_t pad40[40];
};
static int calls, failures[4];
static uint64_t flags[4];
static unsigned long sizes[4];
static int
pan_kmod_ioctl(int dev, unsigned long size, union kbase_ioctl_mem_import *req)
{
   assert(dev == 3 && *(int *)(uintptr_t)req->in.phandle == 4);
   assert(req->in.type == 2 && !req->in.padding && !req->pad40[39]);
   assert(calls < 4);
   flags[calls] = req->in.flags;
   sizes[calls] = size;
   memset(req, 0xff, sizeof(*req));
   errno = failures[calls++];
   return errno ? -1 : 0;
}
#include "mc7_kbase_import.h"

static void
check_import(void)
{
   int fd = 4;
   union kbase_ioctl_mem_import req;
   const uint64_t own = BASE_MEM_IMPORT_SHARED | BASE_MEM_COHERENT_SYSTEM | 15;
   const uint64_t foreign = BASE_MEM_SAME_VA | 15;
   const uint64_t local = BASE_MEM_COHERENT_LOCAL | foreign;
   assert(!mc7_import(3, &fd, own, true, &req));
   assert(calls == 1 && flags[0] == (local | BASE_MEM_IMPORT_SHARED));
   calls = 0;
   assert(!mc7_import(3, &fd, foreign, true, &req));
   assert(calls == 1 && flags[0] == (local | BASE_MEM_IMPORT_SHARED));
   calls = 0;
   assert(!mc7_import(3, &fd, own, false, &req));
   assert(calls == 1 && flags[0] == own);
   calls = 0;
   failures[0] = ENOTTY;
   failures[1] = EINVAL;
   failures[2] = EINVAL;
   assert(!mc7_import(3, &fd, own | 4096, true, &req));
   assert(calls == 4 && sizes[0] == 24 && sizes[1] == 40 && sizes[3] == 40);
   assert(flags[0] == flags[1] && flags[2] == (local | 4096) && flags[3] == (own | 4096));
   calls = 0;
   failures[0] = ENOMEM;
   assert(mc7_import(3, &fd, own, true, &req) && errno == ENOMEM && calls == 1);
}

static void
run(struct mc7_pvk_policy *p, const char *title, const char *rev, unsigned avail)
{
   assert(!setenv("DM_TEMP", title, 1) && !setenv("DM_BUILD_COMMIT", rev, 1));
   mc7_pvk_apply_with(p, avail, 7308, 37);
   assert(p->n < MC7_PVK_MAX_SET);
   for (unsigned i = 0; i < p->n; i++)
      for (unsigned j = 0; j < i; j++)
         assert(strcmp(p->e[i].key, p->e[j].key));
}
int main(void)
{
   check_import();
   struct mc7_pvk_policy p;
   const char *host = "b208b0cc8ca4";
   const char *fc = "/t" MC7_PVK_TITLE_FC;
   for (int i = 0; i < 2; i++) {
      assert(!clearenv());
      run(&p, fc, host, i ? 4043 : 3599);
      assert(!getenv("DM_VK_IMG_LIMIT_MB") && mc7_pvk_is("DM_VK_IMG_PSI","1"));
      assert(mc7_pvk_is("DM_VK_IMG_DEAD","0") && mc7_pvk_is("DM_VK_TEX_LINGER_FRESH","1"));
      assert(mc7_pvk_is("DM_VK_CHUNK","512") && mc7_pvk_is("DM_VK_CHUNK_PASS","640"));
      assert(mc7_pvk_is("DM_VK_PUSH_DELTA","1") && mc7_pvk_is("DM_VK_REUP_SAME","1"));
      assert(mc7_pvk_is("DM_VK_ENC_BATCH","4096") && mc7_pvk_is("DM_VK_ENC_TAIL","16384"));
      assert(mc7_pvk_is("DM_VK_IMG_RESERVE_MB","1152") && mc7_pvk_is("DM_VK_PSO_ASYNC","0"));
      assert(!getenv("DM_RES_SCALE") && !getenv("DM_VK_TEX_SOFT") && !getenv("DM_FPS_TARGET"));
      for (unsigned j = 0; j < p.n; j++)
         assert(!mc7_pvk_host_draw_key(p.e[j].key));
   }
   assert(!clearenv());
   assert(!setenv("DM_VK_IMG_LIMIT_MB","940",1) && !setenv("DM_VK_IMG_DEAD","0",1));
   assert(!setenv("DM_VK_CHUNK_PASS","0",1) && !setenv("DM_VK_ENC_BATCH","2048",1));
   assert(!setenv("DM_VK_PUSH_DELTA","0",1) && !setenv("DM_VK_REUP_SAME","0",1));
   run(&p, fc, host, 1500);
   assert(mc7_pvk_is("DM_VK_PUSH_DELTA","0") && mc7_pvk_is("DM_VK_REUP_SAME","0"));
   assert(mc7_pvk_is("DM_VK_IMG_LIMIT_MB","940") && mc7_pvk_is("DM_VK_IMG_DEAD","0"));
   assert(mc7_pvk_is("DM_VK_CHUNK_PASS","0") && mc7_pvk_is("DM_VK_ENC_BATCH","2048"));
   assert(mc7_pvk_is("DM_VK_PSO_SLOTS","1"));
   assert(!clearenv());
   run(&p, fc, "8d8214e74b60", 3599);
   assert(mc7_pvk_is("DM_VK_IMG_LIMIT_MB","1600") && !getenv("DM_VK_CHUNK_PASS"));
   assert(!clearenv());
   run(&p, "/t" MC7_PVK_TITLE_HOGWARTS, host, 3599);
   assert(!getenv("DM_VK_PUSH_DELTA") && !getenv("DM_VK_REUP_SAME"));
   assert(!getenv("DM_VK_CHUNK") && !getenv("DM_VK_CHUNK_PASS") && !getenv("DM_VK_IMG_DEAD"));
   assert(!clearenv());
   mc7_pvk_apply_with(&p, 3599, 7308, 37);
   assert(!p.peanuts && !p.n);
   puts("MC7 b30 runtime policy and dma-buf import tests PASS");
   return 0;
}
