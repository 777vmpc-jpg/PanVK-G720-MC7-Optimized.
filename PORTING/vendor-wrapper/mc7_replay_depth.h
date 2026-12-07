/* SPDX-License-Identifier: GPL-3.0-or-later
 * P40.78-R1: restricted camera-depth experiment. No change to original UW
 * color pipelines; retain native depth unless exact shader and scope match.
 */
#pragma once
static bool mc7_rd_hash(uint64_t h){
    return h==0x46f8f2037ad8e5baull||h==0xf5a4f2c84e51dc57ull||h==0x69a613b3b9c2f37dull;
}
static bool mc7_rd_on(void){
    const char *p=getenv("DM_TEMP"),*e=getenv("MC7_UW_REPLAY_DEPTH");
    return p&&strstr(p,"/0100C49025D3E000")&&(!e||strcmp(e,"0")!=0);
}
static bool mc7_rd_area(const VkRenderingInfo *ri){
    if(!ri||ri->colorAttachmentCount||!ri->pDepthAttachment||!ri->pDepthAttachment->imageView||
       ri->pStencilAttachment||ri->layerCount!=1||ri->viewMask||ri->renderArea.offset.x||ri->renderArea.offset.y)return false;
    uint32_t w=ri->renderArea.extent.width,h=ri->renderArea.extent.height;
    return (w==1280&&h==720)||(w==640&&h==360)||(w==320&&h==180);
}
static bool mc7_rd_format(const VkPipelineRenderingCreateInfo *ri){
    return ri&&ri->colorAttachmentCount==0&&ri->depthAttachmentFormat==VK_FORMAT_D32_SFLOAT&&
        ri->stencilAttachmentFormat==VK_FORMAT_UNDEFINED&&!ri->viewMask;
}
static pthread_mutex_t mc7_rd_mu=PTHREAD_MUTEX_INITIALIZER;
static struct {VkShaderModule m;uint64_t h;} mc7_rd_mod[64];
static void mc7_rd_note(VkShaderModule m,uint64_t h,bool transformed){
    if(!mc7_rd_on()||!mc7_rd_hash(h)||!m)return;
    LOGI("P43 replay depth candidate shader %016llx transform=%d",(unsigned long long)h,transformed);
    if(!transformed)return;
    pthread_mutex_lock(&mc7_rd_mu);
    for(unsigned i=0;i<64;i++)if(!mc7_rd_mod[i].m||mc7_rd_mod[i].m==m){mc7_rd_mod[i].m=m;mc7_rd_mod[i].h=h;break;}
    pthread_mutex_unlock(&mc7_rd_mu);
}
static void mc7_rd_forget(VkShaderModule m){
    if(!mc7_rd_on())return;
    pthread_mutex_lock(&mc7_rd_mu);
    for(unsigned i=0;i<64;i++)if(mc7_rd_mod[i].m==m){mc7_rd_mod[i].m=VK_NULL_HANDLE;mc7_rd_mod[i].h=0;}
    pthread_mutex_unlock(&mc7_rd_mu);
}
static uint64_t mc7_rd_module(VkShaderModule m){
    uint64_t h=0;pthread_mutex_lock(&mc7_rd_mu);
    for(unsigned i=0;i<64;i++)if(mc7_rd_mod[i].m==m){h=mc7_rd_mod[i].h;break;}
    pthread_mutex_unlock(&mc7_rd_mu);return h;
}
struct mc7_rd_pair{VkPipeline p,t;uint64_t h;};
static struct mc7_rd_pair mc7_rd_pairs[256];
static unsigned mc7_rd_index(VkPipeline p){return (unsigned)(((uint64_t)(uintptr_t)p*0x9e3779b97f4a7c15ull)>>56);}
static _Atomic(PFN_vkDestroyPipeline) mc7_rd_destroy_n;
static struct mc7_rd_pair mc7_rd_pair(VkPipeline p){
    pthread_mutex_lock(&mc7_rd_mu);struct mc7_rd_pair a=mc7_rd_pairs[mc7_rd_index(p)];pthread_mutex_unlock(&mc7_rd_mu);
    return a.p==p?a:(struct mc7_rd_pair){0};
}
static VKAPI_ATTR void VKAPI_CALL mc7_rd_destroy(VkDevice d,VkPipeline p,const VkAllocationCallbacks *a){
    pthread_mutex_lock(&mc7_rd_mu);struct mc7_rd_pair *q=&mc7_rd_pairs[mc7_rd_index(p)];VkPipeline t=VK_NULL_HANDLE;
    if(q->p==p){t=q->t;*q=(struct mc7_rd_pair){0};}pthread_mutex_unlock(&mc7_rd_mu);
    PFN_vkDestroyPipeline f=atomic_load(&mc7_rd_destroy_n);if(f){if(t)f(d,t,a);f(d,p,a);}
}
static VKAPI_ATTR VkResult VKAPI_CALL mc7_rd_pipelines(VkDevice d,VkPipelineCache cache,uint32_t n,const VkGraphicsPipelineCreateInfo *ci,const VkAllocationCallbacks *a,VkPipeline *out){
    VkResult r=mc7_uw_pipelines(d,cache,n,ci,a,out);
    PFN_vkCreateGraphicsPipelines next=atomic_load(&mc7_uw_pipes_next);
    PFN_vkDestroyPipeline destroy=atomic_load(&mc7_rd_destroy_n);
    if(r!=VK_SUCCESS||!next||!destroy||!ci||!out||!n||n>16||!mc7_rd_on())return r;
    for(uint32_t i=0;i<n;i++){
        if(!out[i]||!ci[i].pStages||ci[i].stageCount>2||ci[i].renderPass)continue;
        const VkPipelineRenderingCreateInfo *ri=NULL;
        for(const VkBaseInStructure *p=(const VkBaseInStructure *)ci[i].pNext;p;p=p->pNext)
            if(p->sType==VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO)ri=(const VkPipelineRenderingCreateInfo *)p;
        if(!mc7_rd_format(ri)||(ci[i].pRasterizationState&&ci[i].pRasterizationState->depthBiasEnable))continue;
        int vs=-1;bool other=false;
        for(unsigned j=0;j<ci[i].stageCount;j++){
            VkShaderStageFlagBits st=ci[i].pStages[j].stage;
            if(st==VK_SHADER_STAGE_VERTEX_BIT)vs=(int)j;else if(st!=VK_SHADER_STAGE_FRAGMENT_BIT)other=true;
        }
        if(vs<0||other)continue;
        uint64_t h=mc7_rd_module(ci[i].pStages[vs].module);if(!h)continue;
        const VkSpecializationInfo *old=ci[i].pStages[vs].pSpecializationInfo;
        uint32_t ne=old?old->mapEntryCount:0;size_t ds=old?old->dataSize:0;
        if(ne>32||ds>256||(ne&&!old->pMapEntries)||(ds&&!old->pData))continue;
        bool taken=false;for(unsigned j=0;j<ne;j++)if(old->pMapEntries[j].constantID==MC7_UW_SPEC)taken=true;
        if(taken)continue;
        VkSpecializationMapEntry me[33];uint8_t data[264]={0};if(ne)memcpy(me,old->pMapEntries,ne*sizeof(*me));if(ds)memcpy(data,old->pData,ds);
        size_t off=(ds+3)&~(size_t)3;float k=mc7_uw_k();memcpy(data+off,&k,4);
        me[ne]=(VkSpecializationMapEntry){MC7_UW_SPEC,(uint32_t)off,4};
        VkSpecializationInfo sp={ne+1,me,off+4,data};
        VkPipelineShaderStageCreateInfo st[2];memcpy(st,ci[i].pStages,ci[i].stageCount*sizeof(*st));st[vs].pSpecializationInfo=&sp;
        VkGraphicsPipelineCreateInfo copy=ci[i];copy.pStages=st;copy.flags&=~(VkPipelineCreateFlags)VK_PIPELINE_CREATE_DERIVATIVE_BIT;copy.basePipelineHandle=VK_NULL_HANDLE;copy.basePipelineIndex=-1;
        VkPipeline t=VK_NULL_HANDLE;VkResult tr=next(d,cache,1,&copy,a,&t);
        if(tr!=VK_SUCCESS||!t){if(t)destroy(d,t,a);LOGI("P43 replay depth twin failed %016llx result=%d",(unsigned long long)h,tr);continue;}
        pthread_mutex_lock(&mc7_rd_mu);struct mc7_rd_pair *q=&mc7_rd_pairs[mc7_rd_index(out[i])];bool ok=!q->p;
        if(ok){*q=(struct mc7_rd_pair){out[i],t,h};}
        pthread_mutex_unlock(&mc7_rd_mu);
        if(!ok)destroy(d,t,a);else LOGI("P43 replay depth twin ready %016llx k=%.4f",(unsigned long long)h,k);
    }
    return r;
}
struct mc7_rd_cb{VkCommandBuffer cb;VkPipeline bound,eff;bool screen,render;uint32_t w,h;};
static _Thread_local struct mc7_rd_cb mc7_rd_tls[16];
static _Thread_local unsigned mc7_rd_rr;
static struct mc7_rd_cb *mc7_rd_state(VkCommandBuffer cb){
    for(unsigned i=0;i<16;i++)if(mc7_rd_tls[i].cb==cb)return &mc7_rd_tls[i];
    struct mc7_rd_cb *s=&mc7_rd_tls[mc7_rd_rr++&15u];*s=(struct mc7_rd_cb){.cb=cb};return s;
}
static _Atomic(PFN_vkCmdBindPipeline) mc7_rd_bind_n;
static void mc7_rd_log(struct mc7_rd_cb *s,struct mc7_rd_pair p,bool used){
    if(!s->render||!p.p)return;
    static atomic_uint n;unsigned i=atomic_fetch_add(&n,1);
    if(i<128)LOGI("P43 replay depth use %016llx area=%ux%u camera=%d twin=%d",(unsigned long long)p.h,s->w,s->h,s->screen,used);
}
static void mc7_rd_settle(VkCommandBuffer cb,struct mc7_rd_cb *s){
    if(!s->bound)return;
    struct mc7_rd_pair p=mc7_rd_pair(s->bound);
    VkPipeline t=s->screen&&p.t?p.t:s->bound;
    PFN_vkCmdBindPipeline b=atomic_load(&mc7_rd_bind_n);
    if(b&&t!=s->eff){b(cb,VK_PIPELINE_BIND_POINT_GRAPHICS,t);s->eff=t;}
    mc7_rd_log(s,p,t!=s->bound);
}
static VKAPI_ATTR void VKAPI_CALL mc7_rd_bind(VkCommandBuffer cb,VkPipelineBindPoint bp,VkPipeline p){
    PFN_vkCmdBindPipeline b=atomic_load(&mc7_rd_bind_n);if(!b)return;
    if(bp!=VK_PIPELINE_BIND_POINT_GRAPHICS){b(cb,bp,p);return;}
    struct mc7_rd_cb *s=mc7_rd_state(cb);struct mc7_rd_pair q=mc7_rd_pair(p);
    VkPipeline t=s->screen&&q.t?q.t:p;b(cb,bp,t);s->bound=p;s->eff=t;mc7_rd_log(s,q,t!=p);
}
static _Atomic(PFN_vkCmdBeginRendering) mc7_rd_br_n,mc7_rd_brk_n;
static void mc7_rd_begin(VkCommandBuffer cb,const VkRenderingInfo *ri){
    struct mc7_rd_cb *s=mc7_rd_state(cb);s->render=true;s->screen=mc7_rd_area(ri);
    s->w=ri?ri->renderArea.extent.width:0;s->h=ri?ri->renderArea.extent.height:0;mc7_rd_settle(cb,s);
}
static VKAPI_ATTR void VKAPI_CALL mc7_rd_br(VkCommandBuffer cb,const VkRenderingInfo *ri){atomic_load(&mc7_rd_br_n)(cb,ri);mc7_rd_begin(cb,ri);}
static VKAPI_ATTR void VKAPI_CALL mc7_rd_brk(VkCommandBuffer cb,const VkRenderingInfo *ri){atomic_load(&mc7_rd_brk_n)(cb,ri);mc7_rd_begin(cb,ri);}
static _Atomic(PFN_vkCmdEndRendering) mc7_rd_er_n,mc7_rd_erk_n;
static void mc7_rd_end(VkCommandBuffer cb){struct mc7_rd_cb *s=mc7_rd_state(cb);s->screen=false;s->render=false;mc7_rd_settle(cb,s);}
static VKAPI_ATTR void VKAPI_CALL mc7_rd_er(VkCommandBuffer cb){atomic_load(&mc7_rd_er_n)(cb);mc7_rd_end(cb);}
static VKAPI_ATTR void VKAPI_CALL mc7_rd_erk(VkCommandBuffer cb){atomic_load(&mc7_rd_erk_n)(cb);mc7_rd_end(cb);}
static _Atomic(PFN_vkBeginCommandBuffer) mc7_rd_bc_n;
static VKAPI_ATTR VkResult VKAPI_CALL mc7_rd_bc(VkCommandBuffer cb,const VkCommandBufferBeginInfo *bi){
    VkResult r=atomic_load(&mc7_rd_bc_n)(cb,bi);if(r==VK_SUCCESS)*mc7_rd_state(cb)=(struct mc7_rd_cb){.cb=cb};return r;
}
static PFN_vkVoidFunction mc7_rd_route(const char *name,PFN_vkVoidFunction f){
    if(!f||!name||!mc7_rd_on())return f;
#define RD(n,fn,ptr) if(!strcmp(name,#n)){atomic_store(&ptr,(PFN_##n)f);return (PFN_vkVoidFunction)fn;}
    RD(vkDestroyPipeline,mc7_rd_destroy,mc7_rd_destroy_n)
    RD(vkCmdBindPipeline,mc7_rd_bind,mc7_rd_bind_n)
    RD(vkCmdBeginRendering,mc7_rd_br,mc7_rd_br_n)
    RD(vkCmdBeginRenderingKHR,mc7_rd_brk,mc7_rd_brk_n)
    RD(vkCmdEndRendering,mc7_rd_er,mc7_rd_er_n)
    RD(vkCmdEndRenderingKHR,mc7_rd_erk,mc7_rd_erk_n)
    RD(vkBeginCommandBuffer,mc7_rd_bc,mc7_rd_bc_n)
#undef RD
    return f;
}
