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
static _Atomic(PFN_vkCreateGraphicsPipelines) p40_fbl_pipes_next;
static atomic_uint_fast64_t p40_fbl_splits,p40_fbl_enables;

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
    c->fbl_in=false;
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
    if(c){p40_fbl_save(c,ri);c->fbl_drawn=false;}
}
static VKAPI_ATTR void VKAPI_CALL p40_fbl_end(VkCommandBuffer cb){
    PFN_vkCmdEndRendering fn=atomic_load(&p40_fbl_end_native);
    if(fn)fn(cb);
    struct bc_cmd *c=bc_find_cmd(cb);
    if(c)c->fbl_in=false;
}
static void p40_fbl_split(VkCommandBuffer cb,struct bc_cmd *c,VkImageAspectFlags aspects){
    PFN_vkCmdBeginRendering begin=atomic_load(&p40_fbl_begin_native);
    PFN_vkCmdEndRendering end=atomic_load(&p40_fbl_end_native);
    if(!c||!c->fbl_in||!begin||!end){static atomic_uint nopass;
        if(atomic_fetch_add(&nopass,1)<4)LOGI("P40 feedback loop emulation: enable 0x%x outside a dynamic pass it saw (left as is)",aspects);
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
    VkMemoryBarrier mb={.sType=VK_STRUCTURE_TYPE_MEMORY_BARRIER,
        .srcAccessMask=VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT|VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
        .dstAccessMask=VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_COLOR_ATTACHMENT_READ_BIT|VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT|
                       VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT|VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT};
    bar(cb,VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT|VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT|VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,
        VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT|VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT|
        VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT|VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,
        0,1,&mb,0,NULL,0,NULL);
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
    /* B01: feedback enable is dynamic state, possibly recorded before
     * vkCmdBeginRendering. Defer the split until the draw, when the actual
     * rendering attachments are known. Avoid a split if no draw follows. */
}
/* Every feedback-enabled draw needs the prior attachment writes visible,
 * including the first draw when feedback was enabled outside rendering. */
static PFN_vkCmdDraw p40_fbl_draw_n;
static PFN_vkCmdDrawIndexed p40_fbl_drawi_n;
static PFN_vkCmdDrawIndirect p40_fbl_drawn_n;
static PFN_vkCmdDrawIndexedIndirect p40_fbl_drawin_n;
static atomic_uint_fast64_t p40_fbl_resplits;
static inline void p40_fbl_pre(VkCommandBuffer cb){
    struct bc_cmd *c=bc_find_cmd(cb);
    if(!c||!c->fbl_in||!c->fbl_aspects)return;
    p40_fbl_split(cb,c,c->fbl_aspects);
    if(c->fbl_drawn)atomic_fetch_add_explicit(&p40_fbl_resplits,1,memory_order_relaxed);
    c->fbl_drawn=true;
}
static VKAPI_ATTR void VKAPI_CALL p40_fbl_draw(VkCommandBuffer cb,uint32_t vc,uint32_t ic,uint32_t fv,uint32_t fi){
    p40_fbl_pre(cb);p40_fbl_draw_n(cb,vc,ic,fv,fi);}
static VKAPI_ATTR void VKAPI_CALL p40_fbl_drawi(VkCommandBuffer cb,uint32_t xc,uint32_t ic,uint32_t fx,int32_t vo,uint32_t fi){
    p40_fbl_pre(cb);p40_fbl_drawi_n(cb,xc,ic,fx,vo,fi);}
static VKAPI_ATTR void VKAPI_CALL p40_fbl_drawn(VkCommandBuffer cb,VkBuffer b,VkDeviceSize o,uint32_t dc,uint32_t st){
    p40_fbl_pre(cb);p40_fbl_drawn_n(cb,b,o,dc,st);}
static VKAPI_ATTR void VKAPI_CALL p40_fbl_drawin(VkCommandBuffer cb,VkBuffer b,VkDeviceSize o,uint32_t dc,uint32_t st){
    p40_fbl_pre(cb);p40_fbl_drawin_n(cb,b,o,dc,st);}
/* Pipelines: the dynamic state the vendor driver does not know is removed. */
static VKAPI_ATTR VkResult VKAPI_CALL p40_fbl_pipelines(VkDevice dev,VkPipelineCache cache,uint32_t n,
    const VkGraphicsPipelineCreateInfo *ci,const VkAllocationCallbacks *a,VkPipeline *out){
    PFN_vkCreateGraphicsPipelines next=atomic_load(&p40_fbl_pipes_next);
    if(!next)next=(PFN_vkCreateGraphicsPipelines)r56_cached_proc(dev,"vkCreateGraphicsPipelines");
    if(!next)return VK_ERROR_INITIALIZATION_FAILED;
    bool any=false;
    for(uint32_t i=0;i<n&&!any;i++){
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
        const VkPipelineDynamicStateCreateInfo *d=ci[i].pDynamicState;
        if(!d)continue;
        dyn[i]=*d;
        states[i]=malloc((d->dynamicStateCount?d->dynamicStateCount:1)*sizeof(VkDynamicState));
        uint32_t m=0;
        for(uint32_t k=0;k<d->dynamicStateCount;k++)
            if(d->pDynamicStates[k]!=VK_DYNAMIC_STATE_ATTACHMENT_FEEDBACK_LOOP_ENABLE_EXT&&states[i])states[i][m++]=d->pDynamicStates[k];
        dyn[i].dynamicStateCount=m;dyn[i].pDynamicStates=states[i];
        copy[i].pDynamicState=&dyn[i];
        copy[i].flags&=~(VkPipelineCreateFlags)(VK_PIPELINE_CREATE_COLOR_ATTACHMENT_FEEDBACK_LOOP_BIT_EXT|VK_PIPELINE_CREATE_DEPTH_STENCIL_ATTACHMENT_FEEDBACK_LOOP_BIT_EXT);
    }
    VkResult r=next(dev,cache,n,copy,a,out);
    for(uint32_t i=0;i<n;i++)free(states[i]);
    free(states);free(dyn);free(copy);
    return r;
}
