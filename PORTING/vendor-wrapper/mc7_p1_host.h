#pragma once
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
/* P25: reviewed 0.1.10 and 0.1.11 revisions; unknown hosts retain
 * native fallback. Version-sensitive command rewriting stays gated. */
static inline bool p1_title(const char *id){
    const char *temp=getenv("DM_TEMP");
    const char *p=temp?strstr(temp,id):NULL;
    return p&&(p[17]=='\0'||p[17]=='/');
}
static inline bool p1_new_host(const char *build){
    return build&&(!strcmp(build,"e446caefbb24")||!strcmp(build,"ee7947e016f6")||!strcmp(build,"663e598b3c93"))&&
        (p1_title("/0100F2C0115B6000")||p1_title("/0100C49025D3E000"));
}
static inline bool p1_reviewed_host(const char *build){
    return build&&(!strcmp(build,"21d8242068b9")||p1_new_host(build));
}

static inline bool p40_fc_etc_host(const char *build){
    return build&&!strcmp(build,"663e598b3c93")&&p1_title("/0100C49025D3E000");
}
static inline bool p40_totk_upload_host(const char *build){
    return build&&!strcmp(build,"663e598b3c93")&&p1_title("/0100F2C0115B6000");
}
static inline bool p40_hogwarts_host(const char *build){
    return build&&!strcmp(build,"663e598b3c93")&&p1_title("/0100F7E00C70E000");
}
static inline bool p40_frame_host(const char *build){
    return p40_fc_etc_host(build)||p40_totk_upload_host(build)||p40_hogwarts_host(build);
}

/* Native push is an explicit experiment, never a feature fabrication. */
static inline bool p5_push_allowed(const char *build,const char *opt){
    return p1_reviewed_host(build)&&opt&&!strcmp(opt,"1");
}
/* P40: FC 27 on the exact 0.1.11 host left 16 buffer-to-texture copies
 * unmirrored for want of push descriptors. Default on for that title and
 * host only; MC7_NATIVE_PUSH=0 restores the conventional path. Every other
 * title still needs an explicit MC7_NATIVE_PUSH=1 on a reviewed host. */
static inline bool p40_push_requested(const char *build,const char *opt){
    if(opt&&!strcmp(opt,"0"))return false;
    if(!opt&&p40_fc_etc_host(build))return true;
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
           p30_process_matches(name,"dev.nxnative.peanutmali.lab");
}
static inline bool p30_mali_reviewed(const char *build){
    return build&&(!strcmp(build,"723fe0b3e8f9")||
                  !strcmp(build,"723fe0b3e8f9f29fbc22143031ea562be8e27860"));
}
