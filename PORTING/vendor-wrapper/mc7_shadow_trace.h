/* SPDX-License-Identifier: GPL-3.0-or-later
 * P40.93 opt-in host-side shadow provenance trace. No GPU copies or extra
 * submits. Original pipeline handles, selected set-0 sampled image views,
 * and attachments at actual draw calls. Bounded, lossy metadata only.
 * MC7_UW_SHADOW_TRACE=1 (FC27 only). No claims about texture contents. */
#pragma once
enum { MC7_ST_N=32768, MC7_ST_SEEN=32768, MC7_ST_LIMIT=12000 };
struct mc7_st_pipe { VkPipeline p; uint64_t vs,fs; VkPipelineLayout layout; };
struct mc7_st_view { VkImageView v; VkImage image; VkFormat fmt; };
struct mc7_st_desc { VkDescriptorSet s; uint32_t b; VkImageView v; };
static struct mc7_st_pipe mc7_st_pipes[MC7_ST_N];
static struct mc7_st_view mc7_st_views[MC7_ST_N];
static struct mc7_st_desc mc7_st_descs[MC7_ST_N];
static uint64_t mc7_st_seen[MC7_ST_SEEN];
static unsigned mc7_st_count;
static pthread_mutex_t mc7_st_mu=PTHREAD_MUTEX_INITIALIZER;
struct mc7_st_cb {
    VkCommandBuffer cb; VkPipeline p; VkDescriptorSet set;
    VkPipelineLayout layout; bool rendering; uint32_t w,h,n;
    VkImageView col[8],depth;
};
static _Thread_local struct mc7_st_cb mc7_st_cbtab[16];
static _Thread_local unsigned mc7_st_rr;
static struct mc7_st_cb *mc7_st_cbget(VkCommandBuffer cb){
    for(unsigned i=0;i<16;i++)if(mc7_st_cbtab[i].cb==cb)return &mc7_st_cbtab[i];
    struct mc7_st_cb *s=&mc7_st_cbtab[mc7_st_rr++&15u];
    *s=(struct mc7_st_cb){.cb=cb};return s;
}
static bool mc7_st_on(void){
    static atomic_int enabled=-1;int x=atomic_load(&enabled);if(x>=0)return x!=0;
    const char *e=getenv("MC7_UW_SHADOW_TRACE");
    x=e&&strcmp(e,"1")==0&&p1_title("/0100C49025D3E000");
    atomic_store(&enabled,x);if(x)LOGI("P43 shadow-trace enabled: bounded draw/descriptor/attachment metadata; no GPU readback");
    return x!=0;
}
static unsigned mc7_st_binding(uint64_t h){
    switch(h){
    case 0x0e364990d6ba197eull:case 0x6661d096b34213e0ull:case 0x84346bce3f725f6dull:return 262;
    case 0x3601c464fe619678ull:return 268;
    case 0x618079a72c8cf1d2ull:case 0xf7af51924850207bull:return 263;
    case 0x95a95d7d12b39ec4ull:case 0xa714e7046e791aebull:return 265;
    case 0xb68b587ba5ed308cull:return 261;
    case 0xb9e12d75cc9d2818ull:return 267;
    case 0xbb56030b9c6bd318ull:return 260;
    case 0xd6aca6dedb23cbacull:return 264;
    default:return 0;
    }
}
static unsigned mc7_st_index(uint64_t k){return mc7_uw_hash(k,MC7_ST_N);}
static unsigned mc7_st_di(VkDescriptorSet s,uint32_t b){return mc7_st_index(mc7_uw_mix((uint64_t)(uintptr_t)s,b));}
static bool mc7_st_new(uint64_t k){
    if(!k)k=1;
    unsigned i=mc7_uw_hash(k,MC7_ST_SEEN);
    for(unsigned n=0;n<MC7_ST_SEEN;n++,i=(i+1)&(MC7_ST_SEEN-1)){
        if(mc7_st_seen[i]==k)return false;
        if(!mc7_st_seen[i]){
            if(mc7_st_count>=MC7_ST_LIMIT)return false;
            mc7_st_seen[i]=k;mc7_st_count++;
            if(mc7_st_count==MC7_ST_LIMIT)LOGI("P43 shadow-trace reached record limit");
            return true;
        }
    }return false;
}
static struct mc7_st_view mc7_st_viewof(VkImageView v){
    struct mc7_st_view x=mc7_st_views[mc7_st_index((uint64_t)(uintptr_t)v)];
    return x.v==v?x:(struct mc7_st_view){0};
}
#define MC7_ST_P(h) ((unsigned long long)(uintptr_t)(h))
static void mc7_st_output(const struct mc7_st_cb *s,const struct mc7_st_pipe *p,VkImageView v,unsigned slot,bool twin,bool gate){
    if(!v)return;
    struct mc7_st_view x=mc7_st_viewof(v);
    uint64_t k=mc7_uw_mix(mc7_uw_mix(p->vs,p->fs),MC7_ST_P(v));
    k=mc7_uw_mix(k,MC7_ST_P(x.image));k=mc7_uw_mix(k,((uint64_t)s->w<<32)|s->h);
    k=mc7_uw_mix(k,slot*4u+(unsigned)twin+2u*(unsigned)gate);
    if(mc7_st_new(k))LOGI("P43 shadow-trace OUT vs=%016llx fs=%016llx image=%llx view=%llx fmt=%d area=%ux%u slot=%u twin=%d gate=%d",
        (unsigned long long)p->vs,(unsigned long long)p->fs,MC7_ST_P(x.image),MC7_ST_P(v),(int)x.fmt,s->w,s->h,slot,twin,gate);
}
static void mc7_st_draw_note(VkCommandBuffer cb){
    struct mc7_st_cb *s=mc7_st_cbget(cb);if(!s->rendering||!s->p)return;
    struct mc7_uw_cbs *uw=mc7_uw_cb(cb,false);
    bool twin=uw&&uw->bound==s->p&&uw->eff&&uw->eff!=s->p,gate=uw&&uw->gate;
    pthread_mutex_lock(&mc7_st_mu);
    struct mc7_st_pipe p=mc7_st_pipes[mc7_st_index(MC7_ST_P(s->p))];
    if(p.p==s->p&&mc7_st_count<MC7_ST_LIMIT){
        for(unsigned i=0;i<s->n;i++)mc7_st_output(s,&p,s->col[i],i,twin,gate);
        mc7_st_output(s,&p,s->depth,8,twin,gate);
        unsigned b=mc7_st_binding(p.fs);
        if(b&&s->set&&s->layout==p.layout){
            struct mc7_st_desc d=mc7_st_descs[mc7_st_di(s->set,b)];
            if(d.s==s->set&&d.b==b&&d.v){
                struct mc7_st_view x=mc7_st_viewof(d.v);
                uint64_t k=mc7_uw_mix(mc7_uw_mix(p.fs,MC7_ST_P(d.v)),MC7_ST_P(x.image));
                k=mc7_uw_mix(k,0x494e0000u+b*4u+(unsigned)twin+2u*(unsigned)gate);
                if(mc7_st_new(k))LOGI("P43 shadow-trace IN fs=%016llx set0binding=%u image=%llx view=%llx fmt=%d area=%ux%u twin=%d gate=%d",
                    (unsigned long long)p.fs,b,MC7_ST_P(x.image),MC7_ST_P(d.v),(int)x.fmt,s->w,s->h,twin,gate);
            }
        }
    }
    pthread_mutex_unlock(&mc7_st_mu);
}
static _Atomic(PFN_vkCreateGraphicsPipelines) mc7_st_gp_n;
static VKAPI_ATTR VkResult VKAPI_CALL mc7_st_gp(VkDevice d,VkPipelineCache cache,uint32_t n,const VkGraphicsPipelineCreateInfo *ci,const VkAllocationCallbacks *a,VkPipeline *out){
    VkResult r=atomic_load(&mc7_st_gp_n)(d,cache,n,ci,a,out);
    if(ci&&out){pthread_mutex_lock(&mc7_st_mu);
        for(uint32_t i=0;i<n;i++)if(out[i]){
            struct mc7_st_pipe p={.p=out[i],.layout=ci[i].layout};
            if(ci[i].pStages)for(uint32_t j=0;j<ci[i].stageCount;j++){
                const VkPipelineShaderStageCreateInfo *st=&ci[i].pStages[j];
                if(st->stage==VK_SHADER_STAGE_VERTEX_BIT)mc7_uw_class_hash(st->module,&p.vs);
                if(st->stage==VK_SHADER_STAGE_FRAGMENT_BIT)mc7_uw_class_hash(st->module,&p.fs);
            }
            mc7_st_pipes[mc7_st_index(MC7_ST_P(p.p))]=p;
        }pthread_mutex_unlock(&mc7_st_mu);}
    return r;
}
static _Atomic(PFN_vkDestroyPipeline) mc7_st_dp_n;
static VKAPI_ATTR void VKAPI_CALL mc7_st_dp(VkDevice d,VkPipeline p,const VkAllocationCallbacks *a){
    pthread_mutex_lock(&mc7_st_mu);struct mc7_st_pipe *x=&mc7_st_pipes[mc7_st_index(MC7_ST_P(p))];if(x->p==p)*x=(struct mc7_st_pipe){0};pthread_mutex_unlock(&mc7_st_mu);
    atomic_load(&mc7_st_dp_n)(d,p,a);
}
static _Atomic(PFN_vkCreateImageView) mc7_st_cv_n;
static VKAPI_ATTR VkResult VKAPI_CALL mc7_st_cv(VkDevice d,const VkImageViewCreateInfo *ci,const VkAllocationCallbacks *a,VkImageView *out){
    VkResult r=atomic_load(&mc7_st_cv_n)(d,ci,a,out);
    if(r==VK_SUCCESS&&ci&&out&&*out){pthread_mutex_lock(&mc7_st_mu);mc7_st_views[mc7_st_index(MC7_ST_P(*out))]=(struct mc7_st_view){*out,ci->image,ci->format};pthread_mutex_unlock(&mc7_st_mu);}return r;
}
static _Atomic(PFN_vkDestroyImageView) mc7_st_dv_n;
static VKAPI_ATTR void VKAPI_CALL mc7_st_dv(VkDevice d,VkImageView v,const VkAllocationCallbacks *a){
    pthread_mutex_lock(&mc7_st_mu);struct mc7_st_view *x=&mc7_st_views[mc7_st_index(MC7_ST_P(v))];if(x->v==v)*x=(struct mc7_st_view){0};pthread_mutex_unlock(&mc7_st_mu);atomic_load(&mc7_st_dv_n)(d,v,a);
}
static _Atomic(PFN_vkUpdateDescriptorSets) mc7_st_ud_n;
static VKAPI_ATTR void VKAPI_CALL mc7_st_ud(VkDevice d,uint32_t n,const VkWriteDescriptorSet *wr,uint32_t nc,const VkCopyDescriptorSet *cp){
    atomic_load(&mc7_st_ud_n)(d,n,wr,nc,cp);
    pthread_mutex_lock(&mc7_st_mu);
    for(uint32_t i=0;wr&&i<n;i++){
        const VkWriteDescriptorSet *x=&wr[i];unsigned b=x->dstBinding;
        if(b<260||b>268||x->dstArrayElement||!x->descriptorCount)continue;
        VkImageView v=VK_NULL_HANDLE;
        if(x->pImageInfo&&(x->descriptorType==VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER||x->descriptorType==VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE))v=x->pImageInfo[0].imageView;
        mc7_st_descs[mc7_st_di(x->dstSet,b)]=(struct mc7_st_desc){x->dstSet,b,v};
    }
    /* Conservative: copied or unusual descriptors may be missing rather than
     * attributing a stale image to a consumer. */
    for(uint32_t i=0;cp&&i<nc;i++)for(unsigned b=260;b<=268;b++){
        struct mc7_st_desc *x=&mc7_st_descs[mc7_st_di(cp[i].dstSet,b)];
        if(x->s==cp[i].dstSet&&x->b==b)*x=(struct mc7_st_desc){0};
    }
    pthread_mutex_unlock(&mc7_st_mu);
}
static _Atomic(PFN_vkCmdBindDescriptorSets) mc7_st_bs_n;
static VKAPI_ATTR void VKAPI_CALL mc7_st_bs(VkCommandBuffer cb,VkPipelineBindPoint bp,VkPipelineLayout l,uint32_t first,uint32_t n,const VkDescriptorSet *sets,uint32_t nd,const uint32_t *offs){
    atomic_load(&mc7_st_bs_n)(cb,bp,l,first,n,sets,nd,offs);
    if(bp==VK_PIPELINE_BIND_POINT_GRAPHICS&&first==0&&n&&sets){struct mc7_st_cb *s=mc7_st_cbget(cb);s->set=sets[0];s->layout=l;}
}
static _Atomic(PFN_vkCmdBindPipeline) mc7_st_bp_n;
static VKAPI_ATTR void VKAPI_CALL mc7_st_bp(VkCommandBuffer cb,VkPipelineBindPoint bp,VkPipeline p){
    atomic_load(&mc7_st_bp_n)(cb,bp,p);
    if(bp==VK_PIPELINE_BIND_POINT_GRAPHICS)mc7_st_cbget(cb)->p=p;
}
static _Atomic(PFN_vkBeginCommandBuffer) mc7_st_bc_n;
static VKAPI_ATTR VkResult VKAPI_CALL mc7_st_bc(VkCommandBuffer cb,const VkCommandBufferBeginInfo *bi){
    VkResult r=atomic_load(&mc7_st_bc_n)(cb,bi);if(r==VK_SUCCESS)*mc7_st_cbget(cb)=(struct mc7_st_cb){.cb=cb};return r;
}
static _Atomic(PFN_vkCmdBeginRendering) mc7_st_br_n,mc7_st_brk_n;
static void mc7_st_render(VkCommandBuffer cb,const VkRenderingInfo *ri){
    struct mc7_st_cb *s=mc7_st_cbget(cb);s->rendering=ri!=NULL;s->n=0;s->depth=VK_NULL_HANDLE;
    if(!ri)return;
    s->w=ri->renderArea.extent.width;s->h=ri->renderArea.extent.height;s->n=ri->pColorAttachments?(ri->colorAttachmentCount<8?ri->colorAttachmentCount:8):0;
    for(unsigned i=0;i<s->n;i++)s->col[i]=ri->pColorAttachments[i].imageView;
    if(ri->pDepthAttachment)s->depth=ri->pDepthAttachment->imageView;
}
static VKAPI_ATTR void VKAPI_CALL mc7_st_br(VkCommandBuffer cb,const VkRenderingInfo *ri){atomic_load(&mc7_st_br_n)(cb,ri);mc7_st_render(cb,ri);}
static VKAPI_ATTR void VKAPI_CALL mc7_st_brk(VkCommandBuffer cb,const VkRenderingInfo *ri){atomic_load(&mc7_st_brk_n)(cb,ri);mc7_st_render(cb,ri);}
static _Atomic(PFN_vkCmdEndRendering) mc7_st_er_n,mc7_st_erk_n;
static VKAPI_ATTR void VKAPI_CALL mc7_st_er(VkCommandBuffer cb){atomic_load(&mc7_st_er_n)(cb);mc7_st_cbget(cb)->rendering=false;}
static VKAPI_ATTR void VKAPI_CALL mc7_st_erk(VkCommandBuffer cb){atomic_load(&mc7_st_erk_n)(cb);mc7_st_cbget(cb)->rendering=false;}
static _Atomic(PFN_vkCmdDraw) mc7_st_d_n;
static VKAPI_ATTR void VKAPI_CALL mc7_st_d(VkCommandBuffer cb,uint32_t a,uint32_t b,uint32_t c,uint32_t d){mc7_st_draw_note(cb);atomic_load(&mc7_st_d_n)(cb,a,b,c,d);}
static _Atomic(PFN_vkCmdDrawIndexed) mc7_st_i_n;
static VKAPI_ATTR void VKAPI_CALL mc7_st_i(VkCommandBuffer cb,uint32_t a,uint32_t b,uint32_t c,int32_t d,uint32_t e){mc7_st_draw_note(cb);atomic_load(&mc7_st_i_n)(cb,a,b,c,d,e);}
static _Atomic(PFN_vkCmdDrawIndirect) mc7_st_di_n;
static VKAPI_ATTR void VKAPI_CALL mc7_st_dind(VkCommandBuffer cb,VkBuffer b,VkDeviceSize o,uint32_t n,uint32_t stride){mc7_st_draw_note(cb);atomic_load(&mc7_st_di_n)(cb,b,o,n,stride);}
static _Atomic(PFN_vkCmdDrawIndexedIndirect) mc7_st_ii_n;
static VKAPI_ATTR void VKAPI_CALL mc7_st_iind(VkCommandBuffer cb,VkBuffer b,VkDeviceSize o,uint32_t n,uint32_t stride){mc7_st_draw_note(cb);atomic_load(&mc7_st_ii_n)(cb,b,o,n,stride);}
static PFN_vkVoidFunction mc7_st_route(const char *name,PFN_vkVoidFunction f){
    if(!name||!f||!mc7_st_on())return f;
#define MC7_ST_ROUTE(n,fn,ptr) if(!strcmp(name,#n)){atomic_store(&ptr,(PFN_##n)f);return (PFN_vkVoidFunction)fn;}
    MC7_ST_ROUTE(vkCreateGraphicsPipelines,mc7_st_gp,mc7_st_gp_n)
    MC7_ST_ROUTE(vkDestroyPipeline,mc7_st_dp,mc7_st_dp_n)
    MC7_ST_ROUTE(vkCreateImageView,mc7_st_cv,mc7_st_cv_n)
    MC7_ST_ROUTE(vkDestroyImageView,mc7_st_dv,mc7_st_dv_n)
    MC7_ST_ROUTE(vkUpdateDescriptorSets,mc7_st_ud,mc7_st_ud_n)
    MC7_ST_ROUTE(vkCmdBindDescriptorSets,mc7_st_bs,mc7_st_bs_n)
    MC7_ST_ROUTE(vkCmdBindPipeline,mc7_st_bp,mc7_st_bp_n)
    MC7_ST_ROUTE(vkBeginCommandBuffer,mc7_st_bc,mc7_st_bc_n)
    MC7_ST_ROUTE(vkCmdBeginRendering,mc7_st_br,mc7_st_br_n)
    MC7_ST_ROUTE(vkCmdBeginRenderingKHR,mc7_st_brk,mc7_st_brk_n)
    MC7_ST_ROUTE(vkCmdEndRendering,mc7_st_er,mc7_st_er_n)
    MC7_ST_ROUTE(vkCmdEndRenderingKHR,mc7_st_erk,mc7_st_erk_n)
    MC7_ST_ROUTE(vkCmdDraw,mc7_st_d,mc7_st_d_n)
    MC7_ST_ROUTE(vkCmdDrawIndexed,mc7_st_i,mc7_st_i_n)
    MC7_ST_ROUTE(vkCmdDrawIndirect,mc7_st_dind,mc7_st_di_n)
    MC7_ST_ROUTE(vkCmdDrawIndexedIndirect,mc7_st_iind,mc7_st_ii_n)
#undef MC7_ST_ROUTE
    return f;
}
#undef MC7_ST_P
