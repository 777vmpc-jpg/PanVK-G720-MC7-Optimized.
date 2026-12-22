/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>
#include <string.h>
/* 114 address search, without changing its candidate acceptance rule.
 * The first five 32-bit prefixes still gate eligibility. Failed prefixes
 * before the first match cannot be complete matches: don't read those
 * scattered addresses twice. Stop once the original exact vote threshold
 * is satisfied. No change to candidate enumeration, mapping or replay. */
static inline int mc7_tm_pool_match164(uintptr_t mlo,uintptr_t mhi,uintptr_t g,
                                     uint64_t io,const uint32_t *off,
                                     const uint8_t (*ref)[64],unsigned np,unsigned need){
    unsigned k=0,m=0;
    for(;k<np&&k<5;k++){
        const uintptr_t at=g+io+off[k];
        uint32_t a,b;
        if(at<mlo||at>mhi||mhi-at<64)continue;
        memcpy(&a,(const void *)at,4);memcpy(&b,ref[k],4);
        if(a==b)break;
    }
    if(k>=np||k>=5||!need)return 0;
    for(;k<np&&m+(np-k)>=need;k++){
        const uintptr_t at=g+io+off[k];
        uint32_t a,b;
        if(at<mlo||at>mhi||mhi-at<64)continue;
        memcpy(&a,(const void *)at,4);memcpy(&b,ref[k],4);
        if(a==b&&!memcmp((const void*)at,ref[k],64)&&++m>=need)return 1;
    }
    return 0;
}
