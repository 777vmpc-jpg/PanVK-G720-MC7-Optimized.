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

    /* Memory & copy-mode staging (MaliPeanutGPT Auto/Perf policy on G720) */
    const char *build=getenv("DM_BUILD_COMMIT");
    /* 187: the good 163 run of Sparking! ZERO had none of these */
    const bool fork_env=is_mali_fork||!(mc7_db114()&&p1_host_0221(build));
    if(fork_env){
        setenv("DM_VK_MALI_STAGING","1",0);
        setenv("DM_VK_MALI_HOST_CACHED","1",0);
        setenv("DM_VK_MALI_READBACK_OPT","1",0);
        setenv("DM_VK_MALI_UPLOAD_OPT","1",0);
        setenv("DM_VK_MALI_ARCH_OPT","1",0);
        setenv("DM_VK_WB_MALI_SYNC","1",0);
        setenv("DM_DIRTY_CHUNK","1",0);
        setenv("DM_VK_MALI_SW_CACHE","1",0);
    }

    /* 8GB RAM saver (<= 9 GiB total RAM): FC 27 file-backs shader code only so
     * texture pools never suffer thousands of major flash faults during gameplay;
     * other titles keep shader,texture. Cap post-close .nup zstd cache to 24 MiB. */
    if(total_mib>0&&total_mib<=9216u){
        setenv("DM_MEM_FILEBACK","1",0);
        setenv("DM_MEM_FILEBACK_KINDS",fc?"shader":"shader,texture",fc?1:0);
        setenv("DM_NUP_CACHE_MB","24",0);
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
    /* P188 (242): on 0.2.2+ vka_psosync.h builds kept-result/small-RT/memory-writing
     * pipelines synchronously and probes the Vulkan cache first, so keeping background
     * pipelines (2) avoids 100-385 ms mid-cutscene static-vertex-input stalls. */
    if(fc){
        const char *fpa=getenv("MC7_FC_PSO_ASYNC");
        if(fpa&&*fpa)setenv("DM_VK_PSO_ASYNC",fpa,1);
        else if(!p1_host_0221(build))setenv("DM_VK_PSO_ASYNC","0",1);
    }
    /* 118.40.142: Sparking! ZERO makes a missing pipeline on the frame path, the pipeline half of what the host's README for the game asks on
     * Android (DM_VK_PSO_ASYNC=0: no skipped draws, no missing cel-shaded slashes and auras); a skipped draw's result the game keeps stays wrong for
     * the session (host docs, rendering.md). The launcher's Background pipelines (2) skipped 696 draws in the 134 log and 151 in the 136 one (and
     * ran in 114's log too). MC7_DB_PSO_ASYNC=<n> keeps any other choice (2 = background). */
    if(mc7_db114()){const char *pa=getenv("MC7_DB_PSO_ASYNC");setenv("DM_VK_PSO_ASYNC",pa&&*pa?pa:"0",1);}
    if(botw)setenv("DM_VK_MALI_PASS_DUP_NULL","1",0);
    if(ds2)setenv("DM_VK_MALI_CLIP_EMU","1",0);

    /* P185 (242): 26 ms 2-stage ADPF span target with GPU floor off by default:
     * cruising 60 fps spans (21-25 ms) stay under target (cool, 120 Hz preserved),
     * while camera cuts, slides, replays and cutscenes (>26 ms) immediately ramp
     * big/prime Cortex-A725 clocks instead of starving at 1.8 GHz. */
    const char *pwr_prof=getenv("MC7_POWER_PROFILE"),*fl_ovr=getenv("MC7_GPU_FLOOR"),*sp_ovr=getenv("MC7_ADPF_SPAN");
    const char *fp_ovr=getenv("MC7_FLOOR_PERIOD"),*ls_ovr=getenv("MC7_LOCK_SPIN");
    const bool max_floor=(pwr_prof&&!strcmp(pwr_prof,"performance"))||(fl_ovr&&!strcmp(fl_ovr,"1"));
    setenv("PN_LOCK_SPIN",(ls_ovr&&*ls_ovr)?ls_ovr:"50",0);
    setenv("DM_VK_GPU_FLOOR",max_floor?"1":"0",0);
    setenv("DM_VK_GPU_FLOOR_ADPF",max_floor?"1":"0",0);
    setenv("DM_VK_ADPF","1",0);
    setenv("DM_VK_ADPF_GPU","1",0);
    setenv("DM_VK_ADPF_PIPELINE","1",0);
    setenv("DM_VK_ADPF_SPAN",(sp_ovr&&*sp_ovr)?sp_ovr:"100",0);
    setenv("DM_VK_GPU_FLOOR_PERIOD",(fp_ovr&&*fp_ovr)?fp_ovr:(max_floor?"0":"26"),0);
    setenv("DM_VK_ENC_SPIN","8",0);

    /* Texture pipeline defaults */
    if(fork_env)setenv("DM_VK_MALI_BC_DECODE",fc?"1":"2",0);
    if(fc)setenv("DM_VK_MALI_BC_ALIAS","1",0);
    if(fc||stray)setenv("DM_VK_MALI_TEX_OUTPUT","1",0);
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
