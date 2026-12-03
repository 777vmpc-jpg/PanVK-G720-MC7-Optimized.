#pragma once
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
/* P25: add the reviewed Peanuts Native 0.1.11 commit 663e598b3c93.
 * Scope new-host features to TOTK and FC; unknown revisions stay off.
 * Compared against e446caefbb24 and checked the documented switches. */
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

/* Native push is an explicit experiment, never a feature fabrication. */
static inline bool p5_push_allowed(const char *build,const char *opt){
    return p1_reviewed_host(build)&&opt&&!strcmp(opt,"1");
}
