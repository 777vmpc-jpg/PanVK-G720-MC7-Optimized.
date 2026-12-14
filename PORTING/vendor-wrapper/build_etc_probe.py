#!/usr/bin/env python3
"""Embed validated SPIR-V and host reference blocks for the R31 GPU probe."""
import pathlib, struct, subprocess, tempfile, sys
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
suffix="\nstatic const uint input[8][2][4]="+table(inputs)+";\n"+r"""
int main(void){
  for(uint m=0;m<8;m++)for(uint k=0;k<2;k++){
    const uint *w=input[m][k];
    for(int j=0;j<4;j++)g_out[j]=0;
    transcode_block(m,w[0],w[1],w[2],w[3],0x30000u);
    for(int j=0;j<4;j++)printf("%08x ",g_out[j]);
    puts("");
  }
}
"""
with tempfile.TemporaryDirectory() as tmp:
    c=pathlib.Path(tmp)/"ref.c"
    exe=pathlib.Path(tmp)/"ref"
    c.write_text(prefix+"\n"+"\n".join(source.read_text().splitlines()[1:])+suffix)
    subprocess.run(["cc","-std=c11","-O2","-ffp-contract=off",str(c),"-lm","-o",str(exe)],check=True)
    vals=[int(x,16) for x in subprocess.check_output([str(exe)],text=True).split()]
assert len(vals)==64
expected=[[vals[8*m+4*k:8*m+4*k+4] for k in range(2)] for m in range(8)]
output.write_text("#pragma once\nstatic const uint32_t r31_etc_spv[]={\n"+
    ",\n".join(",".join("0x%08xu"%w for w in words[i:i+8]) for i in range(0,len(words),8))+
    "\n};\nstatic const uint32_t r31_etc_input[8][2][4]="+table(inputs)+
    ";\nstatic const uint32_t r31_etc_expected[8][2][4]="+table(expected)+";\n")
print("R31 embedded ETC2/EAC shader and 16 CPU-reference blocks")
