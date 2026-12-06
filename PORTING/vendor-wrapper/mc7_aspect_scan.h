/* P48: read-only aspect discovery for the two reviewed game builds.
 * No guest memory patching, no root, no network. P50 local file export.
 * Scan only main.patched.bin next to matching main.fixups.tsv, with
 * bounded directory traversal and small, bounded log records. */
#pragma once
#include <dirent.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <stdint.h>
#include <ctype.h>
#include "mc7_aspect_export.h"
struct p48_job {char id[17],home[1024],romfs[1024],profile[1024];unsigned dirs,found;};
static bool p48_join(char *out,size_t cap,const char *a,const char *b){
    int n=snprintf(out,cap,"%s/%s",a,b);return n>0&&(size_t)n<cap;
}
static void p48_parent(char *s){char *p=strrchr(s,'/');if(p&&p!=s)*p=0;else s[0]=0;}
static bool p48_build(const char *id,const char *b){
    if(!strcmp(id,"0100C49025D3E000"))return !strcmp(b,"570dc9f1750fa7ea9df20b95b482d039")||!strcmp(b,"464512b32a94dd3b6517a5b5d711d0d0");
    return !strcmp(b,"0c00fc37b0610fbdb2cf73aed0cc73e7")||!strcmp(b,"70658a5c238d69c24698fded6a34efa6");
}
/* Distinguish float constants from compiler magic integer divisors.
 * Scan data independently of text budget; report only adjacent MOVZ/MOVK
 * pairs actually constructing a known aspect or reciprocal. */
static bool p49_float(uint32_t w){
    return w==0x3fe38e39u||w==0x3fe38e38u||w==0x3f100000u;
}
static bool p49_pair(uint32_t a,uint32_t b){
    if((a&0xff800000u)!=0x52800000u||(b&0xffe00000u)!=0x72a00000u||(a&31)!=(b&31))return false;
    return p49_float(((a>>5)&65535u)|(((b>>5)&65535u)<<16));
}
static void p48_context(int fd,uint64_t off,uint64_t end,const char *b,const char *kind){
    uint64_t start=off>=24?off-24:0;
    uint32_t w[13]={0};size_t want=sizeof w;
    if(end-start<want)want=(size_t)(end-start);
    ssize_t got=pread(fd,w,want,(off_t)start);if(got<4)return;
    char buf[180];size_t used=0;
    for(size_t k=0;k<(size_t)got/4;k++){int n=snprintf(buf+used,sizeof buf-used,"%s%08x",k?",":"",w[k]);if(n<0||(size_t)n>=sizeof buf-used)break;used+=(size_t)n;}
    LOGI("P48 aspect candidate build=%s kind=%s off=0x%llx context_start=0x%llx words=%s",b,kind,(unsigned long long)off,(unsigned long long)start,buf);
}
static bool p48_scan(struct p48_job *j,const char *dir){
    char path[1200],b[40]="";uint64_t text=0,ro=0,data=0,fl=0;
    if(!p48_join(path,sizeof path,dir,"main.fixups.tsv"))return false;
    int md=open(path,O_RDONLY|O_CLOEXEC|O_NOFOLLOW);if(md<0)return false;
    struct stat st;if(fstat(md,&st)||!S_ISREG(st.st_mode)){close(md);return false;}
    FILE *f=fdopen(md,"r");if(!f){close(md);return false;}
    char line[256];for(unsigned i=0;i<512&&fgets(line,sizeof line,f);i++){
        unsigned long long v=0;
        if(sscanf(line,"# BUILD_ID %32[0-9a-f]",b)==1)continue;
        if(sscanf(line,"# TEXT_END %llx",&v)==1)text=v;
        else if(sscanf(line,"# RO_OFF %llx",&v)==1)ro=v;
        else if(sscanf(line,"# DATA_OFF %llx",&v)==1)data=v;
        else if(sscanf(line,"# FILE_IMAGE_LEN %llx",&v)==1)fl=v;
    }
    fclose(f);
    if(strlen(b)!=32||!p48_build(j->id,b)||!text)return false;
    if(!p48_join(path,sizeof path,dir,"main.patched.bin"))return false;
    int fd=open(path,O_RDONLY|O_CLOEXEC|O_NOFOLLOW);if(fd<0)return false;
    if(fstat(fd,&st)||!S_ISREG(st.st_mode)||st.st_size<4||st.st_size>(off_t)(512u<<20)){close(fd);return false;}
    uint64_t end=(uint64_t)st.st_size;if(fl&&fl<end)end=fl;if(data>text&&data<end)end=data;
    if(text>end){close(fd);return false;}
    LOGI("P48 aspect module title=%s build=%s text=0x%llx ro=0x%llx data=0x%llx scan_end=0x%llx",j->id,b,(unsigned long long)text,(unsigned long long)ro,(unsigned long long)data,(unsigned long long)end);
    uint32_t *buf=malloc(65536);if(!buf){close(fd);return false;}
    uint64_t off=0;unsigned hits=0,printed=0,pairs=0,pair_printed=0,th=0,tp=0;uint32_t prev=0;
    uint64_t refs[256];unsigned nr=0;
    while(off+4<=end){
        size_t want=end-off<65536?(size_t)(end-off):65536;
        ssize_t n=pread(fd,buf,want,(off_t)off);if(n<4)break;
        for(size_t k=0;k<(size_t)n/4;k++){
            uint64_t pos=off+k*4;uint32_t w=buf[k];
            if(pos>=text&&p49_float(w)){hits++;if(printed<256){p48_context(fd,pos,end,b,"ro_float");printed++;if(nr<256)refs[nr++]=pos;}}
            if(pos>=4&&pos<text&&p49_pair(prev,w)){th++;if(tp<128){p48_context(fd,pos-4,end,b,"text_float_pair");tp++;}}
            if(pos>=text&&((prev==0x1c71c71cu&&w==0x3ffc71c7u)||(prev==0&&w==0x3fe20000u))){
                hits++;if(printed<256){p48_context(fd,pos-4,end,b,"ro_double");printed++;}
            }
            if(pos>=4&&((prev==1920&&w==1080)||(prev==1280&&w==720)||(prev==1600&&w==900))){
                pairs++;if(pair_printed<96){p48_context(fd,pos-4,end,b,"size_pair");pair_printed++;}
            }
            prev=w;
        }
        off+=(uint64_t)n&~UINT64_C(3);
    }
    /* Direct PC-relative float loads provide stronger evidence than a raw
     * constant. Search only code, with a sorted list of reported RO offsets. */
    unsigned xhits=0,xprinted=0;
    for(uint64_t p=0;nr&&p+4<=text;){
        size_t want=text-p<65536?(size_t)(text-p):65536;
        ssize_t n=pread(fd,buf,want,(off_t)p);if(n<4)break;
        for(size_t k=0;k<(size_t)n/4;k++){
            uint32_t w=buf[k];uint64_t at=p+k*4;
            if((w&0xff000000u)!=0x1c000000u)continue; /* LDR St, literal */
            int64_t imm=(int64_t)((w>>5)&0x7ffffu);if(imm&0x40000)imm-=0x80000;
            int64_t target=(int64_t)at+4*imm;if(target<0)continue;
            unsigned lo=0,hi=nr;while(lo<hi){unsigned mid=lo+(hi-lo)/2;if(refs[mid]<(uint64_t)target)lo=mid+1;else hi=mid;}
            if(lo<nr&&refs[lo]==(uint64_t)target){xhits++;if(xprinted<128){LOGI("P49 literal float xref target=0x%llx",(unsigned long long)target);p48_context(fd,at,text,b,"ldr_float_xref");xprinted++;}}
        }
        p+=(uint64_t)n&~UINT64_C(3);
    }
    LOGI("P49 literal xrefs hits=%u printed=%u",xhits,xprinted);
    free(buf);
    p50_export(j->id,b,dir,fd);
    close(fd);
    LOGI("P49 aspect scan done build=%s scanned=%llu bytes ro_hits=%u printed=%u text_pairs=%u printed=%u size_pairs=%u printed=%u (candidates only, no patch applied)",b,(unsigned long long)off,hits,printed,th,tp,pairs,pair_printed);
    j->found++;return true;
}
static bool p48_skip(const char *n){
    return n[0]=='.'||!strcmp(n,"MC7-Aspect")||!strcmp(n,"Android")||!strcmp(n,"DCIM")||!strcmp(n,"Pictures")||!strcmp(n,"Movies")||!strcmp(n,"Music")||!strcmp(n,"save")||!strcmp(n,"saves")||!strcmp(n,"romfs")||!strcmp(n,"RomFS")||!strcmp(n,"Data")||!strcmp(n,"Patch")||!strcmp(n,"temp")||!strcmp(n,"cache");
}
static void p48_walk(struct p48_job *j,const char *dir,unsigned depth){
    if(!dir||dir[0]!='/'||j->dirs>=1500||j->found>=1)return;
    j->dirs++;
    if(p48_scan(j,dir)||!depth)return;
    DIR *d=opendir(dir);if(!d)return;
    struct dirent *e;char path[1200];
    while(j->dirs<1500&&!j->found&&(e=readdir(d))){
        if(p48_skip(e->d_name)||!p48_join(path,sizeof path,dir,e->d_name))continue;
        struct stat st;if(lstat(path,&st)||!S_ISDIR(st.st_mode))continue;
        p48_walk(j,path,depth-1);
    }
    closedir(d);
}
static void p48_near(struct p48_job *j,const char *root){
    if(!root||root[0]!='/'||j->found)return;
    char sub[64],p[1200];snprintf(sub,sizeof sub,"%s-work",j->id);
    if(p48_join(p,sizeof p,root,sub))p48_walk(j,p,4);
    if(!j->found)p48_walk(j,root,2);
}
static void *p48_worker(void *arg){
    struct p48_job *j=arg;
    (void)setpriority(PRIO_PROCESS,0,10);
    if(j->profile[0]=='/'){p48_parent(j->profile);p48_walk(j,j->profile,2);}
    if(j->romfs[0]=='/'){
        /* NUP selectors follow the container path; try its parent too. */
        char *colon=strchr(j->romfs,':');if(colon)*colon=0;
        p48_parent(j->romfs);p48_near(j,j->romfs);p48_parent(j->romfs);p48_near(j,j->romfs);
    }
    p48_near(j,j->home);
    if(!j->found)p48_walk(j,"/storage/emulated/0/Download",5);
    if(!j->found)p48_walk(j,"/storage/emulated/0",4);
    LOGI("P48 aspect collection %s title=%s dirs=%u modules=%u",j->found?"COMPLETE":"NOT_FOUND (pack unavailable or outside accessible search roots)",j->id,j->dirs,j->found);
    free(j);return NULL;
}
static void p48_start(const char *build){
    const char *opt=getenv("MC7_ASPECT_SCAN");if(opt&&!strcmp(opt,"0"))return;
    bool fc=p40_fc_etc_host(build),hg=p40_hogwarts_host(build);
    if(!fc&&!hg)return;
    static atomic_bool started;
    bool expected=false;if(!atomic_compare_exchange_strong(&started,&expected,true))return;
    struct p48_job *j=calloc(1,sizeof *j);if(!j){atomic_store(&started,false);return;}
    snprintf(j->id,sizeof j->id,"%s",fc?"0100C49025D3E000":"0100F7E00C70E000");
    const char *home=getenv("HOME"),*romfs=getenv("DM_ROMFS"),*profile=getenv("DM_PROFILE_PATH");
    if(home)snprintf(j->home,sizeof j->home,"%s",home);
    if(profile)snprintf(j->profile,sizeof j->profile,"%s",profile);
    if(romfs){
        if(!strncmp(romfs,"fd:",3)){unsigned n;if(sscanf(romfs+3,"%u",&n)==1){char fdpath[64];snprintf(fdpath,sizeof fdpath,"/proc/self/fd/%u",n);ssize_t len=readlink(fdpath,j->romfs,sizeof j->romfs-1);if(len>0)j->romfs[len]=0;}}
        else snprintf(j->romfs,sizeof j->romfs,"%s",romfs);
    }
    pthread_t t;int r=pthread_create(&t,NULL,p48_worker,j);
    if(r){free(j);atomic_store(&started,false);LOGE("P48 collection worker failed: %d",r);return;}
    pthread_detach(t);
    LOGI("P50 aspect scan and local export started; check Download/MC7-Aspect and P50 export status");
}
