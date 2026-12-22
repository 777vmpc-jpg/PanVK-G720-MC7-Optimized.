/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include <strings.h>

/* One Peanuts :game process owns one title. Do not make this core build
 * eligible for any legacy host ABI or 0.2.x camera/lighting hooks. */
static atomic_bool mc7_fc157_active;
static inline bool mc7_fc157(void){
    return atomic_load_explicit(&mc7_fc157_active,memory_order_acquire);
}
static inline bool mc7_fc157_match(const char *process,const char *revision,
                                  const char *temp,const char *main_id){
    static const char suffix[]="/0100C49025D3E000";
    static const char program[]="731AE9FEAA0C8856657F5123951CF2D2";
    if(!process||strcmp(process,"dev.peanuts.android.test:game")||
       !revision||strcmp(revision,"24ce8a91a101")||
       !temp||*temp!='/'||!main_id)return false;
    size_t n=strlen(temp);
    while(n&&temp[n-1]=='/')n--;
    if(n<sizeof(suffix)-1||memcmp(temp+n-(sizeof(suffix)-1),suffix,sizeof(suffix)-1))return false;
    if(strncasecmp(main_id,program,sizeof(program)-1))return false;
    const char *tail=main_id+sizeof(program)-1;
    return !*tail||!strcmp(tail,"00000000000000000000000000000000");
}
static inline const char *mc7_fc157_cache_owner(void){
    return mc7_fc157()?"dev.peanuts.android.test":"dev.nxnative.android.peanuts";
}
/* Only CPUs allowed by the process contribute to the capacity ranking.
 * Leave an already constrained, uniform or unknown topology untouched.
 * Keep at least two scheduling choices and share every fast CPU with
 * Android. No fixed CPU numbers or real-time priorities. */
static inline unsigned mc7_fc157_threshold(const unsigned *cap,size_t count){
    unsigned max=0,available=0,preferred=0;
    for(size_t i=0;i<count;i++)if(cap[i]){
        if(cap[i]>max)max=cap[i];
        available++;
    }
    if(available<4||max>1000000u)return 0;
    unsigned threshold=(max*80u+99u)/100u;
    for(size_t i=0;i<count;i++)if(cap[i]>=threshold)preferred++;
    return preferred>=2&&preferred<available?threshold:0;
}
/* Only change scratch retained after a successful reset. A fresh
 * allocation for a live command still uses the full original budget. */
static inline unsigned mc7_fc157_scratch(unsigned prior,unsigned pressure){
    return pressure>prior?pressure:prior;
}
