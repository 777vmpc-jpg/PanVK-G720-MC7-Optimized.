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
lighter="--light" in sys.argv[3:]
# 118.40.200: the partitions worth a fit. A line leaves at least the texels'
# distance from the best line there is, less the rounding of what the decoder
# interpolates (half a value a channel); the penalties only add. That distance
# ranks the 64 partitions in one pass: in 9 of 10 blocks the search over all of them
# ends at one of the first four, and in a block one line holds well (a mean
# squared error under 0.7) at none. So four are fitted, and all 64 only where a
# texel can still be far off (88, where the penalties begin). What cannot be under
# the best so far is never fitted.
# Only with --light, which no package is built with: the packages keep the
# shaders of the FC-Texturas reference to the byte (verify_fc148_shader_identity.py).
# test_cv12_light_quality.py holds the two against one another.
def swap(old,new):
    global generic
    if not lighter: return
    assert generic.count(old)==1,old
    generic=generic.replace(old,new)
swap("/* one partition, RGB ends (cem 8) or RGBA (12)", """#ifndef MC7_ASTC_FLOOR
#define MC7_ASTC_FLOOR 1
#endif
#define MC7_ASTC_PLAIN 40u /* no second line or plane for a block with this error or less */
#if MC7_ASTC_MODE == 0
#define MC7_ASTC_FAR 1024u /* BC1's third colour may be a black off the line */
#else
#define MC7_ASTC_FAR (88u * 88u)
#endif
#if MC7_ASTC_FLOOR
/* the block's sums: each channel's, and each product's of two channels */
ivec4 fl_s, fl_d;
ivec3 fl_c, fl_a; /* rg rb gb; ra ga ba */
void FloorSums() {
    fl_s = fl_d = ivec4(0);
    fl_c = fl_a = ivec3(0);
    for (uint k = 0u; k < 16u; k++) {
        const uint p = PX(k);
        const ivec4 v = ivec4(p & 255u, (p >> 8u) & 255u, (p >> 16u) & 255u, p >> 24u);
        fl_s += v;
        fl_d += v * v;
        fl_c += v.xxy * v.yzz;
        fl_a += v.xyz * v.w;
    }
}
/* the least error of n texels against any line: their scatter less its largest eigenvalue, that no more than
   t / d + sqrt((d - 1) / d (|C|^2 - t^2 / d)) for d channels, t the trace; everything n times itself, exact until it
   is a float, and the slack is far more than the floats' rounding. d2 the diagonal, o the sum of twice the squares
   of the others */
float fl_like; /* and what a fit is likely to leave: that, and a ninth along the line, which has four places */
float FloorOf(float n, float d, float t, float d2, float o) {
    const float most = t / d + sqrt(max((d - 1.0) / d * (d2 + o - t * t / d), 0.0));
    fl_like += (t - most * (8.0 / 9.0)) / n;
    const float far = sqrt(max(t - most - 2e-5 * t, 0.0) / n) - sqrt(0.25 * d * n);
    return far > 0.0 ? far * far * 0.999 - 0.01 : 0.0;
}
/* n texels' red, green and blue against a line */
float FloorRgb(int n, ivec3 s, ivec3 d, ivec3 c) {
    if (n < 2) return 0.0;
    const vec3 a = vec3(n * d - s * s), b = vec3(n * c - s.xxy * s.yzz);
    return FloorOf(float(n), 3.0, a.x + a.y + a.z, dot(a, a), 2.0 * dot(b, b));
}
/* the block's channels of mask against a line */
float FloorBlock(uint mask) {
    const vec4 on = vec4(uvec4(mask, mask >> 1u, mask >> 2u, mask >> 3u) & 1u);
    const vec4 a = vec4(16 * fl_d - fl_s * fl_s) * on;
    const vec3 b = vec3(16 * fl_c - fl_s.xxy * fl_s.yzz) * on.xxy * on.yzz;
    const vec3 e = vec3(16 * fl_a - fl_s.xyz * fl_s.w) * on.xyz * on.w;
    return FloorOf(16.0, on.x + on.y + on.z + on.w, a.x + a.y + a.z + a.w, dot(a, a), 2.0 * (dot(b, b) + dot(e, e)));
}
/* partition part's two subsets; subset 1's own is kept for when subset 0 is fitted */
float fl_second;
float FloorTwo(uint part) {
    ivec3 s = ivec3(0), d = ivec3(0), c = ivec3(0);
    int n = 0;
    fl_like = 0.0;
    for (uint m = AS_P2(part); m != 0u; m &= m - 1u) {
        const uint p = PX(uint(findLSB(m)));
        const ivec3 v = ivec3(p & 255u, (p >> 8u) & 255u, (p >> 16u) & 255u);
        s += v;
        d += v * v;
        c += v.xxy * v.yzz;
        n++;
    }
    fl_second = FloorRgb(n, s, d, c);
    return fl_second + FloorRgb(16 - n, fl_s.xyz - s, fl_d.xyz - d, fl_c - c);
}
#define FLOOR_PAST(f) ((f) >= float(as_err))
#else
#define FLOOR_PAST(f) false
#define FloorSums()
#define FloorBlock(m) 0.0
#endif

/* one partition, RGB ends (cem 8) or RGBA (12)""")
swap("""    AsShape(1u, 0u, ib, range, cem == 12u ? 1u : 0u, 15u);
    FitSubset(0u);
""","""    if (FLOOR_PAST(FloorBlock(cem == 12u ? 15u : 7u))) return;
    AsShape(1u, 0u, ib, range, cem == 12u ? 1u : 0u, 15u);
    FitSubset(0u);
""")
swap("""    if(!black)return;
""","""    if(!black||FLOOR_PAST(FloorBlock(7u)))return;
""")
swap("""    AsShape(1u, 0u, 2u, range, rgb ? 0u : 1u, 15u ^ (1u << plane));
""","""    if (FLOOR_PAST(FloorBlock((rgb ? 7u : 15u) ^ (1u << plane)))) return;
    AsShape(1u, 0u, 2u, range, rgb ? 0u : 1u, 15u ^ (1u << plane));
""")
swap("""        if (err >= as_err) return;
        lo |= fit_lo;
""","""        if (err >= as_err) return;
#if MC7_ASTC_FLOOR
        if (s == 0u && !hinted && FLOOR_PAST(float(err) + fl_second)) return;
#endif
        lo |= fit_lo;
""")
swap("""    as_err = 0xFFFFFFFFu;
    as_more = false;
""","""    as_err = 0xFFFFFFFFu;
    as_more = false;
    FloorSums();
""")
swap("""    // AsTryDual retains only a lower error candidate.
    if (as_err > uint(SNX_ASTC_GOOD)) {
""","""    // AsTryDual retains only a lower error candidate.
#if MC7_ASTC_FLOOR
    if (as_err > MC7_ASTC_PLAIN) {
#else
    if (as_err > uint(SNX_ASTC_GOOD)) {
#endif
""")
two="""            AsTryTwo(part, false);
            for (uint candidate = 0u; candidate < 64u; candidate++) {
                if (candidate != part) AsTryTwo(candidate, false);
            }"""
swap("            if (!hinted) {\n                BlockSums();","            if (!hinted && MC7_ASTC_FLOOR == 0) {\n                BlockSums();")
swap(two,"""#if MC7_ASTC_FLOOR
            if (as_err > MC7_ASTC_PLAIN) {
                vec4 low = vec4(3e9); /* the four likely to leave least, in order */
                uvec4 at = uvec4(64u);
                for (uint i = 0u; i < 64u; i++) {
                    if (FLOOR_PAST(FloorTwo(i))) continue;
                    const float f = fl_like;
                    if (f < low.x) low = vec4(f, low.xyz), at = uvec4(i, at.xyz);
                    else if (f < low.y) low.yzw = vec3(f, low.yz), at.yzw = uvec3(i, at.yz);
                    else if (f < low.z) low.zw = vec2(f, low.z), at.zw = uvec2(i, at.z);
                    else if (f < low.w) low.w = f, at.w = i;
                }
                /* then, for a block still far off, all of them: 4 to 67. Those that cannot win are passed in the
                   inner loop, so that blocks side by side on the GPU meet at the next fit */
                for (uint i = 0u; i < 68u; i++) {
                    uint candidate = 0u;
                    bool found = false;
                    for (; i < (as_err > MC7_ASTC_FAR ? 68u : 4u); i++) {
                        candidate = i == 0u ? at.x : i == 1u ? at.y : i == 2u ? at.z : i == 3u ? at.w : i - 4u;
                        if (i < 4u ? candidate == 64u : any(equal(at, uvec4(candidate)))) continue;
                        found = !FLOOR_PAST(FloorTwo(candidate));
                        if (found) break;
                    }
                    if (!found) break;
                    AsTryTwo(candidate, false);
                }
            }
#else
"""+two+"""
#endif""")
swap("""        for (uint plane = 0u; plane < (all_opaque ? 3u : 4u); plane++) {
""","""        /* alpha's own plane was tried above, to the same end */
        for (uint plane = 0u; plane < (all_opaque || MC7_ASTC_FLOOR != 0 ? 3u : 4u); plane++) {
""")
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
