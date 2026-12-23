/* SPDX-License-Identifier: GPL-3.0-or-later
 * FC b208 experiment: disable sampled RGB of the exact observed HDR
 * environment probe (128 square, six layers, six mips, packed float).
 * The host trace shows one such probe shared by 34 fragment shaders.
 * Do not clear storage, modify render targets, or suppress the skybox.
 * Direct sunlight is a separate unconfirmed contribution.
 */
#pragma once
#include <stdbool.h>
#include <vulkan/vulkan.h>
static inline bool fc173_sky_image(VkFormat format,VkImageType type,VkExtent3D extent,
    uint32_t levels,uint32_t layers,VkImageUsageFlags use,VkImageCreateFlags flags){
    return format==VK_FORMAT_B10G11R11_UFLOAT_PACK32&&type==VK_IMAGE_TYPE_2D&&
        extent.width==128&&extent.height==128&&extent.depth==1&&levels==6&&layers==6&&
        (use&VK_IMAGE_USAGE_SAMPLED_BIT)&&(flags&VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT);
}
static inline bool fc173_sky_view_shape(const VkImageViewCreateInfo *v){
    if(!v||v->format!=VK_FORMAT_B10G11R11_UFLOAT_PACK32||v->flags||
        (v->viewType!=VK_IMAGE_VIEW_TYPE_CUBE&&v->viewType!=VK_IMAGE_VIEW_TYPE_CUBE_ARRAY))return false;
    const VkImageSubresourceRange r=v->subresourceRange;
    /* Host b208 storage and framebuffer views always select one mip.
     * Affect only the full six-level sampled view, never face views. */
    return r.aspectMask==VK_IMAGE_ASPECT_COLOR_BIT&&!r.baseMipLevel&&!r.baseArrayLayer&&
        (r.levelCount==6||r.levelCount==VK_REMAINING_MIP_LEVELS)&&
        (r.layerCount==6||r.layerCount==VK_REMAINING_ARRAY_LAYERS);
}
static inline bool fc173_sky_make_view(const VkImageViewCreateInfo *v,VkImageViewCreateInfo *out,
    VkImageViewUsageCreateInfo *usage){
    if(!fc173_sky_view_shape(v))return false;
    if(v->pNext){
        const VkBaseInStructure *b=v->pNext;
        if(b->sType!=VK_STRUCTURE_TYPE_IMAGE_VIEW_USAGE_CREATE_INFO||b->pNext||
           !(((const VkImageViewUsageCreateInfo*)b)->usage&VK_IMAGE_USAGE_SAMPLED_BIT))return false;
    }
    *out=*v;
    *usage=(VkImageViewUsageCreateInfo){.sType=VK_STRUCTURE_TYPE_IMAGE_VIEW_USAGE_CREATE_INFO,
        .usage=VK_IMAGE_USAGE_SAMPLED_BIT};
    out->pNext=usage;
    /* Alpha stays as the game requested. Native sampled RGB is zero. */
    out->components.r=out->components.g=out->components.b=VK_COMPONENT_SWIZZLE_ZERO;
    return true;
}
