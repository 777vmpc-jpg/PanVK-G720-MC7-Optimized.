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
#ifdef MC7_CV12_SCALAR_CHANNEL
// Diagnostic GPU scalar HDR: ASTC CEM2/3 luminance and 32 weights.
// Endpoint interpretation: Khronos DataFormat ASTC HDR endpoint decoding.
// A channel is replicated in RGB; the logical shader reads R only.
// No runtime image or descriptor remapping is enabled.
#ifdef MC7_CV16_INTEGER_HDR
/* All decisions use integer math, including endpoint quantization and
 * the error metric. No device-dependent log2, rounding, or FMA. Q12
 * fits all finite nonnegative fp16 values in 28 bits. */
int cv16_q12(int h){
    int e=h>>10,m=h&1023;
    if(e==0)return (m+2048)>>12;
    int sig=1024+m,shift=e-13;
    return shift>=0?sig<<shift:(sig+(1<<(-shift-1)))>>(-shift);
}
int cv16_log(int v){
    int q=4096+v,e=findMSB(q);
    int f=(q>>(e-8))-256;
    return (e-12)*256+f+f*(256-f)/768;
}
int cv16_lns(int h){
    int m=(h&1023)*8+4;
    return h==0?0:(h>>10)*2048+(m<1536?(m+1)/3:m<5632?(m+514)/4:(m+2050)/5);
}
int cv16_round_div(int n,int d){
    return n>=0?(n+d/2)/d:-((-n+d/2)/d);
}
int cv16_normal(int q,int shift,int scale){
    return (min(q>>shift,16*scale)*256+scale/2)/scale;
}
uvec4 cv12_scalar_hdr(uvec4 v,int channel,bool signed_mode,bool negative){
    int hs[16],values[16],logs[16];bool opposite[16];
    int low=65535,high=0,scale=4096;
    bool same=true,zero=false;
    for(int p=0;p<16;p++){
        uint raw=cv12_bc6_half(v,p,signed_mode)[channel];
        int mag=int(min(raw&32767u,0x7bffu));
        bool keep=!signed_mode||((raw&32768u)!=0u)==negative;
        hs[p]=keep?mag:0;
        values[p]=cv16_q12(hs[p]);logs[p]=cv16_log(values[p]);
        opposite[p]=!keep&&mag>=0x1419;zero=zero||opposite[p];
        scale=max(scale,values[p]);
        int l=cv16_lns(hs[p]);low=min(low,l);high=max(high,l);
        if(p>0)same=same&&hs[p]==hs[0];
    }
    uint first=uint(hs[0]);
    if(same)return uvec4(0xfffffffcu,0xffffffffu,first|(first<<16u),first|0x3c000000u);
    int shift=max(0,findMSB(scale)-13);scale>>=shift;
    for(int p=0;p<16;p++)values[p]=cv16_normal(values[p],shift,scale);
    uint best=0xffffffffu;uvec4 result=uvec4(0u);
    for(int variant=0;variant<4;variant++){
        int step=variant<2?256:variant==2?32:64;
        int offset=variant==1?128:0;
        int maxbase=variant<2?255:variant==2?2047:1023;
        int maxdelta=variant==2?15:31;
        int base=cv16_round_div(low-offset,step);
        for(int a=-1;a<=1;a++)for(int b=-1;b<=1;b++){
            int qa=clamp(base+a,0,maxbase),lo=qa*step+offset;
            int qb,hi,v0,v1,cem;
            if(variant<2){
                qb=clamp(cv16_round_div(high+offset,256)+b,0,255);
                if((variant==1&&qb<=qa)||(variant==0&&qb<qa))continue;
                hi=qb*256-offset;v0=variant==0?qa:qb;v1=variant==0?qb:qa;cem=2;
            }else{
                qb=clamp(cv16_round_div(high-lo,step)+b,0,maxdelta);
                hi=min(lo+qb*step,65520);
                if(variant==2){v0=qa&127;v1=((qa>>7)<<4)|qb;}
                else{v0=128|(qa&127);v1=((qa>>7)<<5)|qb;}
                cem=3;
            }
            if(hi<lo||(zero&&lo!=0))continue;
            int val[32],lg[32],hval[32];
            for(int k=0;k<32;k++){
                int wt=uw(W32,k),h=astc_lns_to_h((lo*(64-wt)+hi*wt+32)>>6);
                hval[k]=h;int q=cv16_q12(h);
                val[k]=cv16_normal(q,shift,scale);lg[k]=cv16_log(q);
            }
            uint total=0u;int wi[32],ep[32];
            for(int i=0;i<32;i++){wi[i]=0;ep[i]=0;}
            for(int p=0;p<16;p++){
                uint least=0xffffffffu;
                for(int k=0;k<32;k++){
                    int dl=lg[k]-logs[p],dv=val[k]-values[p];
                    uint e=uint(dl*dl)+4u*uint(dv*dv);
                    if((opposite[p]&&hval[k]!=0)||(hs[p]>=0x1419&&hval[k]==0))e+=100000000u;
                    if(e<least){least=e;wi[p]=k;}
                }
                if(least>=best-total){total=best;break;}
                total+=least;
            }
            if(total<best){ep[0]=v0;ep[1]=v1;best=total;result=encode(cem,C256,W32,ep,2,wi,16,false);}
        }
    }
    return result;
}
#else
uvec4 cv12_scalar_hdr(uvec4 v,int channel,bool signed_mode,bool negative){
    int halfs[16];float target[16],logs[16],opposite[16];
    float low=65535.0,high=0.0,scale=1.0;
    bool same=true, require_zero=false;
    for(int p=0;p<16;p++){
        uint raw=cv12_bc6_half(v,p,signed_mode)[channel];
        uint mag=min(raw&32767u,0x7bffu);
        bool neg=(raw&32768u)!=0u;
        bool keep=!signed_mode||neg==negative;
        halfs[p]=int(keep?mag:0u);
        target[p]=astc_half_value(halfs[p]);
        opposite[p]=keep?0.0:astc_half_value(int(mag));
        require_zero=require_zero||opposite[p]>0.001;
        logs[p]=log2(1.0+target[p]);
        scale=max(scale,target[p]);
        float l=halfs[p]==0?0.0:astc_h_to_lns(halfs[p]);
        low=min(low,l);high=max(high,l);
        if(p>0)same=same&&halfs[p]==halfs[0];
    }
    uint first=uint(halfs[0]);
    if(same)return uvec4(0xfffffffcu,0xffffffffu,first|(first<<16u),first|0x3c000000u);
    float best=1e30;
    uvec4 result=uvec4(0u);
    // CEM2 direct and half-step, CEM3 narrow and medium-range.
    for(int variant=0;variant<4;variant++){
        int step=variant<2?256:variant==2?32:64;
        int offset=variant==1?128:0;
        int maxbase=variant<2?255:variant==2?2047:1023;
        int maxdelta=variant==2?15:31;
        int base=int(round((low-float(offset))/float(step)));
        for(int a=-1;a<=1;a++)for(int b=-1;b<=1;b++){
            int qa=clamp(base+a,0,maxbase);
            int lo=qa*step+offset;
            int qb,hi,v0,v1,cem;
            if(variant<2){
                qb=clamp(int(round((high+float(offset))/256.0))+b,0,255);
                if(variant==1&&qb<=qa)continue;
                if(variant==0&&qb<qa)continue;
                hi=qb*256-offset;
                v0=variant==0?qa:qb;v1=variant==0?qb:qa;cem=2;
            }else{
                qb=clamp(int(round((high-float(lo))/float(step)))+b,0,maxdelta);
                hi=min(lo+qb*step,65520);
                if(variant==2){v0=qa&127;v1=((qa>>7)<<4)|qb;}
                else{v0=128|(qa&127);v1=((qa>>7)<<5)|qb;}
                cem=3;
            }
            // A signed magnitude plane needs exact zero wherever the
            // opposite sign exists. Keep a legal zero endpoint rather
            // than attempting to correct leakage after interpolation.
            if(hi<lo||(require_zero&&lo!=0))continue;
            float value[32],lg[32];
            for(int k=0;k<32;k++){
                int wt=uw(W32,k);
                value[k]=astc_half_value(astc_lns_to_h((lo*(64-wt)+hi*wt+32)>>6));
                lg[k]=log2(1.0+value[k]);
            }
            float total=0.0;
            int wi[32],ep[32];
            for(int i=0;i<32;i++){wi[i]=0;ep[i]=0;}
            for(int p=0;p<16;p++){
                float least=1e30;
                for(int k=0;k<32;k++){
                    float dl=lg[k]-logs[p],dv=(value[k]-target[p])/scale;
                    float e=dl*dl+4.0*dv*dv;
                    // Exact zero for the opposite sign and nonzero
                    // output for a meaningful same-sign magnitude. The
                    // zero-anchored direct layout always offers both
                    // when its high endpoint is nonzero. Score failure
                    // separately from ordinary reconstruction error.
                    if(opposite[p]>0.001&&value[k]!=0.0)e+=1000000.0;
                    if(target[p]>0.001&&value[k]==0.0)e+=1000000.0;
                    if(e<least){least=e;wi[p]=k;}
                }
                total+=least;
                if(total>=best)break;
            }
            if(total<best){
                ep[0]=v0;ep[1]=v1;
                best=total;result=encode(cem,C256,W32,ep,2,wi,16,false);
            }
        }
    }
    return result;
}
#endif /* integer/float scalar fitter */
#endif
uvec4 convert(uvec4 v){
#ifdef MC7_CV12_SCALAR_CHANNEL
#ifdef MC7_CV12_MULTIPLANE
#if (MC7_ASTC_MODE == 9 && MC7_CV12_MULTIPLANE != 3) || (MC7_ASTC_MODE == 10 && MC7_CV12_MULTIPLANE != 6) || MC7_ASTC_MODE == 11
#error invalid HDR multiplane configuration
#endif
    uint plane=gl_GlobalInvocationID.z%uint(MC7_CV12_MULTIPLANE);
    return cv12_scalar_hdr(v,int(plane%3u),MC7_ASTC_MODE!=9,plane>=3u);
#else
    return cv12_scalar_hdr(v,MC7_CV12_SCALAR_CHANNEL,MC7_ASTC_MODE!=9,MC7_ASTC_MODE==11);
#endif
#endif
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
