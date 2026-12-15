#pragma once
/* FC exact 0.2.1, classic render passes. The preceding B4 diagnostic
 * observed dynamic rendering only; the device logs confirm classic RP.
 * Track only a 256x1 / 1x256 render area and at most 64 distinct pipeline
 * candidates. No GPU readback, extra commands, per-draw hooks or shader
 * replacement. Bind is not proof of a draw or a nonfinite output. */
static bool mc7_b9_fc(void){
    return p1_host_021(getenv("DM_BUILD_COMMIT"))&&p1_title("/0100C49025D3E000");
}
static atomic_bool b9_audit_on;
static pthread_mutex_t b9_audit_mu=PTHREAD_MUTEX_INITIALIZER;
struct b9_audit_pipe{VkPipeline p;uint64_t fs;int kind;};
static struct b9_audit_pipe b9_pipes[8192];
static uint64_t b9_seen[64];static unsigned b9_seen_n;
static unsigned b9_pipe_slot(VkPipeline p){
    uintptr_t v=(uintptr_t)p;return (unsigned)((v^(v>>11)^(v>>23))&8191u);
}
static void mc7_b9_note_pipes(uint32_t n,const VkGraphicsPipelineCreateInfo *ci,const VkPipeline *out){
    if(!ci||!out||!mc7_b9_fc())return;
    for(uint32_t i=0;i<n;i++){
        if(!out[i]||!ci[i].pStages)continue;
        uint64_t h=0;int kind=0;
        for(uint32_t k=0;k<ci[i].stageCount;k++)
            if(ci[i].pStages[k].stage==VK_SHADER_STAGE_FRAGMENT_BIT){h=mc7_mod_hash(ci[i].pStages[k].module);break;}
        if(!h)continue;
        if(ci[i].renderPass)kind=mc7_nr_rp_f32(ci[i].renderPass,ci[i].subpass);
        else for(const VkBaseInStructure *s=ci[i].pNext;s;s=s->pNext)
            if(s->sType==VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO){
                const VkPipelineRenderingCreateInfo *ri=(const VkPipelineRenderingCreateInfo *)s;
                if(ri->pColorAttachmentFormats)kind=mc7_nr_f32(ri->pColorAttachmentFormats,ri->colorAttachmentCount);
            }
        pthread_mutex_lock(&b9_audit_mu);
        b9_pipes[b9_pipe_slot(out[i])]=(struct b9_audit_pipe){out[i],h,kind};
        pthread_mutex_unlock(&b9_audit_mu);
    }
}
struct b9_audit_cb{VkCommandBuffer cb;VkPipeline bound;bool small;};
static _Thread_local struct b9_audit_cb b9_cbs[16];
static struct b9_audit_cb *b9_cb(VkCommandBuffer cb){
    uintptr_t v=(uintptr_t)cb;
    struct b9_audit_cb *s=&b9_cbs[(v^(v>>9)^(v>>17))&15u];
    if(s->cb!=cb)*s=(struct b9_audit_cb){.cb=cb};
    return s;
}
static void b9_log_bound(struct b9_audit_cb *s,const char *when){
    if(!s->small||!s->bound)return;
    pthread_mutex_lock(&b9_audit_mu);
    struct b9_audit_pipe p=b9_pipes[b9_pipe_slot(s->bound)];
    if(p.p==s->bound&&p.fs&&b9_seen_n<64){
        unsigned i=0;for(;i<b9_seen_n;i++)if(b9_seen[i]==p.fs)break;
        if(i==b9_seen_n){
            b9_seen[b9_seen_n++]=p.fs;
            LOGI("MC7 b9 FC small-target bound candidate fs=%016llx float_kinds=%d area=256x1-or-transposed when=%s (not a draw/readback)",(unsigned long long)p.fs,p.kind,when);
        }
    }
    pthread_mutex_unlock(&b9_audit_mu);
}
static void b9_begin_area(VkCommandBuffer cb,const VkRect2D *area){
    struct b9_audit_cb *s=b9_cb(cb);
    s->small=area&&((area->extent.width==256&&area->extent.height==1)||(area->extent.width==1&&area->extent.height==256));
    if(s->small)b9_log_bound(s,"begin");
}
static _Atomic(PFN_vkCmdBindPipeline) b9_bind_next;
static _Atomic(PFN_vkBeginCommandBuffer) b9_cbbegin_next;
static _Atomic(PFN_vkCmdBeginRenderPass) b9_rp_next;
static _Atomic(PFN_vkCmdBeginRenderPass2) b9_rp2_next,b9_rp2khr_next;
static _Atomic(PFN_vkCmdEndRenderPass) b9_erp_next;
static _Atomic(PFN_vkCmdEndRenderPass2) b9_erp2_next,b9_erp2khr_next;
static _Atomic(PFN_vkCmdBeginRendering) b9_dr_next,b9_drkhr_next;
static _Atomic(PFN_vkCmdEndRendering) b9_edr_next,b9_edrkhr_next;
static _Atomic(PFN_vkDestroyPipeline) b9_dp_next;
static VKAPI_ATTR void VKAPI_CALL b9_bind(VkCommandBuffer cb,VkPipelineBindPoint bp,VkPipeline p){
    PFN_vkCmdBindPipeline f=atomic_load(&b9_bind_next);if(f)f(cb,bp,p);
    if(bp==VK_PIPELINE_BIND_POINT_GRAPHICS){struct b9_audit_cb *s=b9_cb(cb);s->bound=p;if(s->small)b9_log_bound(s,"bind");}
}
static VKAPI_ATTR VkResult VKAPI_CALL b9_cbbegin(VkCommandBuffer cb,const VkCommandBufferBeginInfo *bi){
    PFN_vkBeginCommandBuffer f=atomic_load(&b9_cbbegin_next);if(!f)return VK_ERROR_INITIALIZATION_FAILED;
    VkResult r=f(cb,bi);if(r==VK_SUCCESS)*b9_cb(cb)=(struct b9_audit_cb){.cb=cb};return r;
}
static VKAPI_ATTR void VKAPI_CALL b9_rp(VkCommandBuffer cb,const VkRenderPassBeginInfo *bi,VkSubpassContents c){
    PFN_vkCmdBeginRenderPass f=atomic_load(&b9_rp_next);if(!f)return;f(cb,bi,c);b9_begin_area(cb,bi?&bi->renderArea:NULL);
}
#define B9_RP2(fn,slot) static VKAPI_ATTR void VKAPI_CALL fn(VkCommandBuffer cb,const VkRenderPassBeginInfo *bi,const VkSubpassBeginInfo *sb){PFN_vkCmdBeginRenderPass2 f=atomic_load(&slot);if(!f)return;f(cb,bi,sb);b9_begin_area(cb,bi?&bi->renderArea:NULL);}
B9_RP2(b9_rp2,b9_rp2_next)
B9_RP2(b9_rp2khr,b9_rp2khr_next)
#undef B9_RP2
static VKAPI_ATTR void VKAPI_CALL b9_erp(VkCommandBuffer cb){PFN_vkCmdEndRenderPass f=atomic_load(&b9_erp_next);if(f)f(cb);b9_cb(cb)->small=false;}
#define B9_ERP2(fn,slot) static VKAPI_ATTR void VKAPI_CALL fn(VkCommandBuffer cb,const VkSubpassEndInfo *e){PFN_vkCmdEndRenderPass2 f=atomic_load(&slot);if(f)f(cb,e);b9_cb(cb)->small=false;}
B9_ERP2(b9_erp2,b9_erp2_next)
B9_ERP2(b9_erp2khr,b9_erp2khr_next)
#undef B9_ERP2
#define B9_DR(fn,slot) static VKAPI_ATTR void VKAPI_CALL fn(VkCommandBuffer cb,const VkRenderingInfo *ri){PFN_vkCmdBeginRendering f=atomic_load(&slot);if(!f)return;f(cb,ri);b9_begin_area(cb,ri?&ri->renderArea:NULL);}
B9_DR(b9_dr,b9_dr_next)
B9_DR(b9_drkhr,b9_drkhr_next)
#undef B9_DR
#define B9_EDR(fn,slot) static VKAPI_ATTR void VKAPI_CALL fn(VkCommandBuffer cb){PFN_vkCmdEndRendering f=atomic_load(&slot);if(f)f(cb);b9_cb(cb)->small=false;}
B9_EDR(b9_edr,b9_edr_next)
B9_EDR(b9_edrkhr,b9_edrkhr_next)
#undef B9_EDR
static VKAPI_ATTR void VKAPI_CALL b9_dp(VkDevice dev,VkPipeline p,const VkAllocationCallbacks *a){
    pthread_mutex_lock(&b9_audit_mu);unsigned k=b9_pipe_slot(p);
    if(b9_pipes[k].p==p)b9_pipes[k]=(struct b9_audit_pipe){0};
    pthread_mutex_unlock(&b9_audit_mu);
    PFN_vkDestroyPipeline f=atomic_load(&b9_dp_next);if(f)f(dev,p,a);
}
static PFN_vkVoidFunction mc7_b9_route(const char *name,PFN_vkVoidFunction f){
    if(!f||!name||!mc7_b9_fc())return f;
    if(!atomic_exchange(&b9_audit_on,true))LOGI("MC7 b9 FC small-target audit enabled: classic/dynamic render area, no per-draw hook");
#define B9_ROUTE(n,slot,T,fn) if(!strcmp(name,n)){atomic_store(&slot,(T)f);return (PFN_vkVoidFunction)fn;}
    B9_ROUTE("vkCmdBindPipeline",b9_bind_next,PFN_vkCmdBindPipeline,b9_bind)
    B9_ROUTE("vkBeginCommandBuffer",b9_cbbegin_next,PFN_vkBeginCommandBuffer,b9_cbbegin)
    B9_ROUTE("vkCmdBeginRenderPass",b9_rp_next,PFN_vkCmdBeginRenderPass,b9_rp)
    B9_ROUTE("vkCmdBeginRenderPass2",b9_rp2_next,PFN_vkCmdBeginRenderPass2,b9_rp2)
    B9_ROUTE("vkCmdBeginRenderPass2KHR",b9_rp2khr_next,PFN_vkCmdBeginRenderPass2,b9_rp2khr)
    B9_ROUTE("vkCmdEndRenderPass",b9_erp_next,PFN_vkCmdEndRenderPass,b9_erp)
    B9_ROUTE("vkCmdEndRenderPass2",b9_erp2_next,PFN_vkCmdEndRenderPass2,b9_erp2)
    B9_ROUTE("vkCmdEndRenderPass2KHR",b9_erp2khr_next,PFN_vkCmdEndRenderPass2,b9_erp2khr)
    B9_ROUTE("vkCmdBeginRendering",b9_dr_next,PFN_vkCmdBeginRendering,b9_dr)
    B9_ROUTE("vkCmdBeginRenderingKHR",b9_drkhr_next,PFN_vkCmdBeginRendering,b9_drkhr)
    B9_ROUTE("vkCmdEndRendering",b9_edr_next,PFN_vkCmdEndRendering,b9_edr)
    B9_ROUTE("vkCmdEndRenderingKHR",b9_edrkhr_next,PFN_vkCmdEndRendering,b9_edrkhr)
    B9_ROUTE("vkDestroyPipeline",b9_dp_next,PFN_vkDestroyPipeline,b9_dp)
#undef B9_ROUTE
    return f;
}
