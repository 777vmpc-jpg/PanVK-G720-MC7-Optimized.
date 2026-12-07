#!/usr/bin/env python3
"""Verify five candidate camera aspect sites in a locally decoded F570 NSO.
Read-only; no game binary output. Usage: python3 verify_native_camera.py main main.f570.decoded.bin
"""
import hashlib, struct, sys
from pathlib import Path
BUILD=bytes.fromhex("464512b32a94dd3b6517a5b5d711d0d0")
ROWS=[["ratio_fmov","9969014","2a7340bd"],["ratio_movz","9969028","28c79152"],["ratio_movk","996902c","68fca772"],["ratio_movz","9969044","28c79152"],["ratio_movk","9969048","68fca772"]]
def verify(nso,decoded):
    h=Path(nso).open("rb").read(256)
    if len(h)!=256 or h[:4]!=b"NSO0" or h[0x40:0x60]!=BUILD+bytes(16):
        raise ValueError("Wrong NSO/build")
    with open(decoded,"rb") as f:
        for i,off in enumerate((0x10,0x20,0x30)):
            _,base,size=struct.unpack_from("<III",h,off)
            f.seek(base)
            digest=hashlib.sha256()
            remain=size
            while remain:
                b=f.read(min(remain,1048576))
                if not b: raise ValueError("Truncated decoded segment")
                digest.update(b);remain-=len(b)
            if digest.digest()!=h[0xa0+32*i:0xc0+32*i]:
                raise ValueError("Decoded segment hash mismatch")
        for kind,addr,raw in ROWS:
            f.seek(int(addr,16))
            if f.read(4)!=bytes.fromhex(raw): raise ValueError("Expected bytes mismatch at "+addr)
            print(kind,addr,raw,"PASS")
    print("Build ID, 3 segment hashes, 5 expected words: PASS")
    print("Visual correctness is NOT established by this check.")
if __name__=="__main__":
    if len(sys.argv)!=3: raise SystemExit(__doc__)
    verify(*sys.argv[1:])
