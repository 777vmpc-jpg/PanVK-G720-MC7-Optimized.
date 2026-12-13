/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* Exact W14 reduction module, f71bce7ec8fe07b7, after translation.
 * Its two histogram scans walk a 256-element Workgroup array until
 * cumulative counts reach percentile thresholds. If the counts are
 * insufficient, they can read past bin 255. The second scan also
 * divides by its selected population, which can be zero.
 * Return only from the surviving reduction invocation, after the
 * workgroup barrier, without overwriting the existing exposure image.
 * This is a bounds/invalid-input safeguard, not an exposure clamp. */
#define W17_OP(n,o) (((uint32_t)(n)<<16)|(uint32_t)(o))
static inline int mc7_w17_kind(uint64_t h,size_t bytes){
    return h==UINT64_C(0x926ec04cccbe0954)&&bytes==6236;
}
static inline size_t mc7_w17_guard(uint32_t *out,size_t j,uint32_t *id,
                                   unsigned op,uint32_t a,uint32_t b){
    uint32_t cmp=(*id)++,bad=(*id)++,merge=(*id)++;
    const uint32_t v[]={W17_OP(5,0),97,cmp,a,b,
        W17_OP(3,247),merge,0,
        W17_OP(4,250),cmp,merge,bad,
        W17_OP(2,248),bad,W17_OP(1,253),W17_OP(2,248),merge};
    memcpy(out+j,v,sizeof v);out[j]=W17_OP(5,op);return j+sizeof v/4;
}
/* Helper is also used with a synthetic structurally valid CI fixture. */
static inline size_t mc7_w17_reduce(const uint32_t *w,size_t n,uint32_t *out){
    if(n<5||w[0]!=0x07230203u||w[1]!=0x00010300u||w[3]<592||w[3]>UINT32_MAX-9)return 0;
    uint32_t id=w[3],label=0;
    unsigned consts=0,bar=0,scan1=0,scan2=0,den=0,stores=0;
    size_t j=5;
    memcpy(out,w,20);
    for(size_t i=5;i<n;){
        const uint32_t *p=w+i;unsigned len=p[0]>>16,op=p[0]&65535;
        if(!len||len>n-i)return 0;
        if(p[0]==W17_OP(4,43)&&p[1]==6&&p[2]==252&&!p[3])consts|=1;
        if(p[0]==W17_OP(4,43)&&p[1]==6&&p[2]==269&&p[3]==256)consts|=2;
        if(p[0]==W17_OP(2,248))label=p[1];
        if(op==224)bar++;
        if(op==99)stores++;
        memcpy(out+j,p,len*4);j+=len;
        if(p[0]==W17_OP(4,61)&&p[1]==6&&p[2]==452&&p[3]==148){
            if(label!=451||bar!=1||consts!=3||scan1++)return 0;
            /* Unsigned comparison rejects negative indices as well. */
            j=mc7_w17_guard(out,j,&id,176,452,269);
        }else if(p[0]==W17_OP(4,61)&&p[1]==6&&p[2]==505&&p[3]==186){
            if(label!=504||bar!=1||scan1!=1||scan2++)return 0;
            j=mc7_w17_guard(out,j,&id,176,505,269);
        }else if(p[0]==W17_OP(5,128)&&p[1]==6&&p[2]==559&&p[3]==534&&p[4]==556){
            if(label!=554||bar!=1||scan2!=1||den++)return 0;
            j=mc7_w17_guard(out,j,&id,173,559,252);
        }
        i+=len;
    }
    if(consts!=3||bar!=1||scan1!=1||scan2!=1||den!=1||stores!=1)return 0;
    out[3]=id;return j;
}
static inline uint32_t *mc7_w17_apply(const uint32_t *w,size_t bytes,uint64_t h,size_t *out_bytes){
    if(!mc7_w17_kind(h,bytes)||!w)return NULL;
    uint32_t *out=malloc(bytes+51*sizeof(uint32_t));
    if(!out)return NULL;
    size_t n=mc7_w17_reduce(w,bytes/4,out);
    if(!n){free(out);return NULL;}
    *out_bytes=n*4;return out;
}
#undef W17_OP
