/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdbool.h>
#include <vulkan/vulkan.h>

/* Only ordinary, private, single-sample sampled attachments. No WSI,
 * imported/exported, explicit modifier, sparse, alias or transient images.
 * Preserve any caller-specified compression control. Restrict the memory
 * cost by limiting the dimensions and array size. */
static inline bool b20_attachment_candidate(const VkImageCreateInfo *ci){
    if(!ci||ci->imageType!=VK_IMAGE_TYPE_2D||ci->tiling!=VK_IMAGE_TILING_OPTIMAL||
       ci->samples!=VK_SAMPLE_COUNT_1_BIT||ci->extent.depth!=1||
       !ci->extent.width||!ci->extent.height||ci->extent.width>2048||ci->extent.height>2048||
       ci->arrayLayers!=1||(ci->flags&~VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT)||
       !(ci->usage&VK_IMAGE_USAGE_SAMPLED_BIT)||
       !(ci->usage&(VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT))||
       (ci->usage&VK_IMAGE_USAGE_TRANSIENT_ATTACHMENT_BIT))return false;
    /* Allow only the harmless ordinary view-format list. */
    const VkBaseInStructure *p=ci->pNext;
    return !p||(p->sType==VK_STRUCTURE_TYPE_IMAGE_FORMAT_LIST_CREATE_INFO&&!p->pNext);
}
static inline bool b20_compression_feature(const void *chain){
    for(const VkBaseInStructure *p=chain;p;p=p->pNext)
        if(p->sType==VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_IMAGE_COMPRESSION_CONTROL_FEATURES_EXT)
            return ((const VkPhysicalDeviceImageCompressionControlFeaturesEXT *)p)->imageCompressionControl==VK_TRUE;
    return false;
}
