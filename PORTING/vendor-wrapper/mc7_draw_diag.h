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
static int mc7_dd_on=-1,mc7_dd_hooks,mc7_dd_plist,mc7_dd_every,mc7_dd_lo=-1,mc7_dd_hi=-1;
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
/* FC27: correlate original SPIR-V hashes with actual draws. No draw
 * suppression or state modification. Unlike the old TLS-only diagnostic,
 * keep the bound pipeline per command buffer, including across threads.
 * The bounded direct-mapped table may miss on collision, never mislabel. */
static atomic_bool mc7_fc_audit_active;
static int mc7_fc_audit_on(void){
    if(atomic_load_explicit(&mc7_fc_audit_active,memory_order_relaxed))return 1;
    const char *host=getenv("DM_BUILD_COMMIT"),*e=getenv("MC7_FC_SHADER_AUDIT");
    if(!host||strcmp(host,"663e598b3c93")||!e||strcmp(e,"1")||!p1_title("/0100C49025D3E000"))return 0;
    if(!atomic_exchange(&mc7_fc_audit_active,true))
        LOGI("NC3 shader correlation: enabled; all draws retained, original module hashes, per-command-buffer state");
    return 1;
}
struct mc7_fc_cb_state{VkCommandBuffer cb;VkPipeline pipe;};
static struct mc7_fc_cb_state mc7_fc_cb[1024];
static pthread_mutex_t mc7_fc_audit_mu=PTHREAD_MUTEX_INITIALIZER;
static unsigned mc7_fc_cb_slot(VkCommandBuffer cb){
    uintptr_t u=(uintptr_t)cb;return (unsigned)((u>>4)^(u>>15))&1023u;
}
static void mc7_fc_cb_set(VkCommandBuffer cb,VkPipeline p){
    if(!atomic_load_explicit(&mc7_fc_audit_active,memory_order_relaxed))return;
    pthread_mutex_lock(&mc7_fc_audit_mu);
    mc7_fc_cb[mc7_fc_cb_slot(cb)]=(struct mc7_fc_cb_state){cb,p};
    pthread_mutex_unlock(&mc7_fc_audit_mu);
}
static PFN_vkBeginCommandBuffer mc7_fc_begin_n;
static VKAPI_ATTR VkResult VKAPI_CALL mc7_fc_begin(VkCommandBuffer cb,const VkCommandBufferBeginInfo *bi){
    VkResult r=mc7_fc_begin_n(cb,bi);if(r==VK_SUCCESS)mc7_fc_cb_set(cb,VK_NULL_HANDLE);return r;
}
static int mc7_dd_init(void){
    if(mc7_dd_on>=0)return mc7_dd_on;
    const char *e=getenv("MC7_DRAW_LIST");mc7_dd_every=e?atoi(e):0;
    mc7_dd_fs=getenv("MC7_HIDE_FS");mc7_dd_vs=getenv("MC7_HIDE_VS");
    e=getenv("MC7_HIDE_IDX");
    if(e){int a=-1,b=-1;int k=sscanf(e,"%d-%d",&a,&b);if(k>=1){mc7_dd_lo=a;mc7_dd_hi=k>=2&&b>=a?b:a;}}
    mc7_dd_hooks=(mc7_dd_every>0||(mc7_dd_fs&&*mc7_dd_fs)||(mc7_dd_vs&&*mc7_dd_vs)||mc7_dd_lo>=0)?1:0;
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
/* FC27: exact input contract of the three decoded matrix-selection modules.
 * Only pipeline creation, no shader replacement, draw filtering or memory reads.
 * A missing W lane is reported, not corrected: the guest format must be known. */
static int mc7_fc_vi_location(uint64_t v){
    switch(v){
    case UINT64_C(0xfcb02648345afbca):
    case UINT64_C(0xec2a52c752787678):return 2;
    case UINT64_C(0xe38404aa6d2bcaa9):return 1;
    default:return -1;
    }
}
static unsigned mc7_fc_vi_uint_lanes(VkFormat f){
    switch(f){
    case VK_FORMAT_R8_UINT:case VK_FORMAT_R16_UINT:case VK_FORMAT_R32_UINT:return 1;
    case VK_FORMAT_R8G8_UINT:case VK_FORMAT_R16G16_UINT:case VK_FORMAT_R32G32_UINT:return 2;
    case VK_FORMAT_R8G8B8_UINT:case VK_FORMAT_B8G8R8_UINT:case VK_FORMAT_R16G16B16_UINT:case VK_FORMAT_R32G32B32_UINT:return 3;
    case VK_FORMAT_R8G8B8A8_UINT:case VK_FORMAT_B8G8R8A8_UINT:case VK_FORMAT_A8B8G8R8_UINT_PACK32:
    case VK_FORMAT_A2R10G10B10_UINT_PACK32:case VK_FORMAT_A2B10G10R10_UINT_PACK32:
    case VK_FORMAT_R16G16B16A16_UINT:case VK_FORMAT_R32G32B32A32_UINT:return 4;
    default:return 0;
    }
}
static void mc7_fc_vi_note(VkPipeline p,const VkGraphicsPipelineCreateInfo *ci,uint64_t v,uint64_t f){
    int loc=mc7_fc_vi_location(v);
    if(loc<0||!mc7_fc_audit_on()||!ci)return;
    bool dyn=false,dyn_stride=false;
    if(ci->pDynamicState&&ci->pDynamicState->pDynamicStates)
        for(uint32_t i=0;i<ci->pDynamicState->dynamicStateCount;i++){
            VkDynamicState d=ci->pDynamicState->pDynamicStates[i];
            if(d==VK_DYNAMIC_STATE_VERTEX_INPUT_EXT)dyn=true;
            if(d==VK_DYNAMIC_STATE_VERTEX_INPUT_BINDING_STRIDE)dyn_stride=true;
        }
    const VkPipelineVertexInputStateCreateInfo *vi=ci->pVertexInputState;
    if(dyn||!vi){LOGI("NC3 vertex contract: vs=%016llx fs=%016llx pipeline=%p expected_loc=%d dynamic=%d static_state=%d; layout unknown",
        (unsigned long long)v,(unsigned long long)f,(void *)(uintptr_t)p,loc,dyn,vi!=NULL);return;}
    const VkVertexInputAttributeDescription *a=NULL;
    if(vi->pVertexAttributeDescriptions)
        for(uint32_t i=0;i<vi->vertexAttributeDescriptionCount;i++)
            if(vi->pVertexAttributeDescriptions[i].location==(uint32_t)loc){a=&vi->pVertexAttributeDescriptions[i];break;}
    if(!a){LOGI("NC3 vertex contract: vs=%016llx fs=%016llx pipeline=%p expected_loc=%d missing_attribute=1",
        (unsigned long long)v,(unsigned long long)f,(void *)(uintptr_t)p,loc);return;}
    const VkVertexInputBindingDescription *b=NULL;
    if(vi->pVertexBindingDescriptions)
        for(uint32_t i=0;i<vi->vertexBindingDescriptionCount;i++)
            if(vi->pVertexBindingDescriptions[i].binding==a->binding){b=&vi->pVertexBindingDescriptions[i];break;}
    unsigned lanes=mc7_fc_vi_uint_lanes(a->format);
    LOGI("NC3 vertex contract: vs=%016llx fs=%016llx pipeline=%p location=%u binding=%u format=%d uint_lanes=%u attr_offset=%u binding_found=%d stride=%u rate=%d dynamic_stride=%d missing_w=%d",
        (unsigned long long)v,(unsigned long long)f,(void *)(uintptr_t)p,a->location,a->binding,(int)a->format,lanes,a->offset,b!=NULL,b?b->stride:0,b?(int)b->inputRate:-1,dyn_stride,lanes>0&&lanes<4);
}
static void mc7_dd_note(VkPipeline p,const VkGraphicsPipelineCreateInfo *ci){
    if(!p||!ci)return;
    struct mc7_dd_pipe e={p,0,0,0,0,0};
    for(uint32_t i=0;i<ci->stageCount;i++){uint64_t h=mc7_mod_hash(ci->pStages[i].module);
        if(ci->pStages[i].stage==VK_SHADER_STAGE_VERTEX_BIT)e.v=h;
        if(ci->pStages[i].stage==VK_SHADER_STAGE_FRAGMENT_BIT)e.f=h;}
    mc7_fc_vi_note(p,ci,e.v,e.f);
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
    if(!out||(!mc7_fc_audit_on()&&mc7_dd_init()<=0))return;
    for(uint32_t i=0;i<n;i++)mc7_dd_note(out[i],&ci[i]);
}
static struct mc7_dd_pipe mc7_dd_find(VkPipeline p){
    struct mc7_dd_pipe r={0,0,0,0,0,0};if(!p)return r;
    unsigned k=(unsigned)(((uintptr_t)p^((uintptr_t)p>>12))%MC7_DD_N);
    pthread_mutex_lock(&mc7_dd_mu);
    for(int i=0;i<MC7_DD_N;i++){unsigned j=(k+i)%MC7_DD_N;if(!mc7_dd_tab[j].p)break;if(mc7_dd_tab[j].p==p){r=mc7_dd_tab[j];break;}}
    pthread_mutex_unlock(&mc7_dd_mu);return r;
}
/* One row for each observed large direct-instanced or indirect draw shape.
 * Indirect arguments are deliberately NOT read from CPU memory: GPU-produced
 * arguments may not be ready until execution. Record kind, count and offset
 * instead. First-instance min/max are for direct draws only. */
struct mc7_fc_draw_sig{uint64_t v,f,n;uint32_t kind,count,inst,lo,hi;};
static struct mc7_fc_draw_sig mc7_fc_sig[256];
static unsigned mc7_fc_nsig;
static void mc7_fc_audit_draw(VkCommandBuffer cb,unsigned kind,uint32_t count,uint32_t inst,uint32_t first,uint32_t base,int32_t vertex,VkDeviceSize off){
    if(!atomic_load_explicit(&mc7_fc_audit_active,memory_order_relaxed)||(kind<2&&inst<128))return;
    pthread_mutex_lock(&mc7_fc_audit_mu);
    struct mc7_fc_cb_state s=mc7_fc_cb[mc7_fc_cb_slot(cb)];
    pthread_mutex_unlock(&mc7_fc_audit_mu);
    if(s.cb!=cb||!s.pipe){static atomic_uint miss;unsigned m=atomic_fetch_add(&miss,1)+1;
        if(m<=4||!(m&1023u))LOGI("NC3 shader correlation: missing CB pipeline count=%u",m);
        return;}
    struct mc7_dd_pipe p=mc7_dd_find(s.pipe);
    if(!p.v||!p.f)return;
    uint64_t n=0;uint32_t lo=0,hi=0;
    pthread_mutex_lock(&mc7_fc_audit_mu);
    unsigned i=0;
    for(;i<mc7_fc_nsig;i++){struct mc7_fc_draw_sig *d=&mc7_fc_sig[i];
        if(d->v==p.v&&d->f==p.f&&d->kind==kind&&d->count==count&&d->inst==inst)break;}
    if(i==mc7_fc_nsig&&i<256){mc7_fc_sig[i]=(struct mc7_fc_draw_sig){p.v,p.f,0,kind,count,inst,base,base};mc7_fc_nsig++;}
    if(i<mc7_fc_nsig){struct mc7_fc_draw_sig *d=&mc7_fc_sig[i];n=++d->n;
        if(base<d->lo)d->lo=base;if(base>d->hi)d->hi=base;lo=d->lo;hi=d->hi;}
    pthread_mutex_unlock(&mc7_fc_audit_mu);
    if(n&&(n==1||!(n&(n-1))))LOGI("NC3 shader correlation: vs=%016llx fs=%016llx kind=%u count=%u instances=%u first=%u base_instance=%u base_range=%u..%u vertex_offset=%d indirect_offset=%llu samples=%llu fmt=%d depth=%d dual=%d",
        (unsigned long long)p.v,(unsigned long long)p.f,kind,count,inst,first,base,lo,hi,vertex,(unsigned long long)off,(unsigned long long)n,p.fmt,p.depth,p.dual);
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
static VKAPI_ATTR void VKAPI_CALL mc7_dd_bind(VkCommandBuffer cb,VkPipelineBindPoint bp,VkPipeline p){
    if(bp==VK_PIPELINE_BIND_POINT_GRAPHICS){mc7_dd_cur=p;mc7_fc_cb_set(cb,p);}
    mc7_dd_bind_n(cb,bp,p);
}
static VKAPI_ATTR void VKAPI_CALL mc7_dd_draw_f(VkCommandBuffer cb,uint32_t vc,uint32_t ic,uint32_t fv,uint32_t fi){
    mc7_fc_audit_draw(cb,0,vc,ic,fv,fi,0,0);if(mc7_dd_hooks&&mc7_dd_draw("arrays",vc,ic))return;mc7_dd_draw_n(cb,vc,ic,fv,fi);
}
static VKAPI_ATTR void VKAPI_CALL mc7_dd_drawi_f(VkCommandBuffer cb,uint32_t xc,uint32_t ic,uint32_t fx,int32_t vo,uint32_t fi){
    mc7_fc_audit_draw(cb,1,xc,ic,fx,fi,vo,0);if(mc7_dd_hooks&&mc7_dd_draw("indexed",xc,ic))return;mc7_dd_drawi_n(cb,xc,ic,fx,vo,fi);
}
static VKAPI_ATTR void VKAPI_CALL mc7_dd_drawn_f(VkCommandBuffer cb,VkBuffer b,VkDeviceSize o,uint32_t dc,uint32_t s){
    mc7_fc_audit_draw(cb,2,dc,0,0,0,0,o);if(mc7_dd_hooks&&mc7_dd_draw("indirect",dc,0))return;mc7_dd_drawn_n(cb,b,o,dc,s);
}
static VKAPI_ATTR void VKAPI_CALL mc7_dd_drawin_f(VkCommandBuffer cb,VkBuffer b,VkDeviceSize o,uint32_t dc,uint32_t s){
    mc7_fc_audit_draw(cb,3,dc,0,0,0,0,o);if(mc7_dd_hooks&&mc7_dd_draw("indexed-indirect",dc,0))return;mc7_dd_drawin_n(cb,b,o,dc,s);
}
static VKAPI_ATTR VkResult VKAPI_CALL mc7_dd_present_f(VkQueue q,const VkPresentInfoKHR *pi){
    unsigned long long f=atomic_fetch_add(&mc7_dd_frame,1)+1;atomic_store(&mc7_dd_idx,0);
    if(f<=3)LOGI("P41 draw diagnostic: frame %llu presented",f);
    if(mc7_dd_every>0&&(f-1)%(unsigned)mc7_dd_every==0)atomic_fetch_add(&mc7_dd_listed,1);
    return mc7_dd_present_n(q,pi);
}
/* Last link of vkGetDeviceProcAddr: puts the hooks around whatever it chose. */
static PFN_vkVoidFunction mc7_dd_wrap(const char *name,PFN_vkVoidFunction f){
    if(!f||!name)return f;
    int audit=mc7_fc_audit_on();(void)mc7_dd_init();
    if(!audit&&!mc7_dd_hooks)return f;
    if(audit&&!strcmp(name,"vkBeginCommandBuffer")){mc7_fc_begin_n=(PFN_vkBeginCommandBuffer)f;return (PFN_vkVoidFunction)mc7_fc_begin;}
#define DD(n,nat,my) if(!strcmp(name,n)){nat=(__typeof__(nat))f;return (PFN_vkVoidFunction)my;}
    DD("vkCmdBindPipeline",mc7_dd_bind_n,mc7_dd_bind)
    DD("vkCmdDraw",mc7_dd_draw_n,mc7_dd_draw_f)
    DD("vkCmdDrawIndexed",mc7_dd_drawi_n,mc7_dd_drawi_f)
    DD("vkCmdDrawIndirect",mc7_dd_drawn_n,mc7_dd_drawn_f)
    DD("vkCmdDrawIndexedIndirect",mc7_dd_drawin_n,mc7_dd_drawin_f)
    if(mc7_dd_hooks){DD("vkQueuePresentKHR",mc7_dd_present_n,mc7_dd_present_f)}
#undef DD
    return f;
}
