/* SPDX-License-Identifier: GPL-3.0-or-later
 * FC 172 A/B: halve the exact two multipliers fixed at 1.0 in 171.
 * Introduce a separate FP32 constant, never modify the shared 1.0.
 * This is a normalization-factor experiment, not a screen-wide dimmer.
 */
#pragma once
#include "mc7_fc171_fixed.h"
static uint32_t *fc172_half_factors_impl(const uint32_t *w,size_t n,size_t *out_n){
    size_t m=0;
    uint32_t *p=fc171_unit_factors_impl(w,n,&m);
    if(!p)return NULL;
    if(p[3]>=0x003fffffu||m>SIZE_MAX/sizeof(uint32_t)-4){free(p);return NULL;}
    uint32_t fresh=p[3];
    uint32_t *o=malloc((m+4)*sizeof(*o));if(!o){free(p);return NULL;}
    memcpy(o,p,5*sizeof(*p));o[3]=fresh+1;
    size_t j=5;unsigned inserts=0,copies=0;
    for(size_t i=5;i<m;){
        const unsigned len=p[i]>>16,op=p[i]&65535u;
        if(!len||len>m-i){free(p);free(o);return NULL;}
        if(op==54&&!inserts){ /* OpFunction; constant belongs to global declarations */
            o[j++]=(4u<<16)|43u;o[j++]=4;o[j++]=fresh;o[j++]=0x3f000000u;
            inserts++;
        }
        memcpy(o+j,p+i,len*sizeof(*p));
        if(op==83&&len==4&&p[i+1]==4&&(p[i+2]==236||p[i+2]==238)&&p[i+3]==234){
            if(!inserts){free(p);free(o);return NULL;}
            o[j+3]=fresh;copies++;
        }
        j+=len;i+=len;
    }
    free(p);
    if(inserts!=1||copies!=2||j!=m+4){free(o);return NULL;}
    *out_n=j;return o;
}
static uint32_t *fc172_half_hold(const uint32_t *w,size_t n,size_t *out_n,
    unsigned *held,unsigned *sites){
    if(!fc171_target(w,n))return NULL;
    size_t m=0;uint32_t *p=fc172_half_factors_impl(w,n,&m);if(!p)return NULL;
    uint32_t *result=fc169_half_hold_impl(p,m,out_n,held,sites,false);
    free(p);return result;
}
