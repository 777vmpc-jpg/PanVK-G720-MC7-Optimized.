/* SPDX-License-Identifier: GPL-3.0-or-later
 * P90: keep P54's original single target blend signature, but commit the
 * reconstructed blend only together with a successfully created P45 module.
 */
#pragma once
#include <stdbool.h>
#include <vulkan/vulkan.h>
static inline bool mc7_p90_src1_candidate(const VkGraphicsPipelineCreateInfo *c){
    if(!c)return false;
    const VkPipelineColorBlendStateCreateInfo *b=c->pColorBlendState;
    if(!b||!b->pAttachments||b->attachmentCount!=1||b->logicOpEnable)return false;
    const VkPipelineColorBlendAttachmentState *x=b->pAttachments;
    if(!x->blendEnable||x->srcColorBlendFactor!=VK_BLEND_FACTOR_ONE||x->dstColorBlendFactor!=VK_BLEND_FACTOR_ZERO||
       x->colorBlendOp!=VK_BLEND_OP_ADD||x->srcAlphaBlendFactor!=VK_BLEND_FACTOR_ONE||
       x->dstAlphaBlendFactor!=VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA||x->alphaBlendOp!=VK_BLEND_OP_ADD)return false;
    if(!c->pStages||c->stageCount>6)return false;
    for(uint32_t k=0;k<c->stageCount;k++)if(c->pStages[k].stage==VK_SHADER_STAGE_FRAGMENT_BIT)return true;
    return false;
}
static inline bool mc7_p90_src1_commit(VkGraphicsPipelineCreateInfo *c,VkPipelineColorBlendStateCreateInfo *bs,
        VkPipelineColorBlendAttachmentState *at,bool dual_module_created){
    if(!dual_module_created||!mc7_p90_src1_candidate(c))return false;
    *bs=*c->pColorBlendState;
    *at=bs->pAttachments[0];at->dstColorBlendFactor=VK_BLEND_FACTOR_SRC1_COLOR;
    bs->pAttachments=at;c->pColorBlendState=bs;return true;
}
