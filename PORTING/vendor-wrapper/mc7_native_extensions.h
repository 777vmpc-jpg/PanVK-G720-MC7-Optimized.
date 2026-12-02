/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include <vulkan/vulkan.h>
/* P8: real native extensions only; feature structures are enabled below
 * after a native query. Do not inject absent extensions or override app data. */
static const char *const p8_extensions[]={
    "VK_EXT_image_compression_control","VK_EXT_pipeline_creation_cache_control",
    "VK_EXT_extended_dynamic_state3","VK_EXT_pipeline_creation_feedback",
    "VK_KHR_maintenance6","VK_KHR_load_store_op_none","VK_EXT_subpass_merge_feedback",
    "VK_KHR_external_semaphore_fd","VK_KHR_sampler_ycbcr_conversion",
    "VK_KHR_timeline_semaphore","VK_KHR_synchronization2","VK_KHR_dynamic_rendering"
};
#define P8_EXT_COUNT (sizeof(p8_extensions)/sizeof(p8_extensions[0]))
static inline bool p8_has_ext(const VkDeviceCreateInfo *ci,const char *name){
    for(uint32_t i=0;i<ci->enabledExtensionCount;i++)
        if(!strcmp(ci->ppEnabledExtensionNames[i],name))return true;
    return false;
}
static inline bool p8_has_feature(const void *chain,VkStructureType type){
    /* Copy the common Vulkan structure prefix instead of accessing
     * unrelated feature structs via a VkBaseInStructure lvalue.
     * GCC -O2 can otherwise miscompile the inlined traversal under
     * strict aliasing (the P8 host regression test caught this). */
    while(chain){
        VkStructureType st;
        const void *next;
        const unsigned char *bytes=chain;
        memcpy(&st,bytes+offsetof(VkBaseInStructure,sType),sizeof(st));
        if(st==type)return true;
        memcpy(&next,bytes+offsetof(VkBaseInStructure,pNext),sizeof(next));
        chain=next;
    }
    return false;
}
/* Caller supplies space for P8_EXT_COUNT additional names. */
static inline void p8_add_exts(VkDeviceCreateInfo *ci,const char **names,const bool available[P8_EXT_COUNT]){
    for(size_t i=0;i<P8_EXT_COUNT;i++)
        if(available[i]&&!p8_has_ext(ci,p8_extensions[i]))
            names[ci->enabledExtensionCount++]=p8_extensions[i];
}
