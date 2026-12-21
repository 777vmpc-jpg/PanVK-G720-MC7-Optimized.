/* SPDX-License-Identifier: GPL-3.0-or-later
 * Software Vulkan integration test. Uses the production metadata, alias
 * pipeline, descriptor and dispatch code with a minimal host command record.
 * Physical GPU identification is only simulated for the selection gate.
 */
#include <assert.h>
#include <stdio.h>
#include <stdatomic.h>
#include <pthread.h>
#include <vulkan/vulkan.h>
#define LOGI(...) do{printf(__VA_ARGS__);puts("");}while(0)
#define r56_cached_proc vkGetDeviceProcAddr
#include "mc7_grid.h"
#include "mc7_rvt.h"
static _Atomic(PFN_vkCmdBindDescriptorSets) bc_native_sets;
static _Atomic(PFN_vkCmdBindPipeline) bc_native_bind;
struct bc_set_bind {VkPipelineLayout layout;uint32_t first,count;VkDescriptorSet sets[1];};
static struct bc_cmd {
    VkDevice dev;VkPipeline compute;VkDescriptorPool grid_pool;
    bool p13_compute_known,overflow,error,r58_push_tracking,simultaneous;
    uint32_t ns,grid_used;struct bc_set_bind sets[1];
} command;
static struct bc_cmd *bc_find_cmd(VkCommandBuffer cb){(void)cb;return &command;}
#include "mc7_grid_dispatch.h"
static const char *output;
/* Validation is done by spirv-val on the exact bytes written by grid_variant. */
int mc7_spv_validate(const uint32_t *w,size_t n,char *msg,size_t len){
    (void)msg;(void)len;
    FILE *f=fopen(output,"wb");assert(f&&fwrite(w,4,n,f)==n);assert(!fclose(f));return 1;
}
static void tiles(void){
    VkImageCopy r[8]={0};VkBufferImageCopy in[8],out[8];
    const VkExtent3D size={2048,2048,1};
    for(unsigned i=0;i<8;i++){
        r[i].srcSubresource.layerCount=r[i].dstSubresource.layerCount=1;
        r[i].extent=(VkExtent3D){33,35,1};r[i].dstOffset.x=(int)i*132;
    }
    assert(mc7_rvt_tiles(r,8,size,8388608,in,out));
    for(unsigned i=0;i<8;i++){
        assert(in[i].imageExtent.width==33&&out[i].imageExtent.width==132&&out[i].imageExtent.height==140);
        assert(!(out[i].bufferOffset%256)&&out[i].imageOffset.x==(int)i*132);
    }
    assert(!mc7_rvt_tiles(r,8,size,147840,in,out));
    r[1].dstOffset.x=128;assert(!mc7_rvt_tiles(r,8,size,8388608,in,out));
    r[1].dstOffset.x=2032;assert(!mc7_rvt_tiles(r,8,size,8388608,in,out));
    r[1].dstOffset.x=132;r[0].extent.depth=2;
    assert(!mc7_rvt_tiles(r,8,size,8388608,in,out));
    assert(grid_range(983104,64,983040,64)&&!grid_range(983103,64,983040,64));
    assert(!grid_range(983104,32,983040,64)&&!grid_range(983104,64,30720,64));
    assert(!grid_range(983104,UINT64_MAX,983040,1));
    puts("RVT boundaries, 8 disjoint pages, overlap and grid range PASS");
}
#define OK(x) assert((x)==VK_SUCCESS)
int main(int argc,char **argv){
    tiles();
    if(argc==1)return 0;
    assert(argc==3||argc==4);output=argv[2];
    FILE *f=fopen(argv[1],"rb");assert(f);
    uint32_t words[8192];size_t n=fread(words,4,8192,f);assert(n>5&&feof(f));fclose(f);
    struct grid_code test={0};
    if(argc==4&&!strcmp(argv[3],"mixed")){
        assert(!grid_lower(words,n,&test));
        puts("MaliPeanutGPT mixed image read + atomic rejected PASS");
        return 0;
    }
    unsigned slot=argc==4?(unsigned)atoi(argv[3]):5;
    assert(grid_binding(slot));
    assert(grid_lower(words,n,&test)&&test.binding==5);free(test.w);
    for(size_t i=5;i<n;i+=words[i]>>16){
        if(words[i]==0x40047&&words[i+2]==33&&words[i+3]==5){
            words[i+3]=6;assert(!grid_lower(words,n,&test));
            for(unsigned k=7;k<=8;k++){words[i+3]=k;assert(grid_lower(words,n,&test)&&test.binding==k);free(test.w);}
            words[i+3]=slot;
        }
        if(words[i]==0x700f1){words[i]--;assert(!grid_lower(words,n,&test));words[i]++;}
    }
    for(size_t i=5;i<n;i++)if(grid_lower(words,i,&test))free(test.w);
    VkApplicationInfo app={.sType=VK_STRUCTURE_TYPE_APPLICATION_INFO,.apiVersion=VK_API_VERSION_1_2};
    VkInstanceCreateInfo ic={.sType=VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,.pApplicationInfo=&app};
    VkInstance instance;OK(vkCreateInstance(&ic,NULL,&instance));
    uint32_t count=1;VkPhysicalDevice pd;OK(vkEnumeratePhysicalDevices(instance,&count,&pd));assert(count);
    VkPhysicalDeviceProperties props;vkGetPhysicalDeviceProperties(pd,&props);
    printf("Software Vulkan: %s\n",props.deviceName);
    float priority=1;VkDeviceQueueCreateInfo qc={.sType=VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,.queueCount=1,.pQueuePriorities=&priority};
    VkDeviceCreateInfo dc={.sType=VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,.queueCreateInfoCount=1,.pQueueCreateInfos=&qc};
    VkDevice dev;OK(vkCreateDevice(pd,&dc,NULL,&dev));
    VkQueue q;vkGetDeviceQueue(dev,0,0,&q);
    atomic_store(&bc_native_bind,vkCmdBindPipeline);atomic_store(&bc_native_sets,vkCmdBindDescriptorSets);
    setenv("DM_VK_PUSH_DESC","0",1);
    grid_start(dev,&props);assert(!grid_enabled(dev));
    props.vendorID=0x13b5;strcpy(props.deviceName,"Mali-G720 MC7 test");
    setenv("DM_VK_MALI_TBUF_ATOMIC_SSBO","0",1);
    grid_start(dev,&props);assert(!grid_enabled(dev));
    unsetenv("DM_VK_MALI_TBUF_ATOMIC_SSBO");
    grid_start(dev,&props);assert(grid_enabled(dev));
    VkBufferCreateInfo bi={.sType=VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,.size=MC7_GRID_BYTES,
        .usage=VK_BUFFER_USAGE_STORAGE_BUFFER_BIT|VK_BUFFER_USAGE_STORAGE_TEXEL_BUFFER_BIT};
    VkBuffer buf;OK(vkCreateBuffer(dev,&bi,NULL,&buf));
    VkMemoryRequirements req;vkGetBufferMemoryRequirements(dev,buf,&req);
    VkPhysicalDeviceMemoryProperties mem;vkGetPhysicalDeviceMemoryProperties(pd,&mem);
    uint32_t type=0,flags=VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    while(type<mem.memoryTypeCount&&(!(req.memoryTypeBits&(1u<<type))||(mem.memoryTypes[type].propertyFlags&flags)!=flags))type++;
    assert(type<mem.memoryTypeCount);
    VkMemoryAllocateInfo ai={.sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,.allocationSize=req.size,.memoryTypeIndex=type};
    VkDeviceMemory memory;OK(vkAllocateMemory(dev,&ai,NULL,&memory));
    OK(vkBindBufferMemory(dev,buf,memory,0));
    void *data=NULL;OK(vkMapMemory(dev,memory,0,bi.size,0,&data));memset(data,0,bi.size);
    grid_buffer_note(dev,buf,&bi);
    VkBufferViewCreateInfo vi={.sType=VK_STRUCTURE_TYPE_BUFFER_VIEW_CREATE_INFO,.buffer=buf,.range=bi.size,.format=VK_FORMAT_R32_UINT};
    VkBufferView v;OK(vkCreateBufferView(dev,&vi,NULL,&v));grid_view_note(dev,v,&vi);
    VkDescriptorSetLayoutBinding b={.binding=slot,.descriptorCount=1,.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER,.stageFlags=VK_SHADER_STAGE_COMPUTE_BIT};
    VkDescriptorSetLayoutCreateInfo li={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,.bindingCount=1,.pBindings=&b};
    VkDescriptorSetLayout l;OK(vkCreateDescriptorSetLayout(dev,&li,NULL,&l));grid_layout(dev,l,&li);
    VkPipelineLayoutCreateInfo pi={.sType=VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,.setLayoutCount=1,.pSetLayouts=&l};
    VkPipelineLayout pl;OK(vkCreatePipelineLayout(dev,&pi,NULL,&pl));grid_layout_pair(dev,pl,&pi);
    VkShaderModuleCreateInfo sm={.sType=VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,.pCode=words,.codeSize=n*4};
    VkShaderModule m;OK(vkCreateShaderModule(dev,&sm,NULL,&m));grid_module(dev,m,&sm);
    VkComputePipelineCreateInfo cp={.sType=VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO,
        .stage={.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,.stage=VK_SHADER_STAGE_COMPUTE_BIT,.module=m,.pName="main"},.layout=pl};
    VkPipeline pipe;OK(vkCreateComputePipelines(dev,VK_NULL_HANDLE,1,&cp,NULL,&pipe));grid_variant(dev,VK_NULL_HANDLE,&cp,pipe);
    assert(atomic_load(&grid_live)==1);
    grid_module(dev,m,NULL);vkDestroyShaderModule(dev,m,NULL);
    VkDescriptorPoolSize size={VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER,1};
    VkDescriptorPoolCreateInfo dp={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,.maxSets=1,.poolSizeCount=1,.pPoolSizes=&size};
    VkDescriptorPool pool;OK(vkCreateDescriptorPool(dev,&dp,NULL,&pool));
    VkDescriptorSetAllocateInfo da={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,.descriptorPool=pool,.descriptorSetCount=1,.pSetLayouts=&l};
    VkDescriptorSet set;OK(vkAllocateDescriptorSets(dev,&da,&set));
    VkWriteDescriptorSet wr={.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,.dstSet=set,.dstBinding=slot,.descriptorCount=1,.descriptorType=b.descriptorType,.pTexelBufferView=&v};
    vkUpdateDescriptorSets(dev,1,&wr,0,NULL);grid_writes(dev,1,&wr,0,NULL);
    struct grid_pipe gp;VkDescriptorBufferInfo gi;
    assert(grid_match(pipe,pl,set,&gp,&gi));
    grid_view_note(dev,v,NULL);grid_view_note(dev,v,&vi);assert(!grid_match(pipe,pl,set,&gp,&gi));
    grid_writes(dev,1,&wr,0,NULL);
    VkCopyDescriptorSet copy={.sType=VK_STRUCTURE_TYPE_COPY_DESCRIPTOR_SET,.dstSet=set};
    grid_writes(dev,0,NULL,1,&copy);assert(!grid_match(pipe,pl,set,&gp,&gi));
    grid_writes(dev,1,&wr,0,NULL);
    VkCommandPoolCreateInfo pci={.sType=VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};VkCommandPool poolcmd;
    OK(vkCreateCommandPool(dev,&pci,NULL,&poolcmd));
    VkCommandBufferAllocateInfo ca={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,.commandPool=poolcmd,.commandBufferCount=1};
    VkCommandBuffer cb;OK(vkAllocateCommandBuffers(dev,&ca,&cb));
    VkCommandBufferBeginInfo begin={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};OK(vkBeginCommandBuffer(cb,&begin));
    vkCmdBindPipeline(cb,VK_PIPELINE_BIND_POINT_COMPUTE,pipe);
    vkCmdBindDescriptorSets(cb,VK_PIPELINE_BIND_POINT_COMPUTE,pl,0,1,&set,0,NULL);
    command.dev=dev;command.compute=pipe;command.p13_compute_known=true;command.ns=1;
    command.sets[0]=(struct bc_set_bind){.layout=pl,.count=1,.sets={set}};
    command.overflow=true;assert(!grid_dispatch(vkCmdDispatch,cb,1,1,1));command.overflow=false;
    assert(grid_dispatch(vkCmdDispatch,cb,1,1,1));
    VkMemoryBarrier mb={.sType=VK_STRUCTURE_TYPE_MEMORY_BARRIER,.srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT,.dstAccessMask=VK_ACCESS_HOST_READ_BIT};
    vkCmdPipelineBarrier(cb,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,1,&mb,0,NULL,0,NULL);
    OK(vkEndCommandBuffer(cb));
    VkSubmitInfo sub={.sType=VK_STRUCTURE_TYPE_SUBMIT_INFO,.commandBufferCount=1,.pCommandBuffers=&cb};
    OK(vkQueueSubmit(q,1,&sub,VK_NULL_HANDLE));OK(vkQueueWaitIdle(q));
    for(uint32_t i=0;i<MC7_GRID_BYTES/4;i++)assert(((uint32_t*)data)[i]==((i==0||i==65535||i==65536||i==245759)?UINT32_MAX:0u));
    vkDestroyCommandPool(dev,poolcmd,NULL);vkDestroyDescriptorPool(dev,command.grid_pool,NULL);
    vkDestroyDescriptorPool(dev,pool,NULL);grid_forget_pipe(dev,pipe);vkDestroyPipeline(dev,pipe,NULL);
    grid_layout_pair(dev,pl,NULL);vkDestroyPipelineLayout(dev,pl,NULL);
    grid_layout(dev,l,NULL);vkDestroyDescriptorSetLayout(dev,l,NULL);
    grid_view_note(dev,v,NULL);vkDestroyBufferView(dev,v,NULL);grid_buffer_note(dev,buf,NULL);
    vkUnmapMemory(dev,memory);vkDestroyBuffer(dev,buf,NULL);vkFreeMemory(dev,memory,NULL);
    grid_stop(dev);vkDestroyDevice(dev,NULL);vkDestroyInstance(instance,NULL);
    puts("Grid SSBO: 32 contending lanes, 4 target words, 245756 untouched words PASS");
    return 0;
}
