/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <vulkan/vulkan.h>
#include <stdio.h>
#include <assert.h>
#include "mc7_atomic_ssbo.h"
#define OK(x) do {VkResult r_=(x);if(r_!=VK_SUCCESS){fprintf(stderr,"%s: %d\n",#x,r_);return 1;}}while(0)
static uint32_t *read_spv(const char *name,size_t *n){
    FILE *f=fopen(name,"rb");if(!f)return NULL;
    if(fseek(f,0,SEEK_END)){fclose(f);return NULL;}
    long bytes=ftell(f);rewind(f);
    if(bytes<20||bytes%4){fclose(f);return NULL;}
    uint32_t *w=malloc((size_t)bytes);
    if(!w||fread(w,1,(size_t)bytes,f)!=(size_t)bytes){free(w);fclose(f);return NULL;}
    fclose(f);*n=(size_t)bytes/4;return w;
}
static int execute(const uint32_t *w,size_t n){
    const uint32_t words=262144;const VkDeviceSize bytes=words*4;
    VkApplicationInfo ai={.sType=VK_STRUCTURE_TYPE_APPLICATION_INFO,.apiVersion=VK_API_VERSION_1_1};
    VkInstanceCreateInfo ii={.sType=VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,.pApplicationInfo=&ai};
    VkInstance inst;OK(vkCreateInstance(&ii,NULL,&inst));
    uint32_t np=1;VkPhysicalDevice pd;OK(vkEnumeratePhysicalDevices(inst,&np,&pd));assert(np==1);
    uint32_t nq=0;vkGetPhysicalDeviceQueueFamilyProperties(pd,&nq,NULL);
    VkQueueFamilyProperties *qf=calloc(nq,sizeof *qf);assert(qf);
    vkGetPhysicalDeviceQueueFamilyProperties(pd,&nq,qf);
    uint32_t q=0;while(q<nq&&!(qf[q].queueFlags&VK_QUEUE_COMPUTE_BIT))q++;
    free(qf);assert(q<nq);
    float pr=1;VkDeviceQueueCreateInfo qi={.sType=VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,.queueFamilyIndex=q,.queueCount=1,.pQueuePriorities=&pr};
    VkDeviceCreateInfo di={.sType=VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,.queueCreateInfoCount=1,.pQueueCreateInfos=&qi};
    VkDevice dev;OK(vkCreateDevice(pd,&di,NULL,&dev));VkQueue queue;vkGetDeviceQueue(dev,q,0,&queue);
    VkBufferCreateInfo bi={.sType=VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,.size=bytes,.usage=VK_BUFFER_USAGE_STORAGE_BUFFER_BIT};
    VkBuffer buf;OK(vkCreateBuffer(dev,&bi,NULL,&buf));
    VkMemoryRequirements mr;vkGetBufferMemoryRequirements(dev,buf,&mr);
    VkPhysicalDeviceMemoryProperties mp;vkGetPhysicalDeviceMemoryProperties(pd,&mp);
    uint32_t mt=0;
    const VkMemoryPropertyFlags required=VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    while(mt<mp.memoryTypeCount&&(!(mr.memoryTypeBits&(1u<<mt))||
        (mp.memoryTypes[mt].propertyFlags&required)!=required)){
        ++mt;
    }
    assert(mt<mp.memoryTypeCount);
    VkMemoryAllocateInfo mi={.sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,.allocationSize=mr.size,.memoryTypeIndex=mt};
    VkDeviceMemory mem;OK(vkAllocateMemory(dev,&mi,NULL,&mem));OK(vkBindBufferMemory(dev,buf,mem,0));
    uint32_t *map;OK(vkMapMemory(dev,mem,0,VK_WHOLE_SIZE,0,(void**)&map));memset(map,0,(size_t)bytes);
    VkDescriptorSetLayoutBinding lb={.binding=0,.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,.descriptorCount=1,.stageFlags=VK_SHADER_STAGE_COMPUTE_BIT};
    VkDescriptorSetLayoutCreateInfo li={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,.bindingCount=1,.pBindings=&lb};
    VkDescriptorSetLayout sl;OK(vkCreateDescriptorSetLayout(dev,&li,NULL,&sl));
    VkDescriptorPoolSize ps={.type=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,.descriptorCount=1};
    VkDescriptorPoolCreateInfo pi={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,.maxSets=1,.poolSizeCount=1,.pPoolSizes=&ps};
    VkDescriptorPool pool;OK(vkCreateDescriptorPool(dev,&pi,NULL,&pool));
    VkDescriptorSetAllocateInfo si={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,.descriptorPool=pool,.descriptorSetCount=1,.pSetLayouts=&sl};
    VkDescriptorSet ds;OK(vkAllocateDescriptorSets(dev,&si,&ds));
    VkDescriptorBufferInfo db={.buffer=buf,.offset=0,.range=bytes};
    VkWriteDescriptorSet dw={.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,.dstSet=ds,.dstBinding=0,.descriptorCount=1,.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,.pBufferInfo=&db};
    vkUpdateDescriptorSets(dev,1,&dw,0,NULL);
    VkPipelineLayoutCreateInfo pli={.sType=VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,.setLayoutCount=1,.pSetLayouts=&sl};
    VkPipelineLayout pl;OK(vkCreatePipelineLayout(dev,&pli,NULL,&pl));
    VkShaderModuleCreateInfo sci={.sType=VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,.codeSize=n*4,.pCode=w};
    VkShaderModule sh;OK(vkCreateShaderModule(dev,&sci,NULL,&sh));
    VkComputePipelineCreateInfo cp={.sType=VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO,.stage={.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,.stage=VK_SHADER_STAGE_COMPUTE_BIT,.module=sh,.pName="main"},.layout=pl};
    VkPipeline pipeline;OK(vkCreateComputePipelines(dev,VK_NULL_HANDLE,1,&cp,NULL,&pipeline));
    VkCommandPoolCreateInfo ci={.sType=VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,.queueFamilyIndex=q};
    VkCommandPool cmdpool;OK(vkCreateCommandPool(dev,&ci,NULL,&cmdpool));
    VkCommandBufferAllocateInfo cai={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,.commandPool=cmdpool,.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY,.commandBufferCount=1};
    VkCommandBuffer cb;OK(vkAllocateCommandBuffers(dev,&cai,&cb));
    VkCommandBufferBeginInfo cbi={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    OK(vkBeginCommandBuffer(cb,&cbi));
    vkCmdBindPipeline(cb,VK_PIPELINE_BIND_POINT_COMPUTE,pipeline);
    vkCmdBindDescriptorSets(cb,VK_PIPELINE_BIND_POINT_COMPUTE,pl,0,1,&ds,0,NULL);
    vkCmdDispatch(cb,6,1,1);
    VkMemoryBarrier barrier={.sType=VK_STRUCTURE_TYPE_MEMORY_BARRIER,.srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT,.dstAccessMask=VK_ACCESS_HOST_READ_BIT};
    vkCmdPipelineBarrier(cb,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,1,&barrier,0,NULL,0,NULL);
    OK(vkEndCommandBuffer(cb));
    VkSubmitInfo sub={.sType=VK_STRUCTURE_TYPE_SUBMIT_INFO,.commandBufferCount=1,.pCommandBuffers=&cb};
    OK(vkQueueSubmit(queue,1,&sub,VK_NULL_HANDLE));OK(vkQueueWaitIdle(queue));
    unsigned bad=0;
    for(uint32_t x=0;x<words;x++){
        uint32_t expect=(x==65534||x==65535||x==65536||x==131072||x==245759||x==262143)?64u:x==65537?UINT32_MAX:x==65538?1u:0;
        if(map[x]!=expect){if(bad<12)fprintf(stderr,"word %u: %u != %u\n",x,map[x],expect);bad++;}
    }
    vkDestroyCommandPool(dev,cmdpool,NULL);vkDestroyPipeline(dev,pipeline,NULL);
    vkDestroyShaderModule(dev,sh,NULL);vkDestroyPipelineLayout(dev,pl,NULL);
    vkDestroyDescriptorPool(dev,pool,NULL);vkDestroyDescriptorSetLayout(dev,sl,NULL);
    vkUnmapMemory(dev,mem);vkDestroyBuffer(dev,buf,NULL);vkFreeMemory(dev,mem,NULL);
    vkDestroyDevice(dev,NULL);vkDestroyInstance(inst,NULL);
    printf("Atomic SSBO concurrent add/OR/CAS across 65535: %s (%u mismatches)\n",bad?"FAIL":"PASS",bad);
    return bad!=0;
}
int main(int argc,char **argv){
    if(argc!=4)return 2;
    size_t n=0,on=0;unsigned sites=0;uint32_t *w=read_spv(argv[1],&n);
    if(!w)return 2;
    uint32_t *out=mc7_atomic_ssbo_lower(w,n,0,0,&on,&sites);free(w);
    if(!out||sites!=3){fprintf(stderr,"conversion refused/count %u\n",sites);free(out);return 1;}
    FILE *f=fopen(argv[2],"wb");if(!f){free(out);return 2;}
    if(fwrite(out,4,on,f)!=on){fclose(f);free(out);return 2;}fclose(f);
    w=read_spv(argv[3],&n);if(!w){free(out);return 2;}
    size_t rejected_n=0;unsigned rejected_sites=0;
    uint32_t *rejected=mc7_atomic_ssbo_lower(w,n,0,0,&rejected_n,&rejected_sites);free(w);
    if(rejected){free(rejected);free(out);fprintf(stderr,"non-atomic image load accepted\n");return 1;}
    int rc=execute(out,on);free(out);return rc;
}
