/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include "mc7_fc_pass.h"

int main(void){
    const VkFormat fp16[]={VK_FORMAT_R16G16B16A16_SFLOAT};
    const VkFormat fp32[]={VK_FORMAT_R32G32B32A32_SFLOAT};
    const VkFormat packed[]={VK_FORMAT_B10G11R11_UFLOAT_PACK32};
    const VkFormat srgb[]={VK_FORMAT_B8G8R8A8_SRGB};
    const VkFormat mixed[]={fp16[0],VK_FORMAT_R32_UINT};
    assert(mc7_fc_hdr_pass(fp16,1,0)&&mc7_fc_hold_half(fp16,1,0));
    assert(mc7_fc_hdr_pass(packed,1,0)&&!mc7_fc_hold_half(packed,1,0));
    assert(!mc7_fc_hdr_pass(fp32,1,0)&&!mc7_fc_hdr_pass(srgb,1,0));
    assert(!mc7_fc_hdr_pass(mixed,2,0)&&!mc7_fc_hold_half(mixed,2,0));
    assert(!mc7_fc_hdr_pass(fp16,1,1)&&!mc7_fc_hold_half(fp16,1,1));
    assert(!mc7_fc_hdr_pass(NULL,1,0)&&!mc7_fc_hold_half(NULL,1,0));
    VkPipelineColorBlendAttachmentState a={.colorWriteMask=7};
    VkPipelineColorBlendStateCreateInfo b={.attachmentCount=1,.pAttachments=&a};
    VkPipelineDepthStencilStateCreateInfo d={0};
    VkGraphicsPipelineCreateInfo c={.pColorBlendState=&b,.pDepthStencilState=&d};
    assert(mc7_fc_single_replace(&c));
    a.blendEnable=1;assert(!mc7_fc_single_replace(&c));a.blendEnable=0;
    d.depthWriteEnable=1;assert(!mc7_fc_single_replace(&c));d.depthWriteEnable=0;
    d.stencilTestEnable=1;assert(!mc7_fc_single_replace(&c));d.stencilTestEnable=0;
    a.colorWriteMask=1;assert(!mc7_fc_single_replace(&c));a.colorWriteMask=7;
    b.attachmentCount=2;assert(!mc7_fc_single_replace(&c));
    puts("FC27 HDR colour, exposure hold candidate and opaque compositor gates: PASS");
}
