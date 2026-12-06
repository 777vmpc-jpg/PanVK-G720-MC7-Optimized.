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
struct mc7_mod_entry { VkShaderModule m; uint64_t h; bool dual; struct mc7_mod_entry *next; };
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
    /* Do not latch a title-less startup probe; FC27 dumps graphics modules
     * automatically. Other titles retain the explicit opt-in. */
    if(!d&&!getenv("DM_TEMP"))return 0;
    bool dump=d?strcmp(d,"0")!=0:mc7_fc_export_title();
    if(dump){mkdir(MC7_IO_DIR,0775);mkdir(MC7_IO_DIR "/dump",0775);
        struct stat st;if(!stat(MC7_IO_DIR "/dump",&st)&&S_ISDIR(st.st_mode))s|=1;
        if(d&&!strcmp(d,"2"))s|=4;}   /* 118.40.59: MC7_SHADER_DUMP=2 dumps compute modules only */
    struct stat ps;if(!stat(MC7_IO_DIR "/patches",&ps)&&S_ISDIR(ps.st_mode))s|=2;
    atomic_store(&mc7_io_state,s);
    LOGI("P40 shader io: dump=%d%s patches=%d (%s; MC7_SHADER_DUMP=0/1, 2 compute only)",s&1,(s&4)?" compute":"",(s>>1)&1,MC7_IO_DIR);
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
static void mc7_dump_module(uint64_t h,const uint32_t *w,size_t bytes){
    if(atomic_load(&mc7_dumped)>=12000)return;
    char path[160];snprintf(path,sizeof(path),MC7_IO_DIR "/dump/%016llx.spv",(unsigned long long)h);
    int fd=open(path,O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC,0664);if(fd<0)return;
    size_t done=0;
    while(done<bytes){
        ssize_t r=write(fd,(const unsigned char *)w+done,bytes-done);
        if(r<0&&errno==EINTR)continue;
        if(r<=0)break;
        done+=(size_t)r;
    }
    int rc=close(fd);
    if(done!=bytes||rc){unlink(path);return;}
    atomic_fetch_add(&mc7_dumped,1);
}
static void mc7_mod_remember(VkShaderModule m,uint64_t h,bool dual){
    struct mc7_mod_entry *e=malloc(sizeof(*e));if(!e)return;
    e->m=m;e->h=h;e->dual=dual;unsigned k=(unsigned)(((uintptr_t)m^((uintptr_t)m>>9))&511u);
    pthread_mutex_lock(&mc7_io_mu);e->next=mc7_mod_map[k];mc7_mod_map[k]=e;pthread_mutex_unlock(&mc7_io_mu);
}
static uint64_t mc7_mod_hash(VkShaderModule m){
    uint64_t h=0;unsigned k=(unsigned)(((uintptr_t)m^((uintptr_t)m>>9))&511u);
    pthread_mutex_lock(&mc7_io_mu);
    for(struct mc7_mod_entry *e=mc7_mod_map[k];e;e=e->next)if(e->m==m){h=e->h;break;}
    pthread_mutex_unlock(&mc7_io_mu);return h;
}
static bool mc7_mod_is_dual(VkShaderModule m){
    bool dual=false;unsigned k=(unsigned)(((uintptr_t)m^((uintptr_t)m>>9))&511u);
    pthread_mutex_lock(&mc7_io_mu);
    for(struct mc7_mod_entry *e=mc7_mod_map[k];e;e=e->next)if(e->m==m){dual=e->dual;break;}
    pthread_mutex_unlock(&mc7_io_mu);return dual;
}
static void mc7_mod_forget(VkShaderModule m){
    unsigned k=(unsigned)(((uintptr_t)m^((uintptr_t)m>>9))&511u);
    pthread_mutex_lock(&mc7_io_mu);
    struct mc7_mod_entry **p=&mc7_mod_map[k];while(*p&&(*p)->m!=m)p=&(*p)->next;
    if(*p){struct mc7_mod_entry *e=*p;*p=e->next;free(e);}
    pthread_mutex_unlock(&mc7_io_mu);
}
/* Called before vkCreateShaderModule: may replace the code (returns a
 * malloc'd module the caller frees) and dumps; *hash gets the original's. */
static uint32_t *mc7_shader_io_pre(const VkShaderModuleCreateInfo *ci,size_t *new_bytes,uint64_t *hash){
    *hash=0;
    if(!ci||!ci->pCode||ci->codeSize<20||ci->codeSize%4||!nx_compat_mode())return NULL;
    int s=mc7_io_init();
    uint64_t h=mc7_spv_hash(ci->pCode,ci->codeSize);*hash=h;
    if(s&1){int st=mc7_spv_stage(ci->pCode,ci->codeSize/4);if((s&4)?st==5:(st==0||st==4))mc7_dump_module(h,ci->pCode,ci->codeSize);}
    if(s&2){uint32_t *p=mc7_patch_load(h,new_bytes);
        if(p){unsigned k=atomic_fetch_add(&mc7_patched,1)+1;if(k<=16)LOGI("P40 shader io: module %016llx replaced by its patch (%zu bytes)",(unsigned long long)h,*new_bytes);return p;}}
    return NULL;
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
    if(n>=0&&n<(int)sizeof(line)-2&&ci->pColorBlendState&&ci->pColorBlendState->pAttachments&&ci->pColorBlendState->attachmentCount){
        const VkPipelineColorBlendAttachmentState *a=ci->pColorBlendState->pAttachments;
        n+=snprintf(line+n,sizeof(line)-n," blend0=%u,%d,%d,%d,%d,%d,%d",
            (unsigned)a->blendEnable,(int)a->srcColorBlendFactor,(int)a->dstColorBlendFactor,
            (int)a->colorBlendOp,(int)a->srcAlphaBlendFactor,(int)a->dstAlphaBlendFactor,(int)a->alphaBlendOp);
    }
    if(n<0)return;
    if(n>=(int)sizeof(line)-2)n=sizeof(line)-2;
    line[n++]='\n';
    pthread_mutex_lock(&mc7_io_mu);
    int fd=open(MC7_IO_DIR "/pipelines.txt",O_WRONLY|O_CREAT|O_APPEND|O_CLOEXEC,0664);
    if(fd>=0){ssize_t r=write(fd,line,n);(void)r;close(fd);}
    pthread_mutex_unlock(&mc7_io_mu);
    atomic_fetch_add(&mc7_pipes_logged,1);
}
