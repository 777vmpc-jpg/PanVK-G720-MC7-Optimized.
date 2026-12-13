// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

// Only for the four exact W15 D16 modules after the explicit LOD rewrite.
// Fetch depth and normals at the original pixel. Undo the VS squeeze only
// at the four matrix products used to reconstruct position. Use the sampled
// mip width and the host's scale instead of assuming a fixed resolution.
static inline uint32_t *cv5_shadow_x(const uint32_t *w,size_t bytes,size_t *result){
    size_t n=bytes/4,at=0;
    if(!w||bytes%4||n<5||n>14000||w[0]!=0x07230203||w[3]<2100||w[3]>65500)return NULL;
    unsigned seen=0,mask=0;
    for(size_t i=5;i<n;){
        const uint32_t *p=w+i;
        unsigned len=p[0]>>16,op=p[0]&65535;
        if(!len||len>n-i)return NULL;
        if(op==43&&len==4&&p[1]==4&&p[2]==2050&&p[3]==0x3f000000)seen|=1;
        if(op==136&&len==5&&p[2]==1948&&p[4]==1945)seen|=2;
        if(op==95&&len==7&&p[2]==1983&&p[3]==1982&&p[6]==1933)seen|=4;
        if(op==112&&len==4&&p[1]==4&&p[2]==1999&&p[3]==1964&&seen==7)at=i+len;
        if(op==133&&len==5&&p[1]==4&&p[3]==1999&&at){
            unsigned bit=p[2]==2007?1:p[2]==2011?2:p[2]==2016?4:p[2]==2020?8:0;
            if(!bit||(mask&bit))return NULL;
            mask|=bit;
        }
        i+=len;
    }
    if(mask!=15)return NULL;
    uint32_t b=w[3];
#define CV5_OP(n,op) (((n)<<16)|(op))
    // x' = x + ((x + .5) - width / (2 * scale)) * .25
    const uint32_t code[]={
        CV5_OP(5,103),1980,b,1982,1933,
        CV5_OP(5,81),6,b+1,b,0,
        CV5_OP(4,111),4,b+2,b+1,
        CV5_OP(5,136),4,b+3,b+2,1945,
        CV5_OP(5,133),4,b+4,b+3,2050,
        CV5_OP(5,129),4,b+5,1999,2050,
        CV5_OP(5,131),4,b+6,b+5,b+4,
        CV5_OP(5,133),4,b+7,b+6,2050,
        CV5_OP(5,133),4,b+8,b+7,2050,
        CV5_OP(5,129),4,b+9,1999,b+8
    };
#undef CV5_OP
    uint32_t *out=malloc(bytes+sizeof code);
    if(!out)return NULL;
    size_t tail=at+sizeof code/4;
    memcpy(out,w,at*4);out[3]=b+10;
    memcpy(out+at,code,sizeof code);
    memcpy(out+tail,w+at,bytes-at*4);
    for(size_t i=tail;i<n+sizeof code/4;i+=out[i]>>16)
        if(out[i]==((5u<<16)|133u)&&out[i+1]==4&&out[i+3]==1999)out[i+3]=b+9;
    *result=bytes+sizeof code;
    return out;
}
