/* SPDX-License-Identifier: GPL-3.0-or-later
 * FC 169: reject an unrepresentable FP16 exposure sample before the
 * attachment conversion. Existing P68 only rejects FP32 NaN/Inf.
 * Exact FC 0.2.2.1 shader fingerprints from physical 168 trace; never
 * rewrite raw game assets or apply to FP32 depth, other scenes or titles.
 */
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdlib.h>
#include "mc7_nan_hold.h"
#include "mc7_nan_bits.h"
#include "mc7_nan_keep.h"
static inline unsigned fc169_target(const uint32_t *w,size_t n){
    if(!w||(n!=2034&&n!=1294&&n!=1039))return 0;
    uint64_t h=UINT64_C(1469598103934665603);
    const unsigned char *p=(const unsigned char *)w;
    for(size_t i=0;i<n*4;i++){h^=p[i];h*=UINT64_C(1099511628211);}
    if(n==2034&&h==UINT64_C(0xab543bf09715a930))return 2;
    if(n==1294&&h==UINT64_C(0x00784bd07a9ca2bf))return 2;
    if(n==1039&&h==UINT64_C(0x15891cd642177a6f))return 4;
    return 0;
}
/* FP16 maximum finite magnitude = 65504, as FP32 bits 0x477fe000.
 * The injection only changes the newly declared Inf threshold from
 * mc7_nan_bits. All original opcodes/constants remain unchanged. */
static uint32_t *fc169_half_hold_impl(const uint32_t *w,size_t n,size_t *out_n,
    unsigned *held,unsigned *sites,bool preserve){
    struct mc7_nk_stats st;
    size_t pn=0,hn=0,bn=0;
    uint32_t *p=preserve?mc7_nk_apply(w,n,&pn,&st):NULL;
    if(preserve&&!p)return NULL;
    uint32_t *h=mc7_nan_hold(p?p:w,p?pn:n,&hn,held,sites);
    free(p);
    if(!h||*held!=1||*sites!=1){free(h);return NULL;}
    const uint32_t newbase=h[3];
    unsigned rewrites=0;uint32_t *b=mc7_nan_bits(h,hn,&bn,&rewrites);
    free(h);
    if(!b||rewrites!=1){free(b);return NULL;}
    unsigned changed=0;
    for(size_t i=5;i<bn;){
        uint32_t len=b[i]>>16,op=b[i]&65535u;
        if(!len||len>bn-i){free(b);return NULL;}
        if(op==43&&len==4&&b[i+2]>=newbase&&b[i+3]==UINT32_C(0x7f800000)){
            b[i+3]=UINT32_C(0x477fe000);
            changed++;
        }
        i+=len;
    }
    if(changed!=1){free(b);return NULL;}
    /* The newly inserted OpUGreaterThan now rejects abs(x)>65504:
     * both signs, non-finite, and any out-of-range finite value. */
    *out_n=bn;return b;
}

static uint32_t *fc169_half_hold(const uint32_t *w,size_t n,size_t *out_n,
    unsigned *held,unsigned *sites,bool preserve){
    if(!fc169_target(w,n))return NULL;
    return fc169_half_hold_impl(w,n,out_n,held,sites,preserve);
}
