// Diagnostic variant: raw fp16 values, never an ASTC runtime pipeline.
#ifdef MC7_CV12_DECODE_CHECK
uvec4 convert(uvec4 v){
    uvec3 h=cv12_bc6_half(v,int(gl_GlobalInvocationID.x&15u),MC7_ASTC_MODE==10);
    return uvec4(h,0u);
}
#else
/* SPDX-License-Identifier: MIT
 * BC6H UFLOAT -> ASTC HDR 4x4 experimental encoder.
 * The pinned Blobferry/Granite BC6H decoder is included by the build script.
 * CEM 11 direct RGB (major component 3), 8-level full-resolution weights.
 * Endpoints and fitting operate in ASTC LNS space, not clamped LDR.
 * Mode 9: UFLOAT. Modes 10/11: positive and negative magnitude planes
 * of SFLOAT. The two planes must be filtered identically and subtracted
 * in the consumer; this is not a runtime descriptor implementation.
 */
int cv12_lns(uint h){
    int e=int(h>>10u),m=int(h&1023u);
    int u=m<192?(8*m+1)/3:m<704?2*m+128:(8*m+2050)/5;
    return clamp(e*2048+u,0,63487);
}
uvec3 cv12_plane_half(uvec4 v,int i){
#if MC7_ASTC_MODE == 9
    return cv12_bc6_half(v,i,false);
#else
    uvec3 h=cv12_bc6_half(v,i,true);
    uvec3 mag=h&uvec3(32767u);
    bvec3 neg=notEqual(h&uvec3(32768u),uvec3(0u));
#if MC7_ASTC_MODE == 10
    return mix(mag,uvec3(0u),neg);
#else
    return mix(uvec3(0u),mag,neg);
#endif
#endif
}
// Adapt only the block encoder, not PanVK's tiled memory or device ABI.
// Keep the previous fitter selectable for controlled A/B comparison.
#ifndef MC7_CV12_PANVK_HDR
#define MC7_CV12_PANVK_HDR 1
#endif
#if MC7_CV12_PANVK_HDR
#define I(x) int(x)
#define U(x) uint(x)
#define F(x) float(x)
#define GLOBAL
#define CARR(type, name, n) const type name[n] = type[n](
#define CEND );
/* MC7_PANVK_HDR_ENCODER */
#undef I
#undef U
#undef F
#undef GLOBAL
#undef CARR
#undef CEND
uvec4 convert(uvec4 v){
    uvec3 first=uvec3(0u);
    bool same=true;
    for(int i=0;i<16;i++){
#if MC7_ASTC_MODE == 9
        uvec3 h=cv12_bc6_half(v,i,false);
#else
        // Decode once per texel, sharing the exact magnitude between planes.
        uvec3 full=cv12_bc6_half(v,i,true);
        uvec3 mag=full&uvec3(32767u);
        bvec3 neg=notEqual(full&uvec3(32768u),uvec3(0u));
#if MC7_ASTC_MODE == 10
        uvec3 h=mix(mag,uvec3(0u),neg);
        uvec3 other=mix(uvec3(0u),mag,neg);
#else
        uvec3 h=mix(uvec3(0u),mag,neg);
        uvec3 other=mix(mag,uvec3(0u),neg);
#endif
        for(int c=0;c<3;c++)g_other_h[3*i+c]=int(min(other[c],0x7bffu));
#endif
        if(i==0)first=h;
        same=same&&all(equal(h,first));
        for(int c=0;c<3;c++)g_h[3*i+c]=int(min(h[c],0x7bffu));
    }
    if(same)return uvec4(0xfffffffcu,0xffffffffu,first.x|(first.y<<16u),first.z|0x3c000000u);
    astc_encode_block();
    return uvec4(g_blk[0],g_blk[1],g_blk[2],g_blk[3]);
}
#else
uvec4 convert(uvec4 v){
    ivec3 t[16],lo,hi;int dmax=-1;
    for(int i=0;i<16;i++){
        uvec3 h=cv12_plane_half(v,i);
        t[i]=ivec3(cv12_lns(h.x),cv12_lns(h.y),cv12_lns(h.z));
    }
    lo=t[0];hi=t[0];
    // Scale before distance to avoid signed 32-bit overflow.
    for(int i=0;i<16;i++)for(int j=i+1;j<16;j++){
        ivec3 d=(t[i]-t[j])/16;
        int e=d.x*d.x+d.y*d.y+d.z*d.z;
        if(e>dmax){dmax=e;lo=t[i];hi=t[j];}
    }
    if(all(equal(lo,hi))){
        uvec3 h=cv12_plane_half(v,0);
        return uvec4(0xfffffffcu,0xffffffffu,h.x|(h.y<<16u),h.z|0x3c000000u);
    }
    // Quantized alternating endpoint/weight fit. Preserve the previous
    // farthest-pair candidate as iteration zero; accept only a lower
    // squared LNS error. All work remains bounded and block-local.
    int ep[32],w[32];
    uint best_error=0xffffffffu;
    uvec4 best_block=uvec4(0u);
    vec3 a=vec3(lo),b=vec3(hi);
    for(int iter=0;iter<4;iter++){
        for(int i=0;i<32;i++){ep[i]=0;w[i]=0;}
        for(int c=0;c<3;c++){
            int step=c==2?512:256;
            int mx=c==2?127:255;
            int qa=clamp(int(a[c]+float(step)*0.5)/step,0,mx);
            int qb=clamp(int(b[c]+float(step)*0.5)/step,0,mx);
            ep[2*c]=qa|(c==2?128:0);
            ep[2*c+1]=qb|(c==2?128:0);
            lo[c]=qa*step;hi[c]=qb*step;
        }
        uint total=0u;
        float aa=0.0,ab=0.0,bb=0.0;
        vec3 at=vec3(0.0),bt=vec3(0.0);
        for(int i=0;i<16;i++){
            int least=2147483647;
            for(int k=0;k<8;k++){
                int wt=uw(W8,k);
                ivec3 delta=((lo*(64-wt)+hi*wt+32)/64-t[i])/16;
                int error=delta.x*delta.x+delta.y*delta.y+delta.z*delta.z;
                if(error<least){least=error;w[i]=k;}
            }
            total+=uint(least);
            float f=float(uw(W8,w[i]))/64.0;
            float g=1.0-f;
            aa+=g*g;ab+=g*f;bb+=f*f;
            at+=g*vec3(t[i]);bt+=f*vec3(t[i]);
        }
        if(total<best_error){
            best_error=total;
            best_block=encode(11,C256,W8,ep,6,w,16,false);
        }
        float det=aa*bb-ab*ab;
        if(det<=0.00001)break;
        a=clamp((bb*at-ab*bt)/det,vec3(0.0),vec3(63487.0));
        b=clamp((aa*bt-ab*at)/det,vec3(0.0),vec3(63487.0));
    }
    return best_block;
}

#endif

#endif
