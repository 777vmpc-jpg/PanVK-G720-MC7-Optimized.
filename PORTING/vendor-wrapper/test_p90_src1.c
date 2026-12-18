/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "mc7_p90_src1.h"
#include <assert.h>
#include <stdio.h>
int main(void){
    VkPipelineColorBlendAttachmentState src={.blendEnable=VK_TRUE,.srcColorBlendFactor=VK_BLEND_FACTOR_ONE,
       .dstColorBlendFactor=VK_BLEND_FACTOR_ZERO,.colorBlendOp=VK_BLEND_OP_ADD,.srcAlphaBlendFactor=VK_BLEND_FACTOR_ONE,
       .dstAlphaBlendFactor=VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,.alphaBlendOp=VK_BLEND_OP_ADD,.colorWriteMask=15};
    VkPipelineColorBlendStateCreateInfo bs={.sType=VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
       .attachmentCount=1,.pAttachments=&src};
    VkPipelineShaderStageCreateInfo stage={.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,.stage=VK_SHADER_STAGE_FRAGMENT_BIT};
    VkGraphicsPipelineCreateInfo ci={.sType=VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,.stageCount=1,.pStages=&stage,.pColorBlendState=&bs};
    VkPipelineColorBlendStateCreateInfo out;
    VkPipelineColorBlendAttachmentState dst;
    assert(mc7_p90_src1_candidate(&ci));
    assert(!mc7_p90_src1_commit(&ci,&out,&dst,false));
    assert(ci.pColorBlendState==&bs&&src.dstColorBlendFactor==VK_BLEND_FACTOR_ZERO);
    assert(mc7_p90_src1_commit(&ci,&out,&dst,true));
    assert(ci.pColorBlendState==&out&&out.pAttachments==&dst);
    assert(dst.dstColorBlendFactor==VK_BLEND_FACTOR_SRC1_COLOR&&dst.colorWriteMask==15);
    assert(src.dstColorBlendFactor==VK_BLEND_FACTOR_ZERO);
    ci.pColorBlendState=&bs;
    bs.attachmentCount=2;assert(!mc7_p90_src1_candidate(&ci));
    bs.attachmentCount=1;bs.logicOpEnable=VK_TRUE;assert(!mc7_p90_src1_candidate(&ci));
    bs.logicOpEnable=VK_FALSE;src.dstColorBlendFactor=VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;assert(!mc7_p90_src1_candidate(&ci));
    src.dstColorBlendFactor=VK_BLEND_FACTOR_ZERO;stage.stage=VK_SHADER_STAGE_VERTEX_BIT;assert(!mc7_p90_src1_candidate(&ci));
    puts("P90 SRC1 transactional blend tests PASS");
}
