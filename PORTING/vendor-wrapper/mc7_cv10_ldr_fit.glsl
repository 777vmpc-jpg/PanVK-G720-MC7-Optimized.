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
/* CV2P11: compare the original fit against a two-partition block.
 * Use actual 4x4 ASTC partition masks generated from the specification.
 * RGB: 16 weights at 8 levels, 12 four-bit color values.
 * RGBA: 16 weights at 4 levels, 16 four-bit color values.
 * All candidate evaluation is integer and uses decoded endpoint values.
 * No global exposure, transparency, or color-space approximation. */
int cv11_err(ivec4 a,ivec4 b,int channels){
    int e=0;for(int c=0;c<channels;c++){int d=a[c]-b[c];e+=d*d;}return e;
}
ivec4 cv11_color(ivec4 a,ivec4 b,int wt){
    ivec4 t;for(int c=0;c<4;c++)t[c]=lerp8(a[c],b[c],wt);return t;
}
int cv11_single_error(uvec4 b,ivec4 tex[16],bool opaque){
    if((b.x&511u)==508u){
        ivec4 a=ivec4(int(b.z&65535u),int(b.z>>16u),int(b.w&65535u),int(b.w>>16u));
        a=(a+128)/257;int e=0;for(int i=0;i<16;i++)e+=cv11_err(a,tex[i],4);return e;
    }
    int ch=opaque?3:4;
    ivec4 lo=ivec4(255),hi=ivec4(255);
    for(int c=0;c<ch;c++){
        uint j=uint(17+16*c),k=j>>5u,u=j&31u;
        uint bits=b[k]>>u;if(u>16u)bits|=b[k+1u]<<(32u-u);
        lo[c]=int(bits&255u);hi[c]=int((bits>>8u)&255u);
    }
    uint rev=bitfieldReverse(b.w),rev2=bitfieldReverse(b.z);
    int n=opaque?3:2,e=0;
    for(int i=0;i<16;i++){
        uint pos=uint(i*n),q=pos>=32u?rev2>>(pos-32u):rev>>pos;
        if(pos<32u&&pos+uint(n)>32u)q|=rev2<<(32u-pos);
        q&=(1u<<uint(n))-1u;
        e+=cv11_err(cv11_color(lo,hi,uw(opaque?W8:W4,int(q))),tex[i],4);
    }return e;
}
uvec4 cv11_two(ivec4 tex[16],bool opaque,bool black_required,uvec4 fallback){
    int channels=opaque?3:4,nw=opaque?8:4,q=opaque?W8:W4;
    int best=cv11_single_error(fallback,tex,opaque);if(best==0)return fallback;
    ivec4 lo=tex[0],hi=tex[0];int spread=-1;
    for(int i=0;i<16;i++)for(int j=i+1;j<16;j++){
        int e=cv11_err(tex[i],tex[j],channels);
        if(e>spread){spread=e;lo=tex[i];hi=tex[j];}
    }
    uint cluster=0u;
    for(int i=0;i<16;i++){
        bool c=cv11_err(tex[i],hi,channels)<cv11_err(tex[i],lo,channels);
        if(black_required)c=all(equal(tex[i].xyz,ivec3(0)));
        if(c)cluster|=1u<<uint(i);
    }
    if(cluster==0u||cluster==65535u)return fallback;
    /* Four closest masks (including either label ordering). */
    int bd[4]=int[4](17,17,17,17);int bs[4]=int[4](-1,-1,-1,-1);
    for(int i=0;i<CV11_NPART;i++){
        uint mask=cv11_masks[i];int d=bitCount(mask^cluster);d=min(d,16-d);
        for(int k=0;k<4;k++)if(d<bd[k]){
            for(int j=3;j>k;j--){bd[j]=bd[j-1];bs[j]=bs[j-1];}
            bd[k]=d;bs[k]=i;break;
        }
    }
    for(int k=0;k<4;k++){
        if(bs[k]<0)continue;
        int index=bs[k];uint mask=cv11_masks[index];
        ivec4 mn[2],mx[2];int ep[32],w[32];
        for(int j=0;j<32;j++){ep[j]=0;w[j]=0;}
        for(int p=0;p<2;p++){
            int first=-1;for(int i=0;i<16;i++)if(int((mask>>uint(i))&1u)==p){first=i;break;}
            mn[p]=tex[first];mx[p]=tex[first];int maxd=0;
            for(int i=first;i<16;i++)if(int((mask>>uint(i))&1u)==p)
            for(int j=i+1;j<16;j++)if(int((mask>>uint(j))&1u)==p){
                int e=cv11_err(tex[i],tex[j],channels);
                if(e>maxd){maxd=e;mn[p]=tex[i];mx[p]=tex[j];}
            }
            mn[p]=((mn[p]+8)/17)*17;mx[p]=((mx[p]+8)/17)*17;
            if(sum3(mx[p].xyz)<sum3(mn[p].xyz)){ivec4 x=mn[p];mn[p]=mx[p];mx[p]=x;}
            for(int c=0;c<channels;c++){
                ep[p*channels*2+2*c]=mn[p][c]/17;
                ep[p*channels*2+2*c+1]=mx[p][c]/17;
            }
        }
        int err=0;bool valid=true;
        for(int i=0;i<16;i++){
            int p=int((mask>>uint(i))&1u),be=2147483647;
            for(int j=0;j<nw;j++){
                ivec4 v=cv11_color(mn[p],mx[p],uw(q,j));
                int e=cv11_err(tex[i],v,channels);
                if(e<be){be=e;w[i]=j;}
            }
            if(black_required&&all(equal(tex[i].xyz,ivec3(0)))&&be!=0)valid=false;
            err+=be;
        }
        if(valid&&err<best){
            best=err;uvec4 b=uvec4(0);put(b,0,11,mode4(q,false));
            put(b,11,2,1u);put(b,13,10,cv11_seeds[index]);put(b,23,6,uint((opaque?8:12)<<2));
            ise(b,29,ep,channels*4,8);weights(b,w,16,q);fallback=b;
        }
    }
    return fallback;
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
    return cv11_two(tex,true,black,cv10_fit(tex,true,black));
}
#elif MC7_ASTC_MODE == 8
uvec4 convert(uvec4 v){
    bc7_decode(v.x,v.y,v.z,v.w);
    ivec4 tex[16];bool opaque=true;
    for(int i=0;i<16;i++){
        int c=g_px[i];tex[i]=ivec4(c&255,(c>>8)&255,(c>>16)&255,g_v[i]);
        opaque=opaque&&g_v[i]==255;
    }
    return cv11_two(tex,opaque,false,cv10_fit(tex,opaque,false));
}
#endif
