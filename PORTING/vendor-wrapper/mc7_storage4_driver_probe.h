/* SPDX-License-Identifier: MIT
 * Isolated alignment diagnostic on NXNative's temporary readiness device.
 * No changes to the advertised limit, the guest allocations or the game shaders.
 */
#pragma once
#include "bc/mc7_storage4_spv.h"
static uint32_t r80_storage_initial(uint32_t i){return 0xaad13400u^(i*0x01010101u);}
static uint32_t r80_storage_mask(uint32_t i){return 0x13579bdfu^(i*0x01020304u);}
static VkResult r80_storage_test(VkDevice dev,uint32_t family,
                                const VkPhysicalDeviceMemoryProperties *mp,
                                VkDeviceSize offset)
{
#define P(name) PFN_vk##name name=(PFN_vk##name)vendor_device_proc(dev,"vk" #name)
    P(GetDeviceQueue);
    P(CreateBuffer);
    P(DestroyBuffer);
    P(GetBufferMemoryRequirements);
    P(AllocateMemory);
    P(FreeMemory);
    P(BindBufferMemory);
    P(MapMemory);
    P(UnmapMemory);
    P(CreateDescriptorSetLayout);
    P(DestroyDescriptorSetLayout);
    P(CreatePipelineLayout);
    P(DestroyPipelineLayout);
    P(CreateShaderModule);
    P(DestroyShaderModule);
    P(CreateComputePipelines);
    P(DestroyPipeline);
    P(CreateDescriptorPool);
    P(DestroyDescriptorPool);
    P(AllocateDescriptorSets);
    P(UpdateDescriptorSets);
    P(CreateCommandPool);
    P(DestroyCommandPool);
    P(AllocateCommandBuffers);
    P(BeginCommandBuffer);
    P(EndCommandBuffer);
    P(CmdPipelineBarrier);
    P(CmdBindPipeline);
    P(CmdBindDescriptorSets);
    P(CmdDispatch);
    P(CreateFence);
    P(DestroyFence);
    P(QueueSubmit);
    P(WaitForFences);
#undef P
    if(!GetDeviceQueue||!CreateBuffer||!DestroyBuffer||!GetBufferMemoryRequirements||!AllocateMemory||!FreeMemory||!BindBufferMemory||!MapMemory||!UnmapMemory||!CreateDescriptorSetLayout||!DestroyDescriptorSetLayout||!CreatePipelineLayout||!DestroyPipelineLayout||!CreateShaderModule||!DestroyShaderModule||!CreateComputePipelines||!DestroyPipeline||!CreateDescriptorPool||!DestroyDescriptorPool||!AllocateDescriptorSets||!UpdateDescriptorSets||!CreateCommandPool||!DestroyCommandPool||!AllocateCommandBuffers||!BeginCommandBuffer||!EndCommandBuffer||!CmdPipelineBarrier||!CmdBindPipeline||!CmdBindDescriptorSets||!CmdDispatch||!CreateFence||!DestroyFence||!QueueSubmit||!WaitForFences)return VK_ERROR_FEATURE_NOT_PRESENT;
    VkResult r=VK_SUCCESS;
    VkQueue queue=VK_NULL_HANDLE;
    VkBuffer buffer=VK_NULL_HANDLE;
    VkDeviceMemory mem=VK_NULL_HANDLE;
    VkDescriptorSetLayout layout=VK_NULL_HANDLE;
    VkPipelineLayout pl=VK_NULL_HANDLE;
    VkShaderModule sm=VK_NULL_HANDLE;
    VkPipeline pipeline=VK_NULL_HANDLE;
    VkDescriptorPool pool=VK_NULL_HANDLE;
    VkDescriptorSet set=VK_NULL_HANDLE;
    VkCommandPool cp=VK_NULL_HANDLE;
    VkCommandBuffer cmd=VK_NULL_HANDLE;
    VkFence fence=VK_NULL_HANDLE;
    void *mapped=NULL;
    uint32_t *words=NULL;
    unsigned mismatches=0;
    uint32_t base=(uint32_t)(offset/4);
    if(offset>4080||offset%4)return VK_ERROR_FEATURE_NOT_PRESENT;
#define TRY(expr) do{r=(expr);if(r!=VK_SUCCESS){LOGE("R80 storage4 offset=%llu %s result=%d",(unsigned long long)offset,#expr,r);goto done;}}while(0)
    GetDeviceQueue(dev,family,0,&queue);
    if(!queue)return VK_ERROR_INITIALIZATION_FAILED;
    VkBufferCreateInfo bi={.sType=VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,.size=4096,.usage=VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,.sharingMode=VK_SHARING_MODE_EXCLUSIVE};
    TRY(CreateBuffer(dev,&bi,NULL,&buffer));
    VkMemoryRequirements req={0};GetBufferMemoryRequirements(dev,buffer,&req);
    uint32_t type=UINT32_MAX;
    const VkMemoryPropertyFlags flags=VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    for(uint32_t i=0;i<mp->memoryTypeCount;i++)if((req.memoryTypeBits&(1u<<i))&&(mp->memoryTypes[i].propertyFlags&flags)==flags){type=i;break;}
    if(type==UINT32_MAX){r=VK_ERROR_FEATURE_NOT_PRESENT;goto done;}
    VkMemoryAllocateInfo ai={.sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,.allocationSize=req.size,.memoryTypeIndex=type};
    TRY(AllocateMemory(dev,&ai,NULL,&mem));
    TRY(BindBufferMemory(dev,buffer,mem,0));
    TRY(MapMemory(dev,mem,0,VK_WHOLE_SIZE,0,&mapped));
    if(!mapped){r=VK_ERROR_MEMORY_MAP_FAILED;goto done;}
    words=mapped;
    for(uint32_t i=0;i<1024;i++)words[i]=r80_storage_initial(i);
    VkDescriptorSetLayoutBinding binding={.binding=0,.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,.descriptorCount=1,.stageFlags=VK_SHADER_STAGE_COMPUTE_BIT};
    VkDescriptorSetLayoutCreateInfo li={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,.bindingCount=1,.pBindings=&binding};
    TRY(CreateDescriptorSetLayout(dev,&li,NULL,&layout));
    VkPipelineLayoutCreateInfo pi={.sType=VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,.setLayoutCount=1,.pSetLayouts=&layout};
    TRY(CreatePipelineLayout(dev,&pi,NULL,&pl));
    VkShaderModuleCreateInfo mi={.sType=VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,.codeSize=sizeof(mc7_storage4_spv),.pCode=mc7_storage4_spv};
    TRY(CreateShaderModule(dev,&mi,NULL,&sm));
    VkComputePipelineCreateInfo ci={.sType=VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO,.layout=pl,
        .stage={.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,.stage=VK_SHADER_STAGE_COMPUTE_BIT,.module=sm,.pName="main"}};
    TRY(CreateComputePipelines(dev,VK_NULL_HANDLE,1,&ci,NULL,&pipeline));
    VkDescriptorPoolSize ps={.type=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,.descriptorCount=1};
    VkDescriptorPoolCreateInfo dpi={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,.maxSets=1,.poolSizeCount=1,.pPoolSizes=&ps};
    TRY(CreateDescriptorPool(dev,&dpi,NULL,&pool));
    VkDescriptorSetAllocateInfo si={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,.descriptorPool=pool,.descriptorSetCount=1,.pSetLayouts=&layout};
    TRY(AllocateDescriptorSets(dev,&si,&set));
    VkDescriptorBufferInfo db={.buffer=buffer,.offset=offset,.range=16};
    VkWriteDescriptorSet wr={.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,.dstSet=set,.descriptorCount=1,.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,.pBufferInfo=&db};
    LOGI("R80 storage4 offset=%llu descriptor update",(unsigned long long)offset);
    UpdateDescriptorSets(dev,1,&wr,0,NULL);
    VkCommandPoolCreateInfo cpi={.sType=VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,.queueFamilyIndex=family};
    TRY(CreateCommandPool(dev,&cpi,NULL,&cp));
    VkCommandBufferAllocateInfo cai={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,.commandPool=cp,.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY,.commandBufferCount=1};
    TRY(AllocateCommandBuffers(dev,&cai,&cmd));
    VkCommandBufferBeginInfo begin={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
    TRY(BeginCommandBuffer(cmd,&begin));
    VkMemoryBarrier before={.sType=VK_STRUCTURE_TYPE_MEMORY_BARRIER,.srcAccessMask=VK_ACCESS_HOST_WRITE_BIT,.dstAccessMask=VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT};
    CmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_HOST_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,0,1,&before,0,NULL,0,NULL);
    CmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,pipeline);
    CmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,pl,0,1,&set,0,NULL);
    CmdDispatch(cmd,1,1,1);
    VkMemoryBarrier after={.sType=VK_STRUCTURE_TYPE_MEMORY_BARRIER,.srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT,.dstAccessMask=VK_ACCESS_HOST_READ_BIT};
    CmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,1,&after,0,NULL,0,NULL);
    TRY(EndCommandBuffer(cmd));
    VkFenceCreateInfo fi={.sType=VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    TRY(CreateFence(dev,&fi,NULL,&fence));
    VkSubmitInfo sub={.sType=VK_STRUCTURE_TYPE_SUBMIT_INFO,.commandBufferCount=1,.pCommandBuffers=&cmd};
    LOGI("R80 storage4 offset=%llu submit",(unsigned long long)offset);
    TRY(QueueSubmit(queue,1,&sub,fence));
    r=WaitForFences(dev,1,&fence,VK_TRUE,5000000000ull);
    if(r!=VK_SUCCESS&&r!=VK_ERROR_DEVICE_LOST){
        /* Pending work may still refer to every object. Do not destroy it.
         * Caller aborts readiness, process termination reclaims the device. */
        LOGE("R80 storage4 fence incomplete=%d; abort readiness, restart process",r);
        return VK_TIMEOUT;
    }
    if(r==VK_ERROR_DEVICE_LOST)goto done;
    for(uint32_t i=0;i<1024;i++){
        uint32_t want=r80_storage_initial(i);
        if(i>=base&&i<base+4)want^=r80_storage_mask(i-base);
        if(words[i]!=want){if(mismatches<8)LOGE("R80 storage4 word=%u expected=%08x actual=%08x",i,want,words[i]);mismatches++;}
    }
    if(mismatches)r=VK_ERROR_UNKNOWN;
done:
    LOGI("R80 storage4 offset=%llu result=%d mismatches=%u",(unsigned long long)offset,r,mismatches);
    if(fence)DestroyFence(dev,fence,NULL);
    if(cp)DestroyCommandPool(dev,cp,NULL);
    if(pool)DestroyDescriptorPool(dev,pool,NULL);
    if(pipeline)DestroyPipeline(dev,pipeline,NULL);
    if(sm)DestroyShaderModule(dev,sm,NULL);
    if(pl)DestroyPipelineLayout(dev,pl,NULL);
    if(layout)DestroyDescriptorSetLayout(dev,layout,NULL);
    if(mapped)UnmapMemory(dev,mem);
    if(buffer)DestroyBuffer(dev,buffer,NULL);
    if(mem)FreeMemory(dev,mem,NULL);
#undef TRY
    return r;
}
static VkResult r80_storage_probe(VkDevice dev,VkPhysicalDevice pd,uint32_t family,
                                  const VkPhysicalDeviceMemoryProperties *mp)
{
    PFN_vkGetPhysicalDeviceProperties2 query=atomic_load(&native_props2);
    PFN_vkGetPhysicalDeviceQueueFamilyProperties queues=atomic_load(&r31_queue_props);
    if(!query||!queues){LOGI("R80 storage4 skipped: missing native queries");return VK_SUCCESS;}
    VkPhysicalDeviceDriverProperties dp={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES};
    VkPhysicalDeviceProperties2 p={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2,.pNext=&dp};
    query(pd,&p);
    if(p.properties.vendorID!=0x13b5||p.properties.deviceID!=0xc8700010||dp.driverID!=VK_DRIVER_ID_ARM_PROPRIETARY){
        LOGI("R80 storage4 skipped: other GPU/driver");return VK_SUCCESS;
    }
    uint32_t n=0;queues(pd,&n,NULL);
    if(!n||n>128||family>=n)return VK_SUCCESS;
    VkQueueFamilyProperties q[128];queues(pd,&n,q);
    if(family>=n||!(q[family].queueFlags&VK_QUEUE_COMPUTE_BIT))return VK_SUCCESS;
    VkDeviceSize native=p.properties.limits.minStorageBufferOffsetAlignment;
    if(!native||native>4080||native%4)return VK_SUCCESS;
    LOGI("R80 storage4 native alignment=%llu (unchanged)",(unsigned long long)native);
    VkResult control=r80_storage_test(dev,family,mp,native);
    if(control==VK_TIMEOUT||control==VK_ERROR_DEVICE_LOST)return control;
    if(control!=VK_SUCCESS){LOGE("R80 storage4 skipped: control failed=%d",control);return VK_SUCCESS;}
    if(native==4){LOGI("R80 native alignment already 4; control passed");return VK_SUCCESS;}
    LOGI("R80 storage4 EXPERIMENT: offset 4 outside native limit; undefined behavior");
    VkResult test=r80_storage_test(dev,family,mp,4);
    LOGI("R80 storage4 control=PASS experiment=%s (native limit remains %llu)",
         test==VK_SUCCESS?"PASS":"FAIL",(unsigned long long)native);
    return test==VK_TIMEOUT||test==VK_ERROR_DEVICE_LOST?test:VK_SUCCESS;
}
