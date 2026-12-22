/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Use the same mapped format list and view translation as the ID9 bridge.
 * This exercises Vulkan creation, not guest rendering or physical Mali. */
#include <assert.h>
#include <stdio.h>
#include "mc7_cv12_copy.h"
#include "mc7_cv8_astc_chain.h"

static VkFormat decoded(VkFormat f){return mc7_bc_fallback_format(f);}
static void exercise(VkDevice dev,VkPhysicalDevice pd,VkFormat base){
    VkFormat pair[]={base,mc7_bc_other_format(base)};
    VkImageFormatListCreateInfo list={.sType=VK_STRUCTURE_TYPE_IMAGE_FORMAT_LIST_CREATE_INFO,
        .viewFormatCount=2,.pViewFormats=pair};
    struct cv8_astc_chain chain={0};
    const void *next=NULL;
    assert(cv8_astc_chain_map(&list,base,decoded,cv12_compat_mode,&chain,&next));
    VkImageCreateInfo ci={.sType=VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,.pNext=next,
        .flags=VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT,.imageType=VK_IMAGE_TYPE_2D,
        .format=decoded(base),.extent={256,128,1},.mipLevels=5,.arrayLayers=2,
        .samples=VK_SAMPLE_COUNT_1_BIT,.tiling=VK_IMAGE_TILING_OPTIMAL,
        .usage=VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT};
    VkImage image=VK_NULL_HANDLE;
    assert(vkCreateImage(dev,&ci,NULL,&image)==VK_SUCCESS);
    VkMemoryRequirements req;
    vkGetImageMemoryRequirements(dev,image,&req);
    VkPhysicalDeviceMemoryProperties mem;
    vkGetPhysicalDeviceMemoryProperties(pd,&mem);
    uint32_t mt=0;
    while(mt<mem.memoryTypeCount&&!(req.memoryTypeBits&(1u<<mt)))++mt;
    assert(mt<mem.memoryTypeCount);
    VkMemoryAllocateInfo ai={.sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
        .allocationSize=req.size,.memoryTypeIndex=mt};
    VkDeviceMemory memory;
    assert(vkAllocateMemory(dev,&ai,NULL,&memory)==VK_SUCCESS);
    assert(vkBindImageMemory(dev,image,memory,0)==VK_SUCCESS);
    VkFormat allowed=mc7_bc_twin_permission(base,ci.format,ci.flags,&chain.list);
    assert(allowed==decoded(pair[1]));
    VkImageViewUsageCreateInfo vu={.sType=VK_STRUCTURE_TYPE_IMAGE_VIEW_USAGE_CREATE_INFO,
        .usage=VK_IMAGE_USAGE_SAMPLED_BIT};
    for(unsigned level=0;level<5;level++){
        VkImageViewCreateInfo original={.sType=VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
            .pNext=&vu,.image=image,.viewType=VK_IMAGE_VIEW_TYPE_2D,.format=pair[1],
            .subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,level,1,level%2,1}};
        VkImageViewCreateInfo mapped;
        assert(mc7_bc_twin_view(base,allowed,&original,&mapped)==VK_SUCCESS);
        assert(original.format==pair[1]&&mapped.format==allowed&&mapped.pNext==&vu);
        assert(mapped.subresourceRange.baseMipLevel==level&&mapped.subresourceRange.baseArrayLayer==level%2);
        VkImageView twin,primary;
        assert(vkCreateImageView(dev,&mapped,NULL,&twin)==VK_SUCCESS);
        mapped.format=ci.format;
        assert(vkCreateImageView(dev,&mapped,NULL,&primary)==VK_SUCCESS);
        vkDestroyImageView(dev,primary,NULL);
        vkDestroyImageView(dev,twin,NULL);
    }
    vkDestroyImage(dev,image,NULL);
    vkFreeMemory(dev,memory,NULL);
}
int main(void){
    VkApplicationInfo app={.sType=VK_STRUCTURE_TYPE_APPLICATION_INFO,.apiVersion=VK_API_VERSION_1_2};
    VkInstanceCreateInfo ii={.sType=VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,.pApplicationInfo=&app};
    VkInstance instance;
    assert(vkCreateInstance(&ii,NULL,&instance)==VK_SUCCESS);
    uint32_t count=1;
    VkPhysicalDevice pd;
    assert(vkEnumeratePhysicalDevices(instance,&count,&pd)==VK_SUCCESS&&count==1);
    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(pd,&props);
    assert(props.apiVersion>=VK_API_VERSION_1_2);
    float prio=1.f;
    VkDeviceQueueCreateInfo qi={.sType=VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,.queueCount=1,.pQueuePriorities=&prio};
    VkDeviceCreateInfo di={.sType=VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,.queueCreateInfoCount=1,.pQueueCreateInfos=&qi};
    VkDevice dev;
    assert(vkCreateDevice(pd,&di,NULL,&dev)==VK_SUCCESS);
    unsigned pairs=0;
    for(int fmt=VK_FORMAT_BC1_RGB_UNORM_BLOCK;fmt<=VK_FORMAT_BC7_SRGB_BLOCK;fmt++){
        if(!mc7_bc_other_format((VkFormat)fmt))continue;
        exercise(dev,pd,(VkFormat)fmt);
        pairs++;
    }
    assert(pairs==10);
    vkDestroyDevice(dev,NULL);
    vkDestroyInstance(instance,NULL);
    printf("ID9 155: 100 RGBA8 image views, all five BC pairs in both directions, five mip levels, two layers PASS on %s\n",props.deviceName);
    return 0;
}
