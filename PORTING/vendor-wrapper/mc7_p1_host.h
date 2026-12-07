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
static inline bool p1_is_0111(const char *build){
    return (build&&!strcmp(build,"663e598b3c93"))||p1_mc7_host;
}
static inline bool p1_title(const char *id){
    const char *temp=getenv("DM_TEMP");
    const char *p=temp?strstr(temp,id):NULL;
    return p&&(p[17]=='\0'||p[17]=='/');
}
/* NC14: narrowly enable the independently checked CSF and descriptor
 * optimizations without broadening the reviewed-host compatibility gate. */
static inline bool p46_sparking_host(const char *build){
    const char *off=getenv("MC7_DB_PERF");
    return build&&!strcmp(build,"663e598b3c93")&&
        p1_title("/010035F022078000")&&(!off||strcmp(off,"0"));
}
/* The imported driver directory is named by DriverZip.safe(meta.name).
 * Match the entire basename, not a substring in a parent directory.
 * Only the separate Turbo package can opt into reduced render targets. */
static inline bool p47_sparking_turbo(const char *path){
    if(!path||!*path)return false;
    const char *base=strrchr(path,'/');
    base=base?base+1:path;
    return !strcmp(base,"FC27_NATIVE_CAMERA_P40.87_NC16_TURBO50_ID9");
}
static inline bool p1_new_host(const char *build){
    return (build||p1_mc7_host)&&((build&&!strcmp(build,"e446caefbb24"))||(build&&!strcmp(build,"ee7947e016f6"))||p1_is_0111(build))&&
        (p1_title("/0100F2C0115B6000")||p1_title("/0100C49025D3E000"));
}
static inline bool p1_reviewed_host(const char *build){
    return (build&&!strcmp(build,"21d8242068b9"))||p1_new_host(build);
}

static inline bool p40_fc_etc_host(const char *build){
    return p1_is_0111(build)&&p1_title("/0100C49025D3E000");
}
static inline bool p40_totk_upload_host(const char *build){
    return p1_is_0111(build)&&p1_title("/0100F2C0115B6000");
}
static inline bool p40_hogwarts_host(const char *build){
    return p1_is_0111(build)&&p1_title("/0100F7E00C70E000");
}
static inline bool p40_frame_host(const char *build){
    return p40_fc_etc_host(build)||p40_totk_upload_host(build)||p40_hogwarts_host(build);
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
           p30_process_matches(name,"dev.nxnative.peanutmali.mc7");   /* Peanut Mali GPT MC7: the fork's Mali work on Peanuts 0.1.11 */
}
static inline bool p30_mc7_package(const char *name){return p30_process_matches(name,"dev.nxnative.peanutmali.mc7");}
static inline bool p30_mali_reviewed(const char *build){
    /* 723fe0b3e8f9: the reviewed lab build; a42f0a17fb1a: v0.3-preview;
     * 89d89b63ae39: v0.4-preview (Peanuts Native 0.1.10 base). */
    return build&&(!strcmp(build,"723fe0b3e8f9")||
                  !strcmp(build,"723fe0b3e8f9f29fbc22143031ea562be8e27860")||
                  !strncmp(build,"a42f0a17fb1a",12)||!strncmp(build,"89d89b63ae39",12));
}
