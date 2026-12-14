/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdbool.h>
#include <vulkan/vulkan.h>

/* Translate only representation-independent creation extensions. Preserve
 * flags, mip count and view semantics; refuse unknown chains and cross-codec
 * reinterpretation rather than lying to the host or allocating RGBA. */
struct cv8_astc_chain {
    VkImageFormatListCreateInfo list;
    VkImageCompressionControlEXT compression;
    VkFormat formats[32];
};
static inline bool cv8_astc_chain_map(const void *next,VkFormat base,
    VkFormat (*map)(VkFormat),unsigned (*mode)(VkFormat),
    struct cv8_astc_chain *storage,const void **out){
    bool have_list=false,have_compression=false;
    *out=NULL;
    for(const VkBaseInStructure *p=next;p;p=p->pNext){
        if(p->sType==VK_STRUCTURE_TYPE_IMAGE_FORMAT_LIST_CREATE_INFO&&!have_list){
            const VkImageFormatListCreateInfo *f=(const VkImageFormatListCreateInfo *)p;
            if(f->viewFormatCount>32||(f->viewFormatCount&&!f->pViewFormats))return false;
            storage->list=*f;
            for(uint32_t i=0;i<f->viewFormatCount;i++){
                VkFormat v=f->pViewFormats[i],target=map(v);
                if(target==VK_FORMAT_UNDEFINED||mode(v)!=mode(base))return false;
                storage->formats[i]=target;
            }
            storage->list.pViewFormats=storage->formats;
            storage->list.pNext=*out;*out=&storage->list;have_list=true;
        }else if(p->sType==VK_STRUCTURE_TYPE_IMAGE_COMPRESSION_CONTROL_EXT&&!have_compression){
            const VkImageCompressionControlEXT *f=(const VkImageCompressionControlEXT *)p;
            /* Default/disabled are image compression policy, not the guest
             * BC block encoding. Do not transfer fixed-rate plane requests. */
            if(f->flags!=VK_IMAGE_COMPRESSION_DEFAULT_EXT&&f->flags!=VK_IMAGE_COMPRESSION_DISABLED_EXT)return false;
            if(f->compressionControlPlaneCount||f->pFixedRateFlags)return false;
            storage->compression=*f;
            storage->compression.pNext=(void *)*out;*out=&storage->compression;have_compression=true;
        }else return false;
    }
    return true;
}
