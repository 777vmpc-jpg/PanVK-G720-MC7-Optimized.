#pragma once
#include "mc7_p1_host.h"
#include "mc7_hl_fog_zero.h"
/* Recover the 114 precision path for only the exact historical Hogwarts
 * compute fog modules, not the rest of B6's approved lighting. The
 * original fog effects remain active; historical zero/no-op modes are
 * not enabled. Preserve per-title texel-buffer atomics and denorm policy.
 * A matching source hash is required; unknown host, stage or user patch
 * does not qualify. This is a selective regression experiment. */
static inline bool mc7_b9_legacy_fog(const char *build,uint64_t hash,int stage,bool patched){
    if(patched||stage!=5||!p1_host_021(build)||!p1_title("/0100F7E00C70E000"))return false;
    for(unsigned i=0;i<sizeof(mc7_hl_fog_mods)/sizeof(mc7_hl_fog_mods[0]);i++)
        if(mc7_hl_fog_mods[i].h==hash)return true;
    return false;
}
