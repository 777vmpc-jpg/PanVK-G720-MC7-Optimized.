#!/usr/bin/env python3
"""Add the MC7 b25 changes to a pinned mali-panvk tree.

usage: apply.py <mali-panvk checkout>

Checks the pinned commit, then:
- copies panvk_mc7_policy.c, panvk_mc7_devinfo.c, panvk_mc7_policy.h and mc7_panvk_policy.h
  into src/panfrost/vulkan and lists the two sources in its meson.build;
- applies the Peanuts host profile at vkCreateInstance and vkCreateDevice (the readiness check
  loads the driver before the title's environment exists, so load time is too early) and
  writes the GPU facts to the MC7 log once the device is made;
- lets the command pools' BO pools keep what their command buffers handed back recently instead
  of at most 16 MiB and no BO over 4 MiB (panvk_mempool.h).

Every anchor must occur exactly once; nothing is written unless all of them do.
"""
import pathlib
import shutil
import subprocess
import sys

PIN = "f43437501d8cd8c0733327adaf87d818d86ce64b"  # JimVulkan/mali-panvk v1.7.0
HERE = pathlib.Path(__file__).resolve().parent
VK = pathlib.Path("src/panfrost/vulkan")
COPIED = ("panvk_mc7_policy.c", "panvk_mc7_devinfo.c", "panvk_mc7_policy.h", "mc7_panvk_policy.h")

MEMPOOL_H_OLD = """\
/* What a BO pool keeps for reuse is bounded: an application that never trims its command pools
 * (DXVK does not) would otherwise hold the BOs of its heaviest frame, per command pool, for
 * good. BOs returned beyond the bound, and single BOs too big to be worth keeping, are freed. */
#define PANVK_BO_POOL_MAX_RETAINED (16ull << 20)
#define PANVK_BO_POOL_MAX_BO_SIZE  (4ull << 20)

struct panvk_bo_pool {
   struct list_head free_bos;
   /* Bytes in free_bos. */
   uint64_t retained;
};

static inline void
panvk_bo_pool_init(struct panvk_bo_pool *bo_pool)
{
   list_inithead(&bo_pool->free_bos);
   bo_pool->retained = 0;
}
"""

MEMPOOL_H_NEW = """\
/* What a BO pool keeps for reuse is bounded: an application that never trims its command pools
 * (DXVK does not) would otherwise hold the BOs of its heaviest frame, per command pool, for
 * good. MC7 G720: the bound follows what the pool's command buffers handed back lately, the
 * largest single return of the current and the previous window of PANVK_BO_POOL_WINDOW returns
 * plus an eighth, at least PANVK_BO_POOL_MAX_RETAINED and at most PANVK_BO_POOL_HARD_CAP, the
 * oldest BOs freed first. No BO is too big to keep: with a 16 MiB bound and no BO over 4 MiB,
 * the workgroup memory of every compute dispatch (one BO each, several MiB on the G720) was
 * freed at each reset and made again by the kernel in the next frame. */
#define PANVK_BO_POOL_MAX_RETAINED (16ull << 20)
#define PANVK_BO_POOL_HARD_CAP     (256ull << 20)
#define PANVK_BO_POOL_WINDOW       128u

struct panvk_bo_pool {
   struct list_head free_bos;
   /* Bytes in free_bos. */
   uint64_t retained;
   /* The largest single return of the current and of the previous window, and the returns in
    * the current window so far. */
   uint64_t peak_cur, peak_prev;
   uint32_t gives;
};

static inline void
panvk_bo_pool_init(struct panvk_bo_pool *bo_pool)
{
   list_inithead(&bo_pool->free_bos);
   bo_pool->retained = 0;
   bo_pool->peak_cur = 0;
   bo_pool->peak_prev = 0;
   bo_pool->gives = 0;
}
"""

MEMPOOL_C_CLEANUP_OLD = """\
      list_del(&bo->node);
      panvk_priv_bo_unref(bo);
   }
   bo_pool->retained = 0;
}
"""

MEMPOOL_C_CLEANUP_NEW = """\
      list_del(&bo->node);
      panvk_priv_bo_unref(bo);
   }
   bo_pool->retained = 0;
   bo_pool->peak_cur = 0;
   bo_pool->peak_prev = 0;
   bo_pool->gives = 0;
}
"""

MEMPOOL_C_GIVE_OLD = """\
/* Hands the BOs of a list back to a BO pool, up to what the pool may keep. */
static void
panvk_bo_pool_give(struct panvk_bo_pool *bo_pool, struct list_head *bos)
{
   list_for_each_entry_safe(struct panvk_priv_bo, bo, bos, node) {
      const uint64_t size = pan_kmod_bo_size(bo->bo);

      list_del(&bo->node);
      if (size > PANVK_BO_POOL_MAX_BO_SIZE ||
          bo_pool->retained + size > PANVK_BO_POOL_MAX_RETAINED) {
         panvk_priv_bo_unref(bo);
      } else {
         list_addtail(&bo->node, &bo_pool->free_bos);
         bo_pool->retained += size;
      }
   }
}
"""

MEMPOOL_C_GIVE_NEW = """\
/* Hands the BOs of a list back to a BO pool, which keeps up to its bound (panvk_mempool.h) and
 * frees its oldest BOs beyond it. */
static void
panvk_bo_pool_give(struct panvk_bo_pool *bo_pool, struct list_head *bos)
{
   uint64_t returned = 0;

   list_for_each_entry(struct panvk_priv_bo, bo, bos, node)
      returned += pan_kmod_bo_size(bo->bo);

   if (++bo_pool->gives > PANVK_BO_POOL_WINDOW) {
      bo_pool->peak_prev = bo_pool->peak_cur;
      bo_pool->peak_cur = 0;
      bo_pool->gives = 1;
   }
   bo_pool->peak_cur = MAX2(bo_pool->peak_cur, returned);

   uint64_t keep = MAX2(bo_pool->peak_cur, bo_pool->peak_prev);
   keep += keep / 8;
   keep = CLAMP(keep, PANVK_BO_POOL_MAX_RETAINED, PANVK_BO_POOL_HARD_CAP);

   list_splicetail(bos, &bo_pool->free_bos);
   list_inithead(bos);
   bo_pool->retained += returned;

   list_for_each_entry_safe(struct panvk_priv_bo, bo, &bo_pool->free_bos, node) {
      if (bo_pool->retained <= keep)
         break;
      list_del(&bo->node);
      bo_pool->retained -= pan_kmod_bo_size(bo->bo);
      panvk_priv_bo_unref(bo);
   }
}
"""

CREATE_DEVICE_OLD = """\
   panvk_arch_dispatch_ret(arch, create_device, result, physical_device,
                           pCreateInfo, pAllocator, pDevice);

   return result;
}
"""

CREATE_DEVICE_NEW = """\
   /* MC7: the Peanuts host profile, if vkCreateInstance did not apply it. */
   panvk_mc7_policy_late("vkCreateDevice");
   panvk_arch_dispatch_ret(arch, create_device, result, physical_device,
                           pCreateInfo, pAllocator, pDevice);
   if (result == VK_SUCCESS)
      panvk_mc7_policy_device(physical_device, panvk_device_from_handle(*pDevice));

   return result;
}
"""

CREATE_INSTANCE_OLD = """\
   panvk_debug_init();
   pan_trace_init();
"""

CREATE_INSTANCE_NEW = """\
   /* MC7: the Peanuts host profile once the title's environment exists (panvk_mc7_policy.c),
    * before PanVK reads its own options. */
   panvk_mc7_policy_late("vkCreateInstance");
   panvk_debug_init();
   pan_trace_init();
"""

INCLUDE_OLD = '#include "panvk_physical_device.h"\n'
INCLUDE_NEW = '#include "panvk_physical_device.h"\n#include "panvk_mc7_policy.h"\n'

EDITS = [
    ("meson.build", "  'panvk_bc_emu.c',\n",
     "  'panvk_bc_emu.c',\n  'panvk_mc7_devinfo.c',\n  'panvk_mc7_policy.c',\n"),
    ("panvk_instance.c", INCLUDE_OLD, INCLUDE_NEW),
    ("panvk_instance.c", CREATE_INSTANCE_OLD, CREATE_INSTANCE_NEW),
    ("panvk_physical_device.c", INCLUDE_OLD, INCLUDE_NEW),
    ("panvk_physical_device.c", CREATE_DEVICE_OLD, CREATE_DEVICE_NEW),
    ("panvk_mempool.h", MEMPOOL_H_OLD, MEMPOOL_H_NEW),
    ("panvk_mempool.c", MEMPOOL_C_CLEANUP_OLD, MEMPOOL_C_CLEANUP_NEW),
    ("panvk_mempool.c", MEMPOOL_C_GIVE_OLD, MEMPOOL_C_GIVE_NEW),
]


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    tree = pathlib.Path(sys.argv[1]).resolve()
    head = subprocess.run(["git", "-C", str(tree), "rev-parse", "HEAD"], check=True,
                          capture_output=True, text=True).stdout.strip()
    if head != PIN:
        sys.exit("error: mali-panvk is at %s, expected the pinned %s" % (head, PIN))
    vk = tree / VK
    for name in COPIED:
        if (vk / name).exists():
            sys.exit("error: %s already exists in the tree" % name)

    texts = {}
    for name, old, new in EDITS:
        text = texts.get(name)
        if text is None:
            text = (vk / name).read_text()
        if text.count(old) != 1:
            sys.exit("error: an anchor occurs %d times in %s, expected once:\n%s"
                     % (text.count(old), VK / name, old))
        texts[name] = text.replace(old, new)

    for name in COPIED:
        shutil.copyfile(HERE / name, vk / name)
    for name, text in texts.items():
        (vk / name).write_text(text)
    print("MC7 b25 changes added to mali-panvk %s (%d edits in %d files, %d files copied)"
          % (PIN[:12], len(EDITS), len(texts), len(COPIED)))


if __name__ == "__main__":
    main()
