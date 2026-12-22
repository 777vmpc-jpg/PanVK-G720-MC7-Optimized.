/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <vulkan/vulkan.h>

/* Bits 0..3 identify the live channels of a floating-point adaptation
 * target. A compatible VkRenderPass may have different load/store ops.
 * Check preservation on the pass actually begun, not the pipeline's pass. */
enum { FC159_LOAD_STORE=16, FC159_DEPTH=32 };
static inline unsigned fc159_channels(VkFormat fmt){
    switch(fmt){
    case VK_FORMAT_R16G16_SFLOAT:
    case VK_FORMAT_R32G32_SFLOAT:return 3;
    case VK_FORMAT_R16G16B16A16_SFLOAT:
    case VK_FORMAT_R32G32B32A32_SFLOAT:return 15;
    default:return 0;
    }
}
static inline bool fc159_area(VkRect2D r){
    return r.offset.x==0&&r.offset.y==0&&r.extent.width==256&&r.extent.height==1;
}
static inline bool fc159_screen(VkRect2D r){
    return !r.offset.x&&!r.offset.y&&r.extent.width>=960&&r.extent.height>=540&&
           (uint64_t)r.extent.width*9u==(uint64_t)r.extent.height*16u;
}
static inline bool fc159_dynamic_load(const VkRenderingInfo *ri){
    if(!ri||!fc159_area(ri->renderArea)||ri->colorAttachmentCount!=1||
       !ri->pColorAttachments||ri->viewMask||ri->layerCount!=1||ri->flags||
       (ri->pDepthAttachment&&ri->pDepthAttachment->imageView)||
       (ri->pStencilAttachment&&ri->pStencilAttachment->imageView))return false;
    const VkRenderingAttachmentInfo *c=ri->pColorAttachments;
    return c->imageView&&c->resolveMode==VK_RESOLVE_MODE_NONE&&
        c->loadOp==VK_ATTACHMENT_LOAD_OP_LOAD&&c->storeOp==VK_ATTACHMENT_STORE_OP_STORE;
}
static inline const VkBaseInStructure *fc159_input_chain(const VkGraphicsPipelineCreateInfo *p){
    const VkBaseInStructure *s=p->pNext;
    if(s&&s->sType==VK_STRUCTURE_TYPE_PIPELINE_CREATION_FEEDBACK_CREATE_INFO)s=s->pNext;
    return s;
}
static inline unsigned fc159_pipeline_mask(const VkGraphicsPipelineCreateInfo *p,unsigned channels){
    if(!p||!channels||p->flags||p->basePipelineHandle||p->stageCount!=2||!p->pStages||
       !p->pColorBlendState||p->pColorBlendState->logicOpEnable||
       p->pColorBlendState->attachmentCount!=1||!p->pColorBlendState->pAttachments||
       p->pColorBlendState->pAttachments[0].blendEnable||
       (p->pDepthStencilState&&(p->pDepthStencilState->depthTestEnable||
          p->pDepthStencilState->depthWriteEnable||p->pDepthStencilState->stencilTestEnable))||
       !p->pMultisampleState||p->pMultisampleState->rasterizationSamples!=VK_SAMPLE_COUNT_1_BIT||
       p->pMultisampleState->alphaToCoverageEnable||p->pMultisampleState->alphaToOneEnable)return 0;
    /* Never echo caller output pointers for e.g. pipeline creation feedback
     * or reuse a library, external binary or flags2 chain. */
    for(const VkBaseInStructure *s=fc159_input_chain(p);s;s=s->pNext)
        if(s->sType!=VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO)return 0;
    if((p->pStages[0].stage|p->pStages[1].stage)!=(VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT)||
       !p->pStages[0].module||!p->pStages[1].module||p->pStages[0].pNext||p->pStages[1].pNext)return 0;
    if(p->pDynamicState)for(uint32_t i=0;i<p->pDynamicState->dynamicStateCount;i++){
        switch(p->pDynamicState->pDynamicStates[i]){
        case VK_DYNAMIC_STATE_COLOR_BLEND_ENABLE_EXT:
        case VK_DYNAMIC_STATE_COLOR_WRITE_ENABLE_EXT:
        case VK_DYNAMIC_STATE_COLOR_WRITE_MASK_EXT:return 0;
        default:break;
        }
    }
    return p->pColorBlendState->pAttachments[0].colorWriteMask&channels&15u;
}
/* Keep the application-visible bind across render passes. A hold variant
 * must never survive into a menu, depth, postprocess or discard pass. */
struct fc159_record {
    VkPipeline requested,bound;
    bool exposure,screen;
    unsigned probes;
    VkExtent2D extent;
};
static inline VkPipeline fc159_select(struct fc159_record *s,VkPipeline variant){
    VkPipeline p=s->exposure&&variant?variant:s->requested;
    if(!p||s->bound==p)return VK_NULL_HANDLE;
    s->bound=p;return p;
}

/* FC 163 legacy extent retained; scope is a real primary inline pass.
 * Never bind state in a secondary-only pass or in suspend/resume segments. */
static inline bool fc163_legacy_area(VkRect2D area){
    return area.extent.width>0&&area.extent.width<=256&&area.extent.height==1;
}
static inline void fc163_legacy_reset(struct fc159_record *s){
    *s=(struct fc159_record){0};
}
static inline bool fc163_legacy_enter(bool primary,bool inline_draw,VkRect2D area){
    return primary&&inline_draw&&fc163_legacy_area(area);
}
static inline VkPipeline fc163_legacy_select(struct fc159_record *s,bool in,VkPipeline twin){
    s->exposure=in;
    return fc159_select(s,twin);
}

/* 166: reference FC148 only replaced an explicit application bind
 * within the exposure pass. Do not eagerly switch a pre-bound graphics
 * pipeline at pass begin; the application may have intended it for a
 * different target. Still restore after an actual substitution. */
static inline VkPipeline fc166_reference_scope(struct fc159_record *s,bool in){
    s->exposure=in;
    if(in)return VK_NULL_HANDLE;
    return fc159_select(s,VK_NULL_HANDLE);
}
static inline VkPipeline fc166_reference_bind(struct fc159_record *s,VkPipeline requested,VkPipeline twin){
    s->requested=requested;
    s->bound=s->exposure&&twin?twin:requested;
    return s->bound;
}
