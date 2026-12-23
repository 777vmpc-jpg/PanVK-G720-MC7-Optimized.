#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""embed.py <cover.spv> <turned.spv> <cover-held.spv> <turned-held.spv> <cover-seen.spv> <turned-seen.spv> <light.spv>: the words of P106's shaders as C arrays (mc7_p106_spv.h)."""
import struct, sys
print("/* SPDX-License-Identifier: GPL-3.0-or-later\n * Made by test_p106/embed.py from test_p106/level.vert, without and with -DTURNED, then both with -DHELD, both with -DSEEN, and the compute shader with -DLIGHT -S comp (glslangValidator -V --target-env vulkan1.1, spirv-opt --strip-debug -O). */")
for name, path in zip(("cover", "turned", "cover_held", "turned_held", "cover_seen", "turned_seen", "light"), sys.argv[1:8]):
    data = open(path, "rb").read()
    words = struct.unpack("<%dI" % (len(data) // 4), data)
    print("static const uint32_t p106_%s_spv[%d]={" % (name, len(words)))
    for i in range(0, len(words), 10):
        print("".join("0x%x," % w for w in words[i:i + 10]))
    print("};")
