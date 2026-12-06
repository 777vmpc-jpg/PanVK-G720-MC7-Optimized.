/* SPDX-License-Identifier: MIT
 * B22: isolate Arm erratum 3843108, using only private resources.
 * No game shader, memory or descriptor is changed by this probe. */
#include "bc/mc7_atomic_probe_spv.h"
#include "bc/mc7_atomic_lowered_spv.h"
#include "bc/mc7_atomic_global_spv.h"
static atomic_bool b22_atomic_tested;
static void b22_atomic_probe(VkDevice dev,VkPhysicalDevice pd,VkQueue q,uint32_t family,
                            const VkPhysicalDeviceMemoryProperties *mp,bool bda_enabled){
    PFN_vkGetPhysicalDeviceQueueFamilyProperties qp=atomic_load(&r31_queue_props);
    PFN_vkGetPhysicalDeviceFormatProperties fp=atomic_load(&bc_native_format);
    PFN_vkGetPhysicalDeviceProperties2 pp=atomic_load(&native_props2);
    enum { N=245760, STRIDE=1048576, TOTAL=2*STRIDE };
    if(!qp||!fp||!pp||!q)return;
    uint32_t nq=0;qp(pd,&nq,NULL);if(!nq||nq>256||family>=nq)return;
    VkQueueFamilyProperties queues[256];qp(pd,&nq,queues);
    if(family>=nq||!(queues[family].queueFlags&VK_QUEUE_COMPUTE_BIT))return;
    VkPhysicalDeviceProperties2 props={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
    pp(pd,&props);VkFormatProperties format={0};fp(pd,VK_FORMAT_R32_UINT,&format);
    VkDeviceSize align=props.properties.limits.minStorageBufferOffsetAlignment;
    if(!(format.bufferFeatures&VK_FORMAT_FEATURE_STORAGE_TEXEL_BUFFER_ATOMIC_BIT)||
       props.properties.limits.maxTexelBufferElements<N||
       props.properties.limits.maxStorageBufferRange<N*4u||(align&&STRIDE%align)){
        LOGI("B22 atomic probe unsupported: R32UI atomics or buffer limits");return;
    }
    if(atomic_exchange(&b22_atomic_tested,true))return;
#define B22_GET(n,v) PFN_##n v=(PFN_##n)vendor_device_proc(dev,#n)
    B22_GET(vkCreateBuffer,cb); B22_GET(vkDestroyBuffer,db);
    B22_GET(vkGetBufferMemoryRequirements,req); B22_GET(vkAllocateMemory,al);
    B22_GET(vkFreeMemory,fr); B22_GET(vkBindBufferMemory,bm);
    B22_GET(vkMapMemory,map); B22_GET(vkUnmapMemory,unmap);
    B22_GET(vkCreateBufferView,bv); B22_GET(vkDestroyBufferView,dbv);
    B22_GET(vkCreateDescriptorSetLayout,sl); B22_GET(vkDestroyDescriptorSetLayout,dsl);
    B22_GET(vkCreateDescriptorPool,dp); B22_GET(vkDestroyDescriptorPool,ddp);
    B22_GET(vkAllocateDescriptorSets,ads); B22_GET(vkUpdateDescriptorSets,uds);
    B22_GET(vkCreatePipelineLayout,pl); B22_GET(vkDestroyPipelineLayout,dpl);
    B22_GET(vkCreateShaderModule,sm); B22_GET(vkDestroyShaderModule,dsm);
    B22_GET(vkCreateComputePipelines,cp); B22_GET(vkDestroyPipeline,dcp);
    B22_GET(vkCreateCommandPool,pc); B22_GET(vkDestroyCommandPool,dpc);
    B22_GET(vkAllocateCommandBuffers,ac); B22_GET(vkBeginCommandBuffer,begin);
    B22_GET(vkEndCommandBuffer,end); B22_GET(vkCmdPipelineBarrier,bar);
    B22_GET(vkCmdBindPipeline,bind); B22_GET(vkCmdBindDescriptorSets,sets);
    B22_GET(vkCmdDispatch,dispatch); B22_GET(vkQueueSubmit,submit);
    B22_GET(vkQueueWaitIdle,idle);
    B22_GET(vkGetBufferDeviceAddress,addr); B22_GET(vkCmdPushConstants,push);
#undef B22_GET
    if(!cb||!db||!req||!al||!fr||!bm||!map||!unmap||!bv||!dbv||!sl||!dsl||
       !dp||!ddp||!ads||!uds||!pl||!dpl||!sm||!dsm||!cp||!dcp||!pc||!dpc||
       !ac||!begin||!end||!bar||!bind||!sets||!dispatch||!submit||!idle){
        LOGI("B22 atomic probe unavailable: missing native functions");return;
    }
    bda_enabled=bda_enabled&&addr&&push;
    VkDeviceAddress gpu_address=0;
    VkBuffer buffer=VK_NULL_HANDLE; VkDeviceMemory mem=VK_NULL_HANDLE;
    VkBufferView view=VK_NULL_HANDLE; VkDescriptorSetLayout layout=VK_NULL_HANDLE;
    VkDescriptorPool pool=VK_NULL_HANDLE; VkDescriptorSet ds=VK_NULL_HANDLE;
    VkPipelineLayout pipe_layout=VK_NULL_HANDLE; VkShaderModule shader=VK_NULL_HANDLE;
    VkPipeline pipeline=VK_NULL_HANDLE,lowered=VK_NULL_HANDLE,global=VK_NULL_HANDLE; VkShaderModule lowered_shader=VK_NULL_HANDLE,global_shader=VK_NULL_HANDLE; VkCommandPool commands=VK_NULL_HANDLE;
    VkCommandBuffer cmd=VK_NULL_HANDLE; void *ptr=NULL;
    VkResult r=VK_SUCCESS;unsigned stage=1;
    VkBufferCreateInfo bi={.sType=VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,.size=TOTAL,
        .usage=VK_BUFFER_USAGE_STORAGE_TEXEL_BUFFER_BIT|VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
        .sharingMode=VK_SHARING_MODE_EXCLUSIVE};
    if(bda_enabled)bi.usage|=VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
    if((r=cb(dev,&bi,NULL,&buffer)))goto done;
    VkMemoryRequirements mr;req(dev,buffer,&mr);uint32_t type=UINT32_MAX;
    const VkMemoryPropertyFlags need=VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    for(uint32_t i=0;i<mp->memoryTypeCount;i++)if((mr.memoryTypeBits&(1u<<i))&&
        (mp->memoryTypes[i].propertyFlags&need)==need){type=i;break;}
    if(type==UINT32_MAX){r=VK_ERROR_FEATURE_NOT_PRESENT;goto done;}
    VkMemoryAllocateInfo ai={.sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,.allocationSize=mr.size,.memoryTypeIndex=type};
    VkMemoryAllocateFlagsInfo af={.sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO,.flags=VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT};
    if(bda_enabled)ai.pNext=&af;
    if((r=al(dev,&ai,NULL,&mem))||(r=bm(dev,buffer,mem,0))||
       (r=map(dev,mem,0,VK_WHOLE_SIZE,0,&ptr)))goto done;
    if(!ptr){r=VK_ERROR_MEMORY_MAP_FAILED;goto done;}memset(ptr,0,TOTAL);
    if(bda_enabled){VkBufferDeviceAddressInfo ad={.sType=VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO,.buffer=buffer};gpu_address=addr(dev,&ad);}
    LOGI("B24 global address available=%u",(unsigned)(gpu_address!=0&&gpu_address%4u==0));
    VkBufferViewCreateInfo vi={.sType=VK_STRUCTURE_TYPE_BUFFER_VIEW_CREATE_INFO,.buffer=buffer,.format=VK_FORMAT_R32_UINT,.range=N*4u};
    if((r=bv(dev,&vi,NULL,&view)))goto done;
    stage=2;
    VkDescriptorSetLayoutBinding bs[3]={
        {.binding=0,.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER,.descriptorCount=1,.stageFlags=VK_SHADER_STAGE_COMPUTE_BIT},
        {.binding=1,.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,.descriptorCount=1,.stageFlags=VK_SHADER_STAGE_COMPUTE_BIT},
        {.binding=2,.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,.descriptorCount=1,.stageFlags=VK_SHADER_STAGE_COMPUTE_BIT}};
    VkDescriptorSetLayoutCreateInfo si={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,.bindingCount=3,.pBindings=bs};
    if((r=sl(dev,&si,NULL,&layout)))goto done;
    VkDescriptorPoolSize sizes[2]={{VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER,1},{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,2}};
    VkDescriptorPoolCreateInfo dpi={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,.maxSets=1,.poolSizeCount=2,.pPoolSizes=sizes};
    if((r=dp(dev,&dpi,NULL,&pool)))goto done;
    VkDescriptorSetAllocateInfo di={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,.descriptorPool=pool,.descriptorSetCount=1,.pSetLayouts=&layout};
    if((r=ads(dev,&di,&ds)))goto done;
    VkDescriptorBufferInfo info={.buffer=buffer,.offset=STRIDE,.range=N*4u};
    VkDescriptorBufferInfo alias={.buffer=buffer,.offset=vi.offset,.range=vi.range};
    VkWriteDescriptorSet writes[3]={
      {.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,.dstSet=ds,.dstBinding=0,.descriptorCount=1,.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER,.pTexelBufferView=&view},
      {.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,.dstSet=ds,.dstBinding=1,.descriptorCount=1,.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,.pBufferInfo=&info},
      {.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,.dstSet=ds,.dstBinding=2,.descriptorCount=1,.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,.pBufferInfo=&alias}};
    uds(dev,3,writes,0,NULL);
    VkPipelineLayoutCreateInfo pli={.sType=VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,.setLayoutCount=1,.pSetLayouts=&layout};
    VkPushConstantRange pr={.stageFlags=VK_SHADER_STAGE_COMPUTE_BIT,.offset=0,.size=8};
    if(gpu_address){pli.pushConstantRangeCount=1;pli.pPushConstantRanges=&pr;}
    if((r=pl(dev,&pli,NULL,&pipe_layout)))goto done;
    VkShaderModuleCreateInfo mi={.sType=VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,.codeSize=sizeof(mc7_atomic_probe_spv),.pCode=mc7_atomic_probe_spv};
    if((r=sm(dev,&mi,NULL,&shader)))goto done;
    VkComputePipelineCreateInfo ci={.sType=VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO,.stage={
        .sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,.stage=VK_SHADER_STAGE_COMPUTE_BIT,.module=shader,.pName="main"},.layout=pipe_layout};
    if((r=cp(dev,VK_NULL_HANDLE,1,&ci,NULL,&pipeline)))goto done;
    mi.pCode=mc7_atomic_lowered_spv;mi.codeSize=sizeof(mc7_atomic_lowered_spv);
    if((r=sm(dev,&mi,NULL,&lowered_shader)))goto done;
    ci.stage.module=lowered_shader;
    if((r=cp(dev,VK_NULL_HANDLE,1,&ci,NULL,&lowered)))goto done;
    stage=3;
    VkCommandPoolCreateInfo cpi={.sType=VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,.queueFamilyIndex=family};
    if((r=pc(dev,&cpi,NULL,&commands)))goto done;
    VkCommandBuffer second=VK_NULL_HANDLE;
    VkCommandBufferAllocateInfo cai={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,.commandPool=commands,.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY,.commandBufferCount=1};
    VkCommandBufferBeginInfo beg={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
    if((r=ac(dev,&cai,&cmd))||(r=begin(cmd,&beg)))goto done;
    VkMemoryBarrier before={.sType=VK_STRUCTURE_TYPE_MEMORY_BARRIER,.srcAccessMask=VK_ACCESS_HOST_WRITE_BIT,.dstAccessMask=VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT};
    bar(cmd,VK_PIPELINE_STAGE_HOST_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,0,1,&before,0,NULL,0,NULL);
    bind(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,pipeline);sets(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,pipe_layout,0,1,&ds,0,NULL);dispatch(cmd,1,1,1);
    VkMemoryBarrier after={.sType=VK_STRUCTURE_TYPE_MEMORY_BARRIER,.srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT,.dstAccessMask=VK_ACCESS_HOST_READ_BIT};
    bar(cmd,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,1,&after,0,NULL,0,NULL);
    if((r=end(cmd)))goto done;
    stage=4;VkSubmitInfo sub={.sType=VK_STRUCTURE_TYPE_SUBMIT_INFO,.commandBufferCount=1,.pCommandBuffers=&cmd};
    if((r=submit(q,1,&sub,VK_NULL_HANDLE))||(r=idle(q)))goto done;
    atomic_thread_fence(memory_order_seq_cst);
    stage=5;
    const unsigned indices[]={0,1,65535,65536,65537,245759};
    const uint32_t *tex=ptr,*ss=(const uint32_t *)((const char*)ptr+STRIDE);
    unsigned bt=0,bsb=0,wrap=0;
    for(unsigned i=0;i<N;i++){
        uint32_t expect=0,truncated=0;
        for(unsigned j=0;j<6;j++){if(indices[j]==i)expect|=1u<<j;if((indices[j]&65535u)==i)truncated|=1u<<j;}
        bt+=tex[i]!=expect;bsb+=ss[i]!=expect;wrap+=tex[i]!=truncated;
    }
    for(unsigned j=0;j<6;j++)LOGI("B22 atomic probe index=%u expected=0x%x texel=0x%x ssbo=0x%x",indices[j],1u<<j,tex[indices[j]],ss[indices[j]]);
    LOGI("B22 ARM 3843108 probe texel_mismatches=%u ssbo_mismatches=%u matches_16bit_wrap=%u",bt,bsb,(unsigned)(bt&&!bsb&&!wrap));
    /* The generated B24 module has the very same atomic instructions but
     * its image pointers now address the exact same underlying byte range
     * through binding 2. Run only after the baseline is complete. */
    stage=6;
    memset(ptr,0,TOTAL);
    if((r=ac(dev,&cai,&second))||(r=begin(second,&beg)))goto done;
    bar(second,VK_PIPELINE_STAGE_HOST_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,0,1,&before,0,NULL,0,NULL);
    bind(second,VK_PIPELINE_BIND_POINT_COMPUTE,lowered);
    sets(second,VK_PIPELINE_BIND_POINT_COMPUTE,pipe_layout,0,1,&ds,0,NULL);
    dispatch(second,1,1,1);
    bar(second,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,1,&after,0,NULL,0,NULL);
    if((r=end(second)))goto done;
    sub.pCommandBuffers=&second;
    if((r=submit(q,1,&sub,VK_NULL_HANDLE))||(r=idle(q)))goto done;
    atomic_thread_fence(memory_order_seq_cst);
    stage=7;
    unsigned lowered_bad=0,control_bad=0;
    for(unsigned i=0;i<N;i++){
        uint32_t expect=0;
        for(unsigned j=0;j<6;j++)if(indices[j]==i)expect|=1u<<j;
        lowered_bad+=tex[i]!=expect;control_bad+=ss[i]!=expect;
    }
    LOGI("B24 lowered alias GPU test mismatches=%u control=%u same_buffer_range=1 (private test, not game shader)",lowered_bad,control_bad);
    if(!gpu_address||gpu_address%4u)goto done;
    stage=8;
    mi.pCode=mc7_atomic_global_spv;mi.codeSize=sizeof(mc7_atomic_global_spv);
    if((r=sm(dev,&mi,NULL,&global_shader)))goto done;
    ci.stage.module=global_shader;
    if((r=cp(dev,VK_NULL_HANDLE,1,&ci,NULL,&global)))goto done;
    memset(ptr,0,TOTAL);
    VkCommandBuffer third=VK_NULL_HANDLE;
    if((r=ac(dev,&cai,&third))||(r=begin(third,&beg)))goto done;
    bar(third,VK_PIPELINE_STAGE_HOST_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,0,1,&before,0,NULL,0,NULL);
    bind(third,VK_PIPELINE_BIND_POINT_COMPUTE,global);
    sets(third,VK_PIPELINE_BIND_POINT_COMPUTE,pipe_layout,0,1,&ds,0,NULL);
    push(third,pipe_layout,VK_SHADER_STAGE_COMPUTE_BIT,0,8,&gpu_address);
    dispatch(third,1,1,1);
    bar(third,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,1,&after,0,NULL,0,NULL);
    if((r=end(third)))goto done;
    sub.pCommandBuffers=&third;
    if((r=submit(q,1,&sub,VK_NULL_HANDLE))||(r=idle(q)))goto done;
    atomic_thread_fence(memory_order_seq_cst);
    stage=9;
    unsigned global_bad=0;control_bad=0;
    for(unsigned i=0;i<N;i++){
        uint32_t expect=0;
        for(unsigned j=0;j<6;j++)if(indices[j]==i)expect|=1u<<j;
        global_bad+=tex[i]!=expect;control_bad+=ss[i]!=expect;
    }
    LOGI("B24 physical storage GPU test mismatches=%u control=%u address_bits=64 (private test)",global_bad,control_bad);
done:
    LOGI("B22 atomic probe finished stage=%u result=%d",stage,r);
    if(commands)dpc(dev,commands,NULL);if(pipeline)dcp(dev,pipeline,NULL);
    if(global)dcp(dev,global,NULL);if(global_shader)dsm(dev,global_shader,NULL);
    if(lowered)dcp(dev,lowered,NULL);if(lowered_shader)dsm(dev,lowered_shader,NULL);
    if(shader)dsm(dev,shader,NULL);if(pipe_layout)dpl(dev,pipe_layout,NULL);
    if(pool)ddp(dev,pool,NULL);if(layout)dsl(dev,layout,NULL);
    if(view)dbv(dev,view,NULL);if(ptr)unmap(dev,mem);
    if(buffer)db(dev,buffer,NULL);if(mem)fr(dev,mem,NULL);
}
