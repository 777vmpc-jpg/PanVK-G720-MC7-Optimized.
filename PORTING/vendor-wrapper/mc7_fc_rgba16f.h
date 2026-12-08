/* SPDX-License-Identifier: GPL-3.0-or-later
 * Single-module FC27 diagnostic: specialize the observed formatless
 * storage texel buffer to Rgba16f. No arithmetic/coordinate changes.
 * Caller MUST restrict to the captured hash, title and reviewed host.
 */
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
static inline uint32_t *nc3_rgba16f(const uint32_t *w,size_t n,size_t *bytes){
    if(!w||!bytes||n<5||n>SIZE_MAX/4||w[0]!=0x07230203u)return NULL;
    size_t fmt=0,cap=0;
    uint32_t image=0,scalar=0,ptr=0,var=0,loaded=0,write=0;
    unsigned entries=0,writes=0,storage=0,caps=0;
    for(size_t i=5;i<n;){
        uint32_t len=w[i]>>16,op=w[i]&65535u;
        if(!len||len>n-i)return NULL;
        if(op==17&&len==2&&w[i+1]==56){cap=i;caps++;}
        if(op==15){if(len<4||w[i+1]!=5)return NULL;entries++;}
        if(op==25){
            if(len<9)return NULL;
            if(w[i+7]==2){
                storage++;
                if(len!=9||w[i+3]!=5||w[i+4]||w[i+5]||w[i+6]||w[i+8])return NULL;
                image=w[i+1];scalar=w[i+2];fmt=i+8;
            }
        }
        if(op==99){if(len<4)return NULL;writes++;write=w[i+1];}
        i+=len;
    }
    if(entries!=1||storage!=1||writes!=1||caps!=1||!fmt||!cap||!image||!scalar||!write)return NULL;
    unsigned fp=0,np=0,nv=0,nb=0,ns=0,nl=0;
    for(size_t i=5;i<n;i+=w[i]>>16){
        uint32_t len=w[i]>>16,op=w[i]&65535u;
        if(op==22&&len==3&&w[i+1]==scalar&&w[i+2]==32)fp++;
        if(op==32&&len==4&&w[i+2]==0&&w[i+3]==image){ptr=w[i+1];np++;}
        if(op==59&&len>=4&&ptr&&w[i+1]==ptr&&w[i+3]==0){var=w[i+2];nv++;}
        if(op==61&&len>=4&&w[i+1]==image&&w[i+3]==var&&var&&w[i+2]==write){loaded=w[i+2];nl++;}
    }
    for(size_t i=5;i<n;i+=w[i]>>16){
        uint32_t len=w[i]>>16,op=w[i]&65535u;
        if(op==71&&len==4&&w[i+1]==var){
            if(w[i+2]==33&&w[i+3]==12)nb++;
            if(w[i+2]==34&&w[i+3]==0)ns++;
        }
    }
    if(fp!=1||np!=1||nv!=1||nl!=1||nb!=1||ns!=1||loaded!=write||cap>=fmt)return NULL;
    uint32_t *o=malloc((n-2)*4);if(!o)return NULL;
    memcpy(o,w,cap*4);
    memcpy(o+cap,w+cap+2,(n-cap-2)*4);
    o[fmt-2]=2; /* SPIR-V ImageFormat Rgba16f */
    *bytes=(n-2)*4;return o;
}
