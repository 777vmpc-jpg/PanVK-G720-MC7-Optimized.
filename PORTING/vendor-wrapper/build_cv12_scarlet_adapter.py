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
# Keep the pinned upstream source and notices intact in the generated copy.
# Candidate 3 extends the generic opaque partition search; it is never
# selected merely because the shader compiles.
generic=(up/"astc_encode.glsl").read_text()
# Keep the baseline variants intact. For candidate 3, score exact black
# and excessive per-component errors while fitting, not just afterwards.
# Worst-case block score stays below 2^31 even with both penalties.
fitter=(up/"bc7_encode.glsl").read_text()
old_error="    return Dot4(v, v) + pp - 2u * Dot4(v, p);"
assert fitter.count(old_error)==1
fitter=fitter.replace(old_error, """    uint e=Dot4(v, v) + pp - 2u * Dot4(v, p);
#if MC7_ASTC_MODE == 0
    if ((p & 0xFFFFFFu)==0u && (v & 0xFFFFFFu)!=0u)
        e += 0x1000000u;
#endif
#if MC7_ASTC_MODE == 0 || MC7_ASTC_MODE == 8
    // Penalize tail errors in either format, with margin for quantization
    // and interpolation differences in the independent decoder.
    for (uint c=0u;c<4u;c++){
        int delta=abs(int(Ch(v,c))-int(Ch(p,c)));
        int excess=clamp(delta-88,0,96);
        e+=512u*uint(excess*excess);
    }
#endif
    return e;""")
# Projection plus adjacent weights is only optimal for the original
# squared-error objective. Search all legal weights when a constraint is
# active, but leave easy texels on the original fast path.
old_eval="        err += be;"
assert fitter.count(old_eval)==1
fitter=fitter.replace(old_eval, """        if(be>uint(88*88)){
            for(uint candidate=0u;candidate<=top;candidate++){
                uint e=LineError(p,pp,ae,ao,de,dx,Weight(candidate));
                if(e<be){be=e;bi=candidate;}
            }
        }
        err += be;""")
(out.parent/"cv12_bc7_encode_constrained.glsl").write_text(fitter)
old_fitter='#include "bc7_encode.glsl"'
assert body.count(old_fitter)==1
body=body.replace(old_fitter, chr(10).join((
    '#if MC7_SCARLET_VENDOR == 3',
    '#include "cv12_bc7_encode_constrained.glsl"',
    '#else',
    old_fitter,
    '#endif',
)))
# Give black-constrained blocks explicit legal zero endpoint candidates,
# instead of hoping a covariance/least-squares fit happens to hit zero.
anchor_black="/* two planes, channel plane"
assert generic.count(anchor_black)==1
generic=generic.replace(anchor_black, """#if MC7_ASTC_MODE == 0
void AsTryBlackAnchor(){
    bool black=false;
    for(uint k=0u;k<16u;k++)black=black||((PX(k)&0xFFFFFFu)==0u);
    if(!black)return;
    for(uint ib=2u;ib<=3u;ib++){
        AsShape(1u,0u,ib,AS_B8,0u,15u);
        fit_err=0xFFFFFFFFu;
        for(uint k=0u;k<16u;k++){
            uint c=PX(k);
            Try(0u,1u,false,0,0,0,255,AsC(c,0u),AsC(c,1u),AsC(c,2u),255);
        }
        AsKeepOne(8u,ib,AS_B8);
    }
}
#endif

/* two planes, channel plane""")
# In the exhaustive variant a source hint is not proof that a partition
# is unnecessary, especially for off-line black and high local errors.
old_skip="            if (hinted && as_hint != 3u) continue;"
assert generic.count(old_skip)==1
generic=generic.replace(old_skip,"            // Try partitions even if the source supplied a line hint.")
old="            AsTryTwo(part, false);"
assert generic.count(old)==1
generic=generic.replace(old, """            AsTryTwo(part, false);
            for (uint candidate = 0u; candidate < 64u; candidate++) {
                if (candidate != part) AsTryTwo(candidate, false);
            }""")
anchor="    return AsPack();\n#endif\n}"
assert generic.count(anchor)==1
generic=generic.replace(anchor, """    // Opaque BC1 black and BC7 color/alpha subsets can be poorly
    // approximated by one line. Test each legal independent component.
    // AsTryDual retains only a lower error candidate.
    if (as_err > uint(SNX_ASTC_GOOD)) {
        for (uint plane = 0u; plane < (all_opaque ? 3u : 4u); plane++) {
            AsTryDual(plane, false, all_opaque);
        }
    }
#if MC7_ASTC_MODE == 0
    AsTryBlackAnchor();
#endif
    return AsPack();
#endif
}""")
(out.parent/"cv12_astc_encode_exhaustive.glsl").write_text(generic)
old='#include "astc_encode.glsl"'
assert body.count(old)==1
body=body.replace(old, chr(10).join((
    '#if MC7_SCARLET_VENDOR == 3',
    '#include "cv12_astc_encode_exhaustive.glsl"',
    '#else',
    old,
    '#endif',
)))
preamble="""#version 450
#extension GL_GOOGLE_include_directive : require
#define SNX_TC_ASTC 1
#define SNX_ASTC_ENC 1
#ifndef MC7_SCARLET_VENDOR
#define MC7_SCARLET_VENDOR 1
#endif
#if MC7_SCARLET_VENDOR == 3
#define SNX_ASTC_VENDOR 0
#else
#define SNX_ASTC_VENDOR MC7_SCARLET_VENDOR
#endif
// Keep the quality search active for difficult blocks. Do not alter the
// independent acceptance thresholds or advertise support on this basis.
#define SNX_ASTC_ARM_GOOD 16
#define SNX_ASTC_GOOD 16
#define SNX_ASTC_HINT_ENOUGH 16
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
    // The upstream BC1 decoder returns transparent black for index 3
    // in three-color mode; BC1 RGB requires opaque black instead.
    // Exact constant/two-color cases use legal RGB endpoints and 2-bit
    // weights, including mixed black, without fitting or alpha changes.
    uint c0=bc1_pixel(b0,b1,true,0u)|0xff000000u;
    uint c1=c0;
    bool have_second=false, many=false;
    uint weights=0u;
    for(uint i=0u;i<16u;i++){
        uint c=bc1_pixel(b0,b1,true,i)|0xff000000u;
        PX_SET(i,c);
        if(c!=c0){
            if(!have_second){c1=c;have_second=true;}
            if(c!=c1)many=true;
            weights|=3u<<(2u*i);
        }
    }
    uint e0=b0&65535u,e1=b0>>16u;
    if(!have_second){
        result=DxVoid(c0);
    }else if(!many){
        result=DxOne(c0,c1,8u,2u,AS_B8,weights,0u);
    }else if(e0>e1&&DirectBc1(b0,b1,false)){
        result=dx_block;
    }else{
        // Only hint a single color line if there are no off-line black
        // texels; a fitter must handle the other cases.
        bool black_index=(b1&(b1>>1u)&0x55555555u)!=0u;
        if(!black_index){
            as_h0a=bc1_pixel(b0,0u,true,0u)|0xff000000u;
            as_h1a=bc1_pixel(b0,1u,true,0u)|0xff000000u;
            as_hint=2u;as_hplane=3u;as_hib=3u;
        }
        result=AstcEncode();
    }
#else
    uint b2=scratch.data[s+2u],b3=scratch.data[s+3u];
    // Candidate 3 measures a full constrained fit, without accepting
    // a direct BC7 transcode solely because the packer can express it.
    if(MC7_SCARLET_VENDOR!=3&&(Direct7(b0,b1,b2,b3)||Direct45(b0,b1,b2,b3))){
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
generated=preamble+body+main
assert chr(92)+"n" not in next(line for line in generated.splitlines() if line.startswith("#if MC7_SCARLET_VENDOR == 3"))
out.write_text(generated)
