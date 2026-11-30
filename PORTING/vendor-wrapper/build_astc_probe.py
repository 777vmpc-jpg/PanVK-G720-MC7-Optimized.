# SPDX-License-Identifier: MIT
# Generate reference vectors from the pinned PR112 CPU encoder, not the GPU shader.
import ctypes, random, struct, sys
from pathlib import Path
lib=ctypes.CDLL(str(Path(sys.argv[1]).resolve()))
rng=random.Random(112)
raw=bytearray()
for i in range(1024):
    a,b=rng.randrange(65536),rng.randrange(65536)
    ix=rng.getrandbits(32)
    if i%8==0: a,b=max(a,b),min(a,b)
    elif i%8==1: a,b=min(a,b),max(a,b); ix &= 0x55555555
    elif i%8==2: a,b=min(a,b),max(a,b); ix |= 3
    elif i%8==3: b=a
    elif i%8==4: a,b=0,65535
    elif i%8==5: a,b=65535,0
    raw.extend(struct.pack("<HHI",a,b,ix))
inp=ctypes.create_string_buffer(bytes(raw))
out=ctypes.create_string_buffer(16384)
ref=ctypes.create_string_buffer(16384)
for name,dst in (("bc1_to_astc",out),("bc1_to_astc_ref",ref)):
    fn=getattr(lib,name);fn.argtypes=[ctypes.c_void_p,ctypes.c_void_p,ctypes.c_uint64];fn.restype=None
    fn(inp,dst,1024)
assert out.raw==ref.raw
def arr(name,data):
    words=struct.unpack("<"+"I"*(len(data)//4),data)
    return "static const uint32_t "+name+"[] = {\n"+",\n".join(",".join(f"0x{x:08x}u" for x in words[i:i+8]) for i in range(0,len(words),8))+"\n};\n"
Path(sys.argv[3]).write_text("#pragma once\n#include <stdint.h>\n"+arr("mc7_astc_input",bytes(raw))+arr("mc7_astc_expected",out.raw)+arr("mc7_astc_spv",Path(sys.argv[2]).read_bytes()))
print("PR112 CPU fast/reference: 1024 golden blocks matched")
