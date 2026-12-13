#pragma once
#include <stdbool.h>
#include <strings.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
/* P25: reviewed 0.1.10 and 0.1.11 revisions; unknown hosts retain
 * native fallback. Version-sensitive command rewriting stays gated. */
/* 118.40.50: Peanut Mali GPT MC7 (dev.nxnative.peanutmali.mc7) is Peanuts
 * Native 0.1.11 with MaliPeanutGPT's Mali work: its own build commit counts
 * as 0.1.11 (663e598b3c93) for every reviewed-host gate. Set by the bridge
 * from the process name. */
static bool p1_mc7_host;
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
/* W6: reuse tested P66/P40 float controls, only for the observed stock
 * Witcher host. Independent switches remain available for diagnostics. */
static inline bool mc7_w6_witcher(const char *build){
    const char *opt=getenv("MC7_WITCHER_W6");
    return mc7_w5_witcher(build)&&(!opt||strcmp(opt,"0"));
}
/* W9: REDengine 3 exposure histogram clear/fill ordering, nxnative #3048.
 * Exact stock 0.2.1 Witcher title; the existing Vulkan wrapper orders
 * dispatches without rewriting the game or replacing shader arithmetic. */
static inline bool mc7_w9_witcher(const char *build){
    const char *opt=getenv("MC7_WITCHER_W9");
    return mc7_w5_witcher(build)&&(!opt||strcmp(opt,"0"));
}
/* W10: capture actual lighting inputs, not another visual workaround. */
static inline bool mc7_w10_witcher(const char *build){
    const char *opt=getenv("MC7_WITCHER_W10");
    return mc7_w5_witcher(build)&&(!opt||strcmp(opt,"0"));
}
/* W12: diagnostic A/B of the upstream eager texture fallback. This can
 * retain extra images, so do not enable it for any other title. */
static inline bool mc7_w12_witcher(const char *build){
    const char *opt=getenv("MC7_WITCHER_W12");
    return mc7_w10_witcher(build)&&(!opt||strcmp(opt,"0"));
}
/* W13: host-owned, bounded inspection of histogram storage bindings
 * before recording and after the submission fence. No shader replacement. */
static inline bool mc7_w13_witcher(const char *build){
    const char *opt=getenv("MC7_WITCHER_W13");
    return mc7_w12_witcher(build)&&(!opt||strcmp(opt,"0"));
}
/* W14 combines the upstream diagnostic paths for the exact observed host.
 * No capability spoofing, new shader transforms or global game defaults. */
static inline bool mc7_w14_witcher(const char *build){
    const char *opt=getenv("MC7_WITCHER_W14");
    return mc7_w13_witcher(build)&&(!opt||strcmp(opt,"0"));
}
/* POSIX-only configuration: shader tests compile in strict ISO C11 and
 * need only the pure title/revision predicate above. */
#if defined(_GNU_SOURCE) || (defined(_POSIX_C_SOURCE) && _POSIX_C_SOURCE >= 200112L)
static inline bool mc7_w5_witcher_defaults(const char *build){
    if(!mc7_w5_witcher(build))return false;
    /* Do not apply a second projection to screen-space lighting. */
    setenv("MC7_AUTO_20_9","0",1);
    setenv("MC7_UW","0",1);
    setenv("DM_VK_STRETCH","0",1);
    setenv("DM_VK_PICTURE_ASPECT","16:9",1);
    /* The old split is not atomic under concurrent writes. Native may
     * still show the vendor erratum; do not claim the erratum is solved. */
    setenv("MC7_TBUF_ATOMIC","0",1);
    /* Stock host sweep checks holds, ownership and completed fences. */
    setenv("DM_VK_IMG_DEAD","1",0);
    if(mc7_w6_witcher(build)){
        setenv("MC7_NAN_KEEP","1",0);
        setenv("MC7_NAN_BITS","1",0);
    }
    if(mc7_w9_witcher(build)){
        /* Existing P41 full compute ordering diagnostic. The W7 log has
         * clear 3ef5601ed7a5dc03, fill c03b77306aeca1c0, and reduce
         * f71bce7ec8fe07b7 with only some dispatches ordered.
         * Do not force all graphics pass breaks (W7) or dynamic rendering (W8). */
        setenv("MC7_SERIAL_DISPATCH","1",0);
    }
    if(mc7_w10_witcher(build)){
        /* The W9 full ordering experiment did not repair the picture.
         * Preserve W6 rendering, collect original host modules and real input
         * texture statistics. Push emulation is selected at enumeration. */
        setenv("MC7_SERIAL_DISPATCH","0",1);
        setenv("MC7_SHADER_DUMP","3",1);
        setenv("DM_VK_TEX_STATS","7e064573d2f24090,095c5da84264dd65",1);
        setenv("DM_VK_TEX_STATS_LINES","400",1);
        setenv("DM_VK_TEX_STATS_DRAWS","1",1);
        setenv("DM_VK_ENC","0",1);
        setenv("DM_VK_PUSH_DESC","0",1);
        if(mc7_w12_witcher(build))setenv("DM_VK_EAGER_TEX","1",0);
        if(mc7_w13_witcher(build)){
            /* The W12 texture stats show populated inputs by frame 3048.
             * Use the host's own fence-completion reread, not unsynchronized
             * reads of mapped memory in the Vulkan wrapper. Keep W12 rendering. */
            setenv("DM_VK_SB_PEEK","3ef5601ed7a5dc03,c03b77306aeca1c0,f71bce7ec8fe07b7",0);
            setenv("DM_VK_SB_WATCH","1",0);
            setenv("DM_VK_LOG_FROM","3000",0);
            setenv("DM_VK_LOG_LINES","1600",0);
        }
        if(mc7_w14_witcher(build)){
            /* The host bounds the peek logs and samples one draw per frame.
             * Do not dump arbitrary 64 MiB guest buffers or enable unbounded
             * per-dispatch logging. Scan passes without splitting them. */
            setenv("DM_VK_LOG_FROM","0",1);
            setenv("DM_VK_LOG_LINES","12000",1);
            setenv("DM_VK_SB_PEEK","3ef5601ed7a5dc03,c03b77306aeca1c0,f71bce7ec8fe07b7,7e064573d2f24090,095c5da84264dd65",1);
            setenv("DM_VK_UB_PEEK","f71bce7ec8fe07b7,c03b77306aeca1c0,7e064573d2f24090,095c5da84264dd65",1);
            setenv("DM_VK_TEX_PEEK","7e064573d2f24090,095c5da84264dd65,c03b77306aeca1c0,f71bce7ec8fe07b7",1);
            setenv("DM_VK_TEX_STATS_LINES","2400",1);
            setenv("DM_VK_NANSCAN","1",1);
            setenv("DM_VK_ZEROLOG","512",1);
            setenv("MC7_THERMAL_LOG","1",0);
            /* Full raw-buffer dumps and per-dispatch logs have no suitable
             * small total byte limit in this host. Keep them disabled. */
            unsetenv("DM_VK_PEEK_DUMP");
            setenv("DM_VK_DISPATCH_LOG","0",1);
        }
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
