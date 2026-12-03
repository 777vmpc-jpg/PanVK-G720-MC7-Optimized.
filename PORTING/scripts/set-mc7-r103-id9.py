#!/usr/bin/env python3
"""Experimental identity only; keep the real Mesa driver name and UUID."""
import pathlib
import re
import sys

root = pathlib.Path(sys.argv[1])
path = root / "src/panfrost/vulkan/panvk_vX_physical_device.c"
text = path.read_text()
pattern = r"(\.driverID\s*=\s*)VK_DRIVER_ID_MESA_PANVK(\s*,)"
new, count = re.subn(pattern, r"\g<1>VK_DRIVER_ID_ARM_PROPRIETARY\g<2>", text)
if count != 1:
    raise SystemExit(f"Expected exactly one native PanVK identity, found {count}")
header = (root / "include/vulkan/vulkan_core.h").read_text()
if not re.search(r"VK_DRIVER_ID_ARM_PROPRIETARY\s*=\s*9\s*,", header):
    raise SystemExit("Unexpected ARM driver enumeration")
if not re.search(r"VK_DRIVER_ID_MESA_PANVK\s*=\s*20\s*,", header):
    raise SystemExit("Unexpected PanVK driver enumeration")
if not re.search(r'properties->driverName[^;]*"panvk"', text):
    raise SystemExit("Native PanVK driver name missing")
# No feature, extension, API, cache UUID or compiler change.
assert re.sub(pattern.replace("MESA_PANVK", "ARM_PROPRIETARY"), r"\g<1>VK_DRIVER_ID_MESA_PANVK\g<2>", new, count=1) == text
path.write_text(new)
print("R103: experimental numeric ID9; PanVK implementation and name retained.")
print("Not ARM proprietary, not a Vulkan conformance claim. Runtime test required.")
