#pragma once
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
/* P25: reviewed 0.1.10 and 0.1.11 revisions; unknown hosts retain
 * native fallback. Version-sensitive command rewriting stays gated. */
/* 118.40.50: Peanut Mali GPT MC7 (dev.nxnative.peanutmali.mc7) is Peanuts
 * Native 0.1.11 with MaliPeanutGPT's Mali work: its own build commit counts
 * as 0.1.11 (663e598b3c93) for every reviewed-host gate. Set by the bridge
 * from the process name. */
static bool p1_mc7_host;
static inline bool p1_host_021(const char *b){return b&&!strcmp(b,"8d8214e74b60");}
static inline bool p1_host_20(const char *b){return b&&!strcmp(b,"24f42e1b109d");}
static inline bool p1_title(const char *id);
static inline bool p1_021_profile(const char *b){
    return p1_host_021(b)&&(p1_title("/0100C49025D3E000")||p1_title("/0100F2C0115B6000")||
        p1_title("/0100F7E00C70E000")||p1_title("/010035F022078000"));
}
static inline bool mc7_w5_witcher(const char *b){
    const char *opt=getenv("MC7_WITCHER_W5");
    return p1_host_021(b)&&p1_title("/01003D100E9C6000")&&(!opt||strcmp(opt,"0"));
}
#if defined(_GNU_SOURCE) || (defined(_POSIX_C_SOURCE) && _POSIX_C_SOURCE >= 200112L)
static inline bool mc7_114_alt_defaults(const char *b,unsigned available){
    if(!p1_021_profile(b)&&!mc7_w5_witcher(b))return false;
    setenv("DM_VK_PSO_SLOTS",available&&available<2048?"1":"2",0);
    setenv("DM_VK_PREWARM_MEM_MB","2048",0);
    setenv("DM_VK_PSO_PREP_MIN_AVAIL_MB","2048",0);
    setenv("DM_VK_DRV_MEMO","1",0);setenv("DM_VK_DRV_STAMP","1",0);
    setenv("DM_VK_TEX_MEMO","1",0);setenv("DM_VK_VIN_SKIP","1",0);
    setenv("DM_VK_VB_FILTER","1",0);setenv("DM_VK_DYN_FILTER","1",0);
    setenv("DM_VK_BAR_KEEP","1",0);setenv("DM_VK_PASS_KEEP","1",0);
    /* The stock 150-draw split was measured on Adreno. Keep pass-boundary
     * chunking, real barriers and fences, but not intra-pass store/reload. */
    setenv("DM_VK_CHUNK_PASS","0",1);setenv("DM_THERMAL_CAP","1",0);
    /* Mali uses the host's ADPF path, not the KGSL context constraint. */
    setenv("DM_VK_GPU_FLOOR_VIA","adpf",0);
    if(p1_title("/0100C49025D3E000"))setenv("DM_VK_PUSH_DESC","0",1);
    setenv("DM_VK_ADPF","1",0);setenv("DM_VK_ADPF_GPU","1",0);
    setenv("DM_VK_ADPF_SPAN","100",0);
    if(mc7_w5_witcher(b)){
        setenv("MC7_TBUF_ATOMIC","0",1);
        setenv("MC7_SERIAL_DISPATCH","0",0);
        setenv("DM_VK_IMG_DEAD","0",0);
        setenv("DM_VK_EAGER_TEX","1",0);
        setenv("DM_VK_POOL_FB","1",0);
    }
    return true;
}
#endif
static inline bool p1_is_0111(const char *build){
    return (build&&!strcmp(build,"663e598b3c93"))||p1_mc7_host;
}
static inline bool p1_title(const char *id){
    const char *temp=getenv("DM_TEMP");
    const char *p=temp?strstr(temp,id):NULL;
    return p&&(p[17]=='\0'||p[17]=='/');
}
static inline bool p1_new_host(const char *build){
    return (build||p1_mc7_host)&&((build&&!strcmp(build,"e446caefbb24"))||(build&&!strcmp(build,"ee7947e016f6"))||p1_is_0111(build))&&
        (p1_title("/0100F2C0115B6000")||p1_title("/0100C49025D3E000"));
}
static inline bool p1_reviewed_host(const char *build){
    return (build&&!strcmp(build,"21d8242068b9"))||p1_new_host(build);
}

static inline bool p40_fc_etc_host(const char *build){
    return (p1_is_0111(build)||p1_021_profile(build))&&p1_title("/0100C49025D3E000");
}
static inline bool p40_totk_upload_host(const char *build){
    return (p1_is_0111(build)||p1_021_profile(build))&&p1_title("/0100F2C0115B6000");
}
static inline bool p40_hogwarts_host(const char *build){
    return (p1_is_0111(build)||p1_021_profile(build))&&p1_title("/0100F7E00C70E000");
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
