#!/usr/bin/env python3
"""T-122 offline reference: BC1 RGBA -> decoded pixels -> ARM astcenc.
This is a CI research test, not a runtime driver transcoder."""
import math
import pathlib
import struct
import subprocess
import time
from PIL import Image

OUT = pathlib.Path("dist/research/astc6")
OUT.mkdir(parents=True, exist_ok=True)

def color565(v):
    r, g, b = (v >> 11) & 31, (v >> 5) & 63, v & 31
    return ((r << 3) | (r >> 2), (g << 2) | (g >> 4), (b << 3) | (b >> 2), 255)

def mix(a, b, wa, wb, div):
    return tuple((x * wa + y * wb) // div for x, y in zip(a, b))

def sample_bc1(w, h):
    blocks = bytearray()
    for by in range((h+3)//4):
        for bx in range((w+3)//4):
            # Include both four-color and three-color/transparent blocks.
            hi = 0xF800 | ((bx*7+by*3) & 0x7FF)
            lo = (bx*13+by*19) & 0x7FF
            a, b = (lo, hi) if (bx+by)%7 == 0 else (hi, lo)
            idx = sum(((x+y+bx+by)%4) << (2*(4*y+x))
                      for y in range(4) for x in range(4))
            blocks.extend(struct.pack("<HHI", a, b, idx))
    return bytes(blocks)

def decode_bc1(w, h, blocks):
    out = bytearray(w*h*4)
    off = 0
    for by in range((h+3)//4):
        for bx in range((w+3)//4):
            c0,c1,idx = struct.unpack_from("<HHI",blocks,off)
            off += 8
            a,b = color565(c0),color565(c1)
            palette = (a,b,mix(a,b,2,1,3),mix(a,b,1,2,3)) if c0>c1 else (a,b,mix(a,b,1,1,2),(0,0,0,0))
            for y in range(4):
                for x in range(4):
                    xx, yy = bx*4+x, by*4+y
                    if xx<w and yy<h:
                        k = (yy*w+xx)*4
                        out[k:k+4] = bytes(palette[(idx>>(2*(4*y+x)))&3])
    assert off == len(blocks)
    return bytes(out)

def astc_header(path, block, w, h):
    b = path.read_bytes()
    assert b[:4] == bytes.fromhex("13aba15c"), path
    assert tuple(b[4:7]) == (block, block, 1)
    assert tuple(int.from_bytes(b[i:i+3], "little") for i in (7,10,13)) == (w,h,1)
    expected = ((w+block-1)//block)*((h+block-1)//block)*16
    assert len(b) == 16+expected, (path, len(b), expected)
    return expected

for w,h in ((12,12),(257,259),(512,512)):
    raw = sample_bc1(w,h)
    rgba = decode_bc1(w,h,raw)
    src = OUT/f"{w}x{h}.png"
    Image.frombytes("RGBA",(w,h),rgba).save(src)
    for profile in ("l","s"):
        for block in (4,6):
            astc=OUT/f"{w}x{h}-{profile}-{block}.astc"
            decoded=astc.with_suffix(".png")
            start=time.perf_counter()
            subprocess.run(["astcenc","-c"+profile,str(src),str(astc),f"{block}x{block}","-fastest","-j","1"],check=True)
            elapsed=(time.perf_counter()-start)*1000
            size=astc_header(astc,block,w,h)
            subprocess.run(["astcenc","-d"+profile,str(astc),str(decoded)],check=True)
            im=Image.open(decoded).convert("RGBA")
            assert im.size==(w,h)
            got=im.tobytes()
            mse=sum((a-b)**2 for a,b in zip(rgba,got))/len(rgba)
            psnr=math.inf if mse==0 else 10*math.log10(255**2/mse)
            print(f"T122 {w}x{h} profile={profile} ASTC={block}x{block} BC1={len(raw)} bytes ASTC={size} bytes encode_ms={elapsed:.2f} RGBA_PSNR={psnr:.2f}",flush=True)
print("T122 reference dimensions, block footprints and encoded payload sizes passed.")
