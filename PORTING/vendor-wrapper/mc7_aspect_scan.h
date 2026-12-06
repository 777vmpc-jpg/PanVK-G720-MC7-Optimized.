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
static const char p52_bad_plan[]=
        "DM_ASPECT_PLAN=464512b32a94dd3b6517a5b5d711d0d0,ratio_f32,m0xbf4be34,3fe38e39\n"
        "DM_VK_PICTURE_ASPECT=2712:1220\n"
        "DM_VK_STRETCH=0\n"
        "DM_VK_PICTURE_SIZE=100\n"
        "MC7_ASPECT_SCAN=0\n";
static const char p52_good_plan[]=
        "DM_ASPECT_PLAN=464512b32a94dd3b6517a5b5d711d0d0,ratio_f32,m0xbf4be34,398ee33f\n"
        "DM_VK_PICTURE_ASPECT=2712:1220\n"
        "DM_VK_STRETCH=0\n"
        "DM_VK_PICTURE_SIZE=100\n"
        "MC7_ASPECT_SCAN=0\n";
/* P53: exact FC output-mode candidates. No global 16:9 float edit.
 * The loader needs a non-16:9 shape to compute widths; once it has run,
 * remove the presentation shape override so Fit uses the actual source.
 * An unchanged 16:9 source must retain bars rather than fake widescreen. */
#define P53_FC_PLAN "464512b32a94dd3b6517a5b5d711d0d0,width_movz,m0x97c2c6c,08a08052;464512b32a94dd3b6517a5b5d711d0d0,width_movz,m0x97c2ce0,08f08052;464512b32a94dd3b6517a5b5d711d0d0,width_u32,m0xbf41cb0,80070000"
static const char p53_plan[]=
    "DM_ASPECT_PLAN=" P53_FC_PLAN "\n"
    "DM_VK_PICTURE_ASPECT=2712:1220\n"
    "DM_VK_STRETCH=0\n"
    "DM_VK_PICTURE_SIZE=100\n"
    "MC7_ASPECT_SCAN=0\n";
/* Repair only the complete, byte-identical config produced by .88.
 * Readiness can load this driver before the host loader parses the plan.
 * Java may already have read the old file; restart once more in that case. */
static void p52_repair(void){
    static atomic_bool attempted;
    if(atomic_exchange(&attempted,true))return;
    char app[128];mc7_log_app(app,sizeof app);
    if(strcmp(app,"dev.nxnative.android.peanuts_game")&&strcmp(app,"dev.nxnative.android.peanuts")&&strcmp(app,"dev.nxnative.android.peanuts_game_game"))return;
    int d=open("/storage/emulated/0/Android/data/dev.nxnative.android.peanuts/files",O_RDONLY|O_DIRECTORY|O_CLOEXEC|O_NOFOLLOW);
    if(d<0){LOGI("P52 recovery folder unavailable errno=%d",errno);return;}
    const char *name="env-0100C49025D3E000.txt";
    int fd=openat(d,name,O_RDONLY|O_CLOEXEC|O_NOFOLLOW);
    if(fd<0){close(d);return;}
    struct stat st;char buf[sizeof p52_good_plan];
    bool match=false;
    if(!fstat(fd,&st)&&S_ISREG(st.st_mode)&&st.st_size==(off_t)(sizeof p52_bad_plan-1)){ssize_t n=read(fd,buf,sizeof buf);match=n==(ssize_t)(sizeof p52_bad_plan-1)&&(!memcmp(buf,p52_bad_plan,sizeof p52_bad_plan-1)||!memcmp(buf,p52_good_plan,sizeof p52_good_plan-1));}
    close(fd);
    if(!match){close(d);return;}
    char tmp[80];snprintf(tmp,sizeof tmp,".mc7-p52-%ld.tmp",(long)getpid());
    int out=openat(d,tmp,O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC|O_NOFOLLOW,0644);
    if(out<0){close(d);return;}
    size_t pos=0;bool ok=true;
    while(pos<sizeof p53_plan-1){ssize_t n=write(out,p53_plan+pos,sizeof p53_plan-1-pos);if(n<0&&errno==EINTR)continue;if(n<=0){ok=false;break;}pos+=(size_t)n;}
    if(ok&&fsync(out))ok=false;
    if(close(out))ok=false;
    struct stat now;
    if(ok&&(fstatat(d,name,&now,AT_SYMLINK_NOFOLLOW)||now.st_ino!=st.st_ino||now.st_size!=st.st_size||now.st_mtime!=st.st_mtime))ok=false;
    if(ok&&renameat(d,tmp,d,name))ok=false;
    if(!ok)unlinkat(d,tmp,0);
    close(d);
    LOGI("P53 old configuration %s; restart the app if the old plan was already read",ok?"migrated to exact output-width candidate":"not changed");
}
/* P51: staged, exact-build FC candidate, read by the launcher BEFORE
 * the loader seals guest code. Never overwrite an existing user config.
 * The game binary remains read-only. No automatic Hogwarts patch. */
static bool p51_fc_plan(struct p48_job *j,const char *build,int fd,uint64_t end){
    const char *opt=getenv("MC7_NATIVE_WIDE");
    if(opt&&!strcmp(opt,"0"))return false;
    if(strcmp(j->id,"0100C49025D3E000")||strcmp(build,"464512b32a94dd3b6517a5b5d711d0d0"))return false;
    if(getenv("DM_ASPECT_PLAN")&&*getenv("DM_ASPECT_PLAN")){LOGI("P51 existing aspect plan active; retained");return true;}
    static const struct {uint64_t off;uint32_t expected;} rows[]={{0x97c2c6c,0x5280a008},{0x97c2ce0,0x5280f008},{0xbf41cb0,1920}};
    for(size_t i=0;i<sizeof rows/sizeof rows[0];i++){
        uint32_t old=0;if(rows[i].off+4>end||pread(fd,&old,4,(off_t)rows[i].off)!=4||old!=rows[i].expected){LOGI("P53 FC output expected word mismatch at 0x%llx; no config written",(unsigned long long)rows[i].off);return false;}
    }
    if(j->home[0]!='/')return false;
    int d=open(j->home,O_RDONLY|O_DIRECTORY|O_CLOEXEC|O_NOFOLLOW);if(d<0){LOGE("P51 HOME unavailable errno=%d",errno);return false;}
    const char *name="env-0100C49025D3E000.txt",*marker="MC7-P51-FC-aspect-attempted";
    struct stat st;
    if(!fstatat(d,marker,&st,AT_SYMLINK_NOFOLLOW)){LOGI("P51 already staged once; will not recreate removed settings");close(d);return true;}
    int out=openat(d,name,O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC|O_NOFOLLOW,0644);
    if(out<0){LOGI("P51 existing configuration or storage unavailable; no overwrite errno=%d",errno);close(d);return false;}
    const char *plan=p53_plan;
    size_t pos=0;bool ok=true;
    while(pos<strlen(plan)){ssize_t n=write(out,plan+pos,strlen(plan)-pos);if(n<0&&errno==EINTR)continue;if(n<=0){ok=false;break;}pos+=(size_t)n;}
    if(ok&&fsync(out))ok=false;
    if(close(out))ok=false;
    if(!ok){unlinkat(d,name,0);close(d);LOGE("P51 staging failed; original files unchanged");return false;}
    int m=openat(d,marker,O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC|O_NOFOLLOW,0644);
    if(m>=0)close(m);
    else LOGI("P51 marker unavailable; disable MC7_NATIVE_WIDE before removing staged config");
    close(d);
    LOGI("P53 FC output-width candidate staged for NEXT startup; experimental, camera/HUD not yet verified; remove env-0100C49025D3E000.txt to revert");
    return true;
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
    /* P51 uses the already verified on-disk word, not a guessed memory patch.
     * Only diagnostic mode explicitly requested repeats the large scan/export. */
    bool staged=p51_fc_plan(j,b,fd,end);
    const char *diag=getenv("MC7_ASPECT_EXPORT");
    if(!diag||strcmp(diag,"1")){
        if(strcmp(j->id,"0100C49025D3E000"))LOGI("P51 Hogwarts aspect constant shared; no unsafe global patch staged");
        else if(!staged)LOGI("P51 FC plan not staged; inspect preceding reason");
        close(fd);j->found++;return true;
    }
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
    LOGI("P51 native aspect staging started; FC exact build only, Hogwarts remains unchanged");
}
