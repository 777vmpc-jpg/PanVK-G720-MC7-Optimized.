/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <vulkan/vulkan.h>

/* Only already validated BC regions from one copy command are eligible.
 * Merge tight, consecutive 2D array layers; source and destination
 * mappings remain identical. Do not merge padding, mip levels, 3D
 * volumes, arbitrary offsets, or beyond the decoder's z limit. */
static bool mc7_bc_join_layers(VkBufferImageCopy *a,const VkBufferImageCopy *b,uint32_t block)
{
    if((block!=8&&block!=16)||a->bufferRowLength||b->bufferRowLength||
       a->bufferImageHeight||b->bufferImageHeight||
       a->imageExtent.depth!=1||b->imageExtent.depth!=1||
       a->imageOffset.z||b->imageOffset.z||
       a->imageOffset.x!=b->imageOffset.x||a->imageOffset.y!=b->imageOffset.y||
       !a->imageExtent.width||!a->imageExtent.height||
       a->imageExtent.width>16384||a->imageExtent.height>16384||
       a->imageExtent.width!=b->imageExtent.width||a->imageExtent.height!=b->imageExtent.height||
       a->imageSubresource.aspectMask!=VK_IMAGE_ASPECT_COLOR_BIT||
       b->imageSubresource.aspectMask!=VK_IMAGE_ASPECT_COLOR_BIT||
       a->imageSubresource.mipLevel!=b->imageSubresource.mipLevel||
       !a->imageSubresource.layerCount||!b->imageSubresource.layerCount||
       a->bufferOffset%block||b->bufferOffset%block)
        return false;
    uint64_t layers=(uint64_t)a->imageSubresource.layerCount+b->imageSubresource.layerCount;
    if(layers>2048||
       (uint64_t)a->imageSubresource.baseArrayLayer+a->imageSubresource.layerCount!=b->imageSubresource.baseArrayLayer||
       (uint64_t)a->imageSubresource.baseArrayLayer+layers>UINT32_MAX)
        return false;
    uint64_t stride=((a->imageExtent.width+3ull)/4)*((a->imageExtent.height+3ull)/4)*block;
    uint64_t bytes=stride*a->imageSubresource.layerCount;
    if(a->bufferOffset>UINT64_MAX-bytes||a->bufferOffset+bytes!=b->bufferOffset)
        return false;
    a->imageSubresource.layerCount=(uint32_t)layers;
    return true;
}
static uint32_t mc7_bc_batch_layers(VkBufferImageCopy *out,const VkBufferImageCopy *in,uint32_t n,uint32_t block)
{
    uint32_t k=0;
    for(uint32_t i=0;i<n;i++){
        VkBufferImageCopy r=in[i];
        if(!k||!mc7_bc_join_layers(&out[k-1],&r,block)) out[k++]=r;
    }
    return k;
}
/* Share decoded scratch only for consecutive copies from the identical
 * byte range and shape in the SAME command, src buffer and format.
 * Destination addressing remains independent; no guest content survives
 * this command and no texture format or shader changes. */
static bool mc7_bc_same_source(const VkBufferImageCopy *a,const VkBufferImageCopy *b)
{
    return a->bufferOffset==b->bufferOffset&&a->bufferRowLength==b->bufferRowLength&&
           a->bufferImageHeight==b->bufferImageHeight&&
           a->imageExtent.width==b->imageExtent.width&&
           a->imageExtent.height==b->imageExtent.height&&
           a->imageExtent.depth==b->imageExtent.depth&&
           a->imageSubresource.layerCount==b->imageSubresource.layerCount&&
           a->imageSubresource.aspectMask==VK_IMAGE_ASPECT_COLOR_BIT&&
           b->imageSubresource.aspectMask==VK_IMAGE_ASPECT_COLOR_BIT;
}
