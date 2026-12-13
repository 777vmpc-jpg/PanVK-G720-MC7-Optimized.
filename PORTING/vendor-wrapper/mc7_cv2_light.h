/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* Peanuts 0.2.1 EU only. Two translated variants of 7e064573d2f24090.
 * This is a visual experiment, not a change to exposure or subgroup width.
 * After the final RGB lighting FMAs, apply a common gain to preserve hue:
 * m=max(1,r,g,b), gain=1-0.5*(1-1/m)^2. Unit slope at the knee.
 * No clamping, no alpha change and no additional texture access. */
static inline unsigned cv2_light_bound(uint64_t h,size_t bytes){
    if(h==UINT64_C(0x2301691ee9a5d042) && bytes==83104)return 10678;
    if(h==UINT64_C(0xd2751b4976d37540) && bytes==83232)return 10685;
    return 0;
}
static inline size_t cv2_light_emit(uint32_t *out,uint32_t b){
    const uint32_t body[]={
        (7u<<16)|12,4,b,4267,40,10459,10463, /* GLSL FMax */
        (7u<<16)|12,4,b+1,4267,40,b,10467,
        (7u<<16)|12,4,b+2,4267,40,b+1,4562,
        (5u<<16)|136,4,b+3,4562,b+2,
        (5u<<16)|131,4,b+4,4562,b+3,
        (5u<<16)|133,4,b+5,b+4,b+4,
        (8u<<16)|12,4,b+6,4267,50,5009,b+5,4562, /* Fma */
        (5u<<16)|133,4,b+7,10459,b+6,
        (5u<<16)|133,4,b+8,10463,b+6,
        (5u<<16)|133,4,b+9,10467,b+6
    };
    memcpy(out,body,sizeof body);
    return sizeof body/sizeof *body;
}
static inline uint32_t *cv2_light_apply(const uint32_t *w,size_t bytes,uint64_t h,size_t *size){
    unsigned b=cv2_light_bound(h,bytes);
    if(!b||!w||!size||w[0]!=0x07230203||w[1]!=0x10300||w[3]!=b)return NULL;
    unsigned flags=0,stores=0;
    size_t n=bytes/4,pos=0,loc[3]={0};
    for(size_t i=5;i<n;){
        const uint32_t *p=w+i;
        unsigned len=*p>>16,op=*p&65535;
        if(!len||len>n-i)return NULL;
        if(op==43&&len==4&&p[1]==4){
            if(p[2]==4562&&p[3]==0x3f800000)flags|=1;
            if(p[2]==5009&&p[3]==0xbf000000)flags|=2;
        }
        if(op==12&&len==8&&p[1]==4&&p[3]==4267&&p[4]==50){
            if(p[2]==10459)flags|=4;
            if(p[2]==10463)flags|=8;
            if(p[2]==10467&&flags==15)pos=i+len;
        }
        if(op==62&&len==3&&p[1]>=10469&&p[1]<=10475){
            if(!pos||stores>=4||p[1]!=10469+2*stores||
               p[2]!=(stores==3?4562:10459+4*stores))return NULL;
            if(stores<3)loc[stores]=i+2;
            stores++;
        }
        i+=len;
    }
    if(stores!=4)return NULL;
    uint32_t body[64];
    size_t extra=cv2_light_emit(body,b);
    uint32_t *out=malloc(bytes+4*extra);
    if(!out)return NULL;
    memcpy(out,w,pos*4);
    out[3]=b+10;
    memcpy(out+pos,body,extra*4);
    memcpy(out+pos+extra,w+pos,(n-pos)*4);
    for(unsigned k=0;k<3;k++)out[loc[k]+extra]=b+7+k;
    *size=bytes+4*extra;
    return out;
}
