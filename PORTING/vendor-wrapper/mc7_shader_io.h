/* SPDX-License-Identifier: GPL-3.0-or-later
 * P40: shader dump and patch loading in the driver (118.40.38; title-aware since 118.40.39).
 *   Download/MC7/patches/<hash>.spv   loaded in place of a module whose
 *                                     SPIR-V hashes to <hash> (any title)
 *   Download/MC7/dump/<hash>.spv      every vertex/fragment module, when
 *                                     dumping is on (Hogwarts by default
 *                                     in this build; MC7_SHADER_DUMP=0 off)
 *   Download/MC7/pipelines.txt        "v=<hash> f=<hash> fmt=<VkFormat,...>"
 *                                     per graphics pipeline, to find the
 *                                     module of a pass the host names
 * <hash> is FNV-1a 64 of the module's bytes, 16 hex digits.
 */
#pragma once
#include <fcntl.h>
#include <sys/stat.h>

#define MC7_IO_DIR "/storage/emulated/0/Download/MC7"
static uint64_t mc7_spv_hash(const uint32_t *w,size_t bytes){
    const unsigned char *p=(const unsigned char *)w;uint64_t h=1469598103934665603ull;
    for(size_t i=0;i<bytes;i++){h^=p[i];h*=1099511628211ull;}
    return h;
}
static pthread_mutex_t mc7_io_mu=PTHREAD_MUTEX_INITIALIZER;
struct mc7_mod_entry { VkShaderModule m; uint64_t h; struct mc7_mod_entry *next; };
static struct mc7_mod_entry *mc7_mod_map[512];
static atomic_int mc7_io_state=-1;   /* bit0 dump on, bit1 patches dir present */
static atomic_uint mc7_dumped,mc7_patched,mc7_pipes_logged;

static int mc7_io_init(void){
    int s=atomic_load(&mc7_io_state);
    if(s>=0)return s;
    s=0;
    const char *d=getenv("MC7_SHADER_DUMP");
    /* The startup probe device comes before the host names the title
     * (DM_TEMP): decide only once it has, so the game's modules count. */
    bool dump=d&&strcmp(d,"0")!=0;   /* 118.40.43: opt-in (MC7_SHADER_DUMP=1) */
    if(dump){mkdir(MC7_IO_DIR,0775);mkdir(MC7_IO_DIR "/dump",0775);
        struct stat st;if(!stat(MC7_IO_DIR "/dump",&st)&&S_ISDIR(st.st_mode))s|=1;
        if(!strcmp(d,"2"))s|=4;
        if(!strcmp(d,"3"))s|=8;}   /* 118.40.59: MC7_SHADER_DUMP=2 dumps compute modules only */
    struct stat ps;if(!mc7_w10_witcher(getenv("DM_BUILD_COMMIT"))&&!stat(MC7_IO_DIR "/patches",&ps)&&S_ISDIR(ps.st_mode))s|=2;
    atomic_store(&mc7_io_state,s);
    LOGI("P40 shader io: dump=%d%s patches=%d (%s; MC7_SHADER_DUMP=0/1, 2 compute only)",s&1,(s&8)?" vertex+fragment+compute":(s&4)?" compute":"",(s>>1)&1,MC7_IO_DIR);
    return s;
}
static int mc7_spv_stage(const uint32_t *w,size_t n){
    for(size_t i=5;i<n;){uint32_t wc=w[i]>>16,op=w[i]&65535u;
        if(!wc||wc>n-i)return -1;
        if(op==15&&wc>=3)return (int)w[i+1];   /* 0 vertex, 4 fragment, 5 compute */
        i+=wc;}
    return -1;
}
/* A patch for this hash, malloc'd (bytes in *size), or NULL. */
static uint32_t *mc7_patch_load(uint64_t h,size_t *size){
    char path[160];snprintf(path,sizeof(path),MC7_IO_DIR "/patches/%016llx.spv",(unsigned long long)h);
    int fd=open(path,O_RDONLY|O_CLOEXEC);if(fd<0)return NULL;
    struct stat st;uint32_t *b=NULL;
    if(!fstat(fd,&st)&&st.st_size>=20&&st.st_size<=(16<<20)&&!(st.st_size%4)&&(b=malloc(st.st_size))){
        ssize_t got=read(fd,b,st.st_size);
        if(got!=st.st_size||b[0]!=0x07230203u){free(b);b=NULL;}
        else *size=(size_t)st.st_size;
    }
    close(fd);return b;
}
/* W14: bounded per-process capture. Deduplicate files by content hash,
 * preserve the original modules separately from vendor-accepted modules. */
static size_t w14_dump_bytes;
static unsigned w14_dump_files;
static void mc7_w14_dump(uint64_t h,const uint32_t *w,size_t bytes,bool accepted){
    if(!w||bytes<20||bytes>(8u<<20)||bytes%4)return;
    char path[256];
    snprintf(path,sizeof(path),MC7_IO_DIR "/W14/%s/%016llx.spv",accepted?"accepted":"input",(unsigned long long)h);
    pthread_mutex_lock(&mc7_io_mu);
    if(w14_dump_files>=12000||bytes>(128u<<20)-w14_dump_bytes){
        pthread_mutex_unlock(&mc7_io_mu);return;
    }
    (void)mkdir(MC7_IO_DIR,0775);
    (void)mkdir(MC7_IO_DIR "/W14",0775);
    (void)mkdir(MC7_IO_DIR "/W14/input",0775);
    (void)mkdir(MC7_IO_DIR "/W14/accepted",0775);
    int fd=open(path,O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC|O_NOFOLLOW,0664);
    if(fd>=0){
        size_t pos=0;
        while(pos<bytes){
            ssize_t n=write(fd,(const unsigned char *)w+pos,bytes-pos);
            if(n<0&&errno==EINTR)continue;
            if(n<=0)break;
            pos+=(size_t)n;
        }
        close(fd);
        if(pos==bytes){w14_dump_bytes+=bytes;w14_dump_files++;}
        else (void)unlink(path);
    }
    pthread_mutex_unlock(&mc7_io_mu);
}
static _Thread_local uint64_t mc7_w14_input_hash;
static void mc7_w14_accepted(const VkShaderModuleCreateInfo *ci,VkResult r){
    if(r!=VK_SUCCESS||!ci||!ci->pCode||ci->codeSize<20||
       ci->codeSize%4||!mc7_w14_witcher(getenv("DM_BUILD_COMMIT")))return;
    uint64_t h=mc7_spv_hash(ci->pCode,ci->codeSize);
    mc7_w14_dump(h,ci->pCode,ci->codeSize,true);
    if(h!=mc7_w14_input_hash&&mc7_w14_input_hash){
        static atomic_uint count;
        if(atomic_fetch_add(&count,1)<2048)
            LOGI("W14 module input=%016llx accepted=%016llx bytes=%zu",
                (unsigned long long)mc7_w14_input_hash,(unsigned long long)h,ci->codeSize);
    }
}
static void mc7_dump_module(uint64_t h,const uint32_t *w,size_t bytes){
    if(mc7_w14_witcher(getenv("DM_BUILD_COMMIT"))){mc7_w14_dump(h,w,bytes,false);return;}
    if(atomic_load(&mc7_dumped)>=12000)return;
    char path[160];snprintf(path,sizeof(path),MC7_IO_DIR "/dump/%016llx.spv",(unsigned long long)h);
    int fd=open(path,O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC,0664);if(fd<0)return;
    ssize_t r=write(fd,w,bytes);(void)r;close(fd);
    atomic_fetch_add(&mc7_dumped,1);
}
static void mc7_mod_remember(VkShaderModule m,uint64_t h){
    struct mc7_mod_entry *e=malloc(sizeof(*e));if(!e)return;
    e->m=m;e->h=h;unsigned k=(unsigned)(((uintptr_t)m^((uintptr_t)m>>9))&511u);
    pthread_mutex_lock(&mc7_io_mu);e->next=mc7_mod_map[k];mc7_mod_map[k]=e;pthread_mutex_unlock(&mc7_io_mu);
}
static uint64_t mc7_mod_hash(VkShaderModule m){
    uint64_t h=0;unsigned k=(unsigned)(((uintptr_t)m^((uintptr_t)m>>9))&511u);
    pthread_mutex_lock(&mc7_io_mu);
    for(struct mc7_mod_entry *e=mc7_mod_map[k];e;e=e->next)if(e->m==m){h=e->h;break;}
    pthread_mutex_unlock(&mc7_io_mu);return h;
}
static void mc7_mod_forget(VkShaderModule m){
    unsigned k=(unsigned)(((uintptr_t)m^((uintptr_t)m>>9))&511u);
    pthread_mutex_lock(&mc7_io_mu);
    struct mc7_mod_entry **p=&mc7_mod_map[k];while(*p&&(*p)->m!=m)p=&(*p)->next;
    if(*p){struct mc7_mod_entry *e=*p;*p=e->next;free(e);}
    pthread_mutex_unlock(&mc7_io_mu);
}
/* P41: Hogwarts' volumetric fog light scattering. These 16 compute variants
 * (4x4x4, two RGBA16F 28x16x64 volumes) leave square light and shadow
 * blocks of about 46x45 px on this GPU that turn with the camera; without
 * them the shadows and local lights are right (fog in-scattering and light
 * shafts are lost). 118.40.65 made them no-ops, which left the volumes with
 * stale memory: a black cloud with a blue edge in the sky. Since 118.40.66
 * they write zero (mc7_hl_fog_zero.h), which brought the blocks back: the
 * writes themselves are the trigger. Since 118.40.67 the originals are kept
 * (with MC7_3D_PAD on); MC7_HOGWARTS_FOG=2 no-ops, 3 zero writes. */
#include "mc7_hl_fog_zero.h"
/* #version 450, local_size 4x4x4, void main(){} (glslang, SPIR-V 1.3) */
static const uint32_t mc7_nop_cs444[]={
    0x07230203,0x00010300,0x0008000b,0x0000000a,0x00000000,0x00020011,0x00000001,
    0x0006000b,0x00000001,0x4c534c47,0x6474732e,0x3035342e,0x00000000,0x0003000e,
    0x00000000,0x00000001,0x0005000f,0x00000005,0x00000004,0x6e69616d,0x00000000,
    0x00060010,0x00000004,0x00000011,0x00000004,0x00000004,0x00000004,0x00030003,
    0x00000002,0x000001c2,0x00040005,0x00000004,0x6e69616d,0x00000000,0x00040047,
    0x00000009,0x0000000b,0x00000019,0x00020013,0x00000002,0x00030021,0x00000003,
    0x00000002,0x00040015,0x00000006,0x00000020,0x00000000,0x00040017,0x00000007,
    0x00000006,0x00000003,0x0004002b,0x00000006,0x00000008,0x00000004,0x0006002c,
    0x00000007,0x00000009,0x00000008,0x00000008,0x00000008,0x00050036,0x00000002,
    0x00000004,0x00000000,0x00000003,0x000200f8,0x00000005,0x000100fd,0x00010038,
};
static int mc7_hl_fog_mode(void){   /* 0 keep, 1 zero, 2 no-op */
    static atomic_int mode=-1;int v=atomic_load(&mode);
    if(v>=0)return v;
    const char *e=getenv("MC7_HOGWARTS_FOG");
    v=!p40_hogwarts_host(getenv("DM_BUILD_COMMIT"))||!e?0:!strcmp(e,"2")?2:!strcmp(e,"3")?1:0;
    atomic_store(&mode,v);
    LOGI("P41 Hogwarts volumetric fog shaders: %s (MC7_HOGWARTS_FOG=2 no-ops, 3 zero writes)",v==1?"write zero":v==2?"no-ops":"kept");
    return v;
}
static uint32_t *mc7_hl_fog_nop(uint64_t h,size_t *size){
    int i=0;while(i<16&&mc7_hl_fog_mods[i].h!=h)i++;
    if(i==16)return NULL;
    int mode=mc7_hl_fog_mode();if(!mode)return NULL;
    const uint32_t *w=mode==1?mc7_hl_fog_mods[i].w:mc7_nop_cs444;
    size_t n=mode==1?mc7_hl_fog_mods[i].bytes:sizeof(mc7_nop_cs444);
    uint32_t *b=malloc(n);if(!b)return NULL;
    memcpy(b,w,n);*size=n;
    static atomic_uint cnt;unsigned k=atomic_fetch_add(&cnt,1)+1;
    if(k<=16)LOGI("P41 Hogwarts fog shader %016llx replaced (%s, %u)",(unsigned long long)h,mode==1?"zero":"no-op",k);
    return b;
}
/* Called before vkCreateShaderModule: may replace the code (returns a
 * malloc'd module the caller frees) and dumps; *hash gets the original's. */
static uint32_t *mc7_shader_io_pre(const VkShaderModuleCreateInfo *ci,size_t *new_bytes,uint64_t *hash){
    *hash=0;
    if(!ci||!ci->pCode||ci->codeSize<20||ci->codeSize%4||!nx_compat_mode())return NULL;
    int s=mc7_io_init();
    uint64_t h=mc7_spv_hash(ci->pCode,ci->codeSize);*hash=h;
    if(s&1){int st=mc7_spv_stage(ci->pCode,ci->codeSize/4);if(mc7_w14_witcher(getenv("DM_BUILD_COMMIT"))||(s&8?(st==0||st==4||st==5):(s&4)?st==5:(st==0||st==4)))mc7_dump_module(h,ci->pCode,ci->codeSize);}
    if(s&2){uint32_t *p=mc7_patch_load(h,new_bytes);
        if(p){unsigned k=atomic_fetch_add(&mc7_patched,1)+1;if(k<=16)LOGI("P40 shader io: module %016llx replaced by its patch (%zu bytes)",(unsigned long long)h,*new_bytes);return p;}}
    return mc7_hl_fog_nop(h,new_bytes);
}
static void mc7_pipeline_note(const VkGraphicsPipelineCreateInfo *ci){
    if(!(atomic_load(&mc7_io_state)>0&&(atomic_load(&mc7_io_state)&1))||!ci)return;
    if(atomic_load(&mc7_pipes_logged)>=20000)return;
    uint64_t v=0,f=0;
    for(uint32_t i=0;i<ci->stageCount;i++){
        uint64_t h=mc7_mod_hash(ci->pStages[i].module);
        if(ci->pStages[i].stage==VK_SHADER_STAGE_VERTEX_BIT)v=h;
        if(ci->pStages[i].stage==VK_SHADER_STAGE_FRAGMENT_BIT)f=h;
    }
    char line[256];int n=snprintf(line,sizeof(line),"v=%016llx f=%016llx fmt=",(unsigned long long)v,(unsigned long long)f);
    for(const VkBaseInStructure *p=(const VkBaseInStructure *)ci->pNext;p;p=p->pNext)
        if(p->sType==VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO){
            const VkPipelineRenderingCreateInfo *r=(const VkPipelineRenderingCreateInfo *)p;
            for(uint32_t k=0;k<r->colorAttachmentCount&&n<240;k++)n+=snprintf(line+n,sizeof(line)-n,"%s%d",k?",":"",(int)r->pColorAttachmentFormats[k]);
            n+=snprintf(line+n,sizeof(line)-n," depth=%d",(int)r->depthAttachmentFormat);
        }
    if(n>=(int)sizeof(line)-2)n=sizeof(line)-2;
    line[n++]='\n';
    pthread_mutex_lock(&mc7_io_mu);
    int fd=open(mc7_w14_witcher(getenv("DM_BUILD_COMMIT"))?MC7_IO_DIR "/W14/pipelines.txt":MC7_IO_DIR "/pipelines.txt",O_WRONLY|O_CREAT|O_APPEND|O_CLOEXEC,0664);
    if(fd>=0){ssize_t r=write(fd,line,n);(void)r;close(fd);}
    pthread_mutex_unlock(&mc7_io_mu);
    atomic_fetch_add(&mc7_pipes_logged,1);
}
