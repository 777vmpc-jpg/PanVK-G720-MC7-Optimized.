#!/usr/bin/env python3
import sys
from pathlib import Path
sys.path.insert(0,str(Path(sys.argv[1])/"dm/gfx/tools"))
from vk_android_delta import Library,VK
from fc27_repair_library import KEYS,TITLE,ABI,CHAIN
l=Library(sys.argv[2])
try:
    assert (l.game,l.version,l.abi)==(TITLE,CHAIN,ABI)
    for key in sorted(KEYS):
        assert key in l.index, key
        assert VK["MOD_DUAL"] in [m[0] for m in l.entry(l.index[key])[-1]],key
    print("PASS: all 14 required dual-source variants are present")
finally: l.close()
