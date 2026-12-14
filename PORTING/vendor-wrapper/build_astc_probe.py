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
# Include random, constant, endpoint order, narrow range and extreme cases.
def channel(i):
    a,b=rng.randrange(256),rng.randrange(256)
    ix=rng.getrandbits(48)
    if i%8==0: a,b=max(a,b),min(a,b)
    elif i%8==1: a,b=min(a,b),max(a,b)
    elif i%8==2: b=a; ix=0
    elif i%8==3: b=min(255,a+5)
    elif i%8==4: a,b=0,255
    elif i%8==5: a,b=255,0
    elif i%8==6: ix=0
    return bytes((a,b))+ix.to_bytes(6,"little")
def golden(name,data):
    a=ctypes.create_string_buffer(data);b=ctypes.create_string_buffer(16384)
    fn=getattr(lib,name);fn.argtypes=[ctypes.c_void_p,ctypes.c_void_p,ctypes.c_uint64];fn.restype=None
    fn(a,b,1024);return b.raw
header="#pragma once\n#include <stdint.h>\n"+arr("mc7_astc_input",bytes(raw))+arr("mc7_astc_expected",out.raw)+arr("mc7_astc_spv",Path(sys.argv[2]).read_bytes())
for mode,func in ((3,"bc3_to_astc"),(4,"bc4_to_astc"),(6,"bc5_to_astc")):
    data=bytearray()
    for i in range(1024):
        data.extend(channel(i))
        if mode==3:
            a,b=rng.randrange(65536),rng.randrange(65536);ix=rng.getrandbits(32)
            if i%7==0: b=a
            elif i%7==1: ix=(i%4)*0x55555555
            data.extend(struct.pack("<HHI",a,b,ix))
        elif mode==6: data.extend(channel(i+3))
    prefix="mc7_astc"+str(mode)
    header+=arr(prefix+"_input",bytes(data))+arr(prefix+"_expected",golden(func,bytes(data)))+arr(prefix+"_spv",Path(sys.argv[3]+str(mode)+".spv").read_bytes())
# BC2/DXT3: all alpha nibbles, constant alpha, color ordering, and
# independent per-pixel alpha with unrelated color indices.
data=bytearray()
for i in range(1024):
    alpha=rng.getrandbits(64)
    if i%8==0: alpha=0
    elif i%8==1: alpha=(1<<64)-1
    elif i%8==2: alpha=0xfedcba9876543210
    elif i%8==3: alpha=(i%16)*0x1111111111111111
    a,b=rng.randrange(65536),rng.randrange(65536)
    ix=rng.getrandbits(32)
    if i%7==0: b=a
    elif i%7==1: ix=(i%4)*0x55555555
    data.extend(struct.pack("<QHHI",alpha,a,b,ix))
header+=arr("mc7_astc2_input",bytes(data))+arr("mc7_astc2_expected",golden("bc2_to_astc",bytes(data)))+arr("mc7_astc2_spv",Path(sys.argv[3]+"2.spv").read_bytes())
# Retain a fixed 32x32 probe dispatch but spread its vectors across
# the complete screened corpus, including regression cases at the end.
def probe_subset(raw,coded,blk):
    assert len(raw)%blk==0
    n=len(raw)//blk
    assert n>=1024 and len(coded)==n*16
    indices=[i*(n-1)//1023 for i in range(1024)]
    assert indices[0]==0 and indices[-1]==n-1 and len(set(indices))==1024
    return (b"".join(raw[i*blk:(i+1)*blk] for i in indices),
            b"".join(coded[i*16:(i+1)*16] for i in indices))
# CV2P11 append only the candidate binaries and vectors produced by the
# independent quality suite. The mask is zero for failed quality gates.
if len(sys.argv)>5:
    candidate=Path(sys.argv[5])
    qualified=0
    for mode in (0,8):
        if (candidate/f"cv11-{mode}-qualified.txt").read_text().strip()=="1":
            qualified|=1<<mode
        blk=8 if mode==0 else 16
        prefix="mc7_astc"+str(mode)
        raw,coded=probe_subset((candidate/f"cv10-{mode}-input.bin").read_bytes(),
            (candidate/f"cv10-{mode}-output.bin").read_bytes(),blk)
        header+=arr(prefix+"_input",raw)
        header+=arr(prefix+"_expected",coded)
        header+=arr(prefix+"_spv",(candidate/f"mc7_cv10_astc{mode}.spv").read_bytes())
    header+=f"\n#define MC7_CV11_QUALIFIED_MASK 0x{qualified:x}u\n"
else:
    header+="\n#define MC7_CV11_QUALIFIED_MASK 0u\n"
# The unsigned HDR candidate is an optional tenth ASTC mode. Failed or
# absent independent quality evidence produces inert placeholder arrays.
hdr=False
if len(sys.argv)>5:
    root=Path(sys.argv[5])
    gate=root/"cv12-hdr9-qualified.txt"
    if gate.exists() and gate.read_text().strip()=="1":
        raw=(root/"cv12-input-9.bin").read_bytes()
        coded=(root/"cv12-output-9.bin").read_bytes()
        shader=(root/"hdr-9.spv").read_bytes()
        assert len(raw)==len(coded) and len(raw)>=1024*16
        assert len(shader)%4==0 and shader[:4]==bytes.fromhex("03022307")
        raw,coded=probe_subset(raw,coded,16)
        header+=arr("mc7_astc9_input",raw)+arr("mc7_astc9_expected",coded)+arr("mc7_astc9_spv",shader)
        hdr=True
if not hdr:
    for name in ("input","expected","spv"):
        header+=arr("mc7_astc9_"+name,bytes(4))
header+=f"#define MC7_CV12_HDR_QUALIFIED {int(hdr)}u"+chr(10)
Path(sys.argv[4]).write_text(header)
print("PR112 reference vectors: 5120 blocks across BC1, BC2, BC3, BC4, BC5")
