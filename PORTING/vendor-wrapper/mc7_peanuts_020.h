/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "mc7_p1_host.h"

/* Peanuts v0.2.0-1, source 24f42e1b109dde7fd6c86c4fa5b66fec12379739.
 * This is a host-policy gate, NOT approval for the 0.1.11 command/shader
 * rewrites. Keep p1_is_0111() and p1_reviewed_host() separate.
 * vka_dev.c: floor_top()>0 enables ADPF on Mali; vka_perf.c reports real
 * frame spans. The old unknown-host fallback forcibly turned both off.
 * Leave their native defaults and all explicit settings intact instead.
 */
static inline bool mc7_peanuts_020_defaults(const char *build){
    if(!p1_is_020(build))return false;
    /* Legacy MC7 aliases remain explicit overrides. Do not inject their
     * old defaults: 0.2.0 owns render passes and GPU-written texture data.
     * Its upload pool stays at the upstream 3 helpers / 256 KiB threshold.
     */
    const char *e=getenv("MC7_CLASSIC_RP");
    if(e&&*e)setenv("DM_VK_CLASSIC_RP",e,1);
    e=getenv("MC7_TBUF_GW");
    if(e&&*e)setenv("DM_VK_TBUF_GW",e,1);
    e=getenv("MC7_UPLOAD_MT");
    if(e&&*e)setenv("DM_VK_UPLOAD_MT",e,1);
    e=getenv("MC7_UPLOAD_MT_MIN");
    if(e&&*e)setenv("DM_VK_UPLOAD_MT_MIN",e,1);
    return true;
}
