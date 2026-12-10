#!/usr/bin/env python3
"""Embed validated SPIR-V and host reference blocks for the R31 GPU probe."""
import pathlib, random, struct, subprocess, tempfile, sys
source, spv, output = map(pathlib.Path, sys.argv[1:4])
raw=spv.read_bytes()
assert len(raw)%4==0 and raw[:4]==b'\x03\x02\x23\x07'
words=struct.unpack("<"+"I"*(len(raw)//4),raw)
# White/black colour; full/empty alpha; unsigned and signed channel extremes.
# Modes match the upstream XC_BC* values. Two blocks per mode.
inputs=[
    [[0xffffffff,0,0,0],[0,0,0,0]],
    [[0xffffffff,0,0,0],[0,0xffffffff,0,0]],
    [[0xffffffff,0xffffffff,0xffffffff,0],[0,0,0,0]],
    [[0x0000ffff,0,0xffffffff,0],[0,0,0,0]],
    [[0x0000ffff,0,0,0],[0,0,0,0]],
    [[0x00007f7f,0,0,0],[0x00008181,0,0,0]],
    [[0x0000ffff,0,0,0],[0,0,0x0000ffff,0]],
    [[0x00007f7f,0,0x00008181,0],[0x00008181,0,0x00007f7f,0]],
]
def row(xs):
    return "{"+",".join("0x%08xu"%v for v in xs)+"}"
def table(xs):
    return "{\n"+",\n".join("{"+",".join(row(y) for y in x)+"}" for x in xs)+"\n}"
prefix=r"""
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
suffix=r"""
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
# P63 (118.40.115): BC7 (mode 8), two pseudo-random blocks (fixed seed) of
# each of its eight modes: partitions, p-bits, rotation, index selection.
# The phone's GPU may fuse a multiply-add or round a division differently
# from this C build: only blocks whose result stays the same with every
# rounding (rnd) nudged by +-1e-3 are used, so a mismatch on the phone means
# a real fault, not a rounding tie.
RND="return I(floor(x + 0.5));"
body="\n".join(source.read_text().splitlines()[1:])
assert body.count(RND)==1
rng=random.Random(63)
candidates=[]
for mode in range(8):
    for _ in range(64):
        b=bytearray(rng.getrandbits(8) for _ in range(16))
        b[0]=(b[0]&~((1<<(mode+1))-1)&0xff)|(1<<mode)
        candidates.append(list(struct.unpack("<4I",bytes(b))))
feed="".join("%x %s\n"%(m," ".join("%08x"%v for v in w)) for m in range(8) for w in inputs[m])
feed+="".join("8 %s\n"%" ".join("%08x"%v for v in w) for w in candidates)
outs=[]
with tempfile.TemporaryDirectory() as tmp:
    for i,bias in enumerate(("", " + 1e-3", " - 1e-3")):
        c=pathlib.Path(tmp)/("ref%d.c"%i)
        exe=pathlib.Path(tmp)/("ref%d"%i)
        c.write_text(prefix+"\n"+body.replace(RND,"return I(floor(x + 0.5%s));"%bias)+suffix)
        subprocess.run(["cc","-std=c11","-O2","-ffp-contract=off",str(c),"-lm","-o",str(exe)],check=True)
        vals=[int(x,16) for x in subprocess.run([str(exe)],input=feed,capture_output=True,text=True,check=True).stdout.split()]
        assert len(vals)==4*(16+len(candidates))
        outs.append([vals[4*k:4*k+4] for k in range(16+len(candidates))])
stable=[outs[0][k]==outs[1][k]==outs[2][k] for k in range(16+len(candidates))]
# The fixed blocks above round exact halves (computed exactly everywhere)
# and have passed on Mali since R42; only the BC7 picks are filtered.
expected=[[outs[0][2*m+k] for k in range(2)] for m in range(8)]
bc7=[];bc7_expected=[]
for mode in range(8):
    picked=[k for k in range(64*mode,64*mode+64) if stable[16+k]][:2]
    assert len(picked)==2, "BC7 mode %d: no two tie-free blocks"%mode
    for k in picked:
        bc7.append(candidates[k]);bc7_expected.append(outs[0][16+k])
output.write_text("#pragma once\nstatic const uint32_t r31_etc_spv[]={\n"+
    ",\n".join(",".join("0x%08xu"%w for w in words[i:i+8]) for i in range(0,len(words),8))+
    "\n};\nstatic const uint32_t r31_etc_input[8][2][4]="+table(inputs)+
    ";\nstatic const uint32_t r31_etc_expected[8][2][4]="+table(expected)+
    ";\nstatic const uint32_t r31_bc7_input[16][4]={\n"+",\n".join(row(x) for x in bc7)+
    "\n};\nstatic const uint32_t r31_bc7_expected[16][4]={\n"+",\n".join(row(x) for x in bc7_expected)+"\n};\n")
print("R31 embedded ETC2/EAC shader, 16 CPU-reference blocks and 16 tie-free BC7 blocks (%d of %d BC7 candidates tie-free)"%
      (sum(stable[16:]),len(candidates)))
