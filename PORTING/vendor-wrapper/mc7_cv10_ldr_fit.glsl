/* SPDX-License-Identifier: MIT
 * MC7 experimental ASTC-only generic LDR block fitting.
 * For BC1 RGB, preserve opaque black semantics (never punch alpha).
 * For BC7, exact decode is supplied by the existing independently tested
 * decoder; encoding is intentionally a candidate until quality is measured.
 * 4x4, one partition, full-resolution weights, no expanded GPU images.
 */
uvec4 cv10_fit(ivec4 tex[16],bool opaque,bool black_required){
    int ep[32],w[32]; for(int k=0;k<32;k++){ep[k]=0;w[k]=0;}
    ivec4 lo=tex[0],hi=tex[0];int spread=-1;
    for(int i=0;i<16;i++)for(int j=i+1;j<16;j++){
        ivec4 d=tex[i]-tex[j];
        int e=d.x*d.x+d.y*d.y+d.z*d.z+d.w*d.w;
        if(e>spread){spread=e;lo=tex[i];hi=tex[j];}
    }
    if(spread<=0)return solid(lo.x,lo.y,lo.z,lo.w);
    if(black_required)lo=ivec4(0,0,0,255);
    if(black_required){int best=-1;for(int i=0;i<16;i++){
        int e=tex[i].x*tex[i].x+tex[i].y*tex[i].y+tex[i].z*tex[i].z;
        if(e>best){best=e;hi=tex[i];}
    }}
    if(sum3(hi.xyz)<sum3(lo.xyz)){ivec4 t=lo;lo=hi;hi=t;}
    int channels=opaque?3:4,q=opaque?W8:W4,nw=opaque?8:4;
    for(int c=0;c<channels;c++){ep[2*c]=lo[c];ep[2*c+1]=hi[c];}
    for(int i=0;i<16;i++){
        int best=2147483647;
        for(int k=0;k<nw;k++){
            int wt=uw(q,k),err=0;
            for(int c=0;c<channels;c++){
                int d=lerp8(lo[c],hi[c],wt)-tex[i][c];err+=d*d;
            }
            if(err<best){best=err;w[i]=k;}
        }
    }
    return encode(opaque?8:12,C256,q,ep,channels*2,w,16,false);
}
#if MC7_ASTC_MODE == 0
uvec4 convert(uvec4 v){
    uint c0=v.x&65535u,c1=v.x>>16u,idx=v.y;
    ivec3 a=rgb565(c0),b=rgb565(c1);
    bool four=c0>c1,black=false;
    if(four){
        int ep[32],w[32];for(int i=0;i<32;i++){ep[i]=0;w[i]=0;}
        bool swap=sum3(b)<sum3(a);ivec3 e0=swap?b:a,e1=swap?a:b;
        for(int c=0;c<3;c++){ep[c*2]=e0[c];ep[c*2+1]=e1[c];}
        for(int i=0;i<16;i++){int k=map4((idx>>uint(2*i))&3u);w[i]=swap?3-k:k;}
        return encode(8,C256,W4,ep,6,w,16,false);
    }
    ivec3 pal[4];pal[0]=a;pal[1]=b;
    pal[2]=four?(2*a+b)/3:(a+b)/2;
    pal[3]=four?(a+2*b)/3:ivec3(0);
    ivec4 tex[16];
    for(int i=0;i<16;i++){uint k=(idx>>uint(2*i))&3u;
        tex[i]=ivec4(pal[k],255);black=black||(!four&&k==3u);}
    return cv10_fit(tex,true,black);
}
#elif MC7_ASTC_MODE == 8
uvec4 convert(uvec4 v){
    bc7_decode(v.x,v.y,v.z,v.w);
    ivec4 tex[16];bool opaque=true;
    for(int i=0;i<16;i++){
        int c=g_px[i];tex[i]=ivec4(c&255,(c>>8)&255,(c>>16)&255,g_v[i]);
        opaque=opaque&&g_v[i]==255;
    }
    return cv10_fit(tex,opaque,false);
}
#endif
