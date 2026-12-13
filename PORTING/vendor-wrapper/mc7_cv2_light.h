/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* The two stock EU fragment variants fetch 5C at (0,0) and 5A at the
 * pixel, then evaluate the filmic curve with the 11.2 white reference.
 * Compress only the final RGB peak before writing the target. Keep the
 * original exposure, adaptation, lighting buffers and alpha intact. */
struct cv3_curve {
    uint64_t hash;
    unsigned bytes,bound,glsl,one,ptr,rgb[3];
};
static inline const struct cv3_curve *cv3_find(uint64_t h,size_t bytes){
    static const struct cv3_curve variants[]={
        {UINT64_C(0x834d0c7085c64652),10084,1032,394,426,885,{878,873,883}},
        {UINT64_C(0x3d62d98be0d14011),6748,658,262,299,511,{503,506,509}}
    };
    for(unsigned i=0;i<2;i++)
        if(variants[i].hash==h && variants[i].bytes==bytes)return variants+i;
    return NULL;
}

/* t=0.5/max(0.5,R,G,B), gain=t*(2-t).
 * Peak is unchanged through 0.5, then 1-0.25/peak, continuous slope
 * at the join. Common gain preserves the RGB ratios. */
static inline size_t cv3_emit(uint32_t *out,const struct cv3_curve *v){
    const unsigned b=v->bound,g=v->glsl;
    const uint32_t *c=v->rgb;
    const uint32_t body[]={
        (7u<<16)|12,4,b+1,g,40,c[0],c[1],
        (7u<<16)|12,4,b+2,g,40,b+1,c[2],
        (7u<<16)|12,4,b+3,g,40,b+2,b,
        (5u<<16)|136,4,b+4,b,b+3,
        (5u<<16)|129,4,b+5,v->one,v->one,
        (5u<<16)|131,4,b+6,b+5,b+4,
        (5u<<16)|133,4,b+7,b+4,b+6,
        (5u<<16)|133,4,b+8,c[0],b+7,
        (5u<<16)|133,4,b+9,c[1],b+7,
        (5u<<16)|133,4,b+10,c[2],b+7
    };
    memcpy(out,body,sizeof body);
    return sizeof body/sizeof *body;
}
static inline uint32_t *cv2_light_apply(const uint32_t *w,size_t bytes,uint64_t h,size_t *size){
    const struct cv3_curve *v=cv3_find(h,bytes);
    if(!v||!w||!size||w[0]!=0x07230203||w[1]!=0x10300||w[3]!=v->bound)return NULL;
    unsigned stores=0,one=0,fetch=0;
    size_t n=bytes/4,decl=0,pos=0,loc[3]={0};
    for(size_t i=5;i<n;){
        const uint32_t *p=w+i;
        unsigned len=*p>>16,op=*p&65535;
        if(!len||len>n-i)return NULL;
        if(op==43&&len==4&&p[1]==4&&p[2]==v->one&&p[3]==0x3f800000)one++;
        if(op==54&&!decl)decl=i;
        if(op==95)fetch++;
        if(op==65&&len==5&&p[2]==v->ptr&&p[3]==34){
            if(!decl||pos||one!=1||fetch!=2)return NULL;
            pos=i;
        }
        if(op==62&&len==3&&p[1]>=v->ptr&&p[1]<=v->ptr+7){
            if(!pos||stores>=4||p[1]!=v->ptr+(stores==3?7:2*stores)||
               p[2]!=(stores==3?v->one:v->rgb[stores]))return NULL;
            if(stores<3)loc[stores]=i+2;
            stores++;
        }
        i+=len;
    }
    if(stores!=4)return NULL;
    uint32_t body[64];
    size_t extra=4+cv3_emit(body,v);
    uint32_t *out=malloc(bytes+4*extra);
    if(!out)return NULL;
    memcpy(out,w,decl*4);
    out[3]=v->bound+11;
    const uint32_t half[]={(4u<<16)|43,4,v->bound,0x3f000000};
    memcpy(out+decl,half,sizeof half);
    memcpy(out+decl+4,w+decl,(pos-decl)*4);
    memcpy(out+pos+4,body,(extra-4)*4);
    memcpy(out+pos+extra,w+pos,(n-pos)*4);
    for(unsigned k=0;k<3;k++)out[loc[k]+extra]=v->bound+8+k;
    *size=bytes+4*extra;
    return out;
}
