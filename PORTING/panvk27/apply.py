#!/usr/bin/env python3
"""Add the MC7 b26 changes to the pinned SyaVK source (v0.0.2-ahb-plain-20261204).

usage: apply.py <SyaVK checkout>

SyaVK stays as it is (Mesa 27.0.0-devel PanVK for kbase, G720 in its model table); this only:
- copies panvk_mc7_policy.c, panvk_mc7_devinfo.c, panvk_mc7_policy.h and mc7_panvk_policy.h
  into src/panfrost/vulkan and lists the two sources in its meson.build;
- applies the Peanuts host profile at vkCreateInstance and vkCreateDevice, leaving the host's
  draw-path switches at the host's defaults, and writes the GPU facts to the MC7 log;
- makes host-visible memory of devices with memoryMapPlaced a dma-buf, so placed maps work on
  the MT6899 kbase driver (which refuses MAP_FIXED on its own fd).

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

EDITS = [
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
    print("MC7 b26 changes added to SyaVK %s (%d edits in %d files, %d files copied)"
          % (PIN[:12], len(EDITS), len(texts), len(COPIED)))


if __name__ == "__main__":
    main()
