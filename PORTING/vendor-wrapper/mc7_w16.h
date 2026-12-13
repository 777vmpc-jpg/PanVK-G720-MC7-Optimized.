/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* Exact translated inputs from Witcher EU, Peanuts 0.2.1. IDs are local
 * to each module. No original shaders or per-frame tracking required. */
enum { W16_TILE, W16_REDUCE, W16_SHADOW };
struct mc7_w16_rule {
    uint64_t hash;
    unsigned bytes, kind;
    unsigned image, binding, zero, samples;
};
static inline const struct mc7_w16_rule *mc7_w16_find(uint64_t hash, size_t bytes) {
    static const struct mc7_w16_rule rules[] = {
        {UINT64_C(0xa3cd3a6c474f8128),20232,W16_TILE,0,0,0,0},
        {UINT64_C(0xed8b78eb8202f73e),42608,W16_REDUCE,0,0,0,0},
        {UINT64_C(0x218f6aea03ab4d07),59268,W16_REDUCE,0,0,0,0},
        {UINT64_C(0x186b253f31680e66),75256,W16_SHADOW,64,270,4129,2},
        {UINT64_C(0x308fd1640983fe14),75384,W16_SHADOW,64,270,4129,2},
        {UINT64_C(0x2f454c2fe7b46792),25584,W16_SHADOW,39,259,1057,14},
        {UINT64_C(0x3efd1def6c887cb1),229868,W16_SHADOW,57,263,11488,28},
        {UINT64_C(0xe86620cf56c6aa64),230012,W16_SHADOW,57,263,11488,28},
        {UINT64_C(0xe9541f3da637d4f9),234856,W16_SHADOW,75,264,11655,28},
        {UINT64_C(0x5931b1d679073d30),141036,W16_SHADOW,55,264,7064,14},
        {UINT64_C(0x84d2bd60eb7b12bb),146276,W16_SHADOW,73,265,7255,14},
        {UINT64_C(0xca6b7bd6152d7213),143360,W16_SHADOW,64,265,7163,14}
    };
    for (size_t k=0;k<sizeof rules/sizeof *rules;k++)
        if (bytes==rules[k].bytes && hash==rules[k].hash) return rules+k;
    return NULL;
}

#define W16_OP(n,o) (((n##u)<<16)|(o##u))
/* Only the first sixteen invocations clear the sixteen depth slots.
 * All 256 contribute to them. Synchronize at the uniform merge, before
 * either UMax path. Halfword writers also need an atomic initial read
 * of the shared packed word used by the compare-exchange loop. */
static inline size_t mc7_w16_tile(const uint32_t *w, size_t n, uint32_t *out) {
    unsigned clear=0, sync=0, load=0, barriers=0, maxima=0, cas=0;
    size_t j=5;
    for (size_t i=5;i<n;) {
        const uint32_t *p=w+i;
        unsigned len=*p>>16, op=*p&65535;
        if (!len || len>n-i) return 0;
        if (*p==W16_OP(3,62) && p[1]==954 && p[2]==936) clear++;
        if (op==224) barriers++;
        if (op==239) maxima++;
        if (op==230) cas++;
        if (*p==W16_OP(4,61) && p[1]==1 && p[2]==2172 && p[3]==2171) {
            if (load++ || barriers!=2) return 0;
            const uint32_t atomic[]={W16_OP(6,227),1,2172,2171,1022,1023};
            memcpy(out+j,atomic,sizeof atomic);
            j+=6;
        } else {
            memcpy(out+j,p,len*4);
            j+=len;
            if (*p==W16_OP(2,248) && p[1]==955) {
                if (sync++ || clear!=1 || barriers || maxima) return 0;
                const uint32_t barrier[]={W16_OP(4,224),1089,1089,1090};
                memcpy(out+j,barrier,sizeof barrier);
                j+=4;
            }
        }
        i+=len;
    }
    return sync && load && maxima==2 && barriers==2 && cas==1 ? j : 0;
}

/* The host replaced XOR shuffles with self reads and lane IDs with 0.
 * Reduce the same uint depth bits across each active hardware subgroup.
 * One elected invocation merges both extrema into the original shared
 * words. Keep the workgroup barriers and separate light list ballots. */
static inline size_t mc7_w16_reduce(const uint32_t *w, size_t n, uint32_t *out, int second) {
    const uint32_t start=second?3052:2104, depth=second?3050:2102;
    const uint32_t lo=second?3117:2170, hi=lo+4, bits=start+3;
    const uint32_t scope=second?5419:3569, boolean=second?134:121;
    const uint32_t pred=second?3010:2074, leader=w[3];
    if (leader!=(second?7556u:5335u) || n<=5 || w[5]!=W16_OP(2,17)) return 0;
    out[3]=leader+1;
    const uint32_t caps[]={W16_OP(2,17),61,W16_OP(2,17),63};
    memcpy(out+5,caps,sizeof caps);
    size_t j=9;
    unsigned state=0, calls=0, branches=0, minimum=0, atomics=0, subgroup=0;
    for (size_t i=5;i<n;) {
        const uint32_t *p=w+i;
        unsigned len=*p>>16, op=*p&65535;
        if (!len || len>n-i) return 0;
        i+=len;
        if (*p==W16_OP(4,43) && p[1]==1 && p[2]==scope && p[3]==3) subgroup++;
        if (*p==W16_OP(4,124) && p[1]==6 && p[2]==start && p[3]==depth) {
            if (state || subgroup!=1) return 0;
            state=1;
        }
        if (state==1) {
            if (op==57) calls++;
            else if (op==12 && len==7 && p[1]==1) {
                if (p[2]==lo && p[4]==38) minimum++;
                if (p[2]==hi && p[4]==41) {
                    if (minimum!=1 || calls!=9) return 0;
                    const uint32_t body[]={
                        W16_OP(4,124),1,bits,depth,
                        W16_OP(6,354),1,lo,scope,0,bits,
                        W16_OP(6,357),1,hi,scope,0,bits,
                        W16_OP(4,333),boolean,leader,scope
                    };
                    memcpy(out+j,body,sizeof body);
                    j+=20;
                    state=2;
                }
            } else if (op!=124) return 0;
            continue;
        }
        memcpy(out+j,p,len*4);
        if (*p==W16_OP(4,250) && p[1]==pred) {
            if (state!=2) return 0;
            out[j+1]=leader;
            branches++;
        }
        if (len==7 && op==237 && p[6]==lo) atomics|=1;
        if (len==7 && op==239 && p[6]==hi) atomics|=2;
        j+=len;
    }
    return state==2 && branches==2 && atomics==3 ? j : 0;
}

/* fp_t_cb720898_2002406A. These variants only sample the direct array.
 * Keep the existing comparison reference, coordinates and sampler. */
static inline size_t mc7_w16_shadow(const uint32_t *w, size_t n, uint32_t *out,
                                     const struct mc7_w16_rule *r) {
    unsigned checks=0, samples=0;
    uint32_t image=0;
    size_t j=5;
    for (size_t i=5;i<n;) {
        const uint32_t *p=w+i;
        unsigned len=*p>>16, op=*p&65535;
        if (!len || len>n-i) return 0;
        if (*p==W16_OP(4,43) && p[1]==4 && p[2]==r->zero && !p[3]) checks|=1;
        if (*p==W16_OP(4,71) && p[1]==r->image) {
            if (p[2]==33 && p[3]==r->binding) checks|=2;
            if (p[2]==34 && !p[3]) checks|=4;
        }
        if (*p==W16_OP(4,61) && p[3]==r->image) image=p[2];
        memcpy(out+j,p,len*4);
        if (op==89) {
            if (len!=7 || p[6] || checks!=7 || !image || p[3]!=image ||
                ++samples>r->samples) return 0;
            out[j]=W16_OP(8,90);
            out[j+6]=2;
            out[j+7]=r->zero;
            image=0;
            j++;
        }
        j+=len;
        i+=len;
    }
    return samples==r->samples ? j : 0;
}
#undef W16_OP

static inline uint32_t *mc7_w16_apply(const uint32_t *w, size_t bytes, uint64_t hash,
                                      int native16, size_t *out_bytes) {
    const struct mc7_w16_rule *r=mc7_w16_find(hash,bytes);
    if (!r || !w || w[0]!=0x07230203u || w[1]!=0x00010300u ||
        (r->kind==W16_REDUCE && !native16)) return NULL;
    uint32_t *out=malloc(bytes+28*sizeof(*out));
    if (!out) return NULL;
    memcpy(out,w,20);
    size_t n=bytes/4;
    if (r->kind==W16_TILE) n=mc7_w16_tile(w,n,out);
    else if (r->kind==W16_REDUCE) n=mc7_w16_reduce(w,n,out,bytes==59268);
    else n=mc7_w16_shadow(w,n,out,r);
    if (!n) { free(out); return NULL; }
    *out_bytes=n*4;
    return out;
}
