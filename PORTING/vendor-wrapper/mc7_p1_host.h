#pragma once
#include <stdbool.h>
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
/* The 0.1.11 profile family: 0.1.11 and 2.0. Every gate that meant "0.1.11"
 * (FC 27 camera/20:9 fills, frame and memory profile, upload and ADPF tuning,
 * bindless, shader optimizer, loop guard) now holds for both. ETC2/EAC (P63)
 * is the one exception and stays on the exact 0.1.11 (p1_is_0111_exact). */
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
/* Cherry M9C: ASTC is a lossy color texture route, not a substitute for
 * HDR or data/normal maps. Extend existing tested driver backend to the
 * scoped Native 0.2.1 profiles, only if explicitly selected. */
static inline bool mc7_c347_astc_host(const char *build){
    return (build&&!strcmp(build,"21d8242068b9"))||p1_021_profile(build);
}
/* The Witcher 3 EU 4.04b: identical vendor fault on a geometry/TF draw
 * with the encoder enabled. Isolate command recording without dropping
 * draws or changing the game's shaders. Not a proven crash fix. */
static inline bool mc7_witcher_direct_host(const char *build,const char *pack){
    return p1_host_021(build)&&p1_title("/01003D100E9C6000")&&pack&&
        !strcmp(pack,"4BC4A8A814FD46A4831B3AA8E689886B0104C339000000000000000000000000")&&
        (!getenv("MC7_WITCHER_DIRECT_ENC")||strcmp(getenv("MC7_WITCHER_DIRECT_ENC"),"0"));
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
/* Cherry 347's Mali replay owns shadow copies, integer shader lowering and
 * BC/ASTC conversion. Keep this independent from the old Mali fork profile.
 * Only our standalone app is recognized here; never match arbitrary prefixes. */
static inline bool mc7_cherry_package(const char *name){
    return p30_process_matches(name,"dev.nxnative.android.mc7native");
}
static inline bool mc7_cherry_revision(const char *build){
    return build&&(!strcmp(build,"e378d15adf64")||
        !strcmp(build,"e378d15adf64812f48a5ea4d8fe9a6eaaef5c1b7"));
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
