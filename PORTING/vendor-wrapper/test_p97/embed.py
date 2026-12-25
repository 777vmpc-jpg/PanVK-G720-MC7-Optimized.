#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""embed.py <tile.spv> <mean.spv> <hist.spv> <grass.spv> <tile_eye.spv> <mean_eye.spv> <grass_eye.spv> <mean_steady.spv>: the words of P97/P98's modules as C arrays (mc7_p97_spv.h)."""
import struct, sys
print("/* SPDX-License-Identifier: GPL-3.0-or-later\n * Made by test_p97/embed.py from test_p97/tile.comp, mean.comp, hist.comp and mean.comp with -DGRASS; those of P156 with -DEYE, that of P159 with -DSTEADY (glslangValidator -V --target-env vulkan1.1, spirv-opt --strip-debug -O). */\n#pragma once")
for name, path in zip(("tile", "mean", "hist", "grass", "tile_eye", "mean_eye", "grass_eye", "mean_steady"), sys.argv[1:9]):
    data = open(path, "rb").read()
    words = struct.unpack("<%dI" % (len(data) // 4), data)
    print("static const uint32_t p97_%s_spv[%d]={" % (name, len(words)))
    for i in range(0, len(words), 10):
        print("".join("0x%x," % w for w in words[i:i + 10]))
    print("};")
