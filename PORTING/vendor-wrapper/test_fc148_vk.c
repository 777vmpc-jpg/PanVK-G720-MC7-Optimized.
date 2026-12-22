/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <vulkan/vulkan.h>
#include <stdio.h>
#include <assert.h>
#include "mc7_nan_hold.h"
#include "mc7_nan_bits.h"
#include "mc7_fc159_spv.h"

#define OK(call) assert((call)==VK_SUCCESS)
#define INFO(x) .sType=VK_STRUCTURE_TYPE_##x
static uint32_t *read_spv(const char *name,size_t *n){
    FILE *fp=fopen(name,"rb");assert(fp);
    assert(!fseek(fp,0,SEEK_END));long len=ftell(fp);assert(len>=20&&!(len%4));rewind(fp);
    uint32_t *p=malloc((size_t)len);assert(p&&fread(p,1,(size_t)len,fp)==(size_t)len);
    *n=(size_t)len/4;fclose(fp);return p;
}
static void prepare(bool hold_inf,const char *path){
    size_t n=0,count=0;unsigned held=0,sites=0;
    uint32_t *src=read_spv("fc159.frag.spv",&n);
    uint32_t *out=fc159_hold_bits(src,n,&count,&held,&sites,hold_inf,0);
    assert(out&&held==1&&sites==1);
    FILE *fp=fopen(path,"wb");assert(fp&&fwrite(out,4,count,fp)==count);fclose(fp);
    free(src);free(out);
}
static VkShaderModule module(VkDevice dev,const char *path){
    size_t n;uint32_t *code=read_spv(path,&n);VkShaderModule m;
    VkShaderModuleCreateInfo ci={INFO(SHADER_MODULE_CREATE_INFO),.codeSize=n*4,.pCode=code};
    OK(vkCreateShaderModule(dev,&ci,NULL,&m));free(code);return m;
}
static VkDeviceMemory allocate(VkDevice d,VkPhysicalDevice pd,VkMemoryRequirements r,VkMemoryPropertyFlags flags){
    VkPhysicalDeviceMemoryProperties p;vkGetPhysicalDeviceMemoryProperties(pd,&p);
    for(uint32_t i=0;i<p.memoryTypeCount;i++)if((r.memoryTypeBits&(1u<<i))&&
            (p.memoryTypes[i].propertyFlags&flags)==flags){
        VkMemoryAllocateInfo ai={INFO(MEMORY_ALLOCATE_INFO),.allocationSize=r.size,.memoryTypeIndex=i};
        VkDeviceMemory m;OK(vkAllocateMemory(d,&ai,NULL,&m));return m;
    }
    abort();
}
/* Synthetic full-size FP32 target, not the 256x1 adaptation pass.
 * P94 classification: old mode 0 holds NaN, recovered 148 mode 3
 * holds both NaN and Inf in one multichannel FP32 attachment. */
static unsigned exercise(VkDevice d,VkPhysicalDevice pd,VkQueue q,bool hold_inf){
    const VkFormat fmt=VK_FORMAT_R32G32B32A32_SFLOAT;
    const unsigned channels=4;
    const VkImageSubresourceRange range={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
    const VkRect2D area={{0,0},{256,16}};
    VkImageCreateInfo ic={INFO(IMAGE_CREATE_INFO),.imageType=VK_IMAGE_TYPE_2D,.format=fmt,
        .extent={256,16,1},.mipLevels=1,.arrayLayers=1,.samples=VK_SAMPLE_COUNT_1_BIT,
        .usage=VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT};
    VkImage img;OK(vkCreateImage(d,&ic,NULL,&img));
    VkMemoryRequirements req;vkGetImageMemoryRequirements(d,img,&req);
    VkDeviceMemory im=allocate(d,pd,req,0);OK(vkBindImageMemory(d,img,im,0));
    VkImageViewCreateInfo iv={INFO(IMAGE_VIEW_CREATE_INFO),.image=img,.viewType=VK_IMAGE_VIEW_TYPE_2D,.format=fmt,.subresourceRange=range};
    VkImageView view;OK(vkCreateImageView(d,&iv,NULL,&view));
    VkBufferCreateInfo bc={INFO(BUFFER_CREATE_INFO),.size=256*16*channels*4,.usage=VK_BUFFER_USAGE_TRANSFER_DST_BIT};
    VkBuffer buf;OK(vkCreateBuffer(d,&bc,NULL,&buf));vkGetBufferMemoryRequirements(d,buf,&req);
    VkDeviceMemory bm=allocate(d,pd,req,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    OK(vkBindBufferMemory(d,buf,bm,0));
    VkAttachmentDescription att={.format=fmt,.samples=VK_SAMPLE_COUNT_1_BIT,.loadOp=VK_ATTACHMENT_LOAD_OP_LOAD,
        .storeOp=VK_ATTACHMENT_STORE_OP_STORE,.initialLayout=VK_IMAGE_LAYOUT_GENERAL,.finalLayout=VK_IMAGE_LAYOUT_GENERAL};
    VkAttachmentReference ref={0,VK_IMAGE_LAYOUT_GENERAL};
    VkSubpassDescription sp={.pipelineBindPoint=VK_PIPELINE_BIND_POINT_GRAPHICS,.colorAttachmentCount=1,.pColorAttachments=&ref};
    VkRenderPassCreateInfo rc={INFO(RENDER_PASS_CREATE_INFO),.attachmentCount=1,.pAttachments=&att,.subpassCount=1,.pSubpasses=&sp};
    VkRenderPass rp;OK(vkCreateRenderPass(d,&rc,NULL,&rp));
    VkFramebufferCreateInfo fc={INFO(FRAMEBUFFER_CREATE_INFO),.renderPass=rp,.attachmentCount=1,.pAttachments=&view,.width=256,.height=16,.layers=1};
    VkFramebuffer fb;OK(vkCreateFramebuffer(d,&fc,NULL,&fb));
    VkPipelineLayoutCreateInfo lc={INFO(PIPELINE_LAYOUT_CREATE_INFO)};
    VkPipelineLayout layout;OK(vkCreatePipelineLayout(d,&lc,NULL,&layout));
    VkPipelineShaderStageCreateInfo stages[]={
        {INFO(PIPELINE_SHADER_STAGE_CREATE_INFO),.stage=VK_SHADER_STAGE_VERTEX_BIT,.module=module(d,"fc159.vert.spv"),.pName="main"},
        {INFO(PIPELINE_SHADER_STAGE_CREATE_INFO),.stage=VK_SHADER_STAGE_FRAGMENT_BIT,.module=module(d,hold_inf?"fc148.naninf.spv":"fc148.nan.spv"),.pName="main"}};
    VkPipelineVertexInputStateCreateInfo vi={INFO(PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO)};
    VkPipelineInputAssemblyStateCreateInfo ia={INFO(PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO),.topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST};
    VkViewport vp={0,0,256,16,0,1};
    VkPipelineViewportStateCreateInfo vs={INFO(PIPELINE_VIEWPORT_STATE_CREATE_INFO),.viewportCount=1,.pViewports=&vp,.scissorCount=1,.pScissors=&area};
    VkPipelineRasterizationStateCreateInfo rs={INFO(PIPELINE_RASTERIZATION_STATE_CREATE_INFO),.lineWidth=1.0f};
    VkPipelineMultisampleStateCreateInfo ms={INFO(PIPELINE_MULTISAMPLE_STATE_CREATE_INFO),.rasterizationSamples=VK_SAMPLE_COUNT_1_BIT};
    VkPipelineColorBlendAttachmentState blend={.colorWriteMask=(1u<<channels)-1};
    VkPipelineColorBlendStateCreateInfo bs={INFO(PIPELINE_COLOR_BLEND_STATE_CREATE_INFO),.attachmentCount=1,.pAttachments=&blend};
    VkGraphicsPipelineCreateInfo ci={INFO(GRAPHICS_PIPELINE_CREATE_INFO),.stageCount=2,.pStages=stages,.pVertexInputState=&vi,
        .pInputAssemblyState=&ia,.pViewportState=&vs,.pRasterizationState=&rs,.pMultisampleState=&ms,
        .pColorBlendState=&bs,.layout=layout,.renderPass=rp};
    VkPipeline pipe;OK(vkCreateGraphicsPipelines(d,VK_NULL_HANDLE,1,&ci,NULL,&pipe));
    VkCommandPoolCreateInfo pc={INFO(COMMAND_POOL_CREATE_INFO)};
    VkCommandPool pool;OK(vkCreateCommandPool(d,&pc,NULL,&pool));
    VkCommandBufferAllocateInfo ca={INFO(COMMAND_BUFFER_ALLOCATE_INFO),.commandPool=pool,.commandBufferCount=1};
    VkCommandBuffer cb;OK(vkAllocateCommandBuffers(d,&ca,&cb));
    VkCommandBufferBeginInfo begin={INFO(COMMAND_BUFFER_BEGIN_INFO)};
    OK(vkBeginCommandBuffer(cb,&begin));
    VkImageMemoryBarrier b={INFO(IMAGE_MEMORY_BARRIER),.image=img,.subresourceRange=range,.newLayout=VK_IMAGE_LAYOUT_GENERAL,
        .srcQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED,.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED,.dstAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT};
    vkCmdPipelineBarrier(cb,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,NULL,0,NULL,1,&b);
    VkClearColorValue old={.float32={2,2,2,2}};
    vkCmdClearColorImage(cb,img,VK_IMAGE_LAYOUT_GENERAL,&old,1,&range);
    b.oldLayout=VK_IMAGE_LAYOUT_GENERAL;b.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
    b.dstAccessMask=VK_ACCESS_COLOR_ATTACHMENT_READ_BIT|VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    vkCmdPipelineBarrier(cb,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,0,0,NULL,0,NULL,1,&b);
    VkRenderPassBeginInfo ri={INFO(RENDER_PASS_BEGIN_INFO),.renderPass=rp,.framebuffer=fb,.renderArea=area};
    vkCmdBeginRenderPass(cb,&ri,VK_SUBPASS_CONTENTS_INLINE);
    vkCmdBindPipeline(cb,VK_PIPELINE_BIND_POINT_GRAPHICS,pipe);vkCmdDraw(cb,3,1,0,0);vkCmdEndRenderPass(cb);
    b.srcAccessMask=VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;b.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
    vkCmdPipelineBarrier(cb,VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,NULL,0,NULL,1,&b);
    VkBufferImageCopy copy={.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1},.imageExtent={256,16,1}};
    vkCmdCopyImageToBuffer(cb,img,VK_IMAGE_LAYOUT_GENERAL,buf,1,&copy);
    VkMemoryBarrier host={INFO(MEMORY_BARRIER),.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT,.dstAccessMask=VK_ACCESS_HOST_READ_BIT};
    vkCmdPipelineBarrier(cb,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,1,&host,0,NULL,0,NULL);
    OK(vkEndCommandBuffer(cb));
    VkSubmitInfo submit={INFO(SUBMIT_INFO),.commandBufferCount=1,.pCommandBuffers=&cb};
    OK(vkQueueSubmit(q,1,&submit,VK_NULL_HANDLE));OK(vkQueueWaitIdle(q));
    void *ptr;OK(vkMapMemory(d,bm,0,VK_WHOLE_SIZE,0,&ptr));
    const uint32_t valid[4]={0x3f000000u,0x3e800000u,0x3f800000u,0x3f000000u};
    unsigned invalid=0,held_count=0;
    for(unsigned i=0;i<256*16;i++){
        const unsigned x=i%8;
        bool held=x==1||x==4||(hold_inf&&(x==2||x==3||x==5));
        held_count+=held;
        for(unsigned k=0;k<channels;k++){
            uint32_t expect=held?0x40000000u:valid[k];
            if(!held&&((x==2&&k==0)||(x==5&&k==3)))expect=0x7f800000u;
            if(!held&&x==3&&k==1)expect=0xff800000u;
            uint32_t got=((uint32_t *)ptr)[channels*i+k];
            if((got&0x7fffffffu)>=0x7f800000u)invalid++;
            assert(got==expect);
        }
    }
    printf("PASS FC148 FP32 256x16 hold_inf=%u invalid=%u held_pixels=%u\n",(unsigned)hold_inf,invalid,held_count);
    vkUnmapMemory(d,bm);vkDestroyCommandPool(d,pool,NULL);
    vkDestroyPipeline(d,pipe,NULL);vkDestroyPipelineLayout(d,layout,NULL);
    for(unsigned i=0;i<2;i++)vkDestroyShaderModule(d,stages[i].module,NULL);
    vkDestroyFramebuffer(d,fb,NULL);vkDestroyRenderPass(d,rp,NULL);
    vkDestroyImageView(d,view,NULL);vkDestroyImage(d,img,NULL);vkFreeMemory(d,im,NULL);
    vkDestroyBuffer(d,buf,NULL);vkFreeMemory(d,bm,NULL);
    return invalid;
}
int main(int argc,char **argv){
    assert(argc==2);
    if(!strcmp(argv[1],"prepare")){
        prepare(false,"fc148.nan.spv");prepare(true,"fc148.naninf.spv");return 0;
    }
    VkApplicationInfo app={INFO(APPLICATION_INFO),.apiVersion=VK_API_VERSION_1_1};
    VkInstanceCreateInfo ic={INFO(INSTANCE_CREATE_INFO),.pApplicationInfo=&app};
    VkInstance instance;OK(vkCreateInstance(&ic,NULL,&instance));
    VkPhysicalDevice pd;uint32_t count=1;OK(vkEnumeratePhysicalDevices(instance,&count,&pd));
    VkFormatProperties fp;vkGetPhysicalDeviceFormatProperties(pd,VK_FORMAT_R32G32B32A32_SFLOAT,&fp);
    const VkFormatFeatureFlags need=VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT|VK_FORMAT_FEATURE_TRANSFER_SRC_BIT|VK_FORMAT_FEATURE_TRANSFER_DST_BIT;
    if((fp.optimalTilingFeatures&need)!=need){
        printf("SKIP: physical device lacks FP32 color/transfer capabilities\n");
        vkDestroyInstance(instance,NULL);return 77;
    }
    const float priority=1;
    VkDeviceQueueCreateInfo qi={INFO(DEVICE_QUEUE_CREATE_INFO),.queueCount=1,.pQueuePriorities=&priority};
    VkDeviceCreateInfo di={INFO(DEVICE_CREATE_INFO),.queueCreateInfoCount=1,.pQueueCreateInfos=&qi};
    VkDevice d;OK(vkCreateDevice(pd,&di,NULL,&d));VkQueue q;vkGetDeviceQueue(d,0,0,&q);
    unsigned a=exercise(d,pd,q,false),b=exercise(d,pd,q,true);
    assert(a==1536&&b==0);
    printf("P94_FP32_AB=PASS invalid channels %u -> %u (synthetic; not FC grass rendered)\n",a,b);
    vkDestroyDevice(d,NULL);vkDestroyInstance(instance,NULL);
    return 0;
}
