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
#include <strings.h>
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
/* P54: FC ViewDefinition reflection (main+0xd2566c8, field table
 * 0xcca5bd8) identifies DesiredAspectRatio at +0x14 and
 * EnableFixedAspectRatio at +0x24. The default constructor and four
 * default/template paths store halfword 0x0100 at +0x24. Preserve the
 * upper byte (other field) and set just the low boolean. The loader's
 * checked option and aspect plans validate expected bytes before writes.
 * This is a camera candidate, not proof that every scene/HUD uses it. */
#define P54_FC_ASPECT "464512b32a94dd3b6517a5b5d711d0d0,ratio_f32,m0xbf4be34,398ee33f"
#define P54_FC_OPTIONS "464512b32a94dd3b6517a5b5d711d0d0,m0x7e83c8,09208052,29208052;464512b32a94dd3b6517a5b5d711d0d0,m0x70e3c3c,1b208052,3b208052;464512b32a94dd3b6517a5b5d711d0d0,m0x70e3e9c,0b208052,2b208052;464512b32a94dd3b6517a5b5d711d0d0,m0x99fe1c8,08208052,28208052;464512b32a94dd3b6517a5b5d711d0d0,m0x99fe3ec,0a208052,2a208052"
#define P54_HG_ARGS "-ResX=1600 -ResY=720 -ForceRes"
static const char p54_fc_plan[]=
    "DM_OPTION_PATCHES=" P54_FC_OPTIONS "\n"
    "DM_ASPECT_PLAN=" P54_FC_ASPECT "\n"
    "DM_VK_PICTURE_ASPECT=2712:1220\n"
    "DM_VK_STRETCH=0\n"
    "DM_VK_PICTURE_SIZE=100\n"
    "MC7_ULTRAWIDE_COVER=0\n"
    "MC7_ASPECT_SCAN=0\n";
/* P56: reflected ViewDefinition copy helper. Preserve all existing
 * copied fields other than desired aspect and fixed aspect flag.
 * Copy +0x18 and +0x1c as one word pair; reuse the freed instructions.
 * ADRP at 0x99fe22c addresses the existing aspect constant in RO,
 * which the loader's P54 ratio plan changes before guest execution.
 * Does not prove this helper is the live match camera projection. */
#define P56_FC_OPTIONS P54_FC_OPTIONS ";464512b32a94dd3b6517a5b5d711d0d0,m0x99fe1f4,091d40b9,090d40f9;464512b32a94dd3b6517a5b5d711d0d0,m0x99fe1f8,091c00b9,090c00f9;464512b32a94dd3b6517a5b5d711d0d0,m0x99fe21c,001940bd,001140bd;464512b32a94dd3b6517a5b5d711d0d0,m0x99fe220,001800bd,001000bd;464512b32a94dd3b6517a5b5d711d0d0,m0x99fe224,001140bd,29008052;464512b32a94dd3b6517a5b5d711d0d0,m0x99fe228,001000bd,09900039;464512b32a94dd3b6517a5b5d711d0d0,m0x99fe22c,09914039,682a01b0;464512b32a94dd3b6517a5b5d711d0d0,m0x99fe230,09900039,09354eb9;464512b32a94dd3b6517a5b5d711d0d0,m0x99fe234,001540bd,091400b9;464512b32a94dd3b6517a5b5d711d0d0,m0x99fe238,001400bd,1f2003d5"
static const char p56_fc_plan[]=
    "DM_OPTION_PATCHES=" P56_FC_OPTIONS "\n"
    "DM_ASPECT_PLAN=" P54_FC_ASPECT "\n"
    "DM_VK_PICTURE_ASPECT=2712:1220\n"
    "DM_VK_STRETCH=0\n"
    "DM_VK_PICTURE_SIZE=100\n"
    "MC7_ULTRAWIDE_COVER=0\n"
    "MC7_ASPECT_SCAN=0\n";
/* P57: keep the verified loader transaction for comparison, but remove
 * forced presentation shape after loading. Enable the host diagnostic
 * thread at startup. Live probe offsets are NOT persisted: the driver
 * supplies them only with an exact current build ID and pack signatures.
 * No unverified additional projection instructions are changed. */
static const char p57_fc_plan[]=
    "DM_OPTION_PATCHES=" P56_FC_OPTIONS "\n"
    "DM_ASPECT_PLAN=" P54_FC_ASPECT "\n"
    "DM_VK_PICTURE_ASPECT=2712:1220\n"
    "DM_VK_STRETCH=0\n"
    "DM_VK_PICTURE_SIZE=100\n"
    "MC7_ULTRAWIDE_COVER=0\n"
    "MC7_ASPECT_SCAN=0\n"
    "DM_DEVTOOLS=1\n"
    "DM_PROBE_FRAMES=1500-8000\n"
    "DM_PROBE_LIMIT=6\n"
    "MC7_FC_CAMERA_TRACE=1\n";
/* P58: use the original game camera until the CO-OP gameplay path has
 * been observed. No P54/P56 instructions, fake shape or cover. Only the
 * host's existing developer trace service is used, on the exact build. */
static const char p58_fc_plan[]=
    "DM_VK_STRETCH=0\n"
    "DM_VK_PICTURE_SIZE=100\n"
    "MC7_ULTRAWIDE_COVER=0\n"
    "MC7_ASPECT_SCAN=0\n"
    "DM_DEVTOOLS=1\n"
    "DM_PROBE_FRAMES=4500-16000\n"
    "DM_PROBE_LIMIT=4\n"
    "MC7_FC_CAMERA_TRACE=2\n";
/* P59: the runtime-observed gameplay call at 0x5bff1cc is inside
 * the function that constructs and stores projection at 0x5c0130c.
 * Dimensions are converted in the dynamic branch and loaded in two
 * fallback branches. They are subsequently used as -height/width at
 * 0x5c01270, multiplied into the horizontal term at 0x5c0127c.
 * Replace only these inputs by 20 and 9 (not framebuffer allocations).
 * FOV/depth, view transforms, vertical coefficient and all other
 * instructions remain unchanged. The host fits the precompensated
 * 3D frame to the display. 2D HUD and alternate paths need visual
 * validation: this is NOT a claim that all screens are corrected. */
#define P59_FC_OPTIONS "464512b32a94dd3b6517a5b5d711d0d0,m0x5c005dc,09d8215e,0990261e;464512b32a94dd3b6517a5b5d711d0d0,m0x5c005e0,2bd8215e,0b50241e;464512b32a94dd3b6517a5b5d711d0d0,m0x5c005e8,089ea852,0834a852;464512b32a94dd3b6517a5b5d711d0d0,m0x5c005f0,e890a852,0822a852;464512b32a94dd3b6517a5b5d711d0d0,m0x5c005fc,089ea852,0834a852;464512b32a94dd3b6517a5b5d711d0d0,m0x5c00604,e890a852,0822a852"
static const char p59_fc_plan[]=
    "DM_OPTION_PATCHES=" P59_FC_OPTIONS "\n"
    "DM_VK_PICTURE_ASPECT=2712:1220\n"
    "DM_VK_STRETCH=0\n"
    "DM_VK_PICTURE_SIZE=100\n"
    "MC7_ULTRAWIDE_COVER=0\n"
    "MC7_ASPECT_SCAN=0\n"
    "MC7_FC_CAMERA_TRACE=0\n"
    "MC7_FC_PROJECTION=1\n";
/* The constructor at 0x5c32300 assigns vtable 0xc8b2238; the named
 * FifaCamera::GameplayBehavior allocation at 0x5c322c8 calls it.
 * The following entries are in that vtable. Do not assume which one
 * implements CO-OP or which controls projection without runtime hits. */
static bool p58_current_pack_ok(void){
    const char *bid=getenv("PN_BUILD_ID");
    if(!bid||strlen(bid)!=64||strncasecmp(bid,"464512b32a94dd3b6517a5b5d711d0d0",32))return false;
    for(unsigned i=32;i<64;i++)if(bid[i]!='0')return false;
    const char *profile=getenv("DM_PROFILE_PATH");
    if(!profile||profile[0]!='/'||strlen(profile)>=1024)return false;
    char root[1024],path[1200];snprintf(root,sizeof root,"%s",profile);
    p48_parent(root);p48_parent(root);
    if(!p48_join(path,sizeof path,root,"main.patched.bin"))return false;
    int fd=open(path,O_RDONLY|O_CLOEXEC|O_NOFOLLOW);
    if(fd<0)return false;
    static const struct {uint64_t off;uint32_t word;} checks[]={
       {0x5c322c8,0x91217042u},{0x5c32300,0xfc1c0fe8u},
       {0x5c32318,0x90036408u},{0x5c3231c,0x9108e108u},
       {0x5c28e70,0xd102c3ffu},{0x5c2be10,0x6dbd23e9u},
       {0x5c2bf40,0xd10283ffu},{0x1973950,0xd10703ffu}
    };
    bool ok=true;
    for(size_t i=0;i<sizeof checks/sizeof checks[0];i++){
        uint32_t w=0;
        if(pread(fd,&w,4,(off_t)checks[i].off)!=4||w!=checks[i].word){ok=false;break;}
    }
    static const struct {uint64_t off,target;} vt[]={
        {0xc8b2260,0x5c28e70},{0xc8b2270,0x5c2be10},{0xc8b2278,0x5c2bf40}};
    for(size_t i=0;ok&&i<sizeof vt/sizeof vt[0];i++){
        uint64_t w=0;
        if(pread(fd,&w,8,(off_t)vt[i].off)!=8||w!=vt[i].target)ok=false;
    }
    close(fd);return ok;
}
static void p57_camera_trace(void){
    const char *opt=getenv("MC7_FC_CAMERA_TRACE"),*dev=getenv("DM_DEVTOOLS");
    if(!opt||strcmp(opt,"2")||!dev||strcmp(dev,"1"))return;
    if(getenv("DM_PROBE")||getenv("DM_PROBE_LIVE")){
        LOGI("P58 existing user probes retained");return;
    }
    if(!p58_current_pack_ok()){LOGI("P58 camera trace skipped: exact current pack/entry/vtable signatures not verified");return;}
    static atomic_bool once;
    if(atomic_exchange(&once,true))return;
    if(setenv("DM_PROBE_LIVE","5c28e70,5c2be10,5c2bf40,1973950",1)){
        LOGE("P58 cannot set live probe environment");return;
    }
    void (*changed)(void)=(void(*)(void))dlsym(RTLD_DEFAULT,"nxhost_env_changed");
    void *h=NULL;
    if(!changed){
        h=dlopen("libnxhost.so",RTLD_NOW|RTLD_NOLOAD);
        if(h)changed=(void(*)(void))dlsym(h,"nxhost_env_changed");
    }
    if(changed)changed();
    if(h)dlclose(h);
    LOGI("P58 CO-OP gameplay path trace requested: 5c28e70,5c2be10,5c2bf40,1973950; host notify=%s; probe installation and hits must be checked in NXNative report",changed?"yes":"not exported (P57 host polling worked)");
}

/* Hogwarts: command-line resolution parser calls the same helper with
 * ResX= at 0x16156f0 and ResY= at 0x1615748, ForceRes is checked at
 * 0x1615814. Use the host's pre-load game arguments, NOT a global
 * constant patch, and Fit to actual rendered extent. */
static const char p54_hg_plan[]=
    "DM_GAME_ARGS_ADD=" P54_HG_ARGS "\n"
    "DM_VK_STRETCH=0\n"
    "DM_VK_PICTURE_SIZE=100\n"
    "MC7_ULTRAWIDE_COVER=0\n"
    "MC7_ASPECT_SCAN=0\n";
static bool p54_write(int fd,const char *plan){
    size_t pos=0,len=strlen(plan);
    while(pos<len){
        ssize_t n=write(fd,plan+pos,len-pos);
        if(n<0&&errno==EINTR)continue;
        if(n<=0)return false;
        pos+=(size_t)n;
    }
    return fsync(fd)==0;
}
static bool p54_owned(const char *buf,size_t n){
    return (n==sizeof p52_bad_plan-1&&!memcmp(buf,p52_bad_plan,n))||
           (n==sizeof p52_good_plan-1&&!memcmp(buf,p52_good_plan,n))||
           (n==sizeof p53_plan-1&&!memcmp(buf,p53_plan,n))||
           (n==sizeof p54_fc_plan-1&&!memcmp(buf,p54_fc_plan,n))||
           (n==sizeof p56_fc_plan-1&&!memcmp(buf,p56_fc_plan,n))||
           (n==sizeof p57_fc_plan-1&&!memcmp(buf,p57_fc_plan,n))||
           (n==sizeof p58_fc_plan-1&&!memcmp(buf,p58_fc_plan,n));
}
/* Migration is limited to exact previously generated config contents.
 * Never replace a custom env file or an existing unrelated plan. */
static void p52_repair(void){
    static atomic_bool attempted;
    if(atomic_exchange(&attempted,true))return;
    char app[128];mc7_log_app(app,sizeof app);
    if(strcmp(app,"dev.nxnative.android.peanuts_game")&&strcmp(app,"dev.nxnative.android.peanuts")&&strcmp(app,"dev.nxnative.android.peanuts_game_game"))return;
    const char *opt=getenv("MC7_NATIVE_WIDE");
    if(opt&&!strcmp(opt,"0"))return;
    int d=open("/storage/emulated/0/Android/data/dev.nxnative.android.peanuts/files",O_RDONLY|O_DIRECTORY|O_CLOEXEC|O_NOFOLLOW);
    if(d<0){LOGI("P54 recovery folder unavailable errno=%d",errno);return;}
    const char *name="env-0100C49025D3E000.txt";
    int fd=openat(d,name,O_RDONLY|O_CLOEXEC|O_NOFOLLOW);
    if(fd<0){close(d);return;}
    struct stat st;char buf[sizeof p57_fc_plan+1];
    bool match=false;
    if(!fstat(fd,&st)&&S_ISREG(st.st_mode)&&st.st_size>0&&(uint64_t)st.st_size<sizeof buf){
        ssize_t n=read(fd,buf,sizeof buf);
        match=n==st.st_size&&p54_owned(buf,(size_t)n);
    }
    close(fd);
    if(!match){close(d);return;}
    char tmp[80];snprintf(tmp,sizeof tmp,".mc7-p54-%ld.tmp",(long)getpid());
    int out=openat(d,tmp,O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC|O_NOFOLLOW,0644);
    if(out<0){close(d);return;}
    bool ok=p54_write(out,p59_fc_plan);
    if(close(out))ok=false;
    struct stat now;
    if(ok&&(fstatat(d,name,&now,AT_SYMLINK_NOFOLLOW)||now.st_ino!=st.st_ino||now.st_size!=st.st_size||now.st_mtime!=st.st_mtime))ok=false;
    if(ok&&renameat(d,tmp,d,name))ok=false;
    if(!ok)unlinkat(d,tmp,0);
    else {
        int mark=openat(d,"MC7-P54-FC-attempted",O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC|O_NOFOLLOW,0644);
        if(mark>=0)close(mark);
    }
    close(d);
    LOGI("P54 old FC configuration %s; restart the app if already read",ok?"migrated to P59 gameplay projection configuration":"not changed");
}
static bool p54_stage(struct p48_job *j,const char *build,int fd,uint64_t end){
    const char *opt=getenv("MC7_NATIVE_WIDE");
    if(opt&&!strcmp(opt,"0"))return false;
    bool fc=!strcmp(j->id,"0100C49025D3E000")&&!strcmp(build,"464512b32a94dd3b6517a5b5d711d0d0");
    bool hg=!strcmp(j->id,"0100F7E00C70E000")&&!strcmp(build,"0c00fc37b0610fbdb2cf73aed0cc73e7");
    if(!fc&&!hg)return false;
    if((fc&&((getenv("DM_ASPECT_PLAN")&&*getenv("DM_ASPECT_PLAN"))||(getenv("DM_OPTION_PATCHES")&&*getenv("DM_OPTION_PATCHES"))))||
       (hg&&getenv("DM_GAME_ARGS_ADD")&&*getenv("DM_GAME_ARGS_ADD"))){
        LOGI("P54 existing startup plan/arguments retained");return true;
    }
    if(fc){
        static const struct {uint64_t off;uint32_t expected;} rows[]={
            {0x5c005dc,0x5e21d809u},{0x5c005e0,0x5e21d82bu},{0x5c005e8,0x52a89e08u},{0x5c005f0,0x52a890e8u},{0x5c005fc,0x52a89e08u},{0x5c00604,0x52a890e8u},
            {0x5bff1cc,0xd63f0100u},{0x5c01270,0x1e2918c6u},{0x5c0127c,0x1e2608a4u},{0x5c0130c,0xad0a8111u}};
        for(size_t i=0;i<sizeof rows/sizeof rows[0];i++){
            uint32_t old=0;
            if(rows[i].off+4>end||pread(fd,&old,4,(off_t)rows[i].off)!=4||old!=rows[i].expected){
                LOGI("P54 FC expected word mismatch at 0x%llx; no config written",(unsigned long long)rows[i].off);return false;
            }
        }
    }else{
        static const struct {uint64_t off;const char *s;} names[]={
            {0x7af0aad,"ResX="},{0x79f3939,"ResY="},{0x79f393f,"ForceRes"}};
        for(size_t i=0;i<sizeof names/sizeof names[0];i++){
            char b[16];size_t n=strlen(names[i].s)+1;
            if(names[i].off+n>end||pread(fd,b,n,(off_t)names[i].off)!=(ssize_t)n||memcmp(b,names[i].s,n)){
                LOGI("P54 Hogwarts argument signature mismatch; no config written");return false;
            }
        }
    }
    if(j->home[0]!='/')return false;
    int d=open(j->home,O_RDONLY|O_DIRECTORY|O_CLOEXEC|O_NOFOLLOW);
    if(d<0){LOGE("P54 HOME unavailable errno=%d",errno);return false;}
    const char *name=fc?"env-0100C49025D3E000.txt":"env-0100F7E00C70E000.txt";
    const char *marker=fc?"MC7-P54-FC-attempted":"MC7-P54-HG-attempted";
    struct stat st;
    if(!fstatat(d,marker,&st,AT_SYMLINK_NOFOLLOW)){LOGI("P54 already staged once; will not recreate removed settings");close(d);return true;}
    int out=openat(d,name,O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC|O_NOFOLLOW,0644);
    if(out<0){LOGI("P54 existing configuration or storage unavailable; no overwrite errno=%d",errno);close(d);return false;}
    bool ok=p54_write(out,fc?p59_fc_plan:p54_hg_plan);
    if(close(out))ok=false;
    if(!ok){unlinkat(d,name,0);close(d);LOGE("P54 staging failed");return false;}
    int m=openat(d,marker,O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC|O_NOFOLLOW,0644);
    if(m>=0)close(m);
    else LOGI("P54 marker unavailable; disable MC7_NATIVE_WIDE before removing staged config");
    close(d);
    LOGI("P54 %s staged for NEXT startup; experimental; remove %s to revert",fc?"FC gameplay projection candidate":"Hogwarts native resolution arguments",name);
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
    bool staged=p54_stage(j,b,fd,end);
    const char *diag=getenv("MC7_ASPECT_EXPORT");
    if(!diag||strcmp(diag,"1")){
        if(!staged)LOGI("P54 plan not staged; inspect preceding reason");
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
    LOGI("P54 exact-build native wide experiment staging; FC ViewDefinition and Hogwarts engine arguments");
}
