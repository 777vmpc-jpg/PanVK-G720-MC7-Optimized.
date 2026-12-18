/* SPDX-License-Identifier: GPL-3.0-or-later
 * P40: VK_EXT_attachment_feedback_loop_layout + _dynamic_state emulated in
 * the bridge for Hogwarts (118.40.34).
 *
 * The host announces a draw that samples a level its own pass draws into
 * through vkCmdSetAttachmentFeedbackLoopEnableEXT; on a tiling GPU the
 * sample otherwise reads what the image held before the pass (host
 * vka_draw.c). The vendor driver lacks both extensions, so the host never
 * announced it on this device, while PanVK, which has them, drew Hogwarts'
 * lighting right (its log: "feedback loop: fragment a11fb1bc400662ed
 * samples its pass's own colour attachment (128 x 128)").
 *
 * Emulation: both extensions and their features are reported to the host
 * and kept from the vendor device; the dynamic state is removed from
 * pipelines; and when a draw enables the loop inside dynamic rendering,
 * the pass is ended, a by-region-free memory barrier makes its attachment
 * writes visible to fragment sampling, and the pass begins again with
 * every attachment loaded, so the draw samples what the pass drew so far.
 */
#pragma once

static _Atomic(PFN_vkCmdBeginRendering) p40_fbl_begin_native;
static _Atomic(PFN_vkCmdEndRendering) p40_fbl_end_native;
static _Atomic(PFN_vkCmdBeginRenderPass) p40_fbl_begin_rp_native;
static _Atomic(PFN_vkCmdEndRenderPass) p40_fbl_end_rp_native;
static _Atomic(PFN_vkCreateGraphicsPipelines) p40_fbl_pipes_next;
static atomic_uint_fast64_t p40_fbl_splits,p40_fbl_enables;

struct p40_fbl_rp_ent {
    VkRenderPass rp,load_rp;
    uint32_t ncol;
    bool has_depth,owned;
    struct p40_fbl_rp_ent *next;
};
static struct p40_fbl_rp_ent *p40_fbl_rpmap[128];
static pthread_mutex_t p40_fbl_rpmu=PTHREAD_MUTEX_INITIALIZER;
static unsigned p40_fbl_rpkey(VkRenderPass rp){return (unsigned)(((uintptr_t)rp^((uintptr_t)rp>>9))&127u);}

static bool p40_fbl_name(const char *e){
    return !strcmp(e,VK_EXT_ATTACHMENT_FEEDBACK_LOOP_LAYOUT_EXTENSION_NAME)||
           !strcmp(e,VK_EXT_ATTACHMENT_FEEDBACK_LOOP_DYNAMIC_STATE_EXTENSION_NAME);
}
/* Features: set the two feedback-loop structures of a features2 chain. */
static void p40_fbl_features(VkPhysicalDeviceFeatures2 *f){
    for(VkBaseOutStructure *p=(VkBaseOutStructure *)f->pNext;p;p=p->pNext){
        if(p->sType==VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ATTACHMENT_FEEDBACK_LOOP_LAYOUT_FEATURES_EXT)
            ((VkPhysicalDeviceAttachmentFeedbackLoopLayoutFeaturesEXT *)p)->attachmentFeedbackLoopLayout=VK_TRUE;
        if(p->sType==VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ATTACHMENT_FEEDBACK_LOOP_DYNAMIC_STATE_FEATURES_EXT)
            ((VkPhysicalDeviceAttachmentFeedbackLoopDynamicStateFeaturesEXT *)p)->attachmentFeedbackLoopDynamicState=VK_TRUE;
    }
}
/* Rendering state of a command buffer (struct bc_cmd fields fbl_*). */
static void p40_fbl_save(struct bc_cmd *c,const VkRenderingInfo *ri){
    c->fbl_in=false;c->fbl_classic=false;
    if(!ri||ri->colorAttachmentCount>8)return;
    c->fbl_ri=*ri;c->fbl_ri.pNext=NULL;
    for(uint32_t i=0;i<ri->colorAttachmentCount;i++)c->fbl_col[i]=ri->pColorAttachments[i];
    c->fbl_ri.pColorAttachments=ri->colorAttachmentCount?c->fbl_col:NULL;
    c->fbl_has_depth=ri->pDepthAttachment!=NULL;
    if(c->fbl_has_depth){c->fbl_depth=*ri->pDepthAttachment;c->fbl_ri.pDepthAttachment=&c->fbl_depth;}
    c->fbl_has_stencil=ri->pStencilAttachment!=NULL;
    if(c->fbl_has_stencil){c->fbl_stencil=*ri->pStencilAttachment;c->fbl_ri.pStencilAttachment=&c->fbl_stencil;}
    c->fbl_in=true;
}
/* 118.40.61: every attachment of a pass is stored (MC7_FBL_STORE=0 keeps the
 * host's store ops). The 118.40.34 split gave up on a pass whose depth was
 * not stored, and the draw then sampled a depth attachment still in tile
 * memory (the host keeps such passes open once feedback loops are on); the
 * picture went black. With every attachment stored, each loop can split. */
static bool p40_fbl_store(void){
    static int s=-1;
    if(s<0){const char *e=getenv("MC7_FBL_STORE");s=!(e&&!strcmp(e,"0"));}
    return s!=0;
}
static atomic_uint_fast64_t p40_fbl_forced;
static void p40_fbl_force(VkRenderingAttachmentInfo *a){
    if(a&&a->imageView&&a->storeOp!=VK_ATTACHMENT_STORE_OP_STORE){a->storeOp=VK_ATTACHMENT_STORE_OP_STORE;
        atomic_fetch_add_explicit(&p40_fbl_forced,1,memory_order_relaxed);}
}
static void p40_fbl_rp_put(VkRenderPass rp,VkRenderPass load_rp,uint32_t ncol,bool has_depth,bool owned){
    if(!rp||!load_rp)return;
    struct p40_fbl_rp_ent *e=calloc(1,sizeof(*e));
    if(!e)return;
    e->rp=rp;e->load_rp=load_rp;e->ncol=ncol;e->has_depth=has_depth;e->owned=owned;
    unsigned k=p40_fbl_rpkey(rp);
    pthread_mutex_lock(&p40_fbl_rpmu);
    e->next=p40_fbl_rpmap[k];p40_fbl_rpmap[k]=e;
    pthread_mutex_unlock(&p40_fbl_rpmu);
}
static VkRenderPass p40_fbl_rp_find(VkRenderPass rp,uint32_t *ncol,bool *has_depth){
    VkRenderPass out=VK_NULL_HANDLE;
    if(!rp)return out;
    pthread_mutex_lock(&p40_fbl_rpmu);
    for(struct p40_fbl_rp_ent *e=p40_fbl_rpmap[p40_fbl_rpkey(rp)];e;e=e->next)
        if(e->rp==rp){out=e->load_rp;if(ncol)*ncol=e->ncol;if(has_depth)*has_depth=e->has_depth;break;}
    pthread_mutex_unlock(&p40_fbl_rpmu);
    return out;
}
static VkResult p40_fbl_create_rp(PFN_vkCreateRenderPass fn,VkDevice dev,const VkRenderPassCreateInfo *ci,
    const VkAllocationCallbacks *a,VkRenderPass *out){
    if(!p40_fbl_emu()||!ci||ci->subpassCount!=1||!ci->pSubpasses||ci->attachmentCount>9||
       (ci->attachmentCount&&!ci->pAttachments))return fn(dev,ci,a,out);
    VkAttachmentDescription at[9];
    const bool st=p40_fbl_store();
    bool all_load=true;
    for(uint32_t i=0;i<ci->attachmentCount;i++){
        at[i]=ci->pAttachments[i];
        if(st&&at[i].storeOp!=VK_ATTACHMENT_STORE_OP_STORE){
            at[i].storeOp=VK_ATTACHMENT_STORE_OP_STORE;
            atomic_fetch_add_explicit(&p40_fbl_forced,1,memory_order_relaxed);
        }
        if(at[i].loadOp!=VK_ATTACHMENT_LOAD_OP_LOAD||at[i].storeOp!=VK_ATTACHMENT_STORE_OP_STORE||
           at[i].stencilLoadOp==VK_ATTACHMENT_LOAD_OP_CLEAR||at[i].initialLayout!=at[i].finalLayout)
            all_load=false;
    }
    VkRenderPassCreateInfo mod=*ci;
    if(ci->attachmentCount)mod.pAttachments=at;
    VkResult r=fn(dev,&mod,a,out);
    if(r!=VK_SUCCESS||!out||!*out)return r;
    VkRenderPass load_rp=VK_NULL_HANDLE;bool owned=false;
    if(all_load)load_rp=*out;
    else{
        VkAttachmentDescription lat[9];
        for(uint32_t i=0;i<ci->attachmentCount;i++){
            lat[i]=at[i];
            lat[i].loadOp=VK_ATTACHMENT_LOAD_OP_LOAD;
            lat[i].storeOp=VK_ATTACHMENT_STORE_OP_STORE;
            if(lat[i].stencilLoadOp==VK_ATTACHMENT_LOAD_OP_CLEAR)lat[i].stencilLoadOp=VK_ATTACHMENT_LOAD_OP_LOAD;
            if(lat[i].finalLayout!=VK_IMAGE_LAYOUT_UNDEFINED)lat[i].initialLayout=lat[i].finalLayout;
        }
        VkRenderPassCreateInfo lci=mod;
        if(ci->attachmentCount)lci.pAttachments=lat;
        if(fn(dev,&lci,a,&load_rp)==VK_SUCCESS&&load_rp)owned=true;
    }
    if(load_rp){
        const VkSubpassDescription *sp=&ci->pSubpasses[0];
        const bool hd=sp->pDepthStencilAttachment&&sp->pDepthStencilAttachment->attachment!=VK_ATTACHMENT_UNUSED;
        p40_fbl_rp_put(*out,load_rp,sp->colorAttachmentCount,hd,owned);
    }
    return r;
}
static void p40_fbl_destroy_rp(PFN_vkDestroyRenderPass fn,VkDevice dev,VkRenderPass rp,const VkAllocationCallbacks *a){
    VkRenderPass extra=VK_NULL_HANDLE;
    if(rp){
        unsigned k=p40_fbl_rpkey(rp);
        pthread_mutex_lock(&p40_fbl_rpmu);
        struct p40_fbl_rp_ent **p=&p40_fbl_rpmap[k];
        while(*p&&(*p)->rp!=rp)p=&(*p)->next;
        if(*p){struct p40_fbl_rp_ent *e=*p;*p=e->next;if(e->owned)extra=e->load_rp;free(e);}
        pthread_mutex_unlock(&p40_fbl_rpmu);
    }
    if(extra&&fn)fn(dev,extra,a);
}
static VKAPI_ATTR void VKAPI_CALL p40_fbl_begin(VkCommandBuffer cb,const VkRenderingInfo *ri){
    PFN_vkCmdBeginRendering fn=atomic_load(&p40_fbl_begin_native);
    VkRenderingInfo mod;VkRenderingAttachmentInfo col[8],dep,ste;
    if(ri&&p40_fbl_store()&&ri->colorAttachmentCount<=8){
        mod=*ri;
        for(uint32_t i=0;i<ri->colorAttachmentCount;i++){col[i]=ri->pColorAttachments[i];p40_fbl_force(&col[i]);}
        if(ri->colorAttachmentCount)mod.pColorAttachments=col;
        if(ri->pDepthAttachment){dep=*ri->pDepthAttachment;p40_fbl_force(&dep);mod.pDepthAttachment=&dep;}
        if(ri->pStencilAttachment){ste=*ri->pStencilAttachment;p40_fbl_force(&ste);mod.pStencilAttachment=&ste;}
        ri=&mod;
    }
    if(fn)fn(cb,ri);
    struct bc_cmd *c=bc_find_cmd(cb);
    if(c){p40_fbl_save(c,ri);c->fbl_drawn=false;c->fbl_aspects=0;}
}
static VKAPI_ATTR void VKAPI_CALL p40_fbl_end(VkCommandBuffer cb){
    PFN_vkCmdEndRendering fn=atomic_load(&p40_fbl_end_native);
    if(fn)fn(cb);
    struct bc_cmd *c=bc_find_cmd(cb);
    if(c){c->fbl_in=false;c->fbl_classic=false;c->fbl_drawn=false;c->fbl_aspects=0;}
}
static VKAPI_ATTR void VKAPI_CALL p40_fbl_begin_rp(VkCommandBuffer cb,const VkRenderPassBeginInfo *bi,VkSubpassContents sc){
    PFN_vkCmdBeginRenderPass fn=atomic_load(&p40_fbl_begin_rp_native);
    if(fn)fn(cb,bi,sc);
    struct bc_cmd *c=bc_find_cmd(cb);
    if(!c)return;
    c->fbl_in=false;c->fbl_classic=false;c->fbl_drawn=false;c->fbl_aspects=0;
    if(!bi||sc!=VK_SUBPASS_CONTENTS_INLINE)return;
    uint32_t ncol=0;bool hd=false;
    VkRenderPass load_rp=p40_fbl_rp_find(bi->renderPass,&ncol,&hd);
    if(!load_rp)return;
    uint32_t nv=0;
    for(const VkBaseInStructure *p=(const VkBaseInStructure *)bi->pNext;p;p=p->pNext){
        if(p->sType==VK_STRUCTURE_TYPE_RENDER_PASS_ATTACHMENT_BEGIN_INFO){
            const VkRenderPassAttachmentBeginInfo *ab=(const VkRenderPassAttachmentBeginInfo *)p;
            if(ab->attachmentCount>9)return;
            nv=ab->attachmentCount;
            if(nv&&ab->pAttachments)memcpy(c->fbl_views,ab->pAttachments,nv*sizeof(VkImageView));
            break;
        }
    }
    c->fbl_rp_load=load_rp;c->fbl_fb=bi->framebuffer;c->fbl_area=bi->renderArea;
    c->fbl_nviews=nv;c->fbl_ncol=ncol;c->fbl_has_depth=hd;c->fbl_classic=true;
}
static VKAPI_ATTR void VKAPI_CALL p40_fbl_end_rp(VkCommandBuffer cb){
    PFN_vkCmdEndRenderPass fn=atomic_load(&p40_fbl_end_rp_native);
    if(fn)fn(cb);
    struct bc_cmd *c=bc_find_cmd(cb);
    if(c){c->fbl_classic=false;c->fbl_in=false;c->fbl_drawn=false;c->fbl_aspects=0;}
}
static void p40_fbl_barrier(PFN_vkCmdPipelineBarrier bar,VkCommandBuffer cb){
    VkMemoryBarrier mb={.sType=VK_STRUCTURE_TYPE_MEMORY_BARRIER,
        .srcAccessMask=VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT|VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
        .dstAccessMask=VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_COLOR_ATTACHMENT_READ_BIT|VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT|
                       VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT|VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT};
    bar(cb,VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT|VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT|VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,
        VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT|VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT|
        VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT|VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,
        0,1,&mb,0,NULL,0,NULL);
}
static void p40_fbl_split(VkCommandBuffer cb,struct bc_cmd *c,VkImageAspectFlags aspects){
    if(c&&c->fbl_classic){
        PFN_vkCmdBeginRenderPass brp=atomic_load(&p40_fbl_begin_rp_native);
        PFN_vkCmdEndRenderPass erp=atomic_load(&p40_fbl_end_rp_native);
        PFN_vkCmdPipelineBarrier bar=(PFN_vkCmdPipelineBarrier)r56_cached_proc(c->dev,"vkCmdPipelineBarrier");
        if(!brp||!erp||!bar||!c->fbl_rp_load)return;
        erp(cb);
        p40_fbl_barrier(bar,cb);
        VkRenderPassAttachmentBeginInfo ab={
            .sType=VK_STRUCTURE_TYPE_RENDER_PASS_ATTACHMENT_BEGIN_INFO,
            .attachmentCount=c->fbl_nviews,
            .pAttachments=c->fbl_nviews?c->fbl_views:NULL};
        VkRenderPassBeginInfo rbi={
            .sType=VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,
            .pNext=c->fbl_nviews?&ab:NULL,
            .renderPass=c->fbl_rp_load,
            .framebuffer=c->fbl_fb,
            .renderArea=c->fbl_area};
        brp(cb,&rbi,VK_SUBPASS_CONTENTS_INLINE);
        uint64_t n=atomic_fetch_add_explicit(&p40_fbl_splits,1,memory_order_relaxed)+1;
        if(n<=6||!(n&4095u))LOGI("P40 feedback loop emulation: classic pass reopened before a draw sampling its own attachment (%llu so far, aspects 0x%x, %ux%u, %u colour%s; %llu store ops made STORE)",
            (unsigned long long)n,aspects,c->fbl_area.extent.width,c->fbl_area.extent.height,c->fbl_ncol,
            c->fbl_has_depth?" + depth":"",(unsigned long long)atomic_load(&p40_fbl_forced));
        return;
    }
    PFN_vkCmdBeginRendering begin=atomic_load(&p40_fbl_begin_native);
    PFN_vkCmdEndRendering end=atomic_load(&p40_fbl_end_native);
    if(!c||!c->fbl_in||!begin||!end){static atomic_uint nopass;
        if(atomic_fetch_add(&nopass,1)<4)LOGI("P40 feedback loop emulation: enable 0x%x outside a tracked pass (left as is)",aspects);
        return;}
    PFN_vkCmdPipelineBarrier bar=(PFN_vkCmdPipelineBarrier)r56_cached_proc(c->dev,"vkCmdPipelineBarrier");
    if(!bar)return;
    /* Suspended passes continue in another command buffer: leave them. */
    if(c->fbl_ri.flags&(VK_RENDERING_SUSPENDING_BIT|VK_RENDERING_RESUMING_BIT)){static atomic_uint susp;
        if(atomic_fetch_add(&susp,1)<4)LOGI("P40 feedback loop emulation: suspended/resumed pass kept");
        return;}
    /* Attachments the pass would not store lose their content at the split. */
    for(uint32_t i=0;i<c->fbl_ri.colorAttachmentCount;i++)
        if(c->fbl_col[i].imageView&&c->fbl_col[i].storeOp!=VK_ATTACHMENT_STORE_OP_STORE){static atomic_uint cs;
            if(atomic_fetch_add(&cs,1)<4)LOGI("P40 feedback loop emulation: pass kept (colour not stored)");
            return;}
    if((c->fbl_has_depth&&c->fbl_depth.imageView&&c->fbl_depth.storeOp!=VK_ATTACHMENT_STORE_OP_STORE)||
       (c->fbl_has_stencil&&c->fbl_stencil.imageView&&c->fbl_stencil.storeOp!=VK_ATTACHMENT_STORE_OP_STORE)){
        static atomic_uint skipped;
        if(atomic_fetch_add(&skipped,1)<4)LOGI("P40 feedback loop emulation: pass kept (depth/stencil not stored)");
        return;
    }
    end(cb);
    p40_fbl_barrier(bar,cb);
    for(uint32_t i=0;i<c->fbl_ri.colorAttachmentCount;i++){
        c->fbl_col[i].loadOp=VK_ATTACHMENT_LOAD_OP_LOAD;
    }
    if(c->fbl_has_depth)c->fbl_depth.loadOp=VK_ATTACHMENT_LOAD_OP_LOAD;
    if(c->fbl_has_stencil)c->fbl_stencil.loadOp=VK_ATTACHMENT_LOAD_OP_LOAD;
    begin(cb,&c->fbl_ri);
    uint64_t n=atomic_fetch_add_explicit(&p40_fbl_splits,1,memory_order_relaxed)+1;
    if(n<=6||!(n&4095u))LOGI("P40 feedback loop emulation: pass reopened before a draw sampling its own attachment (%llu so far, aspects 0x%x, %ux%u, %u colour%s; %llu store ops made STORE)",
        (unsigned long long)n,aspects,c->fbl_ri.renderArea.extent.width,c->fbl_ri.renderArea.extent.height,c->fbl_ri.colorAttachmentCount,
        c->fbl_has_depth?" + depth":"",(unsigned long long)atomic_load(&p40_fbl_forced));
}
static VKAPI_ATTR void VKAPI_CALL p40_fbl_enable(VkCommandBuffer cb,VkImageAspectFlags aspects){
    atomic_fetch_add_explicit(&p40_fbl_enables,1,memory_order_relaxed);
    struct bc_cmd *c=bc_find_cmd(cb);
    if(c){c->fbl_aspects=aspects;c->fbl_drawn=false;}
    if(!aspects)return;
    p40_fbl_split(cb,c,aspects);
}
/* 118.40.61: every draw while the loop is on samples what the draws before
 * it wrote: the pass is reopened again before each draw after the first. */
static _Atomic(PFN_vkCmdDraw) p40_fbl_draw_n;
static _Atomic(PFN_vkCmdDrawIndexed) p40_fbl_drawi_n;
static _Atomic(PFN_vkCmdDrawIndirect) p40_fbl_drawn_n;
static _Atomic(PFN_vkCmdDrawIndexedIndirect) p40_fbl_drawin_n;
static atomic_uint_fast64_t p40_fbl_resplits;
static inline void p40_fbl_pre(VkCommandBuffer cb){
    struct bc_cmd *c=bc_find_cmd(cb);
    if(!c||!c->fbl_aspects)return;
    if(c->fbl_drawn){p40_fbl_split(cb,c,c->fbl_aspects);atomic_fetch_add_explicit(&p40_fbl_resplits,1,memory_order_relaxed);}
    c->fbl_drawn=true;
}
static VKAPI_ATTR void VKAPI_CALL p40_fbl_draw(VkCommandBuffer cb,uint32_t vc,uint32_t ic,uint32_t fv,uint32_t fi){
    p40_fbl_pre(cb);PFN_vkCmdDraw fn=atomic_load(&p40_fbl_draw_n);if(fn)fn(cb,vc,ic,fv,fi);}
static VKAPI_ATTR void VKAPI_CALL p40_fbl_drawi(VkCommandBuffer cb,uint32_t xc,uint32_t ic,uint32_t fx,int32_t vo,uint32_t fi){
    p40_fbl_pre(cb);PFN_vkCmdDrawIndexed fn=atomic_load(&p40_fbl_drawi_n);if(fn)fn(cb,xc,ic,fx,vo,fi);}
static VKAPI_ATTR void VKAPI_CALL p40_fbl_drawn(VkCommandBuffer cb,VkBuffer b,VkDeviceSize o,uint32_t dc,uint32_t st){
    p40_fbl_pre(cb);PFN_vkCmdDrawIndirect fn=atomic_load(&p40_fbl_drawn_n);if(fn)fn(cb,b,o,dc,st);}
static VKAPI_ATTR void VKAPI_CALL p40_fbl_drawin(VkCommandBuffer cb,VkBuffer b,VkDeviceSize o,uint32_t dc,uint32_t st){
    p40_fbl_pre(cb);PFN_vkCmdDrawIndexedIndirect fn=atomic_load(&p40_fbl_drawin_n);if(fn)fn(cb,b,o,dc,st);}
static PFN_vkVoidFunction p40_fbl_wrap(const char *name,PFN_vkVoidFunction real){
    if(!real||!name)return real;
    if(!strcmp(name,"vkCmdDraw")){atomic_store(&p40_fbl_draw_n,(PFN_vkCmdDraw)real);return (PFN_vkVoidFunction)p40_fbl_draw;}
    if(!strcmp(name,"vkCmdDrawIndexed")){atomic_store(&p40_fbl_drawi_n,(PFN_vkCmdDrawIndexed)real);return (PFN_vkVoidFunction)p40_fbl_drawi;}
    if(!strcmp(name,"vkCmdDrawIndirect")){atomic_store(&p40_fbl_drawn_n,(PFN_vkCmdDrawIndirect)real);return (PFN_vkVoidFunction)p40_fbl_drawn;}
    if(!strcmp(name,"vkCmdDrawIndexedIndirect")){atomic_store(&p40_fbl_drawin_n,(PFN_vkCmdDrawIndexedIndirect)real);return (PFN_vkVoidFunction)p40_fbl_drawin;}
    if(!strcmp(name,"vkCmdBeginRendering")||!strcmp(name,"vkCmdBeginRenderingKHR")){
        atomic_store(&p40_fbl_begin_native,(PFN_vkCmdBeginRendering)real);return (PFN_vkVoidFunction)p40_fbl_begin;}
    if(!strcmp(name,"vkCmdEndRendering")||!strcmp(name,"vkCmdEndRenderingKHR")){
        atomic_store(&p40_fbl_end_native,(PFN_vkCmdEndRendering)real);return (PFN_vkVoidFunction)p40_fbl_end;}
    if(!strcmp(name,"vkCmdBeginRenderPass")){
        atomic_store(&p40_fbl_begin_rp_native,(PFN_vkCmdBeginRenderPass)real);return (PFN_vkVoidFunction)p40_fbl_begin_rp;}
    if(!strcmp(name,"vkCmdEndRenderPass")){
        atomic_store(&p40_fbl_end_rp_native,(PFN_vkCmdEndRenderPass)real);return (PFN_vkVoidFunction)p40_fbl_end_rp;}
    return real;
}
/* Pipelines: the dynamic state the vendor driver does not know is removed. */
static VKAPI_ATTR VkResult VKAPI_CALL p40_fbl_pipelines(VkDevice dev,VkPipelineCache cache,uint32_t n,
    const VkGraphicsPipelineCreateInfo *ci,const VkAllocationCallbacks *a,VkPipeline *out){
    PFN_vkCreateGraphicsPipelines next=atomic_load(&p40_fbl_pipes_next);
    if(!next)next=(PFN_vkCreateGraphicsPipelines)r56_cached_proc(dev,"vkCreateGraphicsPipelines");
    if(!next)return VK_ERROR_INITIALIZATION_FAILED;
    bool any=false;
    for(uint32_t i=0;i<n&&!any;i++){
        if(ci[i].flags&(VK_PIPELINE_CREATE_COLOR_ATTACHMENT_FEEDBACK_LOOP_BIT_EXT|VK_PIPELINE_CREATE_DEPTH_STENCIL_ATTACHMENT_FEEDBACK_LOOP_BIT_EXT))any=true;
        const VkPipelineDynamicStateCreateInfo *d=ci[i].pDynamicState;
        for(uint32_t k=0;d&&k<d->dynamicStateCount&&!any;k++)any=d->pDynamicStates[k]==VK_DYNAMIC_STATE_ATTACHMENT_FEEDBACK_LOOP_ENABLE_EXT;
    }
    if(!any)return next(dev,cache,n,ci,a,out);
    VkGraphicsPipelineCreateInfo *copy=malloc(n*sizeof(*copy));
    VkPipelineDynamicStateCreateInfo *dyn=malloc(n*sizeof(*dyn));
    VkDynamicState **states=calloc(n,sizeof(*states));
    if(!copy||!dyn||!states){free(copy);free(dyn);free(states);return VK_ERROR_OUT_OF_HOST_MEMORY;}
    for(uint32_t i=0;i<n;i++){
        copy[i]=ci[i];
        copy[i].flags&=~(VkPipelineCreateFlags)(VK_PIPELINE_CREATE_COLOR_ATTACHMENT_FEEDBACK_LOOP_BIT_EXT|VK_PIPELINE_CREATE_DEPTH_STENCIL_ATTACHMENT_FEEDBACK_LOOP_BIT_EXT);
        const VkPipelineDynamicStateCreateInfo *d=ci[i].pDynamicState;
        if(!d)continue;
        dyn[i]=*d;
        states[i]=malloc((d->dynamicStateCount?d->dynamicStateCount:1)*sizeof(VkDynamicState));
        uint32_t m=0;
        for(uint32_t k=0;k<d->dynamicStateCount;k++)
            if(d->pDynamicStates[k]!=VK_DYNAMIC_STATE_ATTACHMENT_FEEDBACK_LOOP_ENABLE_EXT&&states[i])states[i][m++]=d->pDynamicStates[k];
        dyn[i].dynamicStateCount=m;dyn[i].pDynamicStates=states[i];
        copy[i].pDynamicState=&dyn[i];
    }
    VkResult r=next(dev,cache,n,copy,a,out);
    for(uint32_t i=0;i<n;i++)free(states[i]);
    free(states);free(dyn);free(copy);
    return r;
}
