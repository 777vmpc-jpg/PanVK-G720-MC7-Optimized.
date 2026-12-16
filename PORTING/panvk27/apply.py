#!/usr/bin/env python3
"""Add the MC7 b27 changes to the pinned SyaVK source (v0.0.2-ahb-plain-20261204).

usage: apply.py <SyaVK checkout>

Use the pinned Mesa 27.0.0-devel PanVK for kbase as input. The overlay:
- copies panvk_mc7_policy.c, panvk_mc7_devinfo.c, panvk_mc7_policy.h and mc7_panvk_policy.h
  into src/panfrost/vulkan and lists the two sources in its meson.build;
- applies the Peanuts host profile at vkCreateInstance and vkCreateDevice, and writes the GPU facts to the MC7 log;
- makes host-visible memory of devices with memoryMapPlaced a dma-buf, so placed maps work on
  the MT6899 kbase driver (which refuses MAP_FIXED on its own fd);
- separates GPU-only allocations and requests local sharing on MC7 dma-buf imports.

Every anchor must occur exactly once; nothing is written unless all of them do.
"""
import pathlib
import shutil
import subprocess
import sys

PIN = "187d67e5ded4ad37e6d0657deb5f1327dccaa35c"  # SyaVK v0.0.2-ahb-plain-20261204
HERE = pathlib.Path(__file__).resolve().parent
VK = pathlib.Path("src/panfrost/vulkan")
COPIED = ("panvk_mc7_policy.c", "panvk_mc7_devinfo.c", "panvk_mc7_policy.h", "mc7_panvk_policy.h")

MEM_ALLOC_OLD = """\
      const bool shareable = can_be_exported;
"""

MEM_ALLOC_NEW = """\
      /* MC7 MT6899: kbase picks the address of every mapping of its own fd and refuses
       * MAP_FIXED, so host-visible memory the application may map at an address of its choice
       * (VK_EXT_map_memory_placed, Peanuts' guest memory) is a dma-buf from the system heap,
       * whose mappings may be placed. Only for devices that enabled the feature. */
      const bool shareable =
         can_be_exported ||
         (device->vk.enabled_features.memoryMapPlaced &&
          (type->propertyFlags & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) &&
          pan_kmod_dev_is_kbase(device->kmod.dev) &&
          kbase_kmod_supports_dmabuf(device->kmod.dev));
"""

MEM_INCLUDE_OLD = '#include "panvk_device_memory.h"\n'
MEM_INCLUDE_NEW = '#include "panvk_device_memory.h"\n#include "kmod/kbase_kmod.h"\n'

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

KBASE = "../lib/kmod/kbase_kmod.c"
KBASE_HEADER = "../lib/kmod/kbase_kmod.h"

MC7_ID = """\
/* The MT6899 G720 MC7 reported by both FC runs. Keep revision bits free. */
static inline bool
mc7_is_g720(uint64_t gpu_id, unsigned variant, uint64_t shaders)
{
   return (gpu_id >> 16) == 0xc870 && variant == 4 && shaders == 0x150055;
}

"""

TYPE_OLD = "   device->memory.type_count = 0;\n"
TYPE_NEW = TYPE_OLD + """\
   /* Give device-only allocations their own first match. PanVK's remaining
    * types are all host-visible or lazy. Without this type every ordinary
    * optimal image goes through the placed dma-buf path. The extra entry
    * shares heap 0, so no additional memory budget is advertised. */
   if (pan_kmod_dev_is_kbase(device->kmod.dev) &&
       mc7_is_g720(device->kmod.dev->props.gpu_id, device->kmod.dev->props.gpu_variant,
                   device->kmod.dev->props.shader_present)) {
      static_assert(ARRAY_SIZE(device->memory.types) >= 4, "MC7 memory types");
      device->memory.types[device->memory.type_count++] = (VkMemoryType) {
         .propertyFlags = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
         .heapIndex = 0,
      };
   }
"""

OWN_OLD = """\
   union kbase_ioctl_mem_import req = {
      .in = {
         .flags = import_flags,
         .phandle = (uintptr_t)&import_fd,
         .type = BASE_MEM_IMPORT_TYPE_UMM,
      },
   };
   if (pan_kmod_ioctl(dev->fd, KBASE_IOCTL_MEM_IMPORT, &req)) {
"""
OWN_NEW = """\
   union kbase_ioctl_mem_import req;
   const bool mc7 = mc7_is_g720(dev->props.gpu_id, dev->props.gpu_variant,
                                dev->props.shader_present);
   if (mc7_import(dev->fd, &import_fd, import_flags, mc7, &req)) {
"""

EXT_OLD = """\
   /* CPU and GPU read/write, SAME_VA. Not COHERENT_LOCAL: that is a property of memory kbase
    * allocates, and an import is the exporter's. */
   int dmabuf = fd;
   union kbase_ioctl_mem_import req;
   memset(&req, 0, sizeof(req));
   req.in.flags = 0xfull | BASE_MEM_SAME_VA;
   req.in.phandle = (uint64_t)(uintptr_t)&dmabuf;
   req.in.type = BASE_MEM_IMPORT_TYPE_UMM;
   static bool import_40;
   int ret = pan_kmod_ioctl(dev->fd, import_40 ? KBASE_IOCTL_MEM_IMPORT_40
                                                : KBASE_IOCTL_MEM_IMPORT, &req);
   if (ret && errno == ENOTTY && !import_40) {
      ret = pan_kmod_ioctl(dev->fd, KBASE_IOCTL_MEM_IMPORT_40, &req);
      if (!ret)
         import_40 = true;
   }
"""
EXT_NEW = """\
   /* Foreign imports use the anchor only. Their lifetime must not be
    * confused with a driver-owned dma-buf's paired CPU/GPU mappings. */
   bo->imported = false;
   bo->dmabuf_fd = -1;
   bo->cpu_mapping = NULL;
   bo->gpu_mapping = NULL;
   int dmabuf = fd;
   union kbase_ioctl_mem_import req;
   const bool mc7 = mc7_is_g720(dev->props.gpu_id, dev->props.gpu_variant,
                                dev->props.shader_present);
   int ret = mc7_import(dev->fd, &dmabuf, 0xfull | BASE_MEM_SAME_VA, mc7, &req);
"""

EDITS = [
    (KBASE_HEADER, "struct pan_kmod_dev;\n", MC7_ID + "struct pan_kmod_dev;\n"),
    (KBASE, "static struct pan_kmod_bo *\nkbase_kmod_bo_import_dmabuf(",
     '#include "mc7_kbase_import.h"\n\nstatic struct pan_kmod_bo *\nkbase_kmod_bo_import_dmabuf('),
    (KBASE, OWN_OLD, OWN_NEW),
    (KBASE, EXT_OLD, EXT_NEW),
    ("panvk_physical_device.c", TYPE_OLD, TYPE_NEW),
    ("meson.build", "  'panvk_bc_emu.c',\n",
     "  'panvk_bc_emu.c',\n  'panvk_mc7_devinfo.c',\n  'panvk_mc7_policy.c',\n"),
    ("panvk_instance.c", INCLUDE_OLD, INCLUDE_NEW),
    ("panvk_instance.c", CREATE_INSTANCE_OLD, CREATE_INSTANCE_NEW),
    ("panvk_physical_device.c", INCLUDE_OLD, INCLUDE_NEW),
    ("panvk_physical_device.c", CREATE_DEVICE_OLD, CREATE_DEVICE_NEW),
    ("panvk_device_memory.c", MEM_INCLUDE_OLD, MEM_INCLUDE_NEW),
    ("panvk_device_memory.c", MEM_ALLOC_OLD, MEM_ALLOC_NEW),
]


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    tree = pathlib.Path(sys.argv[1]).resolve()
    if (tree / ".git").exists():
        head = subprocess.run(["git", "-C", str(tree), "rev-parse", "HEAD"], check=True,
                              capture_output=True, text=True).stdout.strip()
        if head != PIN:
            sys.exit("error: SyaVK is at %s, expected the pinned %s" % (head, PIN))
    elif (tree / "VERSION").read_text().strip() != "27.0.0-devel":
        sys.exit("error: not a SyaVK v0.0.2 tree")
    vk = tree / VK
    copies = {name: name for name in COPIED}
    copies["../lib/kmod/mc7_kbase_import.h"] = "mc7_kbase_import.h"
    for name in copies:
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

    for name, source in copies.items():
        shutil.copyfile(HERE / source, vk / name)
    for name, text in texts.items():
        (vk / name).write_text(text)
    print("MC7 b27 changes added to SyaVK %s (%d edits in %d files, %d files copied)"
          % (PIN[:12], len(EDITS), len(texts), len(copies)))


if __name__ == "__main__":
    main()
