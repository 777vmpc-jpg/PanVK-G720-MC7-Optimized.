/* SPDX-License-Identifier: GPL-3.0-or-later
 * P67 (118.40.121): FC 27's native 20:9 camera, as in build 114, on main
 * builds other than 464512b3.
 *
 * Up to 114 FC 27 was drawn wide through the host's aspect plan
 * (DM_ASPECT_PLAN, dm/host/aspect_plan.h): five words of main build 464512b3,
 * the user-verified rows of mc7_fc_native_camera.h. The game then works out
 * its own 3D view for 20:9, so every pass agrees with it, the players'
 * shadows included (the P42 squeeze moves only vertices, and the passes that
 * take a pixel back to the world put the shadows beside the players).
 * Update 655360 (main build 731ae9fe) moved that code, and the host takes
 * rows of the running build only.
 *
 * At the readiness open of the HAL, before the host loads the modules, the
 * pack's main of the build being started is read once and the same code is
 * looked for: at +0x00 the instruction that leaves the picture's ratio in a
 * float register (LDR St,[Xn,#imm] or FDIV Sd: the plan's ratio_fmov), and
 * the float 16/9 built in a register (MOVZ Wd,#0x8e39 then MOVK
 * Wd,#0x3fe3,LSL #16: ratio_movz, ratio_movk) at +0x14 and again at +0x30.
 * First the 464512b3 words themselves, then the same shape with any
 * registers; exactly one place must answer. The rows carry the words read
 * from the file the host loads, and the host checks each one again before it
 * writes anything.
 *
 * MC7_FC_NATIVE_CAMERA=0 turns it off (as for 464512b3); MC7_FC_PACK=<dir>
 * names the pack folder when it is not the app's own. Only the place found
 * and how (offsets, counts) go to the log, no game code.
 */
#pragma once
#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "mc7_fc_native_camera.h"
#include "mc7_p1_host.h"

#define MC7_FCS_TITLE "0100C49025D3E000"
#define MC7_FCS_SPAN 14u          /* words from the ratio to the end of the second 16/9 */
#define MC7_FCS_CHUNK (1u<<20)    /* words read at a time (4 MiB) */
static const unsigned mc7_fcs_pos[5]={0,5,6,12,13};
/* the 464512b3 words (rows of mc7_fc_camera_plan): LDR S10,[X25,#0x70];
 * MOVZ W8,#0x8e39; MOVK W8,#0x3fe3,LSL #16; the same pair again */
static const uint32_t mc7_fcs_old[5]={0xbd40732au,0x5291c728u,0x72a7fc68u,0x5291c728u,0x72a7fc68u};

/* the forms the host's kinds take (aspect_plan.h asp_word) */
static inline bool mc7_fcs_ratio_src(uint32_t x){
    return (x&0xffc00000u)==0xbd400000u||(x&0xffe0fc00u)==0x1e201800u;
}
static inline bool mc7_fcs_movz(uint32_t x){return (x&0x7fffffe0u)==0x5291c720u;}
static inline bool mc7_fcs_movk(uint32_t x){return (x&0x7fffffe0u)==0x72a7fc60u;}
static inline bool mc7_fcs_pair(const uint32_t *w){
    return mc7_fcs_movz(w[0])&&mc7_fcs_movk(w[1])&&(w[0]&31u)==(w[1]&31u);
}

struct mc7_fcs_result {
    unsigned exact,shape;          /* places with the 464512b3 words / with the shape */
    unsigned long long pairs;      /* 16/9 pairs seen, for the log */
    uint64_t exact_at,shape_at;    /* word index of the first of each */
    uint32_t exact_w[5],shape_w[5];
};
/* w[0..nw): words of the file from word number base on; each place starting
 * in it that fits whole is looked at once */
static void mc7_fcs_scan_words(const uint32_t *w,size_t nw,uint64_t base,struct mc7_fcs_result *r){
    if(nw<MC7_FCS_SPAN)return;
    for(size_t i=0;i+MC7_FCS_SPAN<=nw;i++){
        if(!mc7_fcs_movz(w[i+5]))continue;
        if(!mc7_fcs_pair(w+i+5))continue;
        r->pairs++;
        if(!mc7_fcs_pair(w+i+12)||!mc7_fcs_ratio_src(w[i]))continue;
        bool ex=true;
        for(unsigned k=0;k<5;k++)if(w[i+mc7_fcs_pos[k]]!=mc7_fcs_old[k])ex=false;
        if(ex&&!r->exact++){r->exact_at=base+i;for(unsigned k=0;k<5;k++)r->exact_w[k]=w[i+mc7_fcs_pos[k]];}
        if(!r->shape++){r->shape_at=base+i;for(unsigned k=0;k<5;k++)r->shape_w[k]=w[i+mc7_fcs_pos[k]];}
    }
}
/* 1 the 464512b3 words, 2 the same shape, 0 none, -1 more than one place */
static int mc7_fcs_choose(const struct mc7_fcs_result *r,uint64_t *at,uint32_t word[5]){
    if(r->exact==1){*at=r->exact_at;memcpy(word,r->exact_w,sizeof r->exact_w);return 1;}
    if(r->exact>1)return -1;
    if(r->shape==1){*at=r->shape_at;memcpy(word,r->shape_w,sizeof r->shape_w);return 2;}
    return r->shape?-1:0;
}
/* The DM_ASPECT_PLAN rows (aspect_plan.h spec) for the place at word at */
static int mc7_fcs_plan(const char *build,uint64_t at,const uint32_t word[5],char *out,size_t cap){
    static const char *const kind[5]={"ratio_fmov","ratio_movz","ratio_movk","ratio_movz","ratio_movk"};
    size_t k=0;
    for(unsigned i=0;i<5;i++){
        const uint32_t x=word[i];
        const unsigned long long off=(unsigned long long)(at+mc7_fcs_pos[i])*4u;
        int n=snprintf(out+k,cap-k,"%s%s,%s,m0x%llx,%02x%02x%02x%02x",i?";":"",build,kind[i],off,
                       (unsigned)(x&255u),(unsigned)((x>>8)&255u),(unsigned)((x>>16)&255u),(unsigned)(x>>24));
        if(n<0||(size_t)n>=cap-k)return -1;
        k+=(size_t)n;
    }
    return (int)k;
}
static bool mc7_fcs_hex32(const char *s){
    for(unsigned i=0;i<32;i++)if(!s[i]||!strchr("0123456789abcdef",s[i]))return false;
    return true;
}
/* main.fixups.tsv's header: the build the host names main by and where its
 * code ends. 0, or -1 (unreadable, no build of the host's form, no end) */
static int mc7_fcs_fixups(const char *path,char build[33],uint64_t *text_end){
    FILE *f=fopen(path,"re");
    if(!f)return -1;
    char line[256];unsigned got=0;
    build[0]=0;*text_end=0;
    for(int n=0;n<256&&fgets(line,sizeof line,f);n++){
        char key[48],val[96];
        if(line[0]!='#'||sscanf(line,"# %47s %95s",key,val)!=2)continue;
        if(!strcmp(key,"BUILD_ID")&&strlen(val)>=32){memcpy(build,val,32);build[32]=0;got|=1u;}
        else if(!strcmp(key,"TEXT_END")){
            char *e=NULL;errno=0;unsigned long long v=strtoull(val,&e,16);
            if(!errno&&e&&e!=val&&!*e&&v>=MC7_FCS_SPAN*4u){*text_end=v;got|=2u;}
        }
    }
    fclose(f);
    /* the host compares rows by its own build string, lower-case hex only */
    return got==3u&&mc7_fcs_hex32(build)?0:-1;
}
static bool mc7_fcs_pkg_ok(const char *p){
    if(!*p||strstr(p,".."))return false;
    for(;*p;p++)if(!((*p>='a'&&*p<='z')||(*p>='A'&&*p<='Z')||(*p>='0'&&*p<='9')||*p=='.'||*p=='_'))return false;
    return true;
}
/* FC 27's pack folder: MC7_FC_PACK, else the app's packs/<title ID> in its
 * external files folder (AppStorage.pack), else in its internal one. The
 * package and user come from the driver's own folder (DM_VK_DRIVER). */
static int mc7_fcs_pack_dir(char *out,size_t cap){
    const char *e=getenv("MC7_FC_PACK");
    if(e&&*e){int n=snprintf(out,cap,"%s",e);return n>0&&(size_t)n<cap?0:-1;}
    char pkg[128]="dev.nxnative.android.peanuts",p[128];
    unsigned user=(unsigned)(getuid()/100000u),u=0;
    const char *d=getenv("DM_VK_DRIVER");
    if(d){
        if(sscanf(d,"/data/user/%u/%127[^/]",&u,p)==2&&mc7_fcs_pkg_ok(p)){user=u;memcpy(pkg,p,sizeof pkg);}
        else if(sscanf(d,"/data/data/%127[^/]",p)==1&&mc7_fcs_pkg_ok(p)){user=0;memcpy(pkg,p,sizeof pkg);}
    }
    static const char *const fmt[2]={"/storage/emulated/%u/Android/data/%s/files/packs/" MC7_FCS_TITLE,
                                     "/data/user/%u/%s/files/packs/" MC7_FCS_TITLE};
    for(unsigned i=0;i<2;i++){
        char f[512];
        int n=snprintf(out,cap,fmt[i],user,pkg);
        if(n<=0||(size_t)n>=cap)continue;
        n=snprintf(f,sizeof f,"%s/main.fixups.tsv",out);
        if(n>0&&(size_t)n<sizeof f&&!access(f,R_OK))return 0;
    }
    return -1;
}
static int mc7_fcs_read_full(int fd,void *dst,size_t bytes,uint64_t off){
    size_t done=0;
    while(done<bytes){
        ssize_t r=pread(fd,(char *)dst+done,bytes-done,(off_t)(off+done));
        if(r<0&&errno==EINTR)continue;
        if(r<=0)return -1;
        done+=(size_t)r;
    }
    return 0;
}
/* main's code [0, text_end) of the pack file, read in pieces */
static int mc7_fcs_scan_file(const char *path,uint64_t text_end,struct mc7_fcs_result *r,uint64_t *bytes){
    memset(r,0,sizeof *r);*bytes=0;
    int fd=open(path,O_RDONLY|O_CLOEXEC);
    if(fd<0)return -1;
    struct stat st;
    if(fstat(fd,&st)||st.st_size<(off_t)(MC7_FCS_SPAN*4u)){close(fd);return -1;}
    uint64_t len=(uint64_t)st.st_size;
    if(text_end<len)len=text_end;
    const uint64_t words=len/4u;
    uint32_t *buf=malloc((MC7_FCS_CHUNK+MC7_FCS_SPAN)*sizeof(uint32_t));
    if(!buf){close(fd);return -1;}
    size_t have=0;uint64_t base=0,pos=0;int rc=0;
    while(pos<words){
        size_t want=MC7_FCS_CHUNK;
        if(words-pos<want)want=(size_t)(words-pos);
        if(mc7_fcs_read_full(fd,buf+have,want*4u,pos*4u)){rc=-1;break;}
        have+=want;pos+=want;
        mc7_fcs_scan_words(buf,have,base,r);
        const size_t keep=have<MC7_FCS_SPAN-1u?have:MC7_FCS_SPAN-1u;
        memmove(buf,buf+have-keep,keep*sizeof(uint32_t));
        base+=have-keep;have=keep;
    }
    free(buf);close(fd);
    *bytes=pos*4u;
    return rc;
}

struct mc7_fcs_report {
    int status,level;
    unsigned exact,shape;
    unsigned long long pairs,at_bytes,scanned;
    double ms;
    char build[33];
    bool from_profile;
};
/* Peanuts can start from a locally built pack with no PN_BUILD_ID in the
 * readiness environment. Its FC27 settings still supply the known FPS row
 * for 655360. Use it only to select which default pack and build to check. */
static const char *mc7_fcs_build_hint(void){
    const char *id=getenv("PN_BUILD_ID");
    if(id&&*id)return strlen(id)>=32?id:NULL;
    const char *variant=getenv("DM_PATCH_VARIANT");
    if(variant&&*variant)return NULL;
    static const char row[]=MC7_FC_BUILD_655360 ",fps_f64,0xda67198/0x8,2,0,";
    const char *rows=getenv("DM_FPS_LOCK_ROWS");
    while(rows&&*rows){
        if(!strncmp(rows,row,sizeof(row)-1))return MC7_FC_BUILD_655360;
        rows=strchr(rows,';');
        if(rows)rows++;
    }
    return NULL;
}
/* Status: 1 rows found and set; 0 not FC 27's pack build or off; 2 a plan
 * already there kept; -1 late (the modules may be loaded); -2 another
 * picture shape asked; -3 environment failure; -4 no pack folder; -5 the
 * pack is of another build; -6 the camera code is not in it; -7 more than one
 * place; -8 the pack's main unreadable. */
static inline int mc7_fcs_prepare(struct mc7_fcs_report *rep){
    memset(rep,0,sizeof *rep);
    if(!mc7_fc_camera_enabled())return 0;
    const char *b=mc7_fcs_build_hint();
    if(!b||!strncasecmp(b,MC7_FC_CAMERA_BUILD,32))return 0;   /* 464512b3: its own rows */
    const char *pn=getenv("PN_BUILD_ID");
    rep->from_profile=!pn||!*pn;
    char dir[384],path[512];uint64_t text_end=0;
    if(mc7_fcs_pack_dir(dir,sizeof dir))return -4;
    int n=snprintf(path,sizeof path,"%s/main.fixups.tsv",dir);
    if(n<=0||(size_t)n>=sizeof path)return -4;
    if(mc7_fcs_fixups(path,rep->build,&text_end))return -8;
    if(strncasecmp(b,rep->build,32))return -5;       /* another game, or a pack of another version */
    const char *t=getenv("DM_TEMP");
    if(t&&*t)return -1;
    const char *old=getenv("DM_ASPECT_PLAN"),*aspect=getenv("DM_VK_PICTURE_ASPECT");
    if(old&&*old)return 2;
    if(aspect&&*aspect&&strcmp(aspect,"20:9"))return -2;
    n=snprintf(path,sizeof path,"%s/main.patched.bin",dir);
    if(n<=0||(size_t)n>=sizeof path)return -8;
    struct timespec t0,t1;clock_gettime(CLOCK_MONOTONIC,&t0);
    struct mc7_fcs_result r;uint64_t scanned=0;
    const int sr=mc7_fcs_scan_file(path,text_end,&r,&scanned);
    clock_gettime(CLOCK_MONOTONIC,&t1);
    rep->ms=(double)(t1.tv_sec-t0.tv_sec)*1e3+(double)(t1.tv_nsec-t0.tv_nsec)/1e6;
    rep->scanned=scanned;rep->exact=r.exact;rep->shape=r.shape;rep->pairs=r.pairs;
    if(sr)return -8;
    uint64_t at=0;uint32_t word[5];
    rep->level=mc7_fcs_choose(&r,&at,word);
    if(rep->level==0)return -6;
    if(rep->level<0)return -7;
    rep->at_bytes=(unsigned long long)at*4u;
    char plan[512];
    if(mc7_fcs_plan(rep->build,at,word,plan,sizeof plan)<0)return -3;
    /* as mc7_fc_camera_prepare: the aspect first, then the rows; settings
     * the launcher gives are kept, and P42 never squeezes on top */
    const bool had_empty=aspect!=NULL,had_aspect=aspect&&*aspect;
    if(!had_aspect&&setenv("DM_VK_PICTURE_ASPECT","20:9",1))return -3;
    if(setenv("DM_ASPECT_PLAN",plan,1)||setenv("MC7_FC_CAMERA_ROWS",plan,1)){
        unsetenv("DM_ASPECT_PLAN");unsetenv("MC7_FC_CAMERA_ROWS");
        if(!had_aspect){if(had_empty)(void)setenv("DM_VK_PICTURE_ASPECT","",1);else (void)unsetenv("DM_VK_PICTURE_ASPECT");}
        return -3;
    }
    if(setenv("MC7_UW","0",0)||setenv("DM_VK_STRETCH","0",0))return -3;
    if(!strcmp(rep->build,MC7_FC_BUILD_655360))
        atomic_store_explicit(&mc7_fc27_verified_pack,true,memory_order_relaxed);
    return 1;
}
