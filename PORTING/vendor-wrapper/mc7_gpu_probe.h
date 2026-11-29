/* SPDX-License-Identifier: MIT
 * Test actual GPU visibility of native AHB-backed memory before the host
 * starts using the queue. No synthetic successful result.
 */
static atomic_int gpu_probe_stage,gpu_probe_result;
static atomic_uint bda_queries;
static bool nx_compat_mode(void);
static void probe_ahb(VkDevice dev);
static bool gpu_alias_test(VkDevice dev,uint32_t family,VkBuffer src,volatile uint32_t *alias,
                           volatile uint32_t *original,const VkPhysicalDeviceMemoryProperties *mp)
{
#define GET(type,var,name) type var=(type)vendor_device_proc(dev,name)
    GET(PFN_vkGetDeviceQueue,gq,"vkGetDeviceQueue");
    GET(PFN_vkCreateCommandPool,cp,"vkCreateCommandPool");
    GET(PFN_vkDestroyCommandPool,dp,"vkDestroyCommandPool");
    GET(PFN_vkAllocateCommandBuffers,ac,"vkAllocateCommandBuffers");
    GET(PFN_vkBeginCommandBuffer,bc,"vkBeginCommandBuffer");
    GET(PFN_vkEndCommandBuffer,ec,"vkEndCommandBuffer");
    GET(PFN_vkCmdPipelineBarrier,bar,"vkCmdPipelineBarrier");
    GET(PFN_vkCmdCopyBuffer,copy,"vkCmdCopyBuffer");
    GET(PFN_vkCmdFillBuffer,fill,"vkCmdFillBuffer");
    GET(PFN_vkQueueSubmit,submit,"vkQueueSubmit");
    GET(PFN_vkQueueWaitIdle,idle,"vkQueueWaitIdle");
    GET(PFN_vkCreateBuffer,cb,"vkCreateBuffer");
    GET(PFN_vkDestroyBuffer,db,"vkDestroyBuffer");
    GET(PFN_vkGetBufferMemoryRequirements,req,"vkGetBufferMemoryRequirements");
    GET(PFN_vkAllocateMemory,al,"vkAllocateMemory");
    GET(PFN_vkFreeMemory,fr,"vkFreeMemory");
    GET(PFN_vkBindBufferMemory,bind,"vkBindBufferMemory");
    GET(PFN_vkMapMemory,map,"vkMapMemory");
    GET(PFN_vkUnmapMemory,unmap,"vkUnmapMemory");
#undef GET
    atomic_store(&gpu_probe_stage,1);
    if(!gq||!cp||!dp||!ac||!bc||!ec||!bar||!copy||!fill||!submit||!idle||
       !cb||!db||!req||!al||!fr||!bind||!map||!unmap){atomic_store(&gpu_probe_result,VK_ERROR_FEATURE_NOT_PRESENT);return false;}
    VkQueue q=VK_NULL_HANDLE;gq(dev,family,0,&q);
    if(!q){atomic_store(&gpu_probe_result,VK_ERROR_INITIALIZATION_FAILED);return false;}
    VkBuffer dst=VK_NULL_HANDLE;VkDeviceMemory mem=VK_NULL_HANDLE;VkCommandPool pool=VK_NULL_HANDLE;
    VkCommandBuffer cmd=VK_NULL_HANDLE;void *ptr=NULL;VkResult r=VK_SUCCESS;
    VkBufferCreateInfo bi={.sType=VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,.size=4096,
        .usage=VK_BUFFER_USAGE_TRANSFER_DST_BIT,.sharingMode=VK_SHARING_MODE_EXCLUSIVE};
    atomic_store(&gpu_probe_stage,2);
    if((r=cb(dev,&bi,NULL,&dst)))goto done;
    VkMemoryRequirements mr;req(dev,dst,&mr);
    uint32_t type=UINT32_MAX;
    VkMemoryPropertyFlags need=VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    for(uint32_t i=0;i<mp->memoryTypeCount;i++)if((mr.memoryTypeBits&(1u<<i))&&(mp->memoryTypes[i].propertyFlags&need)==need){type=i;break;}
    if(type==UINT32_MAX){r=VK_ERROR_FEATURE_NOT_PRESENT;goto done;}
    VkMemoryAllocateInfo ai={.sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,.allocationSize=mr.size,.memoryTypeIndex=type};
    if((r=al(dev,&ai,NULL,&mem))||(r=bind(dev,dst,mem,0))||(r=map(dev,mem,0,VK_WHOLE_SIZE,0,&ptr)))goto done;
    if(!ptr){r=VK_ERROR_MEMORY_MAP_FAILED;goto done;}
    VkCommandPoolCreateInfo pi={.sType=VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,.queueFamilyIndex=family};
    VkCommandBufferAllocateInfo ca={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY,.commandBufferCount=1};
    VkCommandBufferBeginInfo begin={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
    atomic_store(&gpu_probe_stage,3);
    if((r=cp(dev,&pi,NULL,&pool)))goto done;
    ca.commandPool=pool;if((r=ac(dev,&ca,&cmd))||(r=bc(cmd,&begin)))goto done;
    alias[0]=0xa7c51e92u;original[1]=0x17b8c0deu;alias[2]=0;
    ((volatile uint32_t *)ptr)[0]=0;((volatile uint32_t *)ptr)[1]=0;
    atomic_thread_fence(memory_order_seq_cst);
    VkMemoryBarrier before={.sType=VK_STRUCTURE_TYPE_MEMORY_BARRIER,.srcAccessMask=VK_ACCESS_HOST_WRITE_BIT,
        .dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT|VK_ACCESS_TRANSFER_WRITE_BIT};
    bar(cmd,VK_PIPELINE_STAGE_HOST_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,1,&before,0,NULL,0,NULL);
    VkBufferCopy region={.size=8};copy(cmd,src,dst,1,&region);
    fill(cmd,src,8,4,0x4d433752u);
    VkMemoryBarrier after={.sType=VK_STRUCTURE_TYPE_MEMORY_BARRIER,.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT,.dstAccessMask=VK_ACCESS_HOST_READ_BIT};
    bar(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,1,&after,0,NULL,0,NULL);
    if((r=ec(cmd)))goto done;
    VkSubmitInfo si={.sType=VK_STRUCTURE_TYPE_SUBMIT_INFO,.commandBufferCount=1,.pCommandBuffers=&cmd};
    atomic_store(&gpu_probe_stage,4);
    if((r=submit(q,1,&si,VK_NULL_HANDLE))||(r=idle(q)))goto done;
    atomic_thread_fence(memory_order_seq_cst);
    atomic_store(&gpu_probe_stage,5);
    if(((volatile uint32_t *)ptr)[0]!=0xa7c51e92u){r=VK_ERROR_MEMORY_MAP_FAILED;goto done;}
    atomic_store(&gpu_probe_stage,6);
    if(((volatile uint32_t *)ptr)[1]!=0x17b8c0deu){r=VK_ERROR_MEMORY_MAP_FAILED;goto done;}
    atomic_store(&gpu_probe_stage,7);
    if(original[2]!=0x4d433752u){r=VK_ERROR_MEMORY_MAP_FAILED;goto done;}
    atomic_store(&gpu_probe_stage,8);
    if(alias[2]!=0x4d433752u){r=VK_ERROR_MEMORY_MAP_FAILED;goto done;}
    atomic_store(&gpu_probe_stage,9);
done:
    atomic_store(&gpu_probe_result,r);
    if(pool)dp(dev,pool,NULL);
    if(ptr)unmap(dev,mem);
    if(dst)db(dev,dst,NULL);
    if(mem)fr(dev,mem,NULL);
    LOGI("R18 GPU AHB probe G%d/R%d",atomic_load(&gpu_probe_stage),r);
    return r==VK_SUCCESS&&atomic_load(&gpu_probe_stage)==9;
}
static VKAPI_ATTR VkDeviceAddress VKAPI_CALL bridge_bda(VkDevice dev,const VkBufferDeviceAddressInfo *info)
{
    PFN_vkGetBufferDeviceAddress fn=(PFN_vkGetBufferDeviceAddress)vendor_device_proc(dev,"vkGetBufferDeviceAddress");
    if(!fn)fn=(PFN_vkGetBufferDeviceAddress)vendor_device_proc(dev,"vkGetBufferDeviceAddressKHR");
    if(!fn)return 0;
    VkDeviceAddress addr=fn(dev,info);
    unsigned n=atomic_fetch_add(&bda_queries,1)+1;
    if(nx_compat_mode()&&info&&info->buffer){
        PFN_vkGetBufferMemoryRequirements req=(PFN_vkGetBufferMemoryRequirements)vendor_device_proc(dev,"vkGetBufferMemoryRequirements");
        VkMemoryRequirements mr={0};if(req)req(dev,info->buffer,&mr);
        const uint64_t fault=0x60cdb8d000ull;
        bool near=addr&&addr<=fault&&fault-addr<mr.size;
        if(n<=24||near||!addr)LOGI("R18 BDA query=%u buffer=%p address=0x%llx requirement=%llu historical_fault_inside=%d",n,(void *)(uintptr_t)info->buffer,(unsigned long long)addr,(unsigned long long)mr.size,near);
    }
    return addr;
}
