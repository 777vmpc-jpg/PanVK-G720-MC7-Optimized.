# SPDX-License-Identifier: MIT
# Run the new GPU candidate against independent BC decoders. Decode the
# restricted ASTC output modes independently, not merely compare SPIR-V bytes.
import io, math, random, struct, subprocess, sys
from pathlib import Path
from PIL import Image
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
# Deterministic BC1 RGB cases: opaque index 3, mixed black, equal
# endpoints, and each possible pair of palette indices.
regression_start=len(blocks)
if mode==0:
    for a,b in [(0,0),(0x07e0,0xf800),(0xf800,0x07e0),(0xffff,0xffff),(0x001f,0xffff)]:
        for x in range(4):
            blocks.append(struct.pack("<HHI",a,b,x*0x55555555))
            for y in range(x+1,4):
                ix=sum((x if j%2==0 else y)<<(2*j) for j in range(16))
                blocks.append(struct.pack("<HHI",a,b,ix))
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
raw=path/f"cv12-scarlet-{mode}-input.bin";out=path/f"cv12-scarlet-{mode}-output.bin"
raw.write_bytes(b"".join(blocks))
subprocess.run([exe,shader,str(mode),str(raw),str(out)],check=True)
result=out.read_bytes()
assert len(result)==16*n
# Decode every output block using Arm's standalone ASTC decoder.
# This checks all partition/endpoint modes, not an approximation shared
# with the encoder, and covers all eight BC7 source modes.
astc=path/f"cv12-scarlet-{mode}.astc"
png=path/f"cv12-scarlet-{mode}.png"
def u24(n):
    return n.to_bytes(3,"little")
astc.write_bytes(b"\x13\xab\xa1\x5c"+bytes([4,4,1])+u24(4*n)+u24(4)+u24(1)+result)
subprocess.run(["astcenc","-dl",str(astc),str(png)],check=True)
decoded=Image.open(png).convert("RGBA")
assert decoded.size==(4*n,4)
sq=0;worst=0;black_error=0;alpha_error=0;opaque_error=0
mode_errors={}
regression_error=0
for i,src in enumerate(original):
    dst=[decoded.getpixel((4*i+j%4,j//4)) for j in range(16)]
    err=sum((x-y)**2 for a,b in zip(src,dst) for x,y in zip(a,b))
    if i>=regression_start:
        regression_error=max(regression_error,max(abs(x-y) for a,b in zip(src,dst) for x,y in zip(a,b)))
    sq+=err
    m=(blocks[i][0]&-blocks[i][0]).bit_length()-1 if mode==8 else 0
    pair=mode_errors.setdefault(m,[0,0]);pair[0]+=err;pair[1]+=64
    for a,b in zip(src,dst):
        if mode==0 and a[:3]==(0,0,0):
            black_error=max(black_error,max(b[:3]))
        if all(p[3]==255 for p in src):
            opaque_error=max(opaque_error,255-b[3])
        alpha_error=max(alpha_error,abs(a[3]-b[3]))
        worst=max(worst,max(abs(x-y) for x,y in zip(a,b)))
psnr=99 if sq==0 else 10*math.log10(255**2*64*n/sq)
for m,(err,count) in sorted(mode_errors.items()):
    db=99 if err==0 else 10*math.log10(255**2*count/err)
    print(f"CV12 Scarlet source mode {m}: PSNR {db:.2f} dB")
floor=28.0 if mode==0 else 25.0
qualified=psnr>=floor and worst<=96 and opaque_error==0 and black_error==0 and (mode!=0 or regression_error<=8)
if mode==0:
    print(f'CV12 exact BC1 RGB regression: blocks={n-regression_start}, max_error={regression_error}')
    assert regression_error<=8, 'BC1 solid/two-color regression'
print(f"CV12 Scarlet format {mode}: blocks={n}, PSNR={psnr:.2f}, max_error={worst}, opaque_error={opaque_error}, black_error={black_error}, alpha_error={alpha_error}, quality_gate={qualified}")
(path/f"cv12-scarlet-{mode}-qualified.txt").write_text("1" if qualified else "0")

# Independent CPU reference: compare the same random blocks and gates
# with Arm's quality-oriented encoder. No CPU fallback is shipped.
if "--reference" in sys.argv[4:]:
    srcimg=Image.new("RGBA",(4*n,4))
    srcimg.putdata([original[k][4*y+x] for y in range(4) for k in range(n) for x in range(4)])
    refpng=path/f"cv12-reference-{mode}.png"
    refastc=path/f"cv12-reference-{mode}.astc"
    refout=path/f"cv12-reference-{mode}-decoded.png"
    srcimg.save(refpng)
    subprocess.run(["astcenc","-cl",str(refpng),str(refastc),"4x4","-thorough"],check=True)
    subprocess.run(["astcenc","-dl",str(refastc),str(refout)],check=True)
    dst=Image.open(refout).convert("RGBA")
    assert dst.size==srcimg.size
    rsq=0;rmax=0;rblack=0;ropaque=0;ralpha=0
    for k,src in enumerate(original):
        for j,a in enumerate(src):
            b=dst.getpixel((4*k+j%4,j//4))
            rsq+=sum((x-y)**2 for x,y in zip(a,b))
            rmax=max(rmax,max(abs(x-y) for x,y in zip(a,b)))
            if mode==0 and a[:3]==(0,0,0):rblack=max(rblack,max(b[:3]))
            if all(p[3]==255 for p in src):ropaque=max(ropaque,255-b[3])
            ralpha=max(ralpha,abs(a[3]-b[3]))
    rpsnr=99 if rsq==0 else 10*math.log10(255**2*64*n/rsq)
    print(f"CV12 Arm reference mode {mode}: PSNR={rpsnr:.2f} max_error={rmax} black_error={rblack} opaque_error={ropaque} alpha_error={ralpha}; no runtime selection")
