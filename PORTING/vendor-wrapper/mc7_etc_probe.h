/* SPDX-License-Identifier: MIT
 * R42 isolated real-device BC1-5 -> ETC2/EAC compute test.
 * No game image remapping, no Vulkan feature overrides.
 * Runs once before host use of a single compute-capable queue.
 */
#include "bc/mc7_etc_probe_spv.h"
#include "mc7_cv14_pipeline_cache.h"
#include <sys/stat.h>
#include <fcntl.h>
static int p63_app_cache_dir(void);
#include "mc7_cv14_cache_name.h"
static bool cv14_cache_io(int fd,void *data,size_t n,bool write_data){
    unsigned char *p=data;
    while(n){
        ssize_t k=write_data?write(fd,p,n):read(fd,p,n);
        if(k<0&&errno==EINTR)continue;
        if(k<=0)return false;
        p+=k;n-=(size_t)k;
    }
    return true;
}
static VkPipelineCache cv14_cache_open(VkDevice dev,VkPhysicalDevice pd,int *dir,
                                     VkPhysicalDeviceProperties *props,const char *cache_name){
    *dir=-1;
    PFN_vkGetPhysicalDeviceProperties query=atomic_load(&p35_native_props);
    PFN_vkCreatePipelineCache create=(PFN_vkCreatePipelineCache)vendor_device_proc(dev,"vkCreatePipelineCache");
    PFN_vkDestroyPipelineCache destroy=(PFN_vkDestroyPipelineCache)vendor_device_proc(dev,"vkDestroyPipelineCache");
    if(!query||!create||!destroy)return VK_NULL_HANDLE;
    query(pd,props);
    *dir=p63_app_cache_dir();
    void *data=NULL;size_t size=0;
    bool legacy_seed=false;
    if(*dir>=0){
        int fd=cv14_astc_cache_read(*dir,cache_name,&legacy_seed);
        if(fd>=0){
            struct stat st;
            if(!fstat(fd,&st)&&S_ISREG(st.st_mode)&&st.st_uid==getuid()&&
                st.st_size>=32&&st.st_size<=CV14_PCACHE_MAX){
                size=(size_t)st.st_size;data=malloc(size);
                if(!data||!cv14_cache_io(fd,data,size,false)||!cv14_cache_valid(data,size,props)){
                    free(data);data=NULL;size=0;
                }
            }
            close(fd);
        }
    }
    VkPipelineCacheCreateInfo ci={.sType=VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO,
        .initialDataSize=size,.pInitialData=data};
    VkPipelineCache out=VK_NULL_HANDLE;
    VkResult r=create(dev,&ci,NULL,&out);
    if(r!=VK_SUCCESS&&size){
        ci.initialDataSize=0;ci.pInitialData=NULL;out=VK_NULL_HANDLE;
        r=create(dev,&ci,NULL,&out);
    }
    LOGI("CV2P14 ASTC persistent pipeline cache input=%zu result=%d namespace=%s legacy_seed=%d",size,r,cache_name,legacy_seed);
    free(data);return r==VK_SUCCESS?out:VK_NULL_HANDLE;
}
static void cv14_cache_close(VkDevice dev,VkPipelineCache cache,int dir,
                            const VkPhysicalDeviceProperties *props,bool save,const char *cache_name){
    PFN_vkGetPipelineCacheData get=(PFN_vkGetPipelineCacheData)vendor_device_proc(dev,"vkGetPipelineCacheData");
    PFN_vkDestroyPipelineCache destroy=(PFN_vkDestroyPipelineCache)vendor_device_proc(dev,"vkDestroyPipelineCache");
    size_t n=0;
    if(cache&&save&&dir>=0&&get&&get(dev,cache,&n,NULL)==VK_SUCCESS&&n>=32&&n<=CV14_PCACHE_MAX){
        void *data=malloc(n);
        if(data&&get(dev,cache,&n,data)==VK_SUCCESS&&cv14_cache_valid(data,n,props)){
            char tmp[80];snprintf(tmp,sizeof tmp,".mc7-astc-cache-%ld.tmp",(long)getpid());
            int fd=openat(dir,tmp,O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC|O_NOFOLLOW,0600);
            if(fd>=0){
                bool ok=cv14_cache_io(fd,data,n,true);
                if(close(fd))ok=false;
                if(ok)ok=renameat(dir,tmp,dir,cache_name)==0;
                if(!ok)unlinkat(dir,tmp,0);
                LOGI("CV2P14 ASTC persistent pipeline cache output=%zu published=%d namespace=%s",n,ok,cache_name);
            }
        }
        free(data);
    }
    if(cache&&destroy)destroy(dev,cache,NULL);
    if(dir>=0)close(dir);
}
/* Run the new native compute corpus once per installed vendor driver.
 * A crash leaves an attempt marker, so subsequent launches do not
 * repeatedly enter a problematic diagnostic. Never use this file to
 * advertise or enable a texture format. A forced probe still retries. */
static int cv17_native_probe_begin(int dir,const VkPhysicalDeviceProperties *p){
    if(dir<0||!p->vendorID||!p->deviceID||MC7_CV12_NATIVE_PROBE_COUNT!=12)return -1;
    char uuid[33],name[112];
    for(unsigned i=0;i<VK_UUID_SIZE;i++)snprintf(uuid+2*i,3,"%02x",(unsigned)p->pipelineCacheUUID[i]);
    snprintf(name,sizeof name,"mc7-cv17-hdr-%08x-%08x-%08x-%s.test",
        p->vendorID,p->deviceID,p->driverVersion,uuid);
    int fd=openat(dir,name,O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC|O_NOFOLLOW,0600);
    if(fd>=0){
        const char attempt[]="attempted; runtime_ready=0\n";
        if(!cv14_cache_io(fd,(void *)attempt,sizeof attempt-1,true)){close(fd);return -1;}
        LOGI("CV2P17 automatic native signed/HDR compute test (once per vendor driver)");
        return fd;
    }
    if(errno==EEXIST){
        fd=openat(dir,name,O_RDONLY|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK);
        if(fd>=0){
            struct stat st;char report[160]={0};
            if(!fstat(fd,&st)&&S_ISREG(st.st_mode)&&st.st_uid==getuid()){
                ssize_t n=read(fd,report,sizeof report-1);
                if(n>0)LOGI("CV2P17 prior native diagnostic: %s",report);
            }
            close(fd);
        }
    }
    return -1;
}
static _Atomic(PFN_vkGetPhysicalDeviceQueueFamilyProperties) r31_queue_props;
static _Atomic(VkDevice) r32_etc_passed_device;
static unsigned p40_fc_etc_blit_caps(VkDevice dev,VkPhysicalDevice pd,uint32_t family){
    PFN_vkGetPhysicalDeviceQueueFamilyProperties queue_props=atomic_load(&r31_queue_props);
    PFN_vkGetPhysicalDeviceFormatProperties format_props=atomic_load(&bc_native_format);
    if(!queue_props||!format_props||!vendor_device_proc(dev,"vkCmdBlitImage"))return 0;
    uint32_t count=0;
    queue_props(pd,&count,NULL);
    VkQueueFamilyProperties queues[256];
    if(count>256||family>=count)return 0;
    queue_props(pd,&count,queues);
    if(family>=count||!(queues[family].queueFlags&VK_QUEUE_GRAPHICS_BIT))return 0;
    VkFormatProperties rgba={0},rgb={0},bc1={0},bc3={0};
    format_props(pd,VK_FORMAT_R8G8B8A8_UNORM,&rgba);
    if(!(rgba.optimalTilingFeatures&VK_FORMAT_FEATURE_BLIT_DST_BIT))return 0;
    format_props(pd,VK_FORMAT_ETC2_R8G8B8_UNORM_BLOCK,&rgb);
    format_props(pd,VK_FORMAT_ETC2_R8G8B8A1_UNORM_BLOCK,&bc1);
    format_props(pd,VK_FORMAT_ETC2_R8G8B8A8_UNORM_BLOCK,&bc3);
    return (rgb.optimalTilingFeatures&VK_FORMAT_FEATURE_BLIT_SRC_BIT?1u<<0:0u)|
        (bc1.optimalTilingFeatures&VK_FORMAT_FEATURE_BLIT_SRC_BIT?1u<<1:0u)|
        (bc3.optimalTilingFeatures&VK_FORMAT_FEATURE_BLIT_SRC_BIT?1u<<3:0u);
}
struct r31_etc_push {
    uint32_t src[2],dst[2],src_row_B,src_slice_B,dst_row_B,dst_slice_B,bx0,by0,bw,bh,mode,opts;
};
_Static_assert(sizeof(struct r31_etc_push)==56,"ETC push ABI");
static void r31_probe_etc(VkDevice dev,VkPhysicalDevice pd,VkQueue q,uint32_t family,
                          const VkPhysicalDeviceMemoryProperties *mp)
{
    PFN_vkGetPhysicalDeviceQueueFamilyProperties qp=atomic_load(&r31_queue_props);
    PFN_vkGetPhysicalDeviceFormatProperties fp=atomic_load(&bc_native_format);
    PFN_vkGetPhysicalDeviceImageFormatProperties ip=atomic_load(&bc_native_image_format);
    if(!qp){LOGI("R42 ETC probe skipped: no queue family query");return;}
    uint32_t nq=0;qp(pd,&nq,NULL);
    if(!nq||nq>256||family>=nq)return;
    VkQueueFamilyProperties qprops[256];qp(pd,&nq,qprops);
    if(family>=nq||!(qprops[family].queueFlags&VK_QUEUE_COMPUTE_BIT)){
        LOGI("R42 ETC probe skipped: queue lacks compute");return;
    }
    VkDevice no_owner=VK_NULL_HANDLE;
    if(!atomic_compare_exchange_strong(&r31_probe_owner,&no_owner,dev)){
        LOGI("R42 texture probe skipped: a live device already owns the probe");
        return;
    }
    const VkFormat formats[]={VK_FORMAT_ETC2_R8G8B8_UNORM_BLOCK,
      VK_FORMAT_ETC2_R8G8B8_SRGB_BLOCK,VK_FORMAT_ETC2_R8G8B8A1_UNORM_BLOCK,
      VK_FORMAT_ETC2_R8G8B8A1_SRGB_BLOCK,VK_FORMAT_ETC2_R8G8B8A8_UNORM_BLOCK,
      VK_FORMAT_ETC2_R8G8B8A8_SRGB_BLOCK,VK_FORMAT_EAC_R11_UNORM_BLOCK,
      VK_FORMAT_EAC_R11_SNORM_BLOCK,VK_FORMAT_EAC_R11G11_UNORM_BLOCK,
      VK_FORMAT_EAC_R11G11_SNORM_BLOCK,VK_FORMAT_ASTC_4x4_UNORM_BLOCK,
      VK_FORMAT_ASTC_4x4_SRGB_BLOCK,VK_FORMAT_ASTC_6x6_UNORM_BLOCK};
    if(fp&&ip)for(size_t i=0;i<sizeof(formats)/sizeof(formats[0]);i++){
        VkFormatProperties f={0};VkImageFormatProperties p={0};fp(pd,formats[i],&f);
        VkResult rr=ip(pd,formats[i],VK_IMAGE_TYPE_2D,VK_IMAGE_TILING_OPTIMAL,
            VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT,0,&p);
        LOGI("R42 native texture format=%d optimal=0x%x image_result=%d max=%ux%u",
          formats[i],f.optimalTilingFeatures,rr,p.maxExtent.width,p.maxExtent.height);
    }
#define EGET(type,var,name) type var=(type)vendor_device_proc(dev,name)
    EGET(PFN_vkCreateBuffer,cb,"vkCreateBuffer");
    EGET(PFN_vkDestroyBuffer,db,"vkDestroyBuffer");
    EGET(PFN_vkGetBufferMemoryRequirements,req,"vkGetBufferMemoryRequirements");
    EGET(PFN_vkAllocateMemory,al,"vkAllocateMemory");
    EGET(PFN_vkFreeMemory,fr,"vkFreeMemory");
    EGET(PFN_vkBindBufferMemory,bm,"vkBindBufferMemory");
    EGET(PFN_vkMapMemory,map,"vkMapMemory");
    EGET(PFN_vkUnmapMemory,unmap,"vkUnmapMemory");
    EGET(PFN_vkCreateDescriptorSetLayout,sl,"vkCreateDescriptorSetLayout");
    EGET(PFN_vkDestroyDescriptorSetLayout,dsl,"vkDestroyDescriptorSetLayout");
    EGET(PFN_vkCreateDescriptorPool,dp,"vkCreateDescriptorPool");
    EGET(PFN_vkDestroyDescriptorPool,ddp,"vkDestroyDescriptorPool");
    EGET(PFN_vkAllocateDescriptorSets,ads,"vkAllocateDescriptorSets");
    EGET(PFN_vkUpdateDescriptorSets,uds,"vkUpdateDescriptorSets");
    EGET(PFN_vkCreatePipelineLayout,pl,"vkCreatePipelineLayout");
    EGET(PFN_vkDestroyPipelineLayout,dpl,"vkDestroyPipelineLayout");
    EGET(PFN_vkCreateShaderModule,sm,"vkCreateShaderModule");
    EGET(PFN_vkDestroyShaderModule,dsm,"vkDestroyShaderModule");
    EGET(PFN_vkCreateComputePipelines,cp,"vkCreateComputePipelines");
    EGET(PFN_vkDestroyPipeline,dcp,"vkDestroyPipeline");
    EGET(PFN_vkCreateCommandPool,pc,"vkCreateCommandPool");
    EGET(PFN_vkDestroyCommandPool,dpc,"vkDestroyCommandPool");
    EGET(PFN_vkAllocateCommandBuffers,ac,"vkAllocateCommandBuffers");
    EGET(PFN_vkBeginCommandBuffer,begin,"vkBeginCommandBuffer");
    EGET(PFN_vkEndCommandBuffer,end,"vkEndCommandBuffer");
    EGET(PFN_vkCmdPipelineBarrier,bar,"vkCmdPipelineBarrier");
    EGET(PFN_vkCmdBindPipeline,bind,"vkCmdBindPipeline");
    EGET(PFN_vkCmdBindDescriptorSets,sets,"vkCmdBindDescriptorSets");
    EGET(PFN_vkCmdPushConstants,push,"vkCmdPushConstants");
    EGET(PFN_vkCmdDispatch,dispatch,"vkCmdDispatch");
    EGET(PFN_vkQueueSubmit,submit,"vkQueueSubmit");
    EGET(PFN_vkQueueWaitIdle,idle,"vkQueueWaitIdle");
#undef EGET
    if(!q||!cb||!db||!req||!al||!fr||!bm||!map||!unmap||!sl||!dsl||
      !dp||!ddp||!ads||!uds||!pl||!dpl||!sm||!dsm||!cp||!dcp||!pc||
      !dpc||!ac||!begin||!end||!bar||!bind||!sets||!push||!dispatch||!submit||!idle){
        LOGI("R42 ETC probe skipped: missing native entry points");return;
    }
    const bool strict=cv7_astc_only();
    VkPipeline keep[13]={0};
    int cache_dir=-1;VkPhysicalDeviceProperties cache_props={0};
    /* The 163-165 FC cache already holds the same seven exact shaders.
     * Fall back to the 148 shared cache only when the FC file is absent. */
    const char *cv14_cache_name=cv14_astc_cache_name(false,p1_title("/0100C49025D3E000"),false);
    VkPipelineCache cache=VK_NULL_HANDLE;bool cache_save=false;
    if(strict){
        pthread_mutex_lock(&bc_mu);
        cv12_probe_pipeline_device=dev;
        cv12_probe_active=true;
        pthread_mutex_unlock(&bc_mu);
    }
    /* P63: nine STRIDE regions per half, the ninth for BC7 (mode 8), which
     * only the runtime stage below tests: its failure turns off BC7 alone. */
    enum { SIDE=32,BLOCKS=SIDE*SIDE,STRIDE=BLOCKS*16,HALF=9*STRIDE,TOTAL=2*HALF };
    VkBuffer buffer=VK_NULL_HANDLE;VkDeviceMemory mem=VK_NULL_HANDLE;
    VkDescriptorSetLayout layout=VK_NULL_HANDLE;VkDescriptorPool pool=VK_NULL_HANDLE;
    VkDescriptorSet ds=VK_NULL_HANDLE;VkPipelineLayout pipeline_layout=VK_NULL_HANDLE;
    VkShaderModule shader=VK_NULL_HANDLE, runtime_shader=VK_NULL_HANDLE;VkPipeline pipeline=VK_NULL_HANDLE, runtime_pipeline=VK_NULL_HANDLE;
    VkShaderModule astc_shader=VK_NULL_HANDLE;VkPipeline astc_pipeline=VK_NULL_HANDLE;
    VkCommandPool commands=VK_NULL_HANDLE;VkCommandBuffer cmd=VK_NULL_HANDLE;
    void *ptr=NULL;VkResult result=VK_SUCCESS;unsigned stage=1,mismatches=0,checked=0;
    struct timespec t0={0},t1={0},t2={0};clock_gettime(CLOCK_MONOTONIC,&t0);
    VkBufferCreateInfo bi={.sType=VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,.size=TOTAL,
      .usage=VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,.sharingMode=VK_SHARING_MODE_EXCLUSIVE};
    if((result=cb(dev,&bi,NULL,&buffer)))goto done;
    VkMemoryRequirements mr;req(dev,buffer,&mr);
    uint32_t type=UINT32_MAX;
    VkMemoryPropertyFlags need=VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    for(uint32_t i=0;i<mp->memoryTypeCount;i++)if((mr.memoryTypeBits&(1u<<i))&&
        (mp->memoryTypes[i].propertyFlags&need)==need){type=i;break;}
    if(type==UINT32_MAX){result=VK_ERROR_FEATURE_NOT_PRESENT;goto done;}
    VkMemoryAllocateInfo ai={.sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,.allocationSize=mr.size,.memoryTypeIndex=type};
    if((result=al(dev,&ai,NULL,&mem))||(result=bm(dev,buffer,mem,0))||
       (result=map(dev,mem,0,VK_WHOLE_SIZE,0,&ptr)))goto done;
    if(!ptr){result=VK_ERROR_MEMORY_MAP_FAILED;goto done;}
    memset(ptr,0,TOTAL);
    memset((char *)ptr+HALF,0xcd,HALF);
    for(unsigned m=0;m<8;m++){
        unsigned nw=(m==0||m==1||m==4||m==5)?2:4;
        uint32_t *dst=(uint32_t *)((char *)ptr+m*STRIDE);
        for(unsigned j=0;j<BLOCKS;j++)memcpy(dst+j*nw,r31_etc_input[m][j&1],nw*4);
    }
    stage=2;
    VkDescriptorSetLayoutBinding bindings[2]={
        {.binding=0,.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,.descriptorCount=1,.stageFlags=VK_SHADER_STAGE_COMPUTE_BIT},
        {.binding=1,.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,.descriptorCount=1,.stageFlags=VK_SHADER_STAGE_COMPUTE_BIT}};
    VkDescriptorSetLayoutCreateInfo si={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,.bindingCount=strict?1u:2u,.pBindings=bindings};
    if((result=sl(dev,&si,NULL,&layout)))goto done;
    VkDescriptorPoolSize ps={.type=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,.descriptorCount=strict?1u:2u};
    VkDescriptorPoolCreateInfo pi={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,.maxSets=1,.poolSizeCount=1,.pPoolSizes=&ps};
    if((result=dp(dev,&pi,NULL,&pool)))goto done;
    VkDescriptorSetAllocateInfo di={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,.descriptorPool=pool,.descriptorSetCount=1,.pSetLayouts=&layout};
    if((result=ads(dev,&di,&ds)))goto done;
    VkDescriptorBufferInfo infos[2]={{.buffer=buffer,.offset=0,.range=HALF},{.buffer=buffer,.offset=HALF,.range=HALF}};
    VkWriteDescriptorSet wr[2]={
        {.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,.dstSet=ds,.dstBinding=0,.descriptorCount=1,.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,.pBufferInfo=&infos[0]},
        {.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,.dstSet=ds,.dstBinding=1,.descriptorCount=1,.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,.pBufferInfo=&infos[1]}};
    if(strict)infos[0].range=TOTAL;
    uds(dev,strict?1u:2u,wr,0,NULL);
    VkPushConstantRange range={.stageFlags=VK_SHADER_STAGE_COMPUTE_BIT,.size=sizeof(struct r31_etc_push)};
    VkPipelineLayoutCreateInfo li={.sType=VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,.setLayoutCount=1,.pSetLayouts=&layout,.pushConstantRangeCount=1,.pPushConstantRanges=&range};
    if((result=pl(dev,&li,NULL,&pipeline_layout)))goto done;
    VkShaderModuleCreateInfo mi={.sType=VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,.codeSize=sizeof(r31_etc_spv),.pCode=r31_etc_spv};
    const uint32_t local[2]={16,4};
    VkSpecializationMapEntry maps[2]={{.constantID=0,.offset=0,.size=4},{.constantID=1,.offset=4,.size=4}};
    VkSpecializationInfo spec={.mapEntryCount=2,.pMapEntries=maps,.dataSize=sizeof(local),.pData=local};
    VkComputePipelineCreateInfo ci={.sType=VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO,
      .stage={.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,.stage=VK_SHADER_STAGE_COMPUTE_BIT,.module=shader,.pName="main",.pSpecializationInfo=&spec},.layout=pipeline_layout};
    VkCommandPoolCreateInfo cpi={.sType=VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,.queueFamilyIndex=family};
    if((result=pc(dev,&cpi,NULL,&commands)))goto done;
    VkCommandBufferAllocateInfo ca={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,.commandPool=commands,.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY,.commandBufferCount=1};
    VkCommandBufferBeginInfo cbeg={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
    VkMemoryBarrier before={.sType=VK_STRUCTURE_TYPE_MEMORY_BARRIER,.srcAccessMask=VK_ACCESS_HOST_WRITE_BIT,.dstAccessMask=VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT};
    VkMemoryBarrier after={.sType=VK_STRUCTURE_TYPE_MEMORY_BARRIER,.srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT,.dstAccessMask=VK_ACCESS_HOST_READ_BIT};
    if(!strict){
    if((result=sm(dev,&mi,NULL,&shader)))goto done;
    ci.stage.module=shader;
    stage=3;if((result=cp(dev,VK_NULL_HANDLE,1,&ci,NULL,&pipeline)))goto done;
    clock_gettime(CLOCK_MONOTONIC,&t1);
    if((result=ac(dev,&ca,&cmd))||(result=begin(cmd,&cbeg)))goto done;
    bar(cmd,VK_PIPELINE_STAGE_HOST_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,0,1,&before,0,NULL,0,NULL);
    bind(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,pipeline);
    sets(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,pipeline_layout,0,1,&ds,0,NULL);
    for(unsigned m=0;m<8;m++){
        uint32_t block=(m==0||m==1||m==4||m==5)?8:16;
        struct r31_etc_push p={.src={m*STRIDE,0},.dst={m*STRIDE,0},
          .src_row_B=SIDE*block,.src_slice_B=BLOCKS*block,
          .dst_row_B=SIDE*block,.dst_slice_B=BLOCKS*block,.bw=SIDE,.bh=SIDE,.mode=m,.opts=0x30000u};
        push(cmd,pipeline_layout,VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(p),&p);
        dispatch(cmd,SIDE/16,SIDE/4,1);
    }
    bar(cmd,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,1,&after,0,NULL,0,NULL);
    if((result=end(cmd)))goto done;
    stage=4;VkSubmitInfo sub={.sType=VK_STRUCTURE_TYPE_SUBMIT_INFO,.commandBufferCount=1,.pCommandBuffers=&cmd};
    if((result=submit(q,1,&sub,VK_NULL_HANDLE))||(result=idle(q)))goto done;
    clock_gettime(CLOCK_MONOTONIC,&t2);
    atomic_thread_fence(memory_order_seq_cst);
    stage=5;
    for(unsigned m=0;m<8;m++){
        unsigned nw=(m==0||m==1||m==4||m==5)?2:4,wrong=0,guard=0;
        const uint32_t *out=(const uint32_t *)((const char *)ptr+HALF+m*STRIDE);
        for(unsigned j=0;j<BLOCKS;j++){
            if(memcmp(out+j*nw,r31_etc_expected[m][j&1],nw*4))wrong++;
            checked++;
        }
        for(unsigned j=BLOCKS*nw;j<STRIDE/4;j++)if(out[j]!=0xcdcdcdcdu)guard++;
        mismatches+=wrong+guard;
        LOGI("R42 ETC probe mode=%u blocks=%u mismatches=%u guard=%u",m,BLOCKS,wrong,guard);
    }
    LOGI("R42 ETC probe setup_ms=%.2f dispatch_wall_ms=%.2f",
      (t1.tv_sec-t0.tv_sec)*1000.0+(t1.tv_nsec-t0.tv_nsec)/1000000.0,
      (t2.tv_sec-t1.tv_sec)*1000.0+(t2.tv_nsec-t1.tv_nsec)/1000000.0);
    /* Test the actual single-SSBO runtime binary for each mode separately.
     * Each workgroup accesses disjoint blocks in the first HALF. Guard each
     * region and the unused second HALF; publish only modes that pass. */
    if(!mismatches&&checked==8*BLOCKS){
        const char *enable=getenv("MC7_ETC_INPLACE");
        if(!enable||strcmp(enable,"0")){
            VkCommandBuffer rt=VK_NULL_HANDLE;
            VkResult ir=VK_SUCCESS;
            unsigned passed=0;
            memset(ptr,0xcd,TOTAL);
            for(unsigned m=0;m<9;m++){
                unsigned nw=(m==0||m==1||m==4||m==5)?2:4;
                uint32_t *input=(uint32_t *)((char *)ptr+m*STRIDE);
                for(unsigned j=0;j<BLOCKS;j++)memcpy(input+j*nw,m==8?r31_bc7_input[j&15]:r31_etc_input[m][j&1],nw*4);
            }
            VkShaderModuleCreateInfo rm={.sType=VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,.codeSize=sizeof(mc7_etc_runtime_spv),.pCode=mc7_etc_runtime_spv};
            if((ir=sm(dev,&rm,NULL,&runtime_shader)))goto inplace_done;
            ci.stage.module=runtime_shader;
            if((ir=cp(dev,VK_NULL_HANDLE,1,&ci,NULL,&runtime_pipeline)))goto inplace_done;
            if((ir=ac(dev,&ca,&rt))||(ir=begin(rt,&cbeg)))goto inplace_done;
            bar(rt,VK_PIPELINE_STAGE_HOST_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,0,1,&before,0,NULL,0,NULL);
            bind(rt,VK_PIPELINE_BIND_POINT_COMPUTE,runtime_pipeline);
            sets(rt,VK_PIPELINE_BIND_POINT_COMPUTE,pipeline_layout,0,1,&ds,0,NULL);
            for(unsigned m=0;m<9;m++){
                uint32_t block=(m==0||m==1||m==4||m==5)?8:16,offset=m*STRIDE;
                struct r31_etc_push inplace={.src={offset,0},.dst={offset,0},
                    .src_row_B=SIDE*block,.src_slice_B=BLOCKS*block,.dst_row_B=SIDE*block,.dst_slice_B=BLOCKS*block,
                    .bw=SIDE,.bh=SIDE,.mode=m,.opts=0x30000u};
                push(rt,pipeline_layout,VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(inplace),&inplace);
                dispatch(rt,SIDE/16,SIDE/4,1);
            }
            bar(rt,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,1,&after,0,NULL,0,NULL);
            if((ir=end(rt)))goto inplace_done;
            VkSubmitInfo isub={.sType=VK_STRUCTURE_TYPE_SUBMIT_INFO,.commandBufferCount=1,.pCommandBuffers=&rt};
            if((ir=submit(q,1,&isub,VK_NULL_HANDLE))||(ir=idle(q)))goto inplace_done;
            atomic_thread_fence(memory_order_seq_cst);
            for(unsigned m=0;m<9;m++){
                unsigned nw=(m==0||m==1||m==4||m==5)?2:4,bad=0,guard=0;
                const uint32_t *out=(const uint32_t *)((const char *)ptr+m*STRIDE);
                for(unsigned j=0;j<BLOCKS;j++)if(memcmp(out+j*nw,m==8?r31_bc7_expected[j&15]:r31_etc_expected[m][j&1],nw*4))bad++;
                for(unsigned j=BLOCKS*nw;j<STRIDE/4;j++)if(out[j]!=0xcdcdcdcdu)guard++;
                if(!bad&&!guard)passed|=1u<<m;
                LOGI("R42 ETC runtime probe mode=%u blocks=%u mismatches=%u guard=%u",m,BLOCKS,bad,guard);
            }
            for(unsigned j=HALF/4;j<TOTAL/4;j++)if(((const uint32_t *)ptr)[j]!=0xcdcdcdcdu){passed=0;break;}
            if(passed){atomic_store(&r42_etc_runtime_modes,passed);atomic_store(&r35_etc_inplace_device,dev);}
inplace_done:
            LOGI("R42 ETC runtime probe result=%d mode_mask=0x%x",ir,passed);
        }
    }
    } /* legacy ETC/EAC tests */
    /* Each production shader is tested independently against PR112 CPU
     * golden output. For 16-byte BC3/5 test the actual in-place alias too.
     * On mismatch retain the corresponding ETC2/EAC path. */
    if(strict||(stage==5&&result==VK_SUCCESS&&!mismatches)){
        bool want=false,hdr=false;pthread_mutex_lock(&memory_lock);
        for(struct tracked_device *d=devices;d;d=d->next)if(d->device==dev){want=d->astc_enabled;hdr=d->astc_hdr_enabled;break;}
        pthread_mutex_unlock(&memory_lock);
        if(want){
            if(strict)cache=cv14_cache_open(dev,pd,&cache_dir,&cache_props,cv14_cache_name);
            const unsigned modes[]={1,3,4,6,2,0,8,9};
            const uint32_t *codes[]={mc7_astc_spv,mc7_astc3_spv,mc7_astc4_spv,mc7_astc6_spv,mc7_astc2_spv,mc7_astc0_spv,mc7_astc8_spv,mc7_astc9_spv};
            const size_t sizes[]={sizeof(mc7_astc_spv),sizeof(mc7_astc3_spv),sizeof(mc7_astc4_spv),sizeof(mc7_astc6_spv),sizeof(mc7_astc2_spv),sizeof(mc7_astc0_spv),sizeof(mc7_astc8_spv),sizeof(mc7_astc9_spv)};
            const uint32_t *inputs[]={mc7_astc_input,mc7_astc3_input,mc7_astc4_input,mc7_astc6_input,mc7_astc2_input,mc7_astc0_input,mc7_astc8_input,mc7_astc9_input};
            const uint32_t *gold[]={mc7_astc_expected,mc7_astc3_expected,mc7_astc4_expected,mc7_astc6_expected,mc7_astc2_expected,mc7_astc0_expected,mc7_astc8_expected,mc7_astc9_expected};
            unsigned passed=0,ipassed=0,cv12_native_passed=0;
            /* Signed/HDR research is not used by the compatibility
             * renderer. Run it only on an explicitly forced probe. */
            const char *research=getenv("MC7_ETC_PROBE");
            const bool force_research=strict&&research&&!strcmp(research,"1");
            int research_fd=-1;
            unsigned extra_count=force_research?MC7_CV12_NATIVE_PROBE_COUNT:0u;
            for(unsigned k=0;k<8+MC7_CV12_NATIVE_PROBE_COUNT;k++){
                if(k==8&&!force_research){
                    /* The b1 physical Mali passed all 12 research-only
                     * kernels. Do not run inactive HDR/SNORM experiments
                     * automatically in a cold game launch. Runtime ASTC
                     * modes still execute their full hardware probes. */
                    const char *auto_research=getenv("MC7_RESEARCH_AUTO");
                    if(auto_research&&!strcmp(auto_research,"1")&&strict&&(passed&r47_astc_mask())==r47_astc_mask())
                        research_fd=cv17_native_probe_begin(cache_dir,&cache_props);
                    if(research_fd>=0)extra_count=MC7_CV12_NATIVE_PROBE_COUNT;
                }
                if(k>=8+extra_count)break;
                const bool extra=k>=8;
                const struct mc7_cv12_native_probe_entry *e=extra?&mc7_cv12_native_probes[k-8]:NULL;
                unsigned mode=extra?e->mode:modes[k];
                unsigned block=extra?e->block:(mode==0||mode==1||mode==4)?8:16;
                const uint32_t *input=extra?e->input:inputs[k],*expected=extra?e->expected:gold[k];
                const uint32_t *code=extra?e->code:codes[k];
                size_t size=extra?e->size:sizes[k];
                if(!extra&&(!(r47_astc_mask()&(1u<<mode))||(mode==9&&!hdr)))continue;
                // These are compute-only diagnostic probes; even a pass
                // does not establish native HDR image sampling support.
                struct timespec cv12_start={0},cv12_end={0};
                clock_gettime(CLOCK_MONOTONIC,&cv12_start);
                VkResult ar=VK_SUCCESS;unsigned bad=0,guard=0,ibad=0;
                double create_ms=-1.0;
                VkCommandBuffer at=VK_NULL_HANDLE;
                memset(ptr,0xcd,TOTAL);
                memcpy(ptr,input,BLOCKS*block);
                // Separate input, output and in-place areas by guard
                // regions. An overrun cannot be hidden by a later dispatch.
                if(block==16)memcpy((char *)ptr+4*STRIDE,input,BLOCKS*block);
                VkShaderModuleCreateInfo am={.sType=VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,.codeSize=size,.pCode=code};
                if((ar=sm(dev,&am,NULL,&astc_shader)))goto astc_done;
                ci.stage.module=astc_shader;ci.stage.pSpecializationInfo=NULL;
                struct timespec cp_begin,cp_end;
                clock_gettime(CLOCK_MONOTONIC,&cp_begin);
                ar=cp(dev,cache,1,&ci,NULL,&astc_pipeline);
                clock_gettime(CLOCK_MONOTONIC,&cp_end);
                create_ms=(cp_end.tv_sec-cp_begin.tv_sec)*1000.0+(cp_end.tv_nsec-cp_begin.tv_nsec)/1000000.0;
                if(ar)goto astc_done;
                if((ar=ac(dev,&ca,&at))||(ar=begin(at,&cbeg)))goto astc_done;
                bar(at,VK_PIPELINE_STAGE_HOST_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,0,1,&before,0,NULL,0,NULL);
                bind(at,VK_PIPELINE_BIND_POINT_COMPUTE,astc_pipeline);
                sets(at,VK_PIPELINE_BIND_POINT_COMPUTE,pipeline_layout,0,1,&ds,0,NULL);
                struct r31_etc_push ap={.src={0,0},.dst={2*STRIDE,0},.src_row_B=SIDE*block,.src_slice_B=BLOCKS*block,
                    .dst_row_B=SIDE*16,.dst_slice_B=BLOCKS*16,.bw=SIDE,.bh=SIDE,.mode=mode};
                push(at,pipeline_layout,VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(ap),&ap);dispatch(at,SIDE/16,SIDE/4,1);
                if(block==16){
                    ap.src[0]=ap.dst[0]=4*STRIDE;
                    push(at,pipeline_layout,VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(ap),&ap);dispatch(at,SIDE/16,SIDE/4,1);
                }
                bar(at,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,1,&after,0,NULL,0,NULL);
                if((ar=end(at)))goto astc_done;
                VkSubmitInfo asub={.sType=VK_STRUCTURE_TYPE_SUBMIT_INFO,.commandBufferCount=1,.pCommandBuffers=&at};
                if((ar=submit(q,1,&asub,VK_NULL_HANDLE))||(ar=idle(q)))goto astc_done;
                atomic_thread_fence(memory_order_seq_cst);
                for(unsigned j=0;j<BLOCKS;j++){
                    if(memcmp((char *)ptr+2*STRIDE+j*16,expected+j*4,16))bad++;
                    if(block==16&&memcmp((char *)ptr+4*STRIDE+j*16,expected+j*4,16))ibad++;
                }
                if(memcmp(ptr,input,BLOCKS*block))guard++;
                for(unsigned j=BLOCKS*block/4;j<2*STRIDE/4;j++)if(((uint32_t *)ptr)[j]!=0xcdcdcdcdu)guard++;
                for(unsigned j=3*STRIDE/4;j<(block==16?4*STRIDE:TOTAL)/4;j++)if(((uint32_t *)ptr)[j]!=0xcdcdcdcdu)guard++;
                if(block==16)for(unsigned j=5*STRIDE/4;j<TOTAL/4;j++)if(((uint32_t *)ptr)[j]!=0xcdcdcdcdu)guard++;
                if(!bad&&!guard){
                    if(extra){if(!ibad)cv12_native_passed|=1u<<(k-8);}
                    else{
                        passed|=1u<<mode;if(block==16&&!ibad)ipassed|=1u<<mode;
                        if(strict){keep[5+k]=astc_pipeline;astc_pipeline=VK_NULL_HANDLE;}
                    }
                }
astc_done:
                clock_gettime(CLOCK_MONOTONIC,&cv12_end);
                if(extra){
                    double ms=(cv12_end.tv_sec-cv12_start.tv_sec)*1000.0+(cv12_end.tv_nsec-cv12_start.tv_nsec)/1000000.0;
                    LOGI("CV2P12 native encoder probe %s result=%d blocks=%u mismatches=%u guard=%u inplace_bad=%u elapsed_ms=%.2f pass=%d runtime_ready=0",
                        e->name,ar,BLOCKS,bad,guard,ibad,ms,(cv12_native_passed&(1u<<(k-8)))!=0);
                }else LOGI("R47 PR112 ASTC probe mode=%u result=%d blocks=%u mismatches=%u guard=%u inplace_bad=%u enabled=%d create_ms=%.2f",
                     mode,ar,BLOCKS,bad,guard,ibad,(passed&(1u<<mode))!=0,create_ms);
                if(astc_pipeline){dcp(dev,astc_pipeline,NULL);astc_pipeline=VK_NULL_HANDLE;}
                if(astc_shader){dsm(dev,astc_shader,NULL);astc_shader=VK_NULL_HANDLE;}
                if(ar==VK_ERROR_DEVICE_LOST){
                    passed=ipassed=cv12_native_passed=0;
                    for(unsigned j=5;j<13;j++)if(keep[j]){dcp(dev,keep[j],NULL);keep[j]=VK_NULL_HANDLE;}
                    break;
                }
            }
            if(extra_count)LOGI("CV2P17 multi-plane encoder native probe passed_mask=0x%x count=%u runtime_ready=0",cv12_native_passed,extra_count);
            if(research_fd>=0){
                char report[96];
                int n=snprintf(report,sizeof report,"passed_mask=0x%x count=%u runtime_ready=0\n",cv12_native_passed,extra_count);
                if(n>0&&(size_t)n<sizeof report&&lseek(research_fd,0,SEEK_SET)==0){
                    if(cv14_cache_io(research_fd,report,(size_t)n,true)) (void)ftruncate(research_fd,n);
                }
                close(research_fd);
            }
            cache_save=(passed&r47_astc_mask())==r47_astc_mask();
            if(passed){atomic_store(&r45_astc_modes,passed);atomic_store(&r45_astc_inplace,ipassed);atomic_store(&r44_astc_device,dev);}
            LOGI("R47 PR112 ASTC mode_mask=0x%x inplace_mask=0x%x requested_mask=0x%x",passed,ipassed,r47_astc_mask());
        }
    }
done:
    if(!cv7_astc_only()&&stage==5&&result==VK_SUCCESS&&checked==8*BLOCKS&&!mismatches)
        atomic_store(&r32_etc_passed_device,dev);
    LOGI("R42 texture probe stage=%u result=%d ETC_blocks=%u mismatches=%u ASTC_only=%d",stage,result,checked,mismatches,cv7_astc_only());
    cv14_cache_close(dev,cache,cache_dir,&cache_props,cache_save,cv14_cache_name);
    if(commands)dpc(dev,commands,NULL);
    if(astc_pipeline)dcp(dev,astc_pipeline,NULL);
    if(astc_shader)dsm(dev,astc_shader,NULL);
    if(runtime_pipeline)dcp(dev,runtime_pipeline,NULL);
    if(runtime_shader)dsm(dev,runtime_shader,NULL);
    if(pipeline)dcp(dev,pipeline,NULL);
    if(shader)dsm(dev,shader,NULL);
    if(pipeline_layout)dpl(dev,pipeline_layout,NULL);
    if(pool)ddp(dev,pool,NULL);
    if(layout)dsl(dev,layout,NULL);
    if(ptr)unmap(dev,mem);
    if(buffer)db(dev,buffer,NULL);
    if(mem)fr(dev,mem,NULL);
    if(strict){
        /* Queue idle and command pool destroyed before transferring
         * pipeline ownership. The independently recreated production
         * descriptor/push layouts are identically defined. */
        pthread_mutex_lock(&bc_mu);
        memcpy(cv12_probe_pipelines,keep,sizeof keep);
        cv12_probe_active=false;
        pthread_mutex_unlock(&bc_mu);
    }
}
