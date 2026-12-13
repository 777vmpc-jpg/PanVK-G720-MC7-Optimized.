# SPDX-License-Identifier: MIT
# Run the new GPU candidate against independent BC decoders. Decode the
# restricted ASTC output modes independently, not merely compare SPIR-V bytes.
import io, math, random, struct, subprocess, sys
from pathlib import Path
from PIL import Image
from cv11_astc_partitions import mask
exe, mode_s, shader = sys.argv[1:4]
mode=int(mode_s)
rng=random.Random(710+mode)
blocks=[]
if mode==0:
    for i in range(1024):
        a,b=rng.randrange(65536),rng.randrange(65536)
        if i%4==0: a,b=min(a,b),max(a,b)
        elif i%4==1: a,b=max(a,b),min(a,b)
        ix=rng.getrandbits(32)
        if i%8==0: ix=0xffffffff
        elif i%8==1: ix=0
        blocks.append(struct.pack("<HHI",a,b,ix))
else:
    for m in range(8):
        for i in range(128):
            b=bytearray(rng.getrandbits(8) for _ in range(16))
            b[0]=(b[0]&~((1<<(m+1))-1))|(1<<m)
            blocks.append(bytes(b))
    blocks.append(bytes(16))
n=len(blocks)
def bc1(b):
    a,z,ix=struct.unpack("<HHI",b)
    def rgb(v):
        return (((v>>11)*527+23)>>6,(((v>>5)&63)*259+33)>>6,((v&31)*527+23)>>6)
    a1,z1=rgb(a),rgb(z)
    pal=[a1,z1,tuple((2*x+y)//3 if a>z else (x+y)//2 for x,y in zip(a1,z1)),
        tuple((x+2*y)//3 for x,y in zip(a1,z1)) if a>z else (0,0,0)]
    return [pal[(ix>>(2*i))&3]+(255,) for i in range(16)]
if mode==0: original=[bc1(b) for b in blocks]
else:
    hdr=struct.pack("<4s7I44x",b"DDS ",124,0x1|0x2|0x4|0x1000|0x80000,4,4*n,16*n,0,0)
    pf=struct.pack("<2I4s5I",32,4,b"DX10",0,0,0,0,0)
    caps=struct.pack("<5I",0x1000,0,0,0,0)
    dx10=struct.pack("<5I",98,3,0,1,0)
    im=Image.open(io.BytesIO(hdr+pf+caps+dx10+b"".join(blocks))).convert("RGBA")
    original=[[im.getpixel((4*k+i%4,i//4)) for i in range(16)] if blocks[k][0] else [(0,0,0,0)]*16 for k in range(n)]
path=Path("dist/research")
raw=path/f"cv10-{mode}-input.bin";out=path/f"cv10-{mode}-output.bin"
raw.write_bytes(b"".join(blocks))
subprocess.run([exe,shader,str(mode),str(raw),str(out)],check=True)
result=out.read_bytes()
assert len(result)==16*n
def unpack(b):
    bits=int.from_bytes(b,"little")
    if bits&0x1ff==0x1fc:
        v=tuple((bits>>(64+16*c))&65535 for c in range(4))
        return [tuple((x+128)//257 for x in v)]*16
    np=((bits>>11)&3)+1
    assert np in (1,2)
    bm=bits&2047
    pm=0
    if np==2:
        assert ((bits>>23)&3)==0
        pm=mask((bits>>13)&1023)
        assert pm not in (0,65535)
        cem=(bits>>25)&15
    else: cem=(bits>>13)&15
    assert (bm,cem) in ((0x53,8),(0x42,8),(0x42,12)),(hex(bm),cem)
    channels=3 if cem==8 else 4
    if np==2:
        assert (bm,cem) in ((0x53,8),(0x42,12))
        ep=[17*((bits>>(29+4*i))&15) for i in range(4*channels)]
    else: ep=[(bits>>(17+8*i))&255 for i in range(2*channels)]
    for p in range(np):
        k=p*channels*2
        assert sum(ep[k:k+6:2])<=sum(ep[k+1:k+6:2]),ep
    table=(0,9,18,27,37,46,55,64) if bm==0x53 else (0,21,43,64)
    nb=3 if bm==0x53 else 2
    tex=[]
    for i in range(16):
        q=0
        for k in range(nb): q|=((bits>>(127-nb*i-k))&1)<<k
        w=table[q]
        off=((pm>>i)&1)*channels*2
        vals=tuple((ep[off+2*c]*257*(64-w)+ep[off+2*c+1]*257*w+32)>>14 for c in range(channels))
        tex.append(vals+(255,) if channels==3 else vals)
    return tex
sq=0;worst=0;black=0;opaque=0
for i,src in enumerate(original):
    dst=unpack(result[16*i:16*i+16])
    for a,b in zip(src,dst):
        if mode==0:
            assert b[3]==255
            if a[:3]==(0,0,0):
                black+=1;assert b[:3]==(0,0,0),(i,a,b)
        if all(p[3]==255 for p in src):
            opaque+=1;assert b[3]==255
        sq+=sum((x-y)**2 for x,y in zip(a,b))
        worst=max(worst,max(abs(x-y) for x,y in zip(a,b)))
psnr=99 if sq==0 else 10*math.log10(255**2*64*n/sq)
print(f"CV10 candidate BC mode {mode}: {n} blocks; PSNR {psnr:.2f} dB; max error {worst}; opaque {opaque}; opaque-black {black}")
# Random all-mode suite is demanding and not a visual game benchmark.
# Fail closed at the runtime feature level, rather than publish a driver
# with severely distorted textures or disable the entire stable build.
floor=28.0 if mode==0 else 25.0
qualified=psnr>=floor and worst<=96
(path/f"cv11-{mode}-qualified.txt").write_text("1" if qualified else "0")
print(f"CV11 mode {mode}: quality gate {qualified} (floor {floor} dB, max error <=96)")
