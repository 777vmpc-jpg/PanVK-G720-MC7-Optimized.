# SPDX-License-Identifier: GPL-3.0-or-later
"""Adapt the pinned ScarletNX Mali LDR encoder to the MC7 scratch ABI.

The upstream source and license notices remain intact. The generated shader
has one SSBO and the existing 56-byte push block, so the same dispatcher and
independent lavapipe harness can exercise it. No device-side feature exposure.
"""
import sys
from pathlib import Path
up=Path(sys.argv[1])
out=Path(sys.argv[2])
src=(up/"texconv.glsl").read_text()
marker="/* a BC block at word at of the input"
assert src.count(marker)==1
body=src.split(marker)[0]
preamble="""#version 450
#extension GL_GOOGLE_include_directive : require
#define SNX_TC_ASTC 1
#define SNX_ASTC_ENC 1
#define SNX_ASTC_VENDOR 1
#define SNX_ASTC_PASS 0
#define SNX_BC7_DOT 0
#include "texconv_modes.glsl"
layout(local_size_x=16,local_size_y=4,local_size_z=1) in;
layout(set=0,binding=0,std430) buffer Scratch {uint data[];} scratch;
layout(push_constant) uniform Push {uvec2 src;uvec2 dst;uint sr;uint ss;uint dr;uint ds;uint bx;uint by;uint bw;uint bh;uint mode;uint opts;} pc;
#define dst scratch.data
uint out_pitch;
"""
main="""
#undef dst
void main(){
    uvec3 g=gl_GlobalInvocationID;
    if(g.x>=pc.bw||g.y>=pc.bh)return;
#if MC7_ASTC_MODE == 0
    const uint blk=8u;
#elif MC7_ASTC_MODE == 8
    const uint blk=16u;
#else
#error Unsupported adapter mode
#endif
    uint s=(pc.src.x+g.z*pc.ss+g.y*pc.sr+g.x*blk)>>2u;
    uint d=(pc.dst.x+g.z*pc.ds+g.y*pc.dr+g.x*16u)>>2u;
    uint b0=scratch.data[s],b1=scratch.data[s+1u];
    uvec4 result;
    as_hint=0u;
    hint_on=false;choice_on=false;
#if MC7_ASTC_MODE == 0
    // BC1 RGB's index 3 in three-color mode is opaque black.
    // DirectBc1 is only valid here for four-color blocks.
    if((b0&65535u)>(b0>>16u)&&DirectBc1(b0,b1,false)){
        result=dx_block;
    }else{
        for(uint i=0u;i<16u;i++)
            PX_SET(i,bc1_pixel(b0,b1,true,i)|0xff000000u);
        result=AstcEncode();
    }
#else
    uint b2=scratch.data[s+2u],b3=scratch.data[s+3u];
    if(Direct7(b0,b1,b2,b3)||Direct45(b0,b1,b2,b3)){
        result=dx_block;
    }else{
        uint b[4];b[0]=b0;b[1]=b1;b[2]=b2;b[3]=b3;
        bc7_block(b,0u,0u);
        result=AstcEncode();
    }
#endif
    scratch.data[d]=result.x;scratch.data[d+1u]=result.y;
    scratch.data[d+2u]=result.z;scratch.data[d+3u]=result.w;
}
"""
out.write_text(preamble+body+main)
