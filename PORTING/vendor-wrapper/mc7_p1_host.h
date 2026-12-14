#pragma once
#include <stdbool.h>
#include <strings.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
/* P25: reviewed 0.1.10 and 0.1.11 revisions; unknown hosts retain
 * native fallback. Version-sensitive command rewriting stays gated. */
/* 118.40.50: Peanut Mali GPT MC7 (dev.nxnative.peanutmali.mc7) is Peanuts
 * Native 0.1.11 with MaliPeanutGPT's Mali work: its own build commit counts
 * as 0.1.11 (663e598b3c93) for every reviewed-host gate. Set by the bridge
 * from the process name. */
static bool p1_mc7_host;
/* Track E proposes dev.peanuts.app. A package name is not a revision or
 * proof of a Core v2 ABI. Keep the new shell on real Vulkan capabilities,
 * not the old replay-specific environment and command hooks. */
static inline bool mc7_core2_candidate(const char *process){
    static const char pkg[]="dev.peanuts.app";
    return process&&!strncmp(process,pkg,sizeof(pkg)-1)&&
        (process[sizeof(pkg)-1]=='\0'||process[sizeof(pkg)-1]==':');
}
/* The exact 0.1.11 revision (or the Peanut Mali MC7 package that counts as it). */
static inline bool p1_is_0111_exact(const char *build){
    return (build&&!strcmp(build,"663e598b3c93"))||p1_mc7_host;
}
/* 118.40.117: Peanuts Native 0.2.0 ("2.0"), host revision 24f42e1b109d (seen
 * in the 115/116 logs). It takes the same profile as 0.1.11. Add the next
 * revision id here once its log is reviewed. */
static inline bool p1_host_20(const char *build){
    return build&&!strcmp(build,"24f42e1b109d");
}
/* 123-native021: admit the observed 0.2.1 revision to portable title
 * profiles only. Keep old revision-specific command hooks separate. */
static inline bool p1_host_021(const char *build){
    return build&&!strcmp(build,"8d8214e74b60");
}
static inline bool p1_title(const char *id);
/* MaliPeanutGPT Community Preview 1: Hogwarts uses dynamic rendering
 * and GPU texel-buffer writeback ON; FC and Stray keep writeback OFF.
 * This selects the existing host operation, not the bridge's separate
 * non-atomic texel-buffer emulation. */
static inline bool mc7_mali_tbuf_writeback_default(bool hogwarts,bool ds2){
    return hogwarts||ds2;
}
static inline bool p1_021_profile(const char *build){
    return p1_host_021(build)&&(p1_title("/0100C49025D3E000")||
        p1_title("/0100F2C0115B6000")||p1_title("/0100F7E00C70E000")||
        p1_title("/010035F022078000"));
}
static inline bool p1_is_0111(const char *build){
    return p1_is_0111_exact(build)||p1_host_20(build)||p1_021_profile(build);
}
/* Same as the family; kept for the call sites added in 118.40.116. */
static inline bool p1_host_recognized(const char *build){
    return p1_is_0111(build);
}
static inline bool p1_title(const char *id){
    const char *temp=getenv("DM_TEMP");
    const char *p=temp?strstr(temp,id):NULL;
    return p&&(p[17]=='\0'||p[17]=='/');
}
/* W5: the exact Witcher 3 / stock 0.2.1 path observed in the 06:52 log.
 * Restore native projection and atomic semantics for comparison. The game
 * keeps its own resolution, HDR values and framebuffer compatibility.
 * This is a diagnostic profile, not a proven lighting fix. */
static inline bool mc7_w5_witcher(const char *build){
    const char *opt=getenv("MC7_WITCHER_W5");
    return p1_host_021(build)&&p1_title("/01003D100E9C6000")&&
        (!opt||strcmp(opt,"0"));
}
/* Exact 4.04b pack used in the screen-space pass audit. */
static inline bool mc7_witcher_wide(void){
    const char *id=getenv("PN_BUILD_ID");
    return id&&mc7_w5_witcher(getenv("DM_BUILD_COMMIT"))&&
        !strncasecmp(id,"4bc4a8a814fd46a4831b3aa8e689886b",32);
}
/* W6: reuse tested P66/P40 float controls, only for the observed stock
 * Witcher host. Independent switches remain available for diagnostics. */
static inline bool mc7_w6_witcher(const char *build){
    const char *opt=getenv("MC7_WITCHER_W6");
    return mc7_w5_witcher(build)&&(!opt||strcmp(opt,"0"));
}
/* POSIX-only configuration: shader tests compile in strict ISO C11 and
 * need only the pure title/revision predicate above. */
#if defined(_GNU_SOURCE) || (defined(_POSIX_C_SOURCE) && _POSIX_C_SOURCE >= 200112L)
/* CV2P6: stock 0.2.1 only. Use actual host implementations of async
 * pool return, equality-checked state memoization and parallel deswizzle.
 * Keep synchronization, image quality, game timing and thermal protection.
 * The FC/Sparking logs showed expensive pool give-back; Witcher did not.
 * No legacy command hook or Core v2 ABI assumption. */
/* MC7 b15: driver-owned profile for the actual reviewed 0.2.1 games.
 * Apply before host device initialization; reapply after legacy defaults.
 * Never claim settings already cached by the host can be changed here.
 * Preserve the FC crowd retention safeguard and W3 fence-aware live LRU.
 * No root, clock locks, attachment invalidation or altered game cadence. */
static inline bool mc7_b15_force(const char *build,unsigned avail){
    const bool fc=p1_title("/0100C49025D3E000"),w3=p1_title("/01003D100E9C6000");
    if(!p1_host_021(build)||(!fc&&!w3))return false;
    static const struct {const char *key,*value;} settings[]={
        {"DM_VK_ADPF","1"},{"DM_VK_ADPF_GPU","1"},{"DM_VK_ADPF_PIPELINE","1"},
        {"DM_THERMAL_CAP","1"},{"DM_VK_TEX_SOFT","0"},
        {"DM_VK_TEX_MEMO","1"},{"DM_VK_DRV_MEMO","1"},{"DM_VK_DRV_STAMP","1"},
        {"DM_VK_VIN_SKIP","1"},{"DM_VK_VB_FILTER","1"},{"DM_VK_DYN_FILTER","1"},
        {"DM_VK_PASS_KEEP","1"},{"DM_VK_BAR_KEEP","1"},{"DM_VK_CHUNK_PASS","0"},
        {"DM_VK_RP_AREA","1"},{"DM_VK_POOL_FB","1"},{"DM_VK_TABLE_PREMAKE","1"},
        {"DM_VK_PRUNE_MS","2"},{"DM_VK_IMG_PSI","1"},
        {"DM_VK_PREWARM_OVERLAP","0"},{"DM_VK_PREWARM_MEM_MB","2048"},
        {"DM_VK_UPLOAD_MT","5"},{"DM_VK_UPLOAD_MT_MIN","131072"},
        {"MC7_SHADER_DEEP","0"},{"MC7_SHADER_CACHE","1"},
        {"MC7_SERIAL_DISPATCH","0"},{"MC7_NAN_GUARD","0"}
    };
    bool ok=true;
    for(size_t i=0;i<sizeof(settings)/sizeof(settings[0]);i++)
        if(setenv(settings[i].key,settings[i].value,1))ok=false;
    /* The earlier adaptive FC cache regressed with other changes; do
     * not evict crowd resources merely to improve a free-RAM metric.
     * Real RAM pressure still governs completed bridge scratch resets. */
    if(setenv("DM_VK_IMG_LIMIT_MB",fc?"1600":"0",1))ok=false;
    if(setenv("DM_VK_IMG_RESERVE_MB",fc?"1280":"512",1))ok=false;
    if(setenv("DM_VK_PSO_SLOTS",avail&&avail<2560u?"1":"2",1))ok=false;
    if(setenv("DM_VK_UPLOAD_BATCH_MB",fc||!avail||avail<3584u?"16":"24",1))ok=false;
    if(setenv("DM_VK_UPLOAD_INFLIGHT_MB",fc||!avail||avail<3584u?"32":"48",1))ok=false;
    if(fc){
        if(setenv("DM_VK_GIVEBACK_ASYNC","1",1))ok=false;
        if(setenv("DM_VK_ENC_BATCH","8192",1))ok=false;
        if(setenv("DM_VK_ENC_TAIL","32768",1))ok=false;
        if(setenv("MC7_NAN_HOLD","0",1))ok=false;
        if(setenv("MC7_SHADER_OPT","0",1))ok=false;
    }else{
        if(setenv("DM_VK_IMG_DEAD","0",1))ok=false;
        if(setenv("MC7_SHADER_OPT","1",1))ok=false;
    }
    /* Stable namespace for b14 texture mapping + conservative shader
     * generation, distinct from system/other drivers. Cache header,
     * vendor/device/UUID and shader library validation are host-owned. */
    const char *temp=getenv("DM_TEMP");
    char cache[1024],keys[1024];
    if(!temp||temp[0]!='/')return false;
    int a=snprintf(cache,sizeof(cache),"%s/vk_pipelines-MC7-ID9-b14-fp0.bin",temp);
    int b=snprintf(keys,sizeof(keys),"%s/vk_pipelines.keys",temp);
    if(a<=0||b<=0||(size_t)a>=sizeof(cache)||(size_t)b>=sizeof(keys))return false;
    if(setenv("DM_VK_PCACHE",cache,1)||setenv("DM_VK_PREWARM_FILE",keys,1))ok=false;
    return ok;
}
/* b17: reviewed stock engine permits missing async draws/dispatches.
 * A missing compute write may leave indirect arguments or lighting
 * history stale. Prefer real frame-path pipelines, retaining prewarm
 * and native cache; this may cost first-use compilation time.
 * This is not a guarantee against a GPU fault or a host deadlock. */
static inline bool mc7_b17_sync_pipelines(const char *build){
    if(!p1_host_021(build)||(!p1_title("/0100C49025D3E000")&&
        !p1_title("/01003D100E9C6000")&&!p1_title("/010035F022078000")&&
        !p1_title("/0100F7E00C70E000")&&!p1_title("/0100F2C0115B6000")))return false;
    bool ok=true;
    if(setenv("DM_VK_PSO_ASYNC","0",1))ok=false;
    if(setenv("DM_VK_CS_ASYNC","0",1))ok=false;
    if(setenv("DM_VK_CS_ASYNC_RETYPE","0",1))ok=false;
    return ok;
}
static inline bool mc7_cv6_performance(const char *build){
    if(!p1_host_021(build))return false;
    (void)mc7_b17_sync_pipelines(build);
    const bool fc=p1_title("/0100C49025D3E000");
    const bool db=p1_title("/010035F022078000");
    const bool w3=p1_title("/01003D100E9C6000");
    const bool hog=p1_title("/0100F7E00C70E000");
    if(!fc&&!db&&!w3&&!hog)return false;
    if(fc||db||hog)setenv("DM_VK_GIVEBACK_ASYNC","1",0);
    /* CV2P11: isolate blanket fragment-output zeroing and non-atomic
     * load/op/store emulation. Logs show missing textures independently;
     * these rollbacks are stability experiments, not proven lighting fixes.
     * Preserve the native camera, native resolution and existing fences. */
    if(fc){
        /* P68 was inadvertently disabled with the global output guard.
         * The prior device capture identified NaN bursts in float
         * exposure data. Retain last valid float-target output rather
         * than zeroing ordinary fragment colors. */
        setenv("MC7_NAN_GUARD","0",0);
        setenv("MC7_NAN_HOLD","1",0);
        /* Keep the host's exact first-use texture-table preparation and
         * feedback active. Never eagerly allocate all registered slots. */
        setenv("DM_VK_POOL_FB","1",0);
        setenv("DM_VK_TABLE_PREMAKE","1",0);
        setenv("DM_VK_PRUNE_MS","2",0);
    }
    /* Restore the 118.40.77 light-grid workaround only for Hogwarts.
     * The original split is not universally atomic; the documented
     * light-grid cells have single writers. Do not enable it for FC/DB. */
    if(hog)setenv("MC7_TBUF_ATOMIC","1",1);
    setenv("DM_VK_VIN_SKIP","1",0);
    setenv("DM_VK_VB_FILTER","1",0);
    setenv("DM_VK_DYN_FILTER","1",0);
    setenv("DM_VK_DRV_MEMO","1",0);
    setenv("DM_VK_DRV_STAMP","1",0);
    setenv("DM_VK_TEX_MEMO","1",0);
    setenv("DM_VK_PASS_KEEP","1",0);
    setenv("DM_VK_BAR_KEEP","1",0);
    setenv("DM_VK_CHUNK_PASS","0",0);
    setenv("DM_VK_UPLOAD_MT","5",0);
    setenv("DM_VK_UPLOAD_MT_MIN","131072",0);
    setenv("DM_THERMAL_CAP","1",0);
    /* Do not introduce a global NaN rewrite in Sparking; restore pre-P5
     * floating-point behavior and true atomic operations. The vendor
     * texel-buffer atomic erratum may still be present: not a proven fix.
     * Leave the existing loop guard and fence waits intact. */
    if(db){
        setenv("MC7_NAN_KEEP","0",0);
        setenv("MC7_NAN_BITS","0",0);
        setenv("MC7_TBUF_ATOMIC","0",0);
    }
    return true;
}
static inline bool mc7_w5_witcher_defaults(const char *build){
    if(!mc7_w5_witcher(build))return false;
    /* mc7_display_prepare selects the camera after checking the pack. */
    setenv("MC7_AUTO_20_9","1",1);
    setenv("MC7_UW","0",1);
    setenv("DM_VK_STRETCH","0",1);
    setenv("DM_VK_PICTURE_ASPECT","16:9",1);
    /* The old split is not atomic under concurrent writes. Native may
     * still show the vendor erratum; do not claim the erratum is solved. */
    setenv("MC7_TBUF_ATOMIC","0",1);
    /* Stock host sweep checks holds, ownership and completed fences. */
    /* W3 CV2P10 SIGSEGV immediately followed a 65-image (141 MiB)
     * dead-image sweep. Keep the stock host's other fence-aware pruning
     * and its memory budget. Temporarily retain GPU-written images rather
     * than force this sweep; retention can increase RAM pressure. */
    setenv("DM_VK_IMG_DEAD","0",0);
    /* Retain W12 texture availability while dropping the W9 serialization
     * experiment, forced direct recording and all W10-W14 capture defaults. */
    /* Revert CV2P14 experiment: feedback also stamps live pool
     * images, so zero new images did not mean it was redundant.
     * Return to the CV2P13 texture availability policy. */
    setenv("DM_VK_EAGER_TEX","1",0);
    if(p1_host_021(build))setenv("DM_VK_POOL_FB","1",0);
    setenv("MC7_SERIAL_DISPATCH","0",0);
    if(mc7_w6_witcher(build)){
        setenv("MC7_NAN_KEEP","1",0);
        setenv("MC7_NAN_BITS","1",0);
    }
    const char *boost=getenv("MC7_BOOST");
    if(!boost||strcmp(boost,"0")){
        setenv("DM_VK_ADPF","1",0);
        setenv("DM_VK_ADPF_GPU","1",0);
        setenv("DM_VK_ADPF_SPAN","100",0);
        if(mc7_w6_witcher(build)){
            /* Existing upstream ADPF mechanism, not direct clock control.
             * The governor and thermal protection retain authority. */
            setenv("DM_VK_GPU_FLOOR","100",0);
            setenv("DM_VK_GPU_FLOOR_VIA","adpf",0);
            setenv("DM_VK_GPU_FLOOR_ADPF","1",0);
            setenv("DM_VK_GPU_FLOOR_PERIOD","0",0);
        }
    }
    setenv("DM_THERMAL_CAP","1",0);
    return true;
}
#endif /* POSIX environment mutation */
#define MC7_FC_BUILD_655360 "731ae9feaa0c8856657f5123951cf2d2"
/* Set after the FC27 readiness check verifies the local pack and camera words. */
static atomic_bool mc7_fc27_verified_pack;
static inline bool mc7_fc27_docked_655360(const char *build,const char *pack,const char *mode){
    if((!p1_host_20(build)&&!p1_host_021(build))||!p1_title("/0100C49025D3E000")||(mode&&*mode&&strcmp(mode,"1")))return false;
    if(!pack||!*pack)return atomic_load_explicit(&mc7_fc27_verified_pack,memory_order_relaxed);
    return !strcasecmp(pack,MC7_FC_BUILD_655360)||
        !strcasecmp(pack,MC7_FC_BUILD_655360 "00000000000000000000000000000000");
}
static inline bool p1_new_host(const char *build){
    return !p1_host_021(build)&&(build||p1_mc7_host)&&((build&&!strcmp(build,"e446caefbb24"))||(build&&!strcmp(build,"ee7947e016f6"))||p1_host_recognized(build))&&
        (p1_title("/0100F2C0115B6000")||p1_title("/0100C49025D3E000"));
}
static inline bool p1_reviewed_host(const char *build){
    return (build&&!strcmp(build,"21d8242068b9"))||p1_new_host(build);
}

static inline bool p40_fc_etc_host(const char *build){
    return p1_host_recognized(build)&&p1_title("/0100C49025D3E000");
}
static inline bool p40_totk_upload_host(const char *build){
    return p1_host_recognized(build)&&p1_title("/0100F2C0115B6000");
}
static inline bool p40_hogwarts_host(const char *build){
    return p1_host_recognized(build)&&p1_title("/0100F7E00C70E000");
}
static inline bool p40_frame_host(const char *build){
    return p40_fc_etc_host(build)||p40_totk_upload_host(build)||p40_hogwarts_host(build);
}
/* P63 (118.40.115): titles whose BC textures go to ETC2/EAC on the GPU,
 * Android 17 included: FC 27, TOTK, Hogwarts Legacy and DRAGON BALL Sparking!
 * ZERO. 118.40.117 kept it to the exact 0.1.11; 118.40.118: the family again
 * (0.1.11 and 2.0). 117 on 2.0 without it: 1.6 GiB of images, 2.75 M major
 * faults and frames of 1-2.7 s, against 679 k with it in 116. */
static inline bool p63_etc_title_host(const char *build){
    return p1_is_0111(build)&&(p1_title("/0100C49025D3E000")||p1_title("/0100F2C0115B6000")||
        p1_title("/0100F7E00C70E000")||p1_title("/010035F022078000"));
}
/* P64 (118.40.117): the shader loop guard follows the 0.1.11 profile family
 * (0.1.11 and 2.0), on its own gate (ETC2 above has one too).
 * 118.40.119: not FC 27 by default (MC7_LOOP_GUARD=1 still guards it). It
 * came with 115 against runaway loops FC never showed (no GPU part of
 * seconds, no device loss up to 114), and it puts a counter and a second
 * exit in every loop (584 in 128 modules by the 118 log), in the light,
 * shadow and screen-space loops of the GPU-bound cutscenes too. 114, the
 * user's reference for the players' shadows, had none. */
static inline bool p64_guard_title_host(const char *build){
    return p1_is_0111(build)&&(p1_title("/0100F2C0115B6000")||
        p1_title("/0100F7E00C70E000")||p1_title("/010035F022078000"));
}

/* Native push is an explicit experiment, never a feature fabrication. */
static inline bool p5_push_allowed(const char *build,const char *opt){
    return p1_reviewed_host(build)&&opt&&!strcmp(opt,"1");
}
/* P40: 118.40.22 defaulted native push on for FC 27; the game crashed in
 * libGLES_mali.so (SIGSEGV, read of 0x4) right after the first native push
 * (compute, storage buffers), the third reproduction of the R58/R60 crash.
 * Back to the explicit opt-in for every title. */
static inline bool p40_push_requested(const char *build,const char *opt){
    return p5_push_allowed(build,opt);
}

/* P30: these packages implement their own Mali shadow buffers and BCN
 * decoder. Never route them through the standard NXNative emulation.
 * Match a complete Android process name or its colon-delimited child. */
static inline bool p30_process_matches(const char *name,const char *pkg){
    size_t n=strlen(pkg);
    return name&&!strncmp(name,pkg,n)&&(name[n]=='\0'||name[n]==':');
}
static inline bool p30_mali_package(const char *name){
    return p30_process_matches(name,"dev.nxnative.peanutmali.gpt")||
           p30_process_matches(name,"dev.nxnative.peanutmali.lab")||
           p30_process_matches(name,"dev.nxnative.peanutmali.mc7")||   /* Peanut Mali GPT MC7: the fork's Mali work on Peanuts 0.1.11 */
           (name&&!strncmp(name,"dev.nxnative.peanutmali.",24));
}
static inline bool p30_mc7_package(const char *name){return p30_process_matches(name,"dev.nxnative.peanutmali.mc7");}
static inline bool p30_mali_reviewed(const char *build){
    /* 723fe0b3e8f9: the reviewed lab build; a42f0a17fb1a: v0.3-preview;
     * 89d89b63ae39: v0.4-preview (Peanuts Native 0.1.10 base);
     * 08647d5c / ac0804e0 / d62c93af: MaliPeanutGPT Community Preview 1. */
    return build&&(!strcmp(build,"723fe0b3e8f9")||
                  !strcmp(build,"723fe0b3e8f9f29fbc22143031ea562be8e27860")||
                  !strncmp(build,"a42f0a17fb1a",12)||!strncmp(build,"89d89b63ae39",12)||
                  !strncmp(build,"08647d5c",8)||!strncmp(build,"ac0804e0",8)||
                  !strncmp(build,"d62c93af",8));
}
