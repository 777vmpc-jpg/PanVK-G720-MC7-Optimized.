/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "mc7_fc_camera_scan.h"

#define MC7_W3_EU_CAMERA_BUILD "4bc4a8a814fd46a4831b3aa8e689886b"
#define MC7_W3_US_CAMERA_SITE 0x1eb92cu
/* Fl4sh9174/TLin-Y's 4.04b ultrawide and FOV mods for the US standalone
 * edition reference this camera load, the degrees constant and the nearby
 * field-of-view immediate. Report possible matches in the EU build. */
#define MC7_W3_CAMERA_LOAD 0xbd402a68u
#define MC7_W3_DEGREES_180 0x52a86688u

struct mc7_w3_camera_candidate {
    uint32_t site;
    int32_t load_delta;
};
struct mc7_w3_camera_report {
    uint32_t reference,scanned,constants,with_load,with_fov,count;
    struct mc7_w3_camera_candidate candidates[4];
};

static void mc7_w3_camera_scan(const uint32_t *words,size_t count,struct mc7_w3_camera_report *report){
    const size_t fov=0x44/4;
    for(size_t i=6;i+fov<count;i++){
        if(words[i]!=MC7_W3_DEGREES_180)continue;
        report->constants++;
        const bool fmov=(words[i+fov]&0xffe01fffu)==0x1e201004u; /* FMOV S4, #imm */
        if(fmov)report->with_fov++;
        int delta=0;
        for(int j=-6;j<=4;j++){
            if(words[(size_t)((int64_t)i+j)]!=MC7_W3_CAMERA_LOAD)continue;
            delta=j*4;
            break;
        }
        if(!delta)continue;
        report->with_load++;
        if(!fmov)continue;
        if(report->count<sizeof report->candidates/sizeof report->candidates[0])
            report->candidates[report->count]=(struct mc7_w3_camera_candidate){(uint32_t)i*4u,delta};
        report->count++;
    }
}

/* Read the launcher-selected local pack and emit only counts and offsets.
 * -1 missing profile path/unsupported variant; -2 wrong or unreadable pack
 * metadata; -3 unreadable text. Caller opts in before any file is opened. */
static int mc7_w3_camera_probe(struct mc7_w3_camera_report *report){
    static const char suffix[]="/kit/profile.bin";
    const char *profile=getenv("DM_PROFILE_PATH"),*variant=getenv("DM_PATCH_VARIANT");
    const size_t len=profile?strlen(profile):0;
    if((variant&&*variant)||len<sizeof suffix||profile[0]!='/'||
       strcmp(profile+len-(sizeof suffix-1),suffix))return -1;
    const int dir_len=(int)(len-(sizeof suffix-1));
    char path[1024],build[33];
    uint64_t text_end=0;
    int n=snprintf(path,sizeof path,"%.*s/main.fixups.tsv",dir_len,profile);
    if(n<=0||(size_t)n>=sizeof path||mc7_fcs_fixups(path,build,&text_end)||
       strcmp(build,MC7_W3_EU_CAMERA_BUILD))return -2;
    n=snprintf(path,sizeof path,"%.*s/main.patched.bin",dir_len,profile);
    if(n<=0||(size_t)n>=sizeof path)return -3;
    const int fd=open(path,O_RDONLY|O_CLOEXEC);
    if(fd<0)return -3;
    struct stat st;
    if(fstat(fd,&st)||!S_ISREG(st.st_mode)||st.st_size<0||text_end>(uint64_t)st.st_size){
        close(fd);
        return -3;
    }
    /* Inspect the first 8 MiB. The published reference is near 2 MiB. */
    const size_t limit=8u<<20;
    const size_t bytes=(text_end<limit?(size_t)text_end:limit)&~(size_t)3u;
    uint32_t *words=malloc(bytes);
    if(!words){
        close(fd);
        return -3;
    }
    const int result=mc7_fcs_read_full(fd,words,bytes,0);
    close(fd);
    if(!result){
        *report=(struct mc7_w3_camera_report){.reference=MC7_W3_US_CAMERA_SITE,.scanned=(uint32_t)bytes};
        mc7_w3_camera_scan(words,bytes/4,report);
    }
    free(words);
    return result?-3:0;
}
