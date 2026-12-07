#include <time.h>
/* P41 (118.40.53): draw list and draw hiding for finding FC 27's crowd on
 * the Mali-G720, with no host change. All opt-in through Extra environment:
 *   MC7_DRAW_LIST=<n>      every n-th frame (n frames apart) is written whole to Download/MC7/draws.txt, 8 frames at most
 *   MC7_HIDE_FS=<hashes>   draws whose fragment module hash (the names in Download/MC7/dump) is listed are not made
 *   MC7_HIDE_VS=<hashes>   the same for the vertex module
 *   MC7_HIDE_IDX=<lo>-<hi> draws numbered lo..hi inside their frame (draws.txt numbering) are not made
 * A frame ends at vkQueuePresentKHR. Lists are comma separated hex. */
#include <pthread.h>
#include <stdatomic.h>
static int mc7_dd_on=-1,mc7_dd_hooks,mc7_dd_plist,mc7_dd_every,mc7_dd_lo=-1,mc7_dd_hi=-1,mc7_nc11_trace;
static _Thread_local struct { VkCommandBuffer cb; VkPipeline p; } mc7_nc11_cb[128];
static unsigned mc7_nc11_cbkey(VkCommandBuffer cb){uintptr_t k=(uintptr_t)cb;return (unsigned)((k^(k>>9)^(k>>17))&127u);}
static const char *mc7_dd_fs,*mc7_dd_vs;
static atomic_ullong mc7_dd_frame,mc7_dd_idx;
static atomic_int mc7_dd_listed;
struct mc7_dd_pipe{VkPipeline p;uint64_t v,f;int fmt,depth,dual;};
#define MC7_DD_N 8192
static struct mc7_dd_pipe mc7_dd_tab[MC7_DD_N];
static pthread_mutex_t mc7_dd_mu=PTHREAD_MUTEX_INITIALIZER;
static __thread VkPipeline mc7_dd_cur;
static PFN_vkCmdBindPipeline mc7_dd_bind_n;
static PFN_vkCmdDraw mc7_dd_draw_n;
static PFN_vkCmdDrawIndexed mc7_dd_drawi_n;
static PFN_vkCmdDrawIndirect mc7_dd_drawn_n;
static PFN_vkCmdDrawIndexedIndirect mc7_dd_drawin_n;
static PFN_vkQueuePresentKHR mc7_dd_present_n;
static int mc7_dd_init(void){
    if(mc7_dd_on>=0)return mc7_dd_on;
    const char *e=getenv("MC7_DRAW_LIST");mc7_dd_every=e?atoi(e):0;
    mc7_dd_fs=getenv("MC7_HIDE_FS");mc7_dd_vs=getenv("MC7_HIDE_VS");
    e=getenv("MC7_HIDE_IDX");
    if(e){int a=-1,b=-1;int k=sscanf(e,"%d-%d",&a,&b);if(k>=1){mc7_dd_lo=a;mc7_dd_hi=k>=2&&b>=a?b:a;}}
    e=getenv("MC7_NC11_TRACE");mc7_nc11_trace=e&&!strcmp(e,"1");
    mc7_dd_hooks=(mc7_nc11_trace||mc7_dd_every>0||(mc7_dd_fs&&*mc7_dd_fs)||(mc7_dd_vs&&*mc7_dd_vs)||mc7_dd_lo>=0)?1:0;
    {const char *pl=getenv("MC7_PIPE_LIST");mc7_dd_plist=(pl&&atoi(pl)>0)?1:0;}
    mc7_dd_on=(mc7_dd_hooks||mc7_dd_plist)?1:0;
    if(mc7_dd_on)LOGI("P41 draw diagnostic: list every %d frames, hide fs [%s] vs [%s] draws %d-%d",mc7_dd_every,
        mc7_dd_fs?mc7_dd_fs:"",mc7_dd_vs?mc7_dd_vs:"",mc7_dd_lo,mc7_dd_hi);
    return mc7_dd_on;
}
static int mc7_dd_in(const char *l,uint64_t k){
    while(l&&*l){char *e;unsigned long long v=strtoull(l,&e,16);if(e==l)break;if(v==k)return 1;
        l=e;while(*l==','||*l==' ')l++;}
    return 0;
}
static void mc7_dd_note(VkPipeline p,const VkGraphicsPipelineCreateInfo *ci){
    if(!p||!ci)return;
    struct mc7_dd_pipe e={p,0,0,0,0,0};
    for(uint32_t i=0;i<ci->stageCount;i++){uint64_t h=mc7_mod_hash(ci->pStages[i].module);
        if(ci->pStages[i].stage==VK_SHADER_STAGE_VERTEX_BIT)e.v=h;
        if(ci->pStages[i].stage==VK_SHADER_STAGE_FRAGMENT_BIT)e.f=h;}
    for(const VkBaseInStructure *b=(const VkBaseInStructure *)ci->pNext;b;b=b->pNext)
        if(b->sType==VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO){
            const VkPipelineRenderingCreateInfo *r=(const VkPipelineRenderingCreateInfo *)b;
            e.fmt=r->colorAttachmentCount?(int)r->pColorAttachmentFormats[0]:0;e.depth=(int)r->depthAttachmentFormat;}
    const VkPipelineColorBlendStateCreateInfo *bs=ci->pColorBlendState;
    if(bs&&bs->pAttachments)for(uint32_t k=0;k<bs->attachmentCount;k++){const VkPipelineColorBlendAttachmentState *a=&bs->pAttachments[k];
        if(!a->blendEnable)continue;
        VkBlendFactor f[4]={a->srcColorBlendFactor,a->dstColorBlendFactor,a->srcAlphaBlendFactor,a->dstAlphaBlendFactor};
        for(int j=0;j<4;j++)if(f[j]>=VK_BLEND_FACTOR_SRC1_COLOR&&f[j]<=VK_BLEND_FACTOR_ONE_MINUS_SRC1_ALPHA)e.dual=1;}
    if(mc7_dd_plist){
        const VkPipelineDepthStencilStateCreateInfo *ds=ci->pDepthStencilState;
        const VkPipelineRasterizationStateCreateInfo *rs=ci->pRasterizationState;
        char line[300];int l=snprintf(line,sizeof(line),"pipe vs %016llx fs %016llx stages %u colour fmt %d depth fmt %d dual %d depthtest %d write %d cmp %d bias %d cull %d\n",
            (unsigned long long)e.v,(unsigned long long)e.f,ci->stageCount,e.fmt,e.depth,e.dual,ds?(int)ds->depthTestEnable:-1,ds?(int)ds->depthWriteEnable:-1,
            ds?(int)ds->depthCompareOp:-1,rs?(int)rs->depthBiasEnable:-1,rs?(int)rs->cullMode:-1);
        if(l>0){static int fd=-2;pthread_mutex_lock(&mc7_io_mu);
            if(fd==-2){mkdir(MC7_IO_DIR,0775);fd=open(MC7_IO_DIR "/pipelines_list.txt",O_WRONLY|O_CREAT|O_TRUNC|O_CLOEXEC,0664);LOGI("P41 pipeline list: on (Download/MC7/pipelines_list.txt)");}
            if(fd>=0){ssize_t w=write(fd,line,l);(void)w;}
            pthread_mutex_unlock(&mc7_io_mu);}
    }
    unsigned k=(unsigned)(((uintptr_t)p^((uintptr_t)p>>12))%MC7_DD_N);
    pthread_mutex_lock(&mc7_dd_mu);
    for(int i=0;i<MC7_DD_N;i++){unsigned j=(k+i)%MC7_DD_N;if(!mc7_dd_tab[j].p||mc7_dd_tab[j].p==p){mc7_dd_tab[j]=e;break;}}
    pthread_mutex_unlock(&mc7_dd_mu);
}
static void mc7_dd_notes(uint32_t n,const VkGraphicsPipelineCreateInfo *ci,const VkPipeline *out){
    if(mc7_dd_init()<=0||!out)return;
    for(uint32_t i=0;i<n;i++)mc7_dd_note(out[i],&ci[i]);
}
static struct mc7_dd_pipe mc7_dd_find(VkPipeline p){
    struct mc7_dd_pipe r={0,0,0,0,0,0};if(!p)return r;
    unsigned k=(unsigned)(((uintptr_t)p^((uintptr_t)p>>12))%MC7_DD_N);
    pthread_mutex_lock(&mc7_dd_mu);
    for(int i=0;i<MC7_DD_N;i++){unsigned j=(k+i)%MC7_DD_N;if(!mc7_dd_tab[j].p)break;if(mc7_dd_tab[j].p==p){r=mc7_dd_tab[j];break;}}
    pthread_mutex_unlock(&mc7_dd_mu);return r;
}
/* Decides one draw: logs it when its frame is listed, returns 1 to skip it. */
static int mc7_dd_draw(const char *kind,uint32_t count,uint32_t inst){
    uint64_t n=atomic_fetch_add(&mc7_dd_idx,1);
    struct mc7_dd_pipe pp=mc7_dd_find(mc7_dd_cur);
    int hide=(mc7_dd_fs&&pp.f&&mc7_dd_in(mc7_dd_fs,pp.f))||(mc7_dd_vs&&pp.v&&mc7_dd_in(mc7_dd_vs,pp.v))||
        (mc7_dd_lo>=0&&(int)n>=mc7_dd_lo&&(int)n<=mc7_dd_hi);
    /* MC7_DRAW_LIST=<n>: after MC7_DRAW_DELAY seconds (default 40) the next n draws are listed, then it stops */
    if(mc7_dd_every>0){
        static struct timespec t0;static int t0set;static int fd=-2;static atomic_int done;
        struct timespec now;clock_gettime(CLOCK_MONOTONIC,&now);
        if(!t0set){t0=now;t0set=1;}
        const char *ds=getenv("MC7_DRAW_DELAY");int dl=ds?atoi(ds):40;
        if(now.tv_sec-t0.tv_sec>=dl&&atomic_load(&done)<mc7_dd_every){
            int k=atomic_fetch_add(&done,1);
            if(k<mc7_dd_every){
                char line[220];int l=snprintf(line,sizeof(line),"draw %d vs %016llx fs %016llx %s count %u instances %u colour fmt %d depth fmt %d dual %d%s\n",
                    k,(unsigned long long)pp.v,(unsigned long long)pp.f,kind,count,inst,pp.fmt,pp.depth,pp.dual,hide?" HIDDEN":"");
                if(l>0){
                    pthread_mutex_lock(&mc7_io_mu);
                    if(fd==-2){mkdir(MC7_IO_DIR,0775);fd=open(MC7_IO_DIR "/draws.txt",O_WRONLY|O_CREAT|O_TRUNC|O_CLOEXEC,0664);LOGI("P41 draw list started (%d draws)",mc7_dd_every);}
                    if(fd>=0){ssize_t w=write(fd,line,l);(void)w;}
                    if(k==mc7_dd_every-1){if(fd>=0)close(fd);fd=-1;LOGI("P41 draw list finished");}
                    pthread_mutex_unlock(&mc7_io_mu);
                }
            }
        }
    }
    return hide;
}
/* Trace only: never change counts, descriptors or draws. Match the
 * recording command buffer, not a previously bound pipeline on another CB.
 * Direct-map collisions and moves between recording threads are unknown,
 * not attributed to an unrelated shader. */
static void mc7_nc11_inst(VkCommandBuffer cb,const char *kind,uint32_t count,uint32_t inst,uint32_t first){
    if(!mc7_nc11_trace||inst<512)return;
    unsigned k=mc7_nc11_cbkey(cb);
    struct mc7_dd_pipe p=mc7_dd_find(mc7_nc11_cb[k].cb==cb?mc7_nc11_cb[k].p:VK_NULL_HANDLE);
    static struct {uint64_t vs,fs;unsigned calls;} samples[128];
    static pthread_mutex_t mu=PTHREAD_MUTEX_INITIALIZER;
    static unsigned total;
    bool log=false;unsigned calls=0;
    pthread_mutex_lock(&mu);
    unsigned slot=(unsigned)((p.v^(p.v>>32)^p.f)&127u);
    if(samples[slot].vs!=p.v||samples[slot].fs!=p.f){
        samples[slot].vs=p.v;samples[slot].fs=p.f;samples[slot].calls=0;
    }
    calls=++samples[slot].calls;
    if(total<256&&(calls<=4||!(calls&255u))){total++;log=true;}
    pthread_mutex_unlock(&mu);
    if(log)LOGI("NC11 instance trace %s vs=%016llx fs=%016llx count=%u instances=%u first=%u fmt=%d depth=%d dual=%d sample=%u frame_hint=%llu",
        kind,(unsigned long long)p.v,(unsigned long long)p.f,count,inst,first,p.fmt,p.depth,p.dual,calls,
        (unsigned long long)atomic_load(&mc7_dd_frame));
}
static VKAPI_ATTR void VKAPI_CALL mc7_dd_bind(VkCommandBuffer cb,VkPipelineBindPoint bp,VkPipeline p){
    if(bp==VK_PIPELINE_BIND_POINT_GRAPHICS){
        mc7_dd_cur=p;
        if(mc7_nc11_trace){unsigned k=mc7_nc11_cbkey(cb);mc7_nc11_cb[k].cb=cb;mc7_nc11_cb[k].p=p;}
    }
    mc7_dd_bind_n(cb,bp,p);
}
static VKAPI_ATTR void VKAPI_CALL mc7_dd_draw_f(VkCommandBuffer cb,uint32_t vc,uint32_t ic,uint32_t fv,uint32_t fi){
    mc7_nc11_inst(cb,"arrays",vc,ic,fi);
    if((mc7_dd_every>0||mc7_dd_fs||mc7_dd_vs||mc7_dd_lo>=0)&&mc7_dd_draw("arrays",vc,ic))return;mc7_dd_draw_n(cb,vc,ic,fv,fi);
}
static VKAPI_ATTR void VKAPI_CALL mc7_dd_drawi_f(VkCommandBuffer cb,uint32_t xc,uint32_t ic,uint32_t fx,int32_t vo,uint32_t fi){
    mc7_nc11_inst(cb,"indexed",xc,ic,fi);
    if((mc7_dd_every>0||mc7_dd_fs||mc7_dd_vs||mc7_dd_lo>=0)&&mc7_dd_draw("indexed",xc,ic))return;mc7_dd_drawi_n(cb,xc,ic,fx,vo,fi);
}
static VKAPI_ATTR void VKAPI_CALL mc7_dd_drawn_f(VkCommandBuffer cb,VkBuffer b,VkDeviceSize o,uint32_t dc,uint32_t s){
    if((mc7_dd_every>0||mc7_dd_fs||mc7_dd_vs||mc7_dd_lo>=0)&&mc7_dd_draw("indirect",dc,0))return;mc7_dd_drawn_n(cb,b,o,dc,s);
}
static VKAPI_ATTR void VKAPI_CALL mc7_dd_drawin_f(VkCommandBuffer cb,VkBuffer b,VkDeviceSize o,uint32_t dc,uint32_t s){
    if((mc7_dd_every>0||mc7_dd_fs||mc7_dd_vs||mc7_dd_lo>=0)&&mc7_dd_draw("indexed-indirect",dc,0))return;mc7_dd_drawin_n(cb,b,o,dc,s);
}
static VKAPI_ATTR VkResult VKAPI_CALL mc7_dd_present_f(VkQueue q,const VkPresentInfoKHR *pi){
    unsigned long long f=atomic_fetch_add(&mc7_dd_frame,1)+1;atomic_store(&mc7_dd_idx,0);
    if(f<=3)LOGI("P41 draw diagnostic: frame %llu presented",f);
    if(mc7_dd_every>0&&(f-1)%(unsigned)mc7_dd_every==0)atomic_fetch_add(&mc7_dd_listed,1);
    return mc7_dd_present_n(q,pi);
}
/* Last link of vkGetDeviceProcAddr: puts the hooks around whatever it chose. */
static PFN_vkVoidFunction mc7_dd_wrap(const char *name,PFN_vkVoidFunction f){
    if(!f||!name||mc7_dd_init()<=0||!mc7_dd_hooks)return f;
#define DD(n,nat,my) if(!strcmp(name,n)){nat=(__typeof__(nat))f;return (PFN_vkVoidFunction)my;}
    DD("vkCmdBindPipeline",mc7_dd_bind_n,mc7_dd_bind)
    DD("vkCmdDraw",mc7_dd_draw_n,mc7_dd_draw_f)
    DD("vkCmdDrawIndexed",mc7_dd_drawi_n,mc7_dd_drawi_f)
    DD("vkCmdDrawIndirect",mc7_dd_drawn_n,mc7_dd_drawn_f)
    DD("vkCmdDrawIndexedIndirect",mc7_dd_drawin_n,mc7_dd_drawin_f)
    DD("vkQueuePresentKHR",mc7_dd_present_n,mc7_dd_present_f)
#undef DD
    return f;
}
