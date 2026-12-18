/* SPDX-License-Identifier: GPL-3.0-or-later
 * DXML-inspired conservative barrier batch deduplication. Only completely
 * identical global memory dependencies within one API call are redundant.
 * Do not combine access masks, change stages or touch image/buffer barriers.
 */
#pragma once
#include <stdint.h>
#include <vulkan/vulkan.h>
#define P77_MAX 16u
static uint32_t p77_legacy(const VkMemoryBarrier *in,uint32_t n,VkMemoryBarrier *out){
    if(!in||n<2||n>P77_MAX)return n;
    for(uint32_t i=0;i<n;i++)if(in[i].sType!=VK_STRUCTURE_TYPE_MEMORY_BARRIER||in[i].pNext)return n;
    uint32_t k=0;
    for(uint32_t i=0;i<n;i++){
        uint32_t j=0;for(;j<k;j++)if(out[j].srcAccessMask==in[i].srcAccessMask&&out[j].dstAccessMask==in[i].dstAccessMask)break;
        if(j==k)out[k++]=in[i];
    }
    return k;
}
static uint32_t p77_sync2(const VkMemoryBarrier2 *in,uint32_t n,VkMemoryBarrier2 *out){
    if(!in||n<2||n>P77_MAX)return n;
    for(uint32_t i=0;i<n;i++)if(in[i].sType!=VK_STRUCTURE_TYPE_MEMORY_BARRIER_2||in[i].pNext)return n;
    uint32_t k=0;
    for(uint32_t i=0;i<n;i++){
        uint32_t j=0;for(;j<k;j++)
            if(out[j].srcStageMask==in[i].srcStageMask&&out[j].dstStageMask==in[i].dstStageMask&&
               out[j].srcAccessMask==in[i].srcAccessMask&&out[j].dstAccessMask==in[i].dstAccessMask)break;
        if(j==k)out[k++]=in[i];
    }
    return k;
}
