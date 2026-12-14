/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include <vulkan/vulkan.h>
#define CV14_PCACHE_MAX (32u*1024u*1024u)
static inline bool cv14_cache_valid(const void *data,size_t n,const VkPhysicalDeviceProperties *p){
    if(!data||!p||n<32u||n>CV14_PCACHE_MAX)return false;
    uint32_t a[4];memcpy(a,data,sizeof a);
    return a[0]>=32u&&a[0]<=n&&a[1]==VK_PIPELINE_CACHE_HEADER_VERSION_ONE&&
        a[2]==p->vendorID&&a[3]==p->deviceID&&
        !memcmp((const unsigned char *)data+16,p->pipelineCacheUUID,VK_UUID_SIZE);
}
