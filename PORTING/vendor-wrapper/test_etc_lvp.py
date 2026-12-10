#!/usr/bin/env python3
"""P63 (118.40.115): the shipped ETC2/EAC transcoder on a real Vulkan
implementation against its own C build, every mode (BC1 RGB/RGBA, BC2, BC3,
BC4/BC5 unsigned and signed, BC7), bit for bit. Catches a GLSL-only
difference before the driver's GPU probe on the phone would turn the mode off.

A GPU may fuse a multiply-add or round a division differently from C: that
only changes a block whose encoding hangs on a rounding tie. The C build is
also made with every rounding (rnd) nudged by +-1e-4; blocks whose result
moves are ties (many are exact halves, computed the same everywhere) and may
differ, all other blocks must match exactly, and at most 1% may differ.

usage: test_etc_lvp.py test-etc-lvp mc7_etc_runtime.spv mc7_bc_etc2_linear.comp [blocks-per-mode]
"""
import pathlib, random, struct, subprocess, sys, tempfile

runner, spv, src = sys.argv[1:4]
per_mode = int(sys.argv[4]) if len(sys.argv) > 4 else 4096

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
  uint m,w[4];
  while(scanf("%x %x %x %x %x",&m,&w[0],&w[1],&w[2],&w[3])==5){
    for(int j=0;j<4;j++)g_out[j]=0;
    transcode_block(m,w[0],w[1],w[2],w[3],0x30000u);
    printf("%08x %08x %08x %08x\n",g_out[0],g_out[1],g_out[2],g_out[3]);
  }
  return 0;
}
"""


def nwords(mode):
    return 2 if mode in (0, 1, 4, 5) else 4


rng = random.Random(1151)


def blocks_for(mode):
    out = []
    for k in range(per_mode):
        b = bytearray(rng.getrandbits(8) for _ in range(16))
        if mode == 8:  # BC7: all eight of its modes
            sub = k % 8
            b[0] = (b[0] & ~((1 << (sub + 1)) - 1) & 0xff) | (1 << sub)
        elif k % 3 == 0:  # close endpoints: smooth blocks, the common case
            b[1] = b[0]
            b[3] = b[2] ^ 1
            b[9] = b[8]
            b[11] = b[10] ^ 1
        out.append(bytes(b[:4 * nwords(mode)]))
    return out


RND = "return I(floor(x + 0.5));"
bad_total = 0
with tempfile.TemporaryDirectory() as tmp:
    tmp = pathlib.Path(tmp)
    body = "\n".join(pathlib.Path(src).read_text().splitlines()[1:])
    assert body.count(RND) == 1
    exes = []
    for i, bias in enumerate(("", " + 1e-4", " - 1e-4")):
        c = tmp / ("ref%d.c" % i)
        exe = tmp / ("ref%d" % i)
        c.write_text(prefix + "\n" + body.replace(RND, "return I(floor(x + 0.5%s));" % bias) + suffix)
        subprocess.run(["cc", "-std=c11", "-O2", "-ffp-contract=off", str(c), "-lm", "-o", str(exe)], check=True)
        exes.append(exe)
    for mode in range(9):
        nw = nwords(mode)
        blocks = blocks_for(mode)
        feed = "".join("%x %s\n" % (mode, " ".join("%08x" % v for v in struct.unpack("<%dI" % nw, b) + (0,) * (4 - nw)))
                       for b in blocks)
        refs = [subprocess.run([str(e)], input=feed, capture_output=True, text=True, check=True).stdout.split()
                for e in exes]
        (tmp / "in.bin").write_bytes(b"".join(blocks))
        subprocess.run([runner, spv, str(mode), str(tmp / "in.bin"), str(tmp / "out.bin")], check=True)
        got = (tmp / "out.bin").read_bytes()
        bad = ties = tie_moved = 0
        for k in range(len(blocks)):
            want = [[int(r[4 * k + j], 16) for j in range(nw)] for r in refs]
            have = list(struct.unpack_from("<%dI" % nw, got, 4 * nw * k))
            if want[0] != want[1] or want[0] != want[2]:
                ties += 1
                tie_moved += have != want[0]
            elif want[0] != have:
                bad += 1
                if bad <= 4:
                    print("mode %d block %d: GPU %s, C %s" % (mode, k, ["%08x" % v for v in have], ["%08x" % v for v in want[0]]))
        print("mode %d: %d blocks, %d differ between the GPU and the C build (%d rounding ties, %d of them different)"
              % (mode, len(blocks), bad, ties, tie_moved))
        bad_total += bad + (tie_moved * 100 > len(blocks))
sys.exit(1 if bad_total else 0)
