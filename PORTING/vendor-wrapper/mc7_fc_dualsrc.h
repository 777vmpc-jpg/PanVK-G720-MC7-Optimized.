/* SPDX-License-Identifier: GPL-3.0-or-later
 * Detect possible dual-source fragment interfaces without rewriting SPIR-V.
 * Decorations on groups are conservatively treated as a match. */
#ifndef MC7_FC_DUALSRC_H
#define MC7_FC_DUALSRC_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
static inline bool mc7_fc_dualsrc(const uint32_t *w, size_t n)
{
    if (!w || n < 5 || w[0] != 0x07230203u) return false;
    bool fragment=false, index1=false;
    for (size_t i=5; i<n;) {
        unsigned wc=w[i]>>16, op=w[i]&65535u;
        if (!wc || wc>n-i) return false;
        if (op==15 && wc>=4 && w[i+1]==4) fragment=true; /* OpEntryPoint */
        if (op==71 && wc==4 && w[i+2]==32 && w[i+3]==1) index1=true; /* OpDecorate Index */
        if (op==72 && wc==5 && w[i+3]==32 && w[i+4]==1) index1=true; /* OpMemberDecorate Index */
        i+=wc;
    }
    return fragment && index1;
}
#endif
