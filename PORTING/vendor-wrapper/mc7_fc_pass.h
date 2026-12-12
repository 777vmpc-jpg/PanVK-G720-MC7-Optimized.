/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdbool.h>
#include <vulkan/vulkan.h>

enum { MC7_FC_HDR_HOLD=2u, MC7_FC_HDR_FILL=2u };
/* One unorm10/float colour only, no depth/stencil: possible scene
 * compositor, not LDR UI and not an MRT used for lighting or shadows. */
static inline int mc7_fc_hdr_pass(const VkFormat *f,uint32_t n,int depth){
    if(!f||n!=1||depth)return 0;
    return f[0]==VK_FORMAT_R16G16B16A16_SFLOAT||f[0]==VK_FORMAT_B10G11R11_UFLOAT_PACK32||
           f[0]==VK_FORMAT_A2B10G10R10_UNORM_PACK32||f[0]==VK_FORMAT_A2R10G10B10_UNORM_PACK32;
}
static inline int mc7_fc_hold_half(const VkFormat *f,uint32_t n,int depth){
    return f&&n==1&&!depth&&f[0]==VK_FORMAT_R16G16B16A16_SFLOAT;
}
/* Do not force geometry/alpha-blended UI onto the fallback. These flags
 * are conservative; library fragments mismatching the caller keep old rules. */
static inline int mc7_fc_single_replace(const VkGraphicsPipelineCreateInfo *ci){
    const VkPipelineColorBlendStateCreateInfo *b=ci->pColorBlendState;
    const VkPipelineDepthStencilStateCreateInfo *d=ci->pDepthStencilState;
    if(d&&(d->depthTestEnable||d->depthWriteEnable||d->stencilTestEnable))return 0;
    if(!b||b->logicOpEnable||b->attachmentCount!=1||!b->pAttachments)return 0;
    const VkPipelineColorBlendAttachmentState *a=b->pAttachments;
    return !a->blendEnable&&
      (a->colorWriteMask&(VK_COLOR_COMPONENT_R_BIT|VK_COLOR_COMPONENT_G_BIT|VK_COLOR_COMPONENT_B_BIT))==
      (VK_COLOR_COMPONENT_R_BIT|VK_COLOR_COMPONENT_G_BIT|VK_COLOR_COMPONENT_B_BIT);
}
