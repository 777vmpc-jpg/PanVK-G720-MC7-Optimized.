#!/usr/bin/env python3
"""Set the MC7 storage-buffer alignment exposed by this build variant."""
from pathlib import Path
import sys

if len(sys.argv) != 3:
    raise SystemExit("usage: set-mc7-storage-alignment.py MESA_SOURCE_DIR 4|64")

root = Path(sys.argv[1])
alignment = int(sys.argv[2])
if alignment not in (4, 64):
    raise SystemExit("only the controlled 4-byte and 64-byte variants are supported")

path = root / "src/panfrost/vulkan/panvk_physical_device.c"
source = path.read_text()
old_values = [
    "device->vk.properties.minStorageBufferOffsetAlignment = 4;",
    "device->vk.properties.minStorageBufferOffsetAlignment = 64;",
]
if sum(source.count(value) for value in old_values) != 1:
    raise SystemExit(f"{path}: expected exactly one MC7 storage alignment assignment")

old = next(value for value in old_values if value in source)
new = f"device->vk.properties.minStorageBufferOffsetAlignment = {alignment};"
source = source.replace(old, new, 1)
path.write_text(source)
print(f"MC7 storage alignment variant: exposed={alignment} bytes; native PanVK baseline=64 bytes")
if source.count(new) != 1:
    raise SystemExit("alignment verification failed")
