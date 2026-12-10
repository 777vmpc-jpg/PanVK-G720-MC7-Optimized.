#!/usr/bin/env python3
"""P63 (118.40.115): check the BC7 decoder of the ETC2 transcoder.

The transcoder (mc7_bc_etc2_linear.comp) is also valid C. Built here as C,
it decodes random BC7 blocks of all eight modes (fixed seed) and the result
must equal Pillow's BC7 decoder bit for bit. Then the ETC2 RGBA8 blocks it
makes from them are decoded with a small ETC2/EAC decoder below and their
error reported (PSNR), with a floor for a sane encoder.

usage: test_bc7_etc.py mc7_bc_etc2_linear.comp [blocks-per-mode]
"""
import io, math, pathlib, random, struct, subprocess, sys, tempfile

from PIL import Image

src = pathlib.Path(sys.argv[1])
per_mode = int(sys.argv[2]) if len(sys.argv) > 2 else 512

prefix = r"""
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <math.h>
typedef uint32_t uint;
#define PANVK_BC_C_TEST
#define I(x) ((int)(x))
#define U(x) ((uint)(x))
#define F(x) ((float)(x))
#define GLOBAL static
#define CARR(type,name,n) static const type name[n]={
#define CEND };
#define min(a,b) ((a)<(b)?(a):(b))
#define max(a,b) ((a)>(b)?(a):(b))
#define clamp(x,a,b) min(max((x),(a)),(b))
"""
suffix = r"""
int main(void){
  uint w[4];
  while(scanf("%x %x %x %x",&w[0],&w[1],&w[2],&w[3])==4){
    bc7_decode(w[0],w[1],w[2],w[3]);
    for(int p=0;p<16;p++)printf("%06x%02x ",(unsigned)(g_px[p]&0xffffff),(unsigned)g_v[p]);
    for(int j=0;j<4;j++)g_out[j]=0;
    transcode_block(8u,w[0],w[1],w[2],w[3],0x30000u);
    printf("| %08x %08x %08x %08x\n",g_out[0],g_out[1],g_out[2],g_out[3]);
  }
  return 0;
}
"""

rng = random.Random(115)
blocks = []
for mode in range(8):
    for _ in range(per_mode):
        b = bytearray(rng.getrandbits(8) for _ in range(16))
        b[0] = (b[0] & ~((1 << (mode + 1)) - 1) & 0xff) | (1 << mode)
        blocks.append(bytes(b))
n_random = len(blocks)


def bc7_mode6(e0, e1, p0, p1, idx):
    """One mode 6 block: RGBA 7-bit endpoints + p-bits, 4-bit indices."""
    bits = pos = 0
    def put(v, n):
        nonlocal bits, pos
        bits |= (v & ((1 << n) - 1)) << pos
        pos += n
    put(1 << 6, 7)
    for c in range(4):
        put(e0[c], 7)
        put(e1[c], 7)
    put(p0, 1)
    put(p1, 1)
    for i, v in enumerate(idx):
        put(v, 3 if i == 0 else 4)
    assert pos == 128 and idx[0] < 8
    return bits.to_bytes(16, "little")


# Smooth blocks, the bulk of real textures: gradients in random directions,
# small spread (most blocks) and full range (worst case for ETC2).
for k in range(per_mode * 2):
    spread = 127 if k % 4 == 0 else 12
    e0 = [rng.randrange(128) for _ in range(4)]
    e1 = [max(0, min(127, v + rng.randint(-spread, spread))) for v in e0]
    if k % 3 == 0:
        e0[3] = e1[3] = 127  # opaque
    dx, dy = rng.choice([(1, 0), (0, 1), (1, 1), (2, 1), (1, 2)])
    idx = [round(15 * (dx * (p & 3) + dy * (p >> 2)) / (3 * (dx + dy))) for p in range(16)]
    blocks.append(bc7_mode6(e0, e1, rng.getrandbits(1), rng.getrandbits(1), idx))
n_smooth = len(blocks) - n_random
# flat, opaque and transparent extremes
blocks.append(bytes([0x40] + [0] * 15))
blocks.append(bytes([0xc0] + [0xff] * 15))  # mode 6, every endpoint 255
blocks.append(bytes(16))  # reserved mode: transparent black

with tempfile.TemporaryDirectory() as tmp:
    c = pathlib.Path(tmp) / "bc7.c"
    exe = pathlib.Path(tmp) / "bc7"
    c.write_text(prefix + "\n" + "\n".join(src.read_text().splitlines()[1:]) + suffix)
    subprocess.run(["cc", "-std=c11", "-O2", "-ffp-contract=off", "-Wall", "-Wno-unused-function",
                    str(c), "-lm", "-o", str(exe)], check=True)
    feed = "".join("%08x %08x %08x %08x\n" % struct.unpack("<4I", b) for b in blocks)
    out = subprocess.run([str(exe)], input=feed, capture_output=True, text=True, check=True).stdout

lines = out.splitlines()
assert len(lines) == len(blocks), (len(lines), len(blocks))
ours, etc = [], []
for ln in lines:
    left, right = ln.split("|")
    ours.append([int(t, 16) for t in left.split()])
    etc.append([int(t, 16) for t in right.split()])

# Pillow reference: one DDS (DX10, BC7_UNORM), blocks side by side.
n = len(blocks)
hdr = struct.pack("<4s7I44x", b"DDS ", 124, 0x1 | 0x2 | 0x4 | 0x1000 | 0x80000, 4, 4 * n, 16 * n, 0, 0)
pf = struct.pack("<2I4s5I", 32, 0x4, b"DX10", 0, 0, 0, 0, 0)
caps = struct.pack("<5I", 0x1000, 0, 0, 0, 0)
dx10 = struct.pack("<5I", 98, 3, 0, 1, 0)
img = Image.open(io.BytesIO(hdr + pf + caps + dx10 + b"".join(blocks))).convert("RGBA")
assert img.size == (4 * n, 4)
px = img.load()
bad = 0
for k in range(n):
    for p in range(16):
        x, y = 4 * k + (p & 3), p >> 2
        r, g, b, a = px[x, y]
        if blocks[k][0] == 0:  # reserved mode: zeros, as D3D and the GPU decoder (Pillow: opaque black)
            r = g = b = a = 0
        v = ours[k][p]
        mine = ((v >> 8) & 0xff, (v >> 16) & 0xff, (v >> 24) & 0xff, v & 0xff)
        if mine != (r, g, b, a):
            bad += 1
            if bad <= 8:
                print("mismatch block %d (mode byte %02x) texel %d: ours %s pillow %s" % (k, blocks[k][0], p, mine, (r, g, b, a)))
print("BC7 decode: %d blocks, %d texel mismatches against Pillow" % (n, bad))
if bad:
    sys.exit(1)

# ETC2 RGBA8 decode (EAC alpha + ETC2 colour, all modes) for the PSNR.
ETC1 = [[2, 8, -2, -8], [5, 17, -5, -17], [9, 29, -9, -29], [13, 42, -13, -42],
        [18, 60, -18, -60], [24, 80, -24, -80], [33, 106, -33, -106], [47, 183, -47, -183]]
HD = [3, 6, 11, 16, 23, 32, 41, 64]
EAC = [[-3, -6, -9, -15, 2, 5, 8, 14], [-3, -7, -10, -13, 2, 6, 9, 12], [-2, -5, -8, -13, 1, 4, 7, 12],
       [-2, -4, -6, -13, 1, 3, 5, 12], [-3, -6, -8, -12, 2, 5, 7, 11], [-3, -7, -9, -11, 2, 6, 8, 10],
       [-4, -7, -8, -11, 3, 6, 7, 10], [-3, -5, -8, -11, 2, 4, 7, 10], [-2, -6, -8, -10, 1, 5, 7, 9],
       [-2, -5, -8, -10, 1, 4, 7, 9], [-2, -4, -8, -10, 1, 3, 7, 9], [-2, -5, -7, -10, 1, 4, 6, 9],
       [-3, -4, -7, -10, 2, 3, 6, 9], [-1, -2, -3, -10, 0, 1, 2, 9], [-4, -6, -8, -9, 3, 5, 7, 8],
       [-3, -5, -7, -9, 2, 4, 6, 8]]
cl = lambda v: max(0, min(255, v))
def ext(v, bits):
    return (v << (8 - bits)) | (v >> (2 * bits - 8))
def sx3(v):
    return v - 8 if v & 4 else v
def etc2_rgb(b):  # b: 8 bytes, big-endian bit layout
    hi = int.from_bytes(b[:4], "big"); lo = int.from_bytes(b[4:], "big")
    out = [None] * 16
    def idx(p):  # p = 4y+x, ETC index is column-major
        j = (p & 3) * 4 + (p >> 2)
        return ((lo >> (j + 16)) & 1) << 1 | ((lo >> j) & 1)
    diff = (hi >> 1) & 1
    r1, g1, b1 = hi >> 27, (hi >> 19) & 31, (hi >> 11) & 31
    dr, dg, db = sx3((hi >> 24) & 7), sx3((hi >> 16) & 7), sx3((hi >> 8) & 7)
    if diff and not 0 <= r1 + dr <= 31:  # T mode
        ra = ((hi >> 27) & 3) << 2 | ((hi >> 24) & 3); ga, ba = (hi >> 20) & 15, (hi >> 16) & 15
        rb, gb, bb = (hi >> 12) & 15, (hi >> 8) & 15, (hi >> 4) & 15
        d = HD[((hi >> 2) & 3) << 1 | (hi & 1)]
        c0 = (ext(ra, 4), ext(ga, 4), ext(ba, 4)); cb = (ext(rb, 4), ext(gb, 4), ext(bb, 4))
        pal = [c0, tuple(cl(x + d) for x in cb), cb, tuple(cl(x - d) for x in cb)]
        return [pal[idx(p)] for p in range(16)]
    if diff and not 0 <= g1 + dg <= 31:  # H mode
        ra = (hi >> 27) & 15; ga = ((hi >> 24) & 7) << 1 | ((hi >> 20) & 1)
        ba = ((hi >> 19) & 1) << 3 | ((hi >> 15) & 7)
        rb = (hi >> 11) & 15; gb = (hi >> 7) & 15; bb = (hi >> 3) & 15
        ca = (ext(ra, 4), ext(ga, 4), ext(ba, 4)); cb = (ext(rb, 4), ext(gb, 4), ext(bb, 4))
        va = ra << 8 | ga << 4 | ba
        vb = rb << 8 | gb << 4 | bb
        d = HD[((hi >> 2) & 1) << 2 | (hi & 1) << 1 | (1 if va >= vb else 0)]
        pal = [tuple(cl(x + d) for x in ca), tuple(cl(x - d) for x in ca),
               tuple(cl(x + d) for x in cb), tuple(cl(x - d) for x in cb)]
        return [pal[idx(p)] for p in range(16)]
    if diff and not 0 <= b1 + db <= 31:  # planar
        ro = (hi >> 25) & 63; go = ((hi >> 24) & 1) << 6 | ((hi >> 17) & 63)
        bo = ((hi >> 16) & 1) << 5 | ((hi >> 11) & 3) << 3 | ((hi >> 7) & 7)
        rh = ((hi >> 2) & 31) << 1 | (hi & 1); gh = (lo >> 25) & 127; bh = (lo >> 19) & 63
        rv = (lo >> 13) & 63; gv = (lo >> 6) & 127; bv = lo & 63
        o = (ext(ro, 6), ext(go, 7), ext(bo, 6)); h = (ext(rh, 6), ext(gh, 7), ext(bh, 6)); v = (ext(rv, 6), ext(gv, 7), ext(bv, 6))
        res = []
        for p in range(16):
            x, y = p & 3, p >> 2
            res.append(tuple(cl((x * (h[c] - o[c]) + y * (v[c] - o[c]) + 4 * o[c] + 2) >> 2) for c in range(3)))
        return res
    flip = hi & 1
    if diff:
        base = [(ext(r1, 5), ext(g1, 5), ext(b1, 5)), (ext(r1 + dr, 5), ext(g1 + dg, 5), ext(b1 + db, 5))]
    else:
        base = [(ext(hi >> 28, 4), ext((hi >> 20) & 15, 4), ext((hi >> 12) & 15, 4)),
                (ext((hi >> 24) & 15, 4), ext((hi >> 16) & 15, 4), ext((hi >> 8) & 15, 4))]
    tables = [(hi >> 5) & 7, (hi >> 2) & 7]
    res = []
    for p in range(16):
        x, y = p & 3, p >> 2
        s = (y >= 2) if flip else (x >= 2)
        # index msb-lsb 00: +a, 01: +b, 10: -a, 11: -b, the table's order
        mod = ETC1[tables[s]][idx(p)]
        res.append(tuple(cl(base[s][c] + mod) for c in range(3)))
    return res
def eac_a(b):
    base, mult, t = b[0], b[1] >> 4, b[1] & 15
    bits = int.from_bytes(b[2:8], "big")
    out = []
    for p in range(16):
        x, y = p & 3, p >> 2
        j = x * 4 + y
        i = (bits >> (45 - 3 * j)) & 7
        out.append(cl(base + EAC[t][i] * mult))
    return out
def block_err(k):
    raw = b"".join(struct.pack("<I", x) for x in etc[k])
    alpha = eac_a(raw[:8])
    col = etc2_rgb(raw[8:])
    e = 0
    for p in range(16):
        v = ours[k][p]
        ref = ((v >> 8) & 0xff, (v >> 16) & 0xff, (v >> 24) & 0xff, v & 0xff)
        got = col[p] + (alpha[p],)
        e += sum((ref[c] - got[c]) ** 2 for c in range(4))
    return e


def psnr(ks, what, floor):
    se = 0
    worst = 99.0
    for k in ks:
        e = block_err(k)
        se += e
        if e:
            worst = min(worst, 10 * math.log10(255 * 255 * 64 / e))
    db = 10 * math.log10(255 * 255 * 64 * len(ks) / se) if se else 99.0
    print("BC7 -> ETC2 RGBA8, %s: %d blocks, PSNR %.2f dB (worst block %.2f dB, floor %.0f)" % (what, len(ks), db, worst, floor))
    return db >= floor


ok = psnr(range(n_random, n_random + n_smooth), "smooth gradients", 30.0)
# Random BC7 blocks are noise (16 unrelated colours per block), about 20 dB
# in ETC2: this floor only catches a broken encoder (a wrong bit layout gives
# about 10 dB), not ETC2's normal loss on noise.
ok &= psnr(range(n_random), "random blocks", 18.0)
flat = [block_err(k) for k in (n - 3, n - 2)]  # skip the reserved block
print("BC7 -> ETC2 RGBA8, flat blocks: squared error %s" % flat)
if not ok or any(flat):
    sys.exit(1)
