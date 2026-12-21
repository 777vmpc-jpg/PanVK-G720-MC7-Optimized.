/* SPDX-License-Identifier: GPL-3.0-or-later
 * MaliPeanutGPT compatibility, 8GB RAM saver, and ClipDistance lowering
 * integration for Mali-G720 MC7 vendor HAL bridge. */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mc7_p1_host.h"
#include "vka_spvpatch.h"

static inline unsigned mc7_total_ram_mib(void){
    FILE *fp=fopen("/proc/meminfo","r");
    if(!fp)return 0;
    char line[160];
    unsigned long kb=0;
    while(fgets(line,sizeof(line),fp)){
        if(sscanf(line,"MemTotal: %lu kB",&kb)==1)break;
    }
    fclose(fp);
    return (unsigned)(kb/1024ul);
}

/* Apply MaliPeanutGPT's validated Mali stock/bridge defaults (non-overriding:
 * setenv(..., ..., 0) so explicit user UI / Extra environment always wins). */
static inline void mc7_peanut_gpt_apply_defaults(bool is_mali_fork){
    const unsigned total_mib=mc7_total_ram_mib();
    const bool fc=p1_title("/0100C49025D3E000");
    const bool botw=p1_title("/01007EF00011E000");
    const bool hogwarts=p1_title("/0100F7E00C70E000");
    const bool stray=p1_title("/010075101EF84000");
    const bool ds2=p1_title("/0100AD80208A8000");

    /* These switches are consumed by the fork's memory backend, not the
     * pinned stock Peanuts runtime. This does not change caller selections. */
    if(is_mali_fork){
        setenv("DM_VK_MALI_STAGING","1",0);
        setenv("DM_VK_MALI_HOST_CACHED","1",0);
        setenv("DM_VK_MALI_READBACK_OPT","1",0);
        setenv("DM_VK_MALI_UPLOAD_OPT","1",0);
        setenv("DM_VK_MALI_ARCH_OPT","1",0);
        setenv("DM_VK_WB_MALI_SYNC","1",0);
        setenv("DM_DIRTY_CHUNK","1",0);
        setenv("DM_VK_MALI_SW_CACHE","1",0);
    }
    const char *build=getenv("DM_BUILD_COMMIT");
    if(!is_mali_fork&&hogwarts&&p1_host_0221(build)){
        /* CP3.1 baseline: use the native deferred dispatch barrier;
         * never override the user's explicit setting or modify fog. */
        setenv("DM_VK_DISPATCH_ORDER","0",0);
    }

    /* 8GB RAM saver (<= 9 GiB total RAM): FC 27 file-backs shader code only so
     * texture pools never suffer thousands of major flash faults during gameplay;
     * other titles keep shader,texture. */
    if(total_mib>0&&total_mib<=9216u){
        setenv("DM_MEM_FILEBACK","1",0);
        setenv("DM_MEM_FILEBACK_KINDS",fc?"shader":"shader,texture",fc?1:0);
    }

    /* Render-pass & TBDR compatibility:
     * MaliPeanutGPT docs/ENVIRONMENT_VARIABLES.md & H2B (commit a8969569):
     * - DM_VK_CLASSIC_RP=1 is required on Mali (except Hogwarts) to prevent
     *   crowd/lighting flicker and improve TBDR perf; force overwrite=1 so
     *   a launcher's DM_VK_CLASSIC_RP=0 cannot disable it unless MC7_CLASSIC_RP=0.
     * - DM_VK_TBUF_GW=0 is required on Mali (except DS2, Hogwarts and reviewed Sparking) to stop FC27/Stray
     *   tbuf GPU-copy/read-in-place hazards (routes buffer textures like FC27's
     *   crowd tables ID 2825/4116 via vka_tex.c row-wrapped snapshots instead of
     *   live placed-memory GPU copies). Explicit MC7_TBUF_GW=1 overrides. */
    const char *crp_ovr=getenv("MC7_CLASSIC_RP");
    if(crp_ovr&&*crp_ovr)setenv("DM_VK_CLASSIC_RP",crp_ovr,1);
    else setenv("DM_VK_CLASSIC_RP",hogwarts?"0":"1",1);
    const char *tgw_ovr=getenv("MC7_TBUF_GW");
    /* CP3.1 dm/games/010035F022078000: the first draw can depend on
     * pending GPU stores. Keep the b208 policy across all init orders. */
    if(is_mali_fork||!mc7_db_gpu_visibility(build)){
        if(tgw_ovr&&*tgw_ovr)setenv("DM_VK_TBUF_GW",tgw_ovr,1);
        else setenv("DM_VK_TBUF_GW",mc7_mali_tbuf_writeback_default(hogwarts,ds2)?"1":"0",1);
        if(mc7_db114()&&tgw_ovr&&!strcmp(tgw_ovr,"1"))setenv("DM_VK_SB_GW","1",0);
    }
    if(fc)setenv("DM_VK_PSO_ASYNC","0",1);
    /* 118.40.142: Sparking! ZERO makes a missing pipeline on the frame path, the pipeline half of what the host's README for the game asks on
     * Android (DM_VK_PSO_ASYNC=0: no skipped draws, no missing cel-shaded slashes and auras); a skipped draw's result the game keeps stays wrong for
     * the session (host docs, rendering.md). The launcher's Background pipelines (2) skipped 696 draws in the 134 log and 151 in the 136 one (and
     * ran in 114's log too). MC7_DB_PSO_ASYNC=<n> keeps any other choice (2 = background). */
    if(mc7_db114()){const char *pa=getenv("MC7_DB_PSO_ASYNC");setenv("DM_VK_PSO_ASYNC",pa&&*pa?pa:"0",1);}
    if(is_mali_fork&&botw)setenv("DM_VK_MALI_PASS_DUP_NULL","1",0);
    if(ds2)setenv("DM_VK_MALI_CLIP_EMU","1",0);

    /* 60 FPS stability on Mali-G720 MC7 (avoid lock handoff stutter & GPU downclocking) */
    setenv("PN_LOCK_SPIN","50",0);
    setenv("DM_VK_GPU_FLOOR","1",0);
    setenv("DM_VK_GPU_FLOOR_ADPF","1",0);
    setenv("DM_VK_ADPF","1",0);
    setenv("DM_VK_ADPF_GPU","1",0);
    setenv("DM_VK_ADPF_PIPELINE","1",0);
    setenv("DM_VK_ADPF_SPAN","100",0);
    setenv("DM_VK_ENC_SPIN",fc?"20":"25",0);

    /* Texture pipeline defaults */
    if(is_mali_fork){
        setenv("DM_VK_MALI_BC_DECODE",fc?"1":"2",0);
        if(fc)setenv("DM_VK_MALI_BC_ALIAS","1",0);
        if(fc||stray)setenv("DM_VK_MALI_TEX_OUTPUT","1",0);
    }
}

/* CP3.1 has a separate implementation and knows its own compatibility.
 * Match its published revision, leave its preset/quality/thermal rules alone. */
static inline bool mc7_cp31_fork_defaults(const char *build){
    if(!p30_mali_cp31(build))return false;
    if(p1_title("/0100F7E00C70E000")){
        setenv("DM_VK_DISPATCH_ORDER","0",0);
        setenv("DM_VK_MALI_TBUF_GPU_SYNC","1",0);
    }
    return true;
}

static inline int mc7_clip_emu_enabled(void){
    const char *e=getenv("MC7_CLIP_EMU");
    if(e&&!strcmp(e,"0"))return 0;
    if(e&&!strcmp(e,"1"))return 1;
    const char *dm=getenv("DM_VK_MALI_CLIP_EMU");
    if(dm&&!strcmp(dm,"1"))return 1;
    return 0;
}

/* Driver-side bounded ClipDistance[0] lowering for vertex shaders when
 * MC7_CLIP_EMU=1 or DM_VK_MALI_CLIP_EMU=1 is active. */
static inline uint32_t *mc7_clip_emu_apply(const uint32_t *code,size_t nwords,size_t *out_nwords){
    if(!code||nwords<5||!out_nwords)return NULL;
    vka_spv_clip_info info;
    if(vka_spv_clip_inspect(code,nwords,&info)!=VKA_SPV_CLIP_SUPPORTED)return NULL;
    if(info.exec_model!=0u)return NULL; /* Vertex shader only */
    int loc=vka_spv_clip_alloc_loc(&info,NULL,32u);
    if(loc<0)return NULL;
    uint32_t out_mask=0;
    char err[128];
    return vka_spv_clip_lower_vs(code,nwords,(uint32_t)loc,info.clip_active_mask,&out_mask,out_nwords,err,sizeof(err));
}
