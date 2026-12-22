/* SPDX-License-Identifier: GPL-3.0-or-later
 * FC 171 diagnostic: neutralize only the two reciprocal normalization
 * factors in the exact last 256x1 RGBA16F pass traced on b208. A unit
 * multiplier preserves the sampled values, not a constant colour.
 * No claim that this pass controls the visible exposure until game A/B.
 */
#pragma once
#include <string.h>
#include "mc7_fc169_half.h"

/* Exact numeric IDs and operands, verified on the captured module.
 * CopyObject is four words: retain the result type/id and use 1.0.
 * Leave unrelated divisions, multiplies, loads and control flow intact. */
static uint32_t *fc171_unit_factors_impl(const uint32_t *w,size_t n,size_t *out_n){
    if(!w||n<5||w[0]!=0x07230203u||w[3]<=238u)return NULL;
    unsigned type=0,one=0,a=0,b=0;
    for(size_t i=5;i<n;){
        unsigned len=w[i]>>16,op=w[i]&65535u;
        if(!len||len>n-i)return NULL;
        if(op==22&&len==3&&w[i+1]==4&&w[i+2]==32)type++;
        if(op==43&&len==4&&w[i+1]==4&&w[i+2]==234&&w[i+3]==0x3f800000u)one++;
        if(op==136&&len==5&&w[i+1]==4&&w[i+3]==234){
            a+=w[i+2]==236&&w[i+4]==197;
            b+=w[i+2]==238&&w[i+4]==199;
        }
        i+=len;
    }
    if(type!=1||one!=1||a!=1||b!=1)return NULL;
    uint32_t *o=malloc((n-2)*sizeof(*o));if(!o)return NULL;
    memcpy(o,w,5*sizeof(*w));size_t j=5;
    for(size_t i=5;i<n;){
        unsigned len=w[i]>>16,op=w[i]&65535u;
        if(op==136&&len==5&&w[i+1]==4&&w[i+3]==234&&
            ((w[i+2]==236&&w[i+4]==197)||(w[i+2]==238&&w[i+4]==199))){
            o[j++]=(4u<<16)|83u; /* OpCopyObject */
            o[j++]=w[i+1];o[j++]=w[i+2];o[j++]=234;
        }else{memcpy(o+j,w+i,len*sizeof(*w));j+=len;}
        i+=len;
    }
    if(j!=n-2){free(o);return NULL;}
    *out_n=j;return o;
}
static inline bool fc171_target(const uint32_t *w,size_t n){
    return n==1039&&fc169_target(w,n)==4;
}
static uint32_t *fc171_fixed_hold(const uint32_t *w,size_t n,size_t *out_n,
    unsigned *held,unsigned *sites){
    if(!fc171_target(w,n))return NULL;
    size_t m=0;uint32_t *p=fc171_unit_factors_impl(w,n,&m);
    if(!p)return NULL;
    uint32_t *result=fc169_half_hold_impl(p,m,out_n,held,sites,false);
    free(p);return result;
}
