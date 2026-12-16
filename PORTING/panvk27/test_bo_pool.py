#!/usr/bin/env python3
"""Test of the b25 BO pool bound, built from the very text apply.py inserts.

usage: test_bo_pool.py <mali-panvk checkout> <scratch dir>

Writes a C program around the new panvk_bo_pool and panvk_bo_pool_give (with Mesa's own
util/list.h and util/macros.h from the checkout and mock BOs), compiles it with -Werror and runs
it: a steady heavy frame is made once and then reused, light frames bring what is kept back under
16 MiB within two windows, frames of slightly different sizes still reuse, and the hard cap holds.
The v1.7.0 rule runs on the same frames for comparison.
"""
import importlib.util
import pathlib
import subprocess
import sys

sys.dont_write_bytecode = True  # no __pycache__ beside apply.py

HERE = pathlib.Path(__file__).resolve().parent

PROLOGUE = r"""
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "util/list.h"
#include "util/macros.h"

struct pan_kmod_bo { uint64_t size; };
struct panvk_priv_bo { struct list_head node; struct pan_kmod_bo *bo; };
static uint64_t pan_kmod_bo_size(struct pan_kmod_bo *bo) { return bo->size; }
static unsigned long made, freed;
static void panvk_priv_bo_unref(struct panvk_priv_bo *bo) { freed++; free(bo->bo); free(bo); }
"""

EPILOGUE = r"""
/* v1.7.0: at most 16 MiB kept and no BO over 4 MiB. */
static void
old_give(struct panvk_bo_pool *bo_pool, struct list_head *bos)
{
   list_for_each_entry_safe(struct panvk_priv_bo, bo, bos, node) {
      const uint64_t size = pan_kmod_bo_size(bo->bo);
      list_del(&bo->node);
      if (size > (4ull << 20) || bo_pool->retained + size > (16ull << 20)) {
         panvk_priv_bo_unref(bo);
      } else {
         list_addtail(&bo->node, &bo_pool->free_bos);
         bo_pool->retained += size;
      }
   }
}

static struct panvk_priv_bo *
bo_new(uint64_t size)
{
   struct panvk_priv_bo *bo = calloc(1, sizeof(*bo));
   bo->bo = calloc(1, sizeof(*bo->bo));
   bo->bo->size = size;
   made++;
   return bo;
}

/* panvk_pool_alloc_backing's pick of a big BO: the smallest pooled one that fits, at most 4x. */
static struct panvk_priv_bo *
bo_get(struct panvk_bo_pool *p, uint64_t size)
{
   struct panvk_priv_bo *best = NULL;
   uint64_t best_sz = UINT64_MAX;
   list_for_each_entry(struct panvk_priv_bo, bo, &p->free_bos, node) {
      const uint64_t s = bo->bo->size;
      if (s >= size && s / 4 <= size && s < best_sz) {
         best = bo;
         best_sz = s;
      }
   }
   if (!best)
      return bo_new(size);
   list_del(&best->node);
   p->retained -= best->bo->size;
   return best;
}

static uint64_t
kept_bytes(struct panvk_bo_pool *p)
{
   uint64_t sum = 0;
   list_for_each_entry(struct panvk_priv_bo, bo, &p->free_bos, node)
      sum += bo->bo->size;
   return sum;
}

#define MIB (1ull << 20)
#define CHECK(c, ...)                                                                              \
   do {                                                                                            \
      if (!(c)) {                                                                                  \
         printf("FAIL: " __VA_ARGS__);                                                             \
         printf("\n");                                                                             \
         exit(1);                                                                                  \
      }                                                                                            \
   } while (0)

/* One command buffer's frame: n BOs of a size, handed back at its reset. */
static void
frame(struct panvk_bo_pool *p, unsigned n, uint64_t size, bool old)
{
   struct list_head used;
   list_inithead(&used);
   for (unsigned i = 0; i < n; i++)
      list_addtail(&bo_get(p, size)->node, &used);
   if (old)
      old_give(p, &used);
   else
      panvk_bo_pool_give(p, &used);
   CHECK(list_is_empty(&used), "the returned list is not empty");
   CHECK(kept_bytes(p) == p->retained, "retained %llu != %llu kept",
         (unsigned long long)p->retained, (unsigned long long)kept_bytes(p));
}

int
main(void)
{
   struct panvk_bo_pool p;

   /* 1. A steady heavy frame: 20 dispatches with 8 MiB of workgroup memory each. */
   panvk_bo_pool_init(&p);
   made = freed = 0;
   for (int i = 0; i < 1000; i++)
      frame(&p, 20, 8 * MIB, true);
   const unsigned long old_made = made;
   panvk_bo_pool_cleanup_test(&p);

   panvk_bo_pool_init(&p);
   made = freed = 0;
   for (int i = 0; i < 1000; i++)
      frame(&p, 20, 8 * MIB, false);
   printf("1000 heavy frames: %lu BOs made (v1.7.0: %lu), %llu MiB kept\n", made, old_made,
          (unsigned long long)(p.retained / MIB));
   CHECK(made == 20 && freed == 0, "steady: %lu made, %lu freed", made, freed);
   CHECK(old_made == 20000, "the v1.7.0 rule made %lu", old_made);

   /* 2. Light frames after them: the heavy BOs go within two windows. */
   for (unsigned i = 0; i < 2 * PANVK_BO_POOL_WINDOW + 1; i++)
      frame(&p, 4, 1 * MIB, false);
   printf("then %u light frames: %llu MiB kept (up to %llu MiB may stay)\n",
          2 * PANVK_BO_POOL_WINDOW + 1, (unsigned long long)(p.retained / MIB),
          (unsigned long long)(PANVK_BO_POOL_MAX_RETAINED / MIB));
   CHECK(p.retained <= PANVK_BO_POOL_MAX_RETAINED, "decay: %llu MiB kept",
         (unsigned long long)(p.retained / MIB));

   /* 3. Frames of slightly different sizes. */
   const unsigned long made3 = made;
   for (int i = 0; i < 500; i++)
      frame(&p, 6, (6 + i % 3) * MIB, false);
   printf("500 frames of 6-8 MiB BOs: %lu BOs made\n", made - made3);
   CHECK(made - made3 <= 18, "varying: %lu made", made - made3);

   /* 4. The hard cap. */
   for (int i = 0; i < 10; i++)
      frame(&p, 50, 8 * MIB, false);
   printf("400 MiB frames: %llu MiB kept (cap %llu MiB)\n", (unsigned long long)(p.retained / MIB),
          (unsigned long long)(PANVK_BO_POOL_HARD_CAP / MIB));
   CHECK(p.retained <= PANVK_BO_POOL_HARD_CAP, "cap: %llu MiB kept",
         (unsigned long long)(p.retained / MIB));

   panvk_bo_pool_cleanup_test(&p);
   CHECK(p.retained == 0 && list_is_empty(&p.free_bos), "cleanup");
   printf("PASS\n");
   return 0;
}
"""

CLEANUP = r"""
static void
panvk_bo_pool_cleanup_test(struct panvk_bo_pool *bo_pool)
{
   list_for_each_entry_safe(struct panvk_priv_bo, bo, &bo_pool->free_bos,
                            node) {
"""


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    tree = pathlib.Path(sys.argv[1]).resolve()
    out = pathlib.Path(sys.argv[2]).resolve()
    out.mkdir(parents=True, exist_ok=True)
    spec = importlib.util.spec_from_file_location("mc7_apply", HERE / "apply.py")
    apply = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(apply)

    src = out / "test_bo_pool.c"
    src.write_text(PROLOGUE + apply.MEMPOOL_H_NEW + CLEANUP + apply.MEMPOOL_C_CLEANUP_NEW
                   + apply.MEMPOOL_C_GIVE_NEW + EPILOGUE)
    exe = out / "test_bo_pool"
    subprocess.run(["cc", "-std=gnu11", "-O1", "-Wall", "-Wextra", "-Werror",
                    "-I", str(tree / "src"), "-I", str(tree / "include"),
                    str(src), "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True)


if __name__ == "__main__":
    main()
