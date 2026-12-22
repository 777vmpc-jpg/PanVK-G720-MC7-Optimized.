/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "mc7_p1_host.h"
#include "mc7_fc157.h"

/* The official NXNative 0.2.2.1 process owns one title. Its exposure
 * policy is independent of the Test/Core ABI, cache and CPU defaults.
 * Honor the launcher's explicit light set, including its legacy opt-ins. */
static atomic_bool mc7_fc161_active;
static inline bool mc7_fc161(void){
    return atomic_load_explicit(&mc7_fc161_active,memory_order_acquire);
}
static inline bool mc7_fc_scoped_exposure(void){
    return mc7_fc161()||mc7_fc157();
}
static inline bool mc7_fc161_match(const char *process,const char *build,const char *path,
                                  const char *id,const char *light){
    static const char suffix[]="/0100C49025D3E000";
    if(!process||strcmp(process,"dev.nxnative.android.peanuts:game")||
       !p1_host_0221(build)||!path||*path!='/'||!id||(light&&*light))return false;
    size_t n=strlen(path);
    while(n&&path[n-1]=='/')--n;
    return n>=sizeof(suffix)-1&&!memcmp(path+n-(sizeof(suffix)-1),suffix,sizeof(suffix)-1)&&
        (!strcasecmp(id,MC7_FC_BUILD_655360)||
         !strcasecmp(id,MC7_FC_BUILD_655360 "00000000000000000000000000000000"));
}
