/* SPDX-License-Identifier: MIT
 * Standalone, one-shot native Mali storage descriptor alignment diagnostic.
 * Never changes the advertised alignment or runs inside NXNative. */
#include <vulkan/vulkan.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <inttypes.h>
#include "storage4_spv.h"
#define CHECK(call) do { VkResult result=(call); if(result!=VK_SUCCESS){fprintf(stderr,"%s failed: %d\n",#call,result);return 2;} } while(0)
#define INIT(T,tag) (T){.sType=VK_STRUCTURE_TYPE_##tag}
static uint32_t initial(uint32_t i){return 0xaad13400u ^ (i*0x01010101u);}
static uint32_t mask(uint32_t i){return 0x13579bdfu ^ (i*0x1020304u);}
int main(int argc,char **argv){
    setvbuf(stdout,NULL,_IONBF,0);
    bool experimental=false;
    if(argc==2&&!strcmp(argv[1],"--experimental-offset4"))experimental=true;
    else if(argc!=1){fprintf(stderr,"usage: %s [--experimental-offset4]\n",argv[0]);return 1;}
    VkApplicationInfo app=INIT(VkApplicationInfo,APPLICATION_INFO);
    app.pApplicationName="MC7 native storage alignment diagnostic";app.apiVersion=VK_API_VERSION_1_1;
    VkInstanceCreateInfo ic=INIT(VkInstanceCreateInfo,INSTANCE_CREATE_INFO);ic.pApplicationInfo=&app;
    VkInstance inst;CHECK(vkCreateInstance(&ic,NULL,&inst));
    uint32_t n=0;CHECK(vkEnumeratePhysicalDevices(inst,&n,NULL));
    if(!n||n>128)return 3;
    VkPhysicalDevice *devices=calloc(n,sizeof(*devices));if(!devices)return 3;
    CHECK(vkEnumeratePhysicalDevices(inst,&n,devices));
    VkPhysicalDevice pd=VK_NULL_HANDLE;VkPhysicalDeviceProperties prop={0};
    for(uint32_t i=0;i<n;i++){
        VkPhysicalDeviceProperties p;vkGetPhysicalDeviceProperties(devices[i],&p);
        if(p.vendorID==0x13b5&&p.deviceID==0xc8700010){pd=devices[i];prop=p;break;}
    }
    free(devices);if(!pd){fprintf(stderr,"Target Mali-G720 MC7 not found\n");return 3;}
    VkPhysicalDeviceDriverProperties driver=INIT(VkPhysicalDeviceDriverProperties,PHYSICAL_DEVICE_DRIVER_PROPERTIES);
    VkPhysicalDeviceProperties2 p2=INIT(VkPhysicalDeviceProperties2,PHYSICAL_DEVICE_PROPERTIES_2);p2.pNext=&driver;
    if(prop.apiVersion<VK_API_VERSION_1_2){fprintf(stderr,"Need Vulkan 1.2 driver properties\n");return 3;}
    vkGetPhysicalDeviceProperties2(pd,&p2);
    if(driver.driverID!=VK_DRIVER_ID_ARM_PROPRIETARY){fprintf(stderr,"Not the native ARM proprietary driver\n");return 3;}
    VkDeviceSize alignment=prop.limits.minStorageBufferOffsetAlignment;
    VkDeviceSize offset=experimental?4:alignment;
    printf("GPU=%s driver=%s %s native_alignment=%" PRIu64 " test_offset=%" PRIu64 "\n",prop.deviceName,driver.driverName,driver.driverInfo,(uint64_t)alignment,(uint64_t)offset);
    if(!alignment||offset>4096-16||offset%4)return 3;
    if(experimental&&offset%alignment)
        fprintf(stderr,"EXPERIMENT: offset violates native Vulkan limit; result is undefined, including possible device loss.\n");
    uint32_t qn=0;vkGetPhysicalDeviceQueueFamilyProperties(pd,&qn,NULL);
    if(!qn||qn>128)return 3;
    VkQueueFamilyProperties *qs=calloc(qn,sizeof(*qs));if(!qs)return 3;
    vkGetPhysicalDeviceQueueFamilyProperties(pd,&qn,qs);
    uint32_t family=UINT32_MAX;
    for(uint32_t i=0;i<qn;i++)if(qs[i].queueCount&&(qs[i].queueFlags&VK_QUEUE_COMPUTE_BIT)){family=i;break;}
    free(qs);if(family==UINT32_MAX)return 3;
    float priority=1.0f;
    VkDeviceQueueCreateInfo qi=INIT(VkDeviceQueueCreateInfo,DEVICE_QUEUE_CREATE_INFO);
    qi.queueFamilyIndex=family;qi.queueCount=1;qi.pQueuePriorities=&priority;
    VkDeviceCreateInfo di=INIT(VkDeviceCreateInfo,DEVICE_CREATE_INFO);di.queueCreateInfoCount=1;di.pQueueCreateInfos=&qi;
    VkDevice dev;CHECK(vkCreateDevice(pd,&di,NULL,&dev));VkQueue queue;vkGetDeviceQueue(dev,family,0,&queue);
    VkBufferCreateInfo bi=INIT(VkBufferCreateInfo,BUFFER_CREATE_INFO);
    bi.size=4096;bi.usage=VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;bi.sharingMode=VK_SHARING_MODE_EXCLUSIVE;
    VkBuffer buffer;CHECK(vkCreateBuffer(dev,&bi,NULL,&buffer));
    VkMemoryRequirements req;vkGetBufferMemoryRequirements(dev,buffer,&req);
    VkPhysicalDeviceMemoryProperties mp;vkGetPhysicalDeviceMemoryProperties(pd,&mp);
    uint32_t type=UINT32_MAX;VkMemoryPropertyFlags flags=VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    for(uint32_t i=0;i<mp.memoryTypeCount;i++)if((req.memoryTypeBits&(1u<<i))&&(mp.memoryTypes[i].propertyFlags&flags)==flags){type=i;break;}
    if(type==UINT32_MAX){fprintf(stderr,"No coherent host-visible memory\n");return 3;}
    VkMemoryAllocateInfo ai=INIT(VkMemoryAllocateInfo,MEMORY_ALLOCATE_INFO);ai.allocationSize=req.size;ai.memoryTypeIndex=type;
    VkDeviceMemory mem;CHECK(vkAllocateMemory(dev,&ai,NULL,&mem));CHECK(vkBindBufferMemory(dev,buffer,mem,0));
    void *mapped=NULL;CHECK(vkMapMemory(dev,mem,0,VK_WHOLE_SIZE,0,&mapped));uint32_t *words=mapped;
    for(uint32_t i=0;i<1024;i++)words[i]=initial(i);
    VkDescriptorSetLayoutBinding binding={.binding=0,.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,.descriptorCount=1,.stageFlags=VK_SHADER_STAGE_COMPUTE_BIT};
    VkDescriptorSetLayoutCreateInfo li=INIT(VkDescriptorSetLayoutCreateInfo,DESCRIPTOR_SET_LAYOUT_CREATE_INFO);li.bindingCount=1;li.pBindings=&binding;
    VkDescriptorSetLayout layout;CHECK(vkCreateDescriptorSetLayout(dev,&li,NULL,&layout));
    VkPipelineLayoutCreateInfo pi=INIT(VkPipelineLayoutCreateInfo,PIPELINE_LAYOUT_CREATE_INFO);pi.setLayoutCount=1;pi.pSetLayouts=&layout;
    VkPipelineLayout pl;CHECK(vkCreatePipelineLayout(dev,&pi,NULL,&pl));
    VkShaderModuleCreateInfo mi=INIT(VkShaderModuleCreateInfo,SHADER_MODULE_CREATE_INFO);mi.codeSize=sizeof(storage4_spv);mi.pCode=storage4_spv;
    VkShaderModule sm;CHECK(vkCreateShaderModule(dev,&mi,NULL,&sm));
    VkComputePipelineCreateInfo ci=INIT(VkComputePipelineCreateInfo,COMPUTE_PIPELINE_CREATE_INFO);
    ci.layout=pl;ci.stage=INIT(VkPipelineShaderStageCreateInfo,PIPELINE_SHADER_STAGE_CREATE_INFO);
    ci.stage.stage=VK_SHADER_STAGE_COMPUTE_BIT;ci.stage.module=sm;ci.stage.pName="main";
    VkPipeline pipeline;CHECK(vkCreateComputePipelines(dev,VK_NULL_HANDLE,1,&ci,NULL,&pipeline));
    VkDescriptorPoolSize ps={VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1};
    VkDescriptorPoolCreateInfo dpi=INIT(VkDescriptorPoolCreateInfo,DESCRIPTOR_POOL_CREATE_INFO);dpi.maxSets=1;dpi.poolSizeCount=1;dpi.pPoolSizes=&ps;
    VkDescriptorPool pool;CHECK(vkCreateDescriptorPool(dev,&dpi,NULL,&pool));
    VkDescriptorSetAllocateInfo si=INIT(VkDescriptorSetAllocateInfo,DESCRIPTOR_SET_ALLOCATE_INFO);si.descriptorPool=pool;si.descriptorSetCount=1;si.pSetLayouts=&layout;
    VkDescriptorSet set;CHECK(vkAllocateDescriptorSets(dev,&si,&set));
    VkDescriptorBufferInfo db={.buffer=buffer,.offset=offset,.range=16};
    VkWriteDescriptorSet wr=INIT(VkWriteDescriptorSet,WRITE_DESCRIPTOR_SET);wr.dstSet=set;wr.descriptorCount=1;wr.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;wr.pBufferInfo=&db;
    puts("descriptor update");vkUpdateDescriptorSets(dev,1,&wr,0,NULL);
    VkCommandPoolCreateInfo cpi=INIT(VkCommandPoolCreateInfo,COMMAND_POOL_CREATE_INFO);cpi.queueFamilyIndex=family;
    VkCommandPool cp;CHECK(vkCreateCommandPool(dev,&cpi,NULL,&cp));
    VkCommandBufferAllocateInfo cai=INIT(VkCommandBufferAllocateInfo,COMMAND_BUFFER_ALLOCATE_INFO);cai.commandPool=cp;cai.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;cai.commandBufferCount=1;
    VkCommandBuffer cmd;CHECK(vkAllocateCommandBuffers(dev,&cai,&cmd));
    VkCommandBufferBeginInfo begin=INIT(VkCommandBufferBeginInfo,COMMAND_BUFFER_BEGIN_INFO);begin.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    CHECK(vkBeginCommandBuffer(cmd,&begin));
    VkMemoryBarrier before=INIT(VkMemoryBarrier,MEMORY_BARRIER);before.srcAccessMask=VK_ACCESS_HOST_WRITE_BIT;before.dstAccessMask=VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT;
    vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_HOST_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,0,1,&before,0,NULL,0,NULL);
    vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,pipeline);vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,pl,0,1,&set,0,NULL);
    vkCmdDispatch(cmd,1,1,1);
    VkMemoryBarrier after=INIT(VkMemoryBarrier,MEMORY_BARRIER);after.srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT;after.dstAccessMask=VK_ACCESS_HOST_READ_BIT;
    vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,1,&after,0,NULL,0,NULL);
    CHECK(vkEndCommandBuffer(cmd));
    VkFenceCreateInfo fi=INIT(VkFenceCreateInfo,FENCE_CREATE_INFO);VkFence fence;CHECK(vkCreateFence(dev,&fi,NULL,&fence));
    VkSubmitInfo sub=INIT(VkSubmitInfo,SUBMIT_INFO);sub.commandBufferCount=1;sub.pCommandBuffers=&cmd;
    puts("submit");CHECK(vkQueueSubmit(queue,1,&sub,fence));CHECK(vkWaitForFences(dev,1,&fence,VK_TRUE,5000000000ull));
    unsigned mismatches=0;uint32_t base=(uint32_t)(offset/4);
    for(uint32_t i=0;i<1024;i++){uint32_t want=initial(i);if(i>=base&&i<base+4)want^=mask(i-base);if(words[i]!=want){if(mismatches<16)printf("word %u want=%08x got=%08x\n",i,want,words[i]);mismatches++;}}
    printf("result=%s mismatches=%u (four transformed words and 1020 guard words)\n",mismatches?"FAIL":"PASS",mismatches);
    vkDestroyFence(dev,fence,NULL);vkDestroyCommandPool(dev,cp,NULL);vkDestroyDescriptorPool(dev,pool,NULL);vkDestroyPipeline(dev,pipeline,NULL);
    vkDestroyShaderModule(dev,sm,NULL);vkDestroyPipelineLayout(dev,pl,NULL);vkDestroyDescriptorSetLayout(dev,layout,NULL);
    vkUnmapMemory(dev,mem);vkDestroyBuffer(dev,buffer,NULL);vkFreeMemory(dev,mem,NULL);vkDestroyDevice(dev,NULL);vkDestroyInstance(inst,NULL);
    return mismatches?4:0;
}
