# SPDX-License-Identifier: MIT
"""Select only independently qualified CV2P12 LDR candidates for existing probe ABI.

Do not infer runtime eligibility from compilation. The existing runtime
hardware probes must still pass. Never overwrite a legacy passing candidate
with an unqualified candidate. No signed/HDR activation here.
"""
import shutil
import sys
from pathlib import Path
root=Path(sys.argv[1])
install="--install" in sys.argv[2:]
mask=0
for mode in (0,8):
    stride=8 if mode==0 else 16
    for vendor in (1,0,3):
        stem=root/f"cv12-scarlet-{vendor}-{mode}"
        gate=root/f"cv12-scarlet-{vendor}-{mode}-qualified.txt"
        if gate.read_text().strip()!="1":
            continue
        raw=root/f"cv12-scarlet-{vendor}-{mode}-input.bin"
        output=root/f"cv12-scarlet-{vendor}-{mode}-output.bin"
        shader=stem.with_suffix(".spv")
        data=raw.read_bytes()
        coded=output.read_bytes()
        binary=shader.read_bytes()
        assert len(data)>=1024*stride and len(data)%stride==0
        assert len(coded)==len(data)//stride*16
        assert len(binary)%4==0 and binary[:4]==b"\x03\x02\x23\x07"
        mask|=1<<mode
        print(f"CV2P12 LDR mode={mode} selected vendor={vendor}")
        if install:
            shutil.copyfile(raw,root/f"cv10-{mode}-input.bin")
            shutil.copyfile(output,root/f"cv10-{mode}-output.bin")
            shutil.copyfile(shader,root/f"mc7_cv10_astc{mode}.spv")
            (root/f"cv11-{mode}-qualified.txt").write_text("1")
        break
    else:
        print(f"CV2P12 LDR mode={mode} remains unqualified")
(root/"cv12-ldr-mask.txt").write_text(f"0x{mask:x}\n")
print(f"CV2P12 independently qualified LDR mask=0x{mask:x}")
# CI 49206191370 established both qualified modes on the independent
# decoder. Treat loss of either as a regression, not an acceptable green
# workflow. Keep this separate from physical-device eligibility.
if "--require-complete" in sys.argv[2:] and mask != 0x101:
    sys.exit("CV2P12 regression: BC1 RGB and BC7 quality mask must be 0x101")
