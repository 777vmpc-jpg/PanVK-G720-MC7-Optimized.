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
    int ep[32],w[32];
    for(int i=0;i<32;i++){ep[i]=0;w[i]=0;}
    for(int c=0;c<3;c++){
        int step=c==2?512:256;
        int mx=c==2?127:255;
        int a=clamp((lo[c]+step/2)/step,0,mx);
        int b=clamp((hi[c]+step/2)/step,0,mx);
        ep[2*c]=a|(c==2?128:0);
        ep[2*c+1]=b|(c==2?128:0);
        lo[c]=a*step;hi[c]=b*step;
    }
    for(int i=0;i<16;i++){
        int best=2147483647;
        for(int k=0;k<8;k++){
            int wt=uw(W8,k);
            ivec3 d=((lo*(64-wt)+hi*wt+32)/64-t[i])/16;
            int e=d.x*d.x+d.y*d.y+d.z*d.z;
            if(e<best){best=e;w[i]=k;}
        }
    }
    return encode(11,C256,W8,ep,6,w,16,false);
}
