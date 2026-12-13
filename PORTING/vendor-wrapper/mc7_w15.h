/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* Exact W14 host inputs, after the one-invocation translation, before P66.
 * These ids are local to those binaries. Never select by size alone. */
static inline int mc7_w15_kind(uint64_t h, size_t bytes) {
    switch (h) {
    case UINT64_C(0xae0a1fd1ce19781f): return bytes == 17704 ? 1 : 0;
    case UINT64_C(0xfd50f1e1ed824b1c): return bytes == 51916 ? 2 : 0;
    case UINT64_C(0x889645e1a96896d7): return bytes == 51928 ? 2 : 0;
    case UINT64_C(0xd2611709b1358129): return bytes == 52124 ? 2 : 0;
    case UINT64_C(0x8c09f22639c5a272): return bytes == 52136 ? 2 : 0;
    default: return 0;
    }
}

/* c03b77306aeca1c0. The four sets of 64 distinct addresses can never
 * require the same-address reduction. Singleton shuffles make the address
 * test vacuously true and double each count five times. Keep the existing
 * direct atomic path for nonzero bins and skip empty bins. The workgroup
 * still has 64 invocations, two barriers and 256 shared counters. */
static inline int mc7_w15_bins(uint32_t *w, size_t n) {
    static const uint32_t eq[4]={1296,1465,1629,1789};
    static const uint32_t count[4]={1249,1427,1585,1726};
    unsigned compares=0, branches=0, constants=0, barriers=0, adds=0;
    for (size_t i=5;i<n;) {
        uint32_t *p=w+i, len=p[0]>>16, op=p[0]&65535u;
        if (!len || len>n-i) return 0;
        /* %2199 is an unused true literal in the singleton translation. */
        if (op==41 && len==3 && p[1]==61) {
            if (p[2]==2199) { p[0]=(3u<<16)|42u; constants|=1; }
            if (p[2]==1075) constants|=2;
        }
        if (op==170 && len==5 && p[1]==61 && compares<4 && p[2]==eq[compares]) {
            p[3]=count[compares++];
            p[4]=894; /* uint zero. The following LogicalNot selects atomic add. */
        }
        if (op==250 && len==4 && branches<4 &&
            p[1]==(branches==3 ? 1811u : eq[branches])) {
            /* Last block exits early, others bypass the XOR reduction. */
            p[1]=branches==3 ? 1075u : 2199u;
            ++branches;
        }
        if (op==224) ++barriers;
        if (op==234) ++adds;
        i+=len;
    }
    return compares==4 && branches==4 && constants==3 && barriers==2 && adds==10;
}

/* 095c5da84264dd65. Only the direct array at set 0 binding 262 is
 * confirmed single-level D16. Use explicit LOD zero in divergent flow.
 * Preserve the Dref, array index, PCF offsets and sampler compare operation.
 * The other 14 samples come from the descriptor table and stay implicit. */
static inline size_t mc7_w15_depth(const uint32_t *w, size_t n, uint32_t *dst) {
    size_t j=5;
    unsigned direct=0, samples=0, zero=0, binding=0;
    uint32_t image=0;
    memcpy(dst,w,5*sizeof(*w));
    for (size_t i=5;i<n;) {
        const uint32_t *p=w+i;
        uint32_t len=p[0]>>16, op=p[0]&65535u;
        if (!len || len>n-i) return 0;
        if (op==43 && len==4 && p[1]==4 && p[2]==1961 && !p[3]) zero=1;
        if (op==71 && len==4 && p[1]==46 && p[2]==33 && p[3]==262) binding=1;
        if (op==61 && len==4 && p[1]==43 && p[3]==46) image=p[2];
        memcpy(dst+j,p,len*sizeof(*w));
        if (op==89) {
            ++samples;
            if (len!=7 || p[6]!=0) return 0;
            if (image && p[3]==image) {
                if (++direct>14 || !zero || !binding) return 0;
                dst[j]=(8u<<16)|90u;
                dst[j+6]=2; /* ImageOperands Lod */
                dst[j+7]=1961;
                image=0;
                ++j;
            }
        }
        i+=len;
        j+=len;
    }
    return direct==14 && samples==28 ? j : 0;
}

static inline uint32_t *mc7_w15_apply(const uint32_t *w, size_t bytes,
                                       uint64_t h, size_t *out_bytes) {
    int kind=mc7_w15_kind(h,bytes);
    if (!kind || !w || w[0]!=0x07230203u || w[1]!=0x00010300u) return NULL;
    uint32_t *out=malloc(bytes+14*sizeof(*out));
    if (!out) return NULL;
    size_t n=bytes/4;
    if (kind==1) {
        memcpy(out,w,bytes);
        if (!mc7_w15_bins(out,n)) n=0;
    } else n=mc7_w15_depth(w,n,out);
    if (!n) { free(out); return NULL; }
    *out_bytes=n*4;
    return out;
}
