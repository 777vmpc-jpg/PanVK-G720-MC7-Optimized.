#!/usr/bin/env python3
"""Check real source version and native Valhall texel lowering after patches.
This is a source gate, not a device conformance or type-punning result."""
import pathlib, re, sys
root = pathlib.Path(sys.argv[1])
def read(path):
    return (root / path).read_text()
def require(test, message):
    if not test:
        raise SystemExit(message)
    print("SOURCE OK:", message)
h = read("include/vulkan/vulkan_core.h")
require(re.search(r"(?m)^#define\s+VK_HEADER_VERSION\s+363\s*$", h), "Vulkan header patch 363")
pd = read("src/panfrost/vulkan/panvk_vX_physical_device.c")
require(re.search(r"VK_MAKE_API_VERSION\s*\(\s*0,\s*1,\s*4,\s*VK_HEADER_VERSION\s*\)", pd), "native physical-device Vulkan 1.4 path")
inst = read("src/panfrost/vulkan/panvk_instance.c")
require(re.search(r"VK_MAKE_API_VERSION\s*\(\s*0,\s*1,\s*4,\s*VK_HEADER_VERSION\s*\)", inst), "instance Vulkan 1.4 path")
tex = read("src/panfrost/compiler/pan_nir_lower_tex.c")
require("va_lower_txf_buf" in tex and "nir_lea_buf_pan" in tex and "nir_load_global_cvt_pan" in tex, "Valhall native texel address and typed load lowering")
view = read("src/panfrost/vulkan/panvk_vX_buffer_view.c")
require("pan_buffer_texture_emit" in view and "vk_format_to_pipe_format" in view, "native buffer view descriptor conversion")
print("Device PASS/FAIL not measured; execute same 12 texel comparisons on Mali-G720.")
