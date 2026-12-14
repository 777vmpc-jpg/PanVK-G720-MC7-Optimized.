/* SPDX-License-Identifier: GPL-3.0-or-later
 * P63 (118.40.115): the shipped BC -> ETC2/EAC transcoder binary (the
 * in-place, single-buffer mc7_etc_runtime.spv) run on a real Vulkan
 * implementation (lavapipe in CI) with the driver's dispatch: local size
 * 16x4 by specialization, the 56-byte push block, source and destination
 * the same bytes. One row of blocks; a guard after them must stay intact.
 * argv: mc7_etc_runtime.spv mode in.bin out.bin (in.bin: 8- or 16-byte
 * BC blocks of that mode; out.bin: the ETC2/EAC blocks). */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vulkan/vulkan_core.h>
#define CK(x) do{VkResult r_=(x);if(r_){printf("FAIL %s = %d (line %d)\n",#x,r_,__LINE__);exit(1);}}while(0)
#define GUARD 256u
static void *load(const char *p,size_t *n){
    FILE *f=fopen(p,"rb");if(!f){printf("cannot read %s\n",p);exit(2);}
    fseek(f,0,SEEK_END);long b=ftell(f);fseek(f,0,SEEK_SET);
    void *w=malloc(b>0?(size_t)b:1u);if(!w||fread(w,1,(size_t)b,f)!=(size_t)b)exit(2);fclose(f);*n=(size_t)b;return w;
}
struct push { uint32_t src[2],dst[2],src_row_B,src_slice_B,dst_row_B,dst_slice_B,bx0,by0,bw,bh,mode,opts; };
_Static_assert(sizeof(struct push)==56,"ETC push ABI");
int main(int argc,char **argv){
    if(argc!=5&&argc!=6){printf("usage: %s runtime.spv mode in.bin out.bin [planes]\n",argv[0]);return 2;}
    const uint32_t planes=argc==6?(uint32_t)strtoul(argv[5],NULL,0):1u;
    if(planes!=1&&planes!=2&&planes!=3&&planes!=6)return 2;
    const uint32_t mode=(uint32_t)strtoul(argv[2],NULL,0);
    const uint32_t block=(mode==0||mode==1||mode==4||mode==5)?8u:16u;
    size_t spv_n,in_n;uint32_t *spv=load(argv[1],&spv_n);uint8_t *in=load(argv[3],&in_n);
    if(!in_n||in_n%block||in_n/block>65536){printf("bad input size %zu\n",in_n);return 2;}
    const uint32_t n=(uint32_t)(in_n/block);
    VkApplicationInfo app={.sType=VK_STRUCTURE_TYPE_APPLICATION_INFO,.apiVersion=VK_API_VERSION_1_1};
    VkInstanceCreateInfo ii={.sType=VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,.pApplicationInfo=&app};
    VkInstance inst;CK(vkCreateInstance(&ii,NULL,&inst));
    uint32_t np=1;VkPhysicalDevice pd;VkResult er=vkEnumeratePhysicalDevices(inst,&np,&pd);
    if((er!=VK_SUCCESS&&er!=VK_INCOMPLETE)||!np){printf("no Vulkan device\n");return 1;}
    uint32_t nq=0;vkGetPhysicalDeviceQueueFamilyProperties(pd,&nq,NULL);
    VkQueueFamilyProperties qp[16];if(nq>16)nq=16;vkGetPhysicalDeviceQueueFamilyProperties(pd,&nq,qp);
    uint32_t qf=0;while(qf<nq&&!(qp[qf].queueFlags&VK_QUEUE_COMPUTE_BIT))qf++;
    if(qf==nq){printf("no compute queue\n");return 1;}
    float prio=1;VkDeviceQueueCreateInfo qi={.sType=VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,.queueFamilyIndex=qf,.queueCount=1,.pQueuePriorities=&prio};
    VkDeviceCreateInfo di={.sType=VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,.queueCreateInfoCount=1,.pQueueCreateInfos=&qi};
    VkDevice dev;CK(vkCreateDevice(pd,&di,NULL,&dev));VkQueue q;vkGetDeviceQueue(dev,qf,0,&q);
    const size_t out_n=(size_t)n*16*planes, out_off=(in_n+63u)&~63u;
    const VkDeviceSize size=out_off+out_n+GUARD;
    VkBufferCreateInfo bi={.sType=VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,.size=size,.usage=VK_BUFFER_USAGE_STORAGE_BUFFER_BIT};
    VkBuffer buf;CK(vkCreateBuffer(dev,&bi,NULL,&buf));
    VkMemoryRequirements mr;vkGetBufferMemoryRequirements(dev,buf,&mr);
    VkPhysicalDeviceMemoryProperties mp;vkGetPhysicalDeviceMemoryProperties(pd,&mp);
    const VkMemoryPropertyFlags want=VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    uint32_t type=UINT32_MAX;
    for(uint32_t i=0;i<mp.memoryTypeCount;i++)if((mr.memoryTypeBits&(1u<<i))&&(mp.memoryTypes[i].propertyFlags&want)==want){type=i;break;}
    if(type==UINT32_MAX){printf("no memory type\n");return 1;}
    VkMemoryAllocateInfo ai={.sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,.allocationSize=mr.size,.memoryTypeIndex=type};
    VkDeviceMemory mem;CK(vkAllocateMemory(dev,&ai,NULL,&mem));CK(vkBindBufferMemory(dev,buf,mem,0));
    uint8_t *map;CK(vkMapMemory(dev,mem,0,VK_WHOLE_SIZE,0,(void **)&map));
    memcpy(map,in,in_n);memset(map+in_n,0xcd,size-in_n);
    VkDescriptorSetLayoutBinding b={.binding=0,.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,.descriptorCount=1,.stageFlags=VK_SHADER_STAGE_COMPUTE_BIT};
    VkDescriptorSetLayoutCreateInfo li={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,.bindingCount=1,.pBindings=&b};
    VkDescriptorSetLayout dsl;CK(vkCreateDescriptorSetLayout(dev,&li,NULL,&dsl));
    VkPushConstantRange range={.stageFlags=VK_SHADER_STAGE_COMPUTE_BIT,.size=sizeof(struct push)};
    VkPipelineLayoutCreateInfo pli={.sType=VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,.setLayoutCount=1,.pSetLayouts=&dsl,.pushConstantRangeCount=1,.pPushConstantRanges=&range};
    VkPipelineLayout pl;CK(vkCreatePipelineLayout(dev,&pli,NULL,&pl));
    VkShaderModuleCreateInfo mi={.sType=VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,.codeSize=spv_n,.pCode=spv};
    VkShaderModule sm;CK(vkCreateShaderModule(dev,&mi,NULL,&sm));
    VkComputePipelineCreateInfo ci={.sType=VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO,
        .stage={.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,.stage=VK_SHADER_STAGE_COMPUTE_BIT,.module=sm,.pName="main",.pSpecializationInfo=NULL},.layout=pl};
    VkPipeline pipe;CK(vkCreateComputePipelines(dev,VK_NULL_HANDLE,1,&ci,NULL,&pipe));
    VkDescriptorPoolSize ps={.type=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,.descriptorCount=1};
    VkDescriptorPoolCreateInfo dpi={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,.maxSets=1,.poolSizeCount=1,.pPoolSizes=&ps};
    VkDescriptorPool pool;CK(vkCreateDescriptorPool(dev,&dpi,NULL,&pool));
    VkDescriptorSetAllocateInfo dai={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,.descriptorPool=pool,.descriptorSetCount=1,.pSetLayouts=&dsl};
    VkDescriptorSet ds;CK(vkAllocateDescriptorSets(dev,&dai,&ds));
    VkDescriptorBufferInfo dbi={.buffer=buf,.offset=0,.range=VK_WHOLE_SIZE};
    VkWriteDescriptorSet w={.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,.dstSet=ds,.dstBinding=0,.descriptorCount=1,.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,.pBufferInfo=&dbi};
    vkUpdateDescriptorSets(dev,1,&w,0,NULL);
    VkCommandPoolCreateInfo cpi={.sType=VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,.queueFamilyIndex=qf};
    VkCommandPool cp;CK(vkCreateCommandPool(dev,&cpi,NULL,&cp));
    VkCommandBufferAllocateInfo ca={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,.commandPool=cp,.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY,.commandBufferCount=1};
    VkCommandBuffer cb;CK(vkAllocateCommandBuffers(dev,&ca,&cb));
    VkCommandBufferBeginInfo cbb={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
    CK(vkBeginCommandBuffer(cb,&cbb));
    VkMemoryBarrier before={.sType=VK_STRUCTURE_TYPE_MEMORY_BARRIER,.srcAccessMask=VK_ACCESS_HOST_WRITE_BIT,.dstAccessMask=VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT};
    vkCmdPipelineBarrier(cb,VK_PIPELINE_STAGE_HOST_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,0,1,&before,0,NULL,0,NULL);
    vkCmdBindPipeline(cb,VK_PIPELINE_BIND_POINT_COMPUTE,pipe);
    vkCmdBindDescriptorSets(cb,VK_PIPELINE_BIND_POINT_COMPUTE,pl,0,1,&ds,0,NULL);
    const uint32_t row=n*block;
    struct push p={.src_row_B=row,.src_slice_B=row,.dst={out_off,0},.dst_row_B=n*16,.dst_slice_B=n*16,.bw=n,.bh=1,.mode=mode,.opts=0x30000u};
    vkCmdPushConstants(cb,pl,VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(p),&p);
    vkCmdDispatch(cb,(n+15)/16,1,planes);
    VkMemoryBarrier after={.sType=VK_STRUCTURE_TYPE_MEMORY_BARRIER,.srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT,.dstAccessMask=VK_ACCESS_HOST_READ_BIT};
    vkCmdPipelineBarrier(cb,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,1,&after,0,NULL,0,NULL);
    CK(vkEndCommandBuffer(cb));
    VkSubmitInfo si={.sType=VK_STRUCTURE_TYPE_SUBMIT_INFO,.commandBufferCount=1,.pCommandBuffers=&cb};
    CK(vkQueueSubmit(q,1,&si,VK_NULL_HANDLE));CK(vkQueueWaitIdle(q));
    if(memcmp(map,in,in_n)){printf("source changed\n");return 1;}
    for(uint32_t i=0;i<GUARD;i++)if(map[out_off+out_n+i]!=0xcd){printf("mode %u: guard after the blocks overwritten\n",mode);return 1;}
    FILE *f=fopen(argv[4],"wb");if(!f||fwrite(map+out_off,1,out_n,f)!=out_n){printf("cannot write %s\n",argv[4]);return 2;}
    fclose(f);
    vkDestroyPipeline(dev,pipe,NULL);vkDestroyShaderModule(dev,sm,NULL);vkDestroyPipelineLayout(dev,pl,NULL);
    vkDestroyDescriptorPool(dev,pool,NULL);vkDestroyDescriptorSetLayout(dev,dsl,NULL);vkDestroyCommandPool(dev,cp,NULL);
    vkUnmapMemory(dev,mem);vkDestroyBuffer(dev,buf,NULL);vkFreeMemory(dev,mem,NULL);vkDestroyDevice(dev,NULL);vkDestroyInstance(inst,NULL);
    free(spv);free(in);
    return 0;
}
