#define _GNU_SOURCE
/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include "mc7_p76_pipeline_cache.h"
/* Real private pipeline-cache lifecycle on software Vulkan; never claim a
 * Mali device or a measured compile-time improvement from this test. */
int main(int argc,char **argv){
    assert(argc==2);
    FILE *shader=fopen(argv[1],"rb");assert(shader);
    uint32_t code[1024];size_t words=fread(code,sizeof(uint32_t),1024,shader);
    assert(words>5&&words<1024&&feof(shader));fclose(shader);
    VkInstance inst=VK_NULL_HANDLE;
    VkApplicationInfo app={.sType=VK_STRUCTURE_TYPE_APPLICATION_INFO,.apiVersion=VK_API_VERSION_1_1};
    VkInstanceCreateInfo ici={.sType=VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,.pApplicationInfo=&app};
    assert(vkCreateInstance(&ici,NULL,&inst)==VK_SUCCESS);
    uint32_t n=1;VkPhysicalDevice pd=VK_NULL_HANDLE;
    VkResult found=vkEnumeratePhysicalDevices(inst,&n,&pd);assert((found==VK_SUCCESS||found==VK_INCOMPLETE)&&n==1);
    VkPhysicalDeviceProperties props;vkGetPhysicalDeviceProperties(pd,&props);
    assert(props.deviceType==VK_PHYSICAL_DEVICE_TYPE_CPU);
    uint32_t nf=0;vkGetPhysicalDeviceQueueFamilyProperties(pd,&nf,NULL);assert(nf&&nf<128);
    VkQueueFamilyProperties families[128];vkGetPhysicalDeviceQueueFamilyProperties(pd,&nf,families);
    uint32_t i=0;for(;i<nf;i++)if(families[i].queueFlags&VK_QUEUE_COMPUTE_BIT)break;assert(i<nf);
    float priority=1.0f;VkDeviceQueueCreateInfo qi={.sType=VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,.queueFamilyIndex=i,.queueCount=1,.pQueuePriorities=&priority};
    VkDeviceCreateInfo di={.sType=VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,.queueCreateInfoCount=1,.pQueueCreateInfos=&qi};
    VkDevice dev;assert(vkCreateDevice(pd,&di,NULL,&dev)==VK_SUCCESS);
    VkShaderModuleCreateInfo si={.sType=VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,.codeSize=words*4,.pCode=code};
    VkShaderModule sm;assert(vkCreateShaderModule(dev,&si,NULL,&sm)==VK_SUCCESS);
    VkPipelineLayoutCreateInfo li={.sType=VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    VkPipelineLayout layout;assert(vkCreatePipelineLayout(dev,&li,NULL,&layout)==VK_SUCCESS);
    VkComputePipelineCreateInfo ci={.sType=VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO,
        .stage={.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,.stage=VK_SHADER_STAGE_COMPUTE_BIT,.module=sm,.pName="main"},.layout=layout};
    char path[]="/tmp/mc7-p76-vk-XXXXXX";assert(mkdtemp(path));
    int dir=open(path,O_RDONLY|O_DIRECTORY|O_CLOEXEC);assert(dir>=0);
    for(unsigned pass=0;pass<2;pass++){
        struct p76_cache *p=p76_new(dup(dir),dev,&props,vkCreatePipelineCache,vkGetPipelineCacheData,vkDestroyPipelineCache,NULL);
        assert(p);if(pass)assert(p->loaded>=32);
        assert(p76_cacheable(ci.flags,ci.pNext));
        VkPipelineCache cache=p76_acquire(p,VK_NULL_HANDLE);assert(cache);
        VkPipeline pipe=VK_NULL_HANDLE;VkResult r=vkCreateComputePipelines(dev,cache,1,&ci,NULL,&pipe);
        p76_release(p,cache,VK_NULL_HANDLE,r,1);assert(r==VK_SUCCESS&&pipe);
        vkDestroyPipeline(dev,pipe,NULL);
        p76_delete(p);
        size_t bytes;void *data=p76_load(dir,&props,&bytes);assert(data&&bytes>=32);free(data);
    }
    unlinkat(dir,"native.bin",0);close(dir);assert(!rmdir(path));
    vkDestroyPipelineLayout(dev,layout,NULL);vkDestroyShaderModule(dev,sm,NULL);
    vkDestroyDevice(dev,NULL);vkDestroyInstance(inst,NULL);
    puts("PASS P76: native software Vulkan pipeline creation, persistent cache save/load and teardown");
}
