/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdlib.h>
#include <stdint.h>
#include <vulkan/vulkan.h>
/* Enumerate an entire native snapshot, not just the first allocation.
 * Retry a changing count; never return a truncated list as VK_SUCCESS.
 * Ownership of a successful nonempty list passes to the caller. */
static inline VkResult mc7_enum_native_full(
    PFN_vkEnumerateDeviceExtensionProperties fn,VkPhysicalDevice pd,
    uint32_t *count,VkExtensionProperties **out)
{
    *count=0; *out=NULL;
    if(!fn)return VK_ERROR_INITIALIZATION_FAILED;
    for(unsigned attempt=0;attempt<4;attempt++){
        uint32_t cap=0;
        VkResult r=fn(pd,NULL,&cap,NULL);
        if(r==VK_INCOMPLETE)continue;
        if(r!=VK_SUCCESS)return r;
        if(!cap)return VK_SUCCESS;
        if(cap>4096)return VK_ERROR_OUT_OF_HOST_MEMORY;
        VkExtensionProperties *p=calloc(cap,sizeof(*p));
        if(!p)return VK_ERROR_OUT_OF_HOST_MEMORY;
        uint32_t n=cap;
        r=fn(pd,NULL,&n,p);
        if(r==VK_SUCCESS&&n<=cap){
            *count=n;*out=p;return VK_SUCCESS;
        }
        free(p);
        if(r!=VK_SUCCESS&&r!=VK_INCOMPLETE)return r;
    }
    return VK_INCOMPLETE;
}
