#!/usr/bin/env python3
"""Install exact RC4 native hooks; stop instead of packaging partial source."""
from pathlib import Path
import re, shutil, sys

mesa = Path(sys.argv[1])
root = mesa / "src/panfrost/vulkan"
here = Path(__file__).resolve().parent
if len(sys.argv) > 2:
    if len(sys.argv) != 4 or sys.argv[2] != "--verify-address-only" or Path(sys.argv[3]).name != "fn-address.patch":
        raise SystemExit("Required CSF patch did not apply; stop")
    text = (root / "csf/panvk_vX_cmd_draw.c").read_text()
    if not re.search(r"uint64_t\s+fn_addr\s*=\s*dev->draw_ctx->fns_bo->addr.dev\s*\+\s*\(uint64_t\)\s*fn_idx\s*\*\s*fn_stride", text):
        raise SystemExit("64-bit helper address must be integrated")
    print("Equivalent 64-bit helper address present")
    raise SystemExit(0)

def once(path, old, new):
    p = root / path
    s = p.read_text()
    if s.count(old) != 1:
        raise SystemExit(f"source drift: {path}: {old}")
    p.write_text(s.replace(old, new, 1))

for name in ("mc7_peanuts_policy.c", "mc7_peanuts_policy.h"):
    dst = root / name
    if dst.exists():
        raise SystemExit(f"unexpected preexisting {name}")
    shutil.copyfile(here / name, dst)
once("meson.build", "  'panvk_instance.c',", "  'panvk_instance.c',\n  'mc7_peanuts_policy.c',")
for file, fn in (("panvk_instance.c", "panvk_CreateInstance"),
                 ("panvk_physical_device.c", "panvk_CreateDevice")):
    p = root / file
    s = p.read_text()
    # Exact Vulkan entrypoint definition, not calls or declarations.
    pattern = rf"(?m)^(VKAPI_ATTR VkResult VKAPI_CALL\n{fn}\([^{{;]+\)\n\{{\n)"
    if len(re.findall(pattern, s)) != 1:
        raise SystemExit(f"entrypoint drift: {file}")
    s = re.sub(pattern, r"\1#ifdef __ANDROID__\n   mc7_b16_policy_late();\n#endif\n", s, count=1)
    # Insert with other local includes (both files contain panvk_physical_device.h).
    anchor = '#include "panvk_physical_device.h"'
    if s.count(anchor) != 1:
        raise SystemExit(f"include drift: {file}")
    s = s.replace(anchor, anchor + '\n#include "mc7_peanuts_policy.h"', 1)
    p.write_text(s)
print("B16 Peanuts compatibility integrated; no changes to driver ID, rendering scale or features")
