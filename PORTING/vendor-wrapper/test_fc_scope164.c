/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <vulkan/vulkan.h>
#include <stdio.h>
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>

#define OK(call) assert((call)==VK_SUCCESS)
#define INFO(x) .sType=VK_STRUCTURE_TYPE_##x
static uint32_t *read_spv(const char *name,size_t *n){
    FILE *fp=fopen(name,"rb");assert(fp);
    assert(!fseek(fp,0,SEEK_END));long len=ftell(fp);assert(len>=20&&!(len%4));rewind(fp);
    uint32_t *p=malloc((size_t)len);assert(p&&fread(p,1,(size_t)len,fp)==(size_t)len);
    *n=(size_t)len/4;fclose(fp);return p;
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
static void exercise(VkDevice d,VkPhysicalDevice pd,VkQueue q,unsigned mode){
    const bool restore=mode!=0;
    const VkFormat fmt=VK_FORMAT_R8G8B8A8_UNORM;
    const VkImageSubresourceRange range={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
    const VkRect2D area={{0,0},{256,2}},exposure={{0,0},{256,1}};
    VkImageCreateInfo ic={INFO(IMAGE_CREATE_INFO),.imageType=VK_IMAGE_TYPE_2D,.format=fmt,
        .extent={256,2,1},.mipLevels=1,.arrayLayers=1,.samples=VK_SAMPLE_COUNT_1_BIT,
        .usage=VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT};
    VkImage img;OK(vkCreateImage(d,&ic,NULL,&img));
    VkMemoryRequirements req;vkGetImageMemoryRequirements(d,img,&req);
    VkDeviceMemory im=allocate(d,pd,req,0);OK(vkBindImageMemory(d,img,im,0));
    VkImageViewCreateInfo iv={INFO(IMAGE_VIEW_CREATE_INFO),.image=img,.viewType=VK_IMAGE_VIEW_TYPE_2D,.format=fmt,.subresourceRange=range};
    VkImageView view;OK(vkCreateImageView(d,&iv,NULL,&view));
    VkBufferCreateInfo bc={INFO(BUFFER_CREATE_INFO),.size=256*2*4,.usage=VK_BUFFER_USAGE_TRANSFER_DST_BIT};
    VkBuffer buf;OK(vkCreateBuffer(d,&bc,NULL,&buf));vkGetBufferMemoryRequirements(d,buf,&req);
    VkDeviceMemory bm=allocate(d,pd,req,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    OK(vkBindBufferMemory(d,buf,bm,0));
    VkAttachmentDescription att={.format=fmt,.samples=VK_SAMPLE_COUNT_1_BIT,.loadOp=VK_ATTACHMENT_LOAD_OP_LOAD,
        .storeOp=VK_ATTACHMENT_STORE_OP_STORE,.initialLayout=VK_IMAGE_LAYOUT_GENERAL,.finalLayout=VK_IMAGE_LAYOUT_GENERAL};
    VkAttachmentReference ref={0,VK_IMAGE_LAYOUT_GENERAL};
    VkSubpassDescription sp={.pipelineBindPoint=VK_PIPELINE_BIND_POINT_GRAPHICS,.colorAttachmentCount=1,.pColorAttachments=&ref};
    VkRenderPassCreateInfo rc={INFO(RENDER_PASS_CREATE_INFO),.attachmentCount=1,.pAttachments=&att,.subpassCount=1,.pSubpasses=&sp};
    VkRenderPass rp;OK(vkCreateRenderPass(d,&rc,NULL,&rp));
    VkFramebufferCreateInfo fc={INFO(FRAMEBUFFER_CREATE_INFO),.renderPass=rp,.attachmentCount=1,.pAttachments=&view,.width=256,.height=2,.layers=1};
    VkFramebuffer fb;OK(vkCreateFramebuffer(d,&fc,NULL,&fb));
    VkPipelineLayoutCreateInfo lc={INFO(PIPELINE_LAYOUT_CREATE_INFO)};
    VkPipelineLayout layout;OK(vkCreatePipelineLayout(d,&lc,NULL,&layout));
    VkPipelineShaderStageCreateInfo stages[]={
        {INFO(PIPELINE_SHADER_STAGE_CREATE_INFO),.stage=VK_SHADER_STAGE_VERTEX_BIT,.module=module(d,"scope.vert.spv"),.pName="main"},
        {INFO(PIPELINE_SHADER_STAGE_CREATE_INFO),.stage=VK_SHADER_STAGE_FRAGMENT_BIT,.module=module(d,"scope.frag.spv"),.pName="main"}};
    VkPipelineVertexInputStateCreateInfo vi={INFO(PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO)};
    VkPipelineInputAssemblyStateCreateInfo ia={INFO(PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO),.topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST};
    VkViewport vp={0,0,256,2,0,1};
    VkPipelineViewportStateCreateInfo vs={INFO(PIPELINE_VIEWPORT_STATE_CREATE_INFO),.viewportCount=1,.pViewports=&vp,.scissorCount=1,.pScissors=&area};
    VkPipelineRasterizationStateCreateInfo rs={INFO(PIPELINE_RASTERIZATION_STATE_CREATE_INFO),.lineWidth=1.0f};
    VkPipelineMultisampleStateCreateInfo ms={INFO(PIPELINE_MULTISAMPLE_STATE_CREATE_INFO),.rasterizationSamples=VK_SAMPLE_COUNT_1_BIT};
    VkPipelineColorBlendAttachmentState blend={.colorWriteMask=15};
    VkPipelineColorBlendStateCreateInfo bs={INFO(PIPELINE_COLOR_BLEND_STATE_CREATE_INFO),.attachmentCount=1,.pAttachments=&blend};
    VkDynamicState dyn=VK_DYNAMIC_STATE_SCISSOR;VkPipelineDynamicStateCreateInfo ds={INFO(PIPELINE_DYNAMIC_STATE_CREATE_INFO),.dynamicStateCount=1,.pDynamicStates=&dyn};
    VkGraphicsPipelineCreateInfo ci={INFO(GRAPHICS_PIPELINE_CREATE_INFO),.stageCount=2,.pStages=stages,.pVertexInputState=&vi,
        .pInputAssemblyState=&ia,.pViewportState=&vs,.pRasterizationState=&rs,.pMultisampleState=&ms,
        .pColorBlendState=&bs,.pDynamicState=&ds,.layout=layout,.renderPass=rp};
    uint32_t sc=0;VkSpecializationMapEntry map={0,0,sizeof(sc)};
    VkSpecializationInfo spec={1,&map,sizeof(sc),&sc};stages[1].pSpecializationInfo=&spec;
    VkPipeline original,twin;OK(vkCreateGraphicsPipelines(d,VK_NULL_HANDLE,1,&ci,NULL,&original));
    sc=1;OK(vkCreateGraphicsPipelines(d,VK_NULL_HANDLE,1,&ci,NULL,&twin));
    VkCommandPoolCreateInfo pc={INFO(COMMAND_POOL_CREATE_INFO)};
    VkCommandPool pool;OK(vkCreateCommandPool(d,&pc,NULL,&pool));
    VkCommandBufferAllocateInfo ca={INFO(COMMAND_BUFFER_ALLOCATE_INFO),.commandPool=pool,.commandBufferCount=1};
    VkCommandBuffer cb;OK(vkAllocateCommandBuffers(d,&ca,&cb));
    VkCommandBufferBeginInfo begin={INFO(COMMAND_BUFFER_BEGIN_INFO)};
    OK(vkBeginCommandBuffer(cb,&begin));
    VkImageMemoryBarrier b={INFO(IMAGE_MEMORY_BARRIER),.image=img,.subresourceRange=range,.newLayout=VK_IMAGE_LAYOUT_GENERAL,
        .srcQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED,.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED,.dstAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT};
    vkCmdPipelineBarrier(cb,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,NULL,0,NULL,1,&b);
    VkClearColorValue old={.float32={0,0,0,1}};
    vkCmdClearColorImage(cb,img,VK_IMAGE_LAYOUT_GENERAL,&old,1,&range);
    b.oldLayout=VK_IMAGE_LAYOUT_GENERAL;b.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
    b.dstAccessMask=VK_ACCESS_COLOR_ATTACHMENT_READ_BIT|VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    vkCmdPipelineBarrier(cb,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,0,0,NULL,0,NULL,1,&b);
    VkRenderPassBeginInfo ri={INFO(RENDER_PASS_BEGIN_INFO),.renderPass=rp,.framebuffer=fb,.renderArea=exposure};
    if(mode>=2)vkCmdBindPipeline(cb,VK_PIPELINE_BIND_POINT_GRAPHICS,original);
    vkCmdBeginRenderPass(cb,&ri,VK_SUBPASS_CONTENTS_INLINE);
    /* 148/166 keep the existing bind (mode 2). 165 additionally
     * selects the twin at begin even though host did not bind (3). */
    if(mode!=2)vkCmdBindPipeline(cb,VK_PIPELINE_BIND_POINT_GRAPHICS,twin);
    vkCmdSetScissor(cb,0,1,&exposure);vkCmdDraw(cb,3,1,0,0);vkCmdEndRenderPass(cb);
    b.srcAccessMask=VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;b.dstAccessMask=VK_ACCESS_COLOR_ATTACHMENT_READ_BIT|VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    vkCmdPipelineBarrier(cb,VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,0,0,NULL,0,NULL,1,&b);
    if(restore)vkCmdBindPipeline(cb,VK_PIPELINE_BIND_POINT_GRAPHICS,original);
    VkRect2D next=mode>=2?(VkRect2D){{0,1},{256,1}}:area;
    ri.renderArea=next;
    vkCmdBeginRenderPass(cb,&ri,VK_SUBPASS_CONTENTS_INLINE);
    /* Second pass intentionally omits a host bind, as b208 may do. */
    vkCmdSetScissor(cb,0,1,&next);vkCmdDraw(cb,3,1,0,0);vkCmdEndRenderPass(cb);
    b.srcAccessMask=VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;b.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
    vkCmdPipelineBarrier(cb,VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,NULL,0,NULL,1,&b);
    VkBufferImageCopy copy={.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1},.imageExtent={256,2,1}};
    vkCmdCopyImageToBuffer(cb,img,VK_IMAGE_LAYOUT_GENERAL,buf,1,&copy);
    VkMemoryBarrier host={INFO(MEMORY_BARRIER),.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT,.dstAccessMask=VK_ACCESS_HOST_READ_BIT};
    vkCmdPipelineBarrier(cb,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,1,&host,0,NULL,0,NULL);
    OK(vkEndCommandBuffer(cb));
    VkSubmitInfo submit={INFO(SUBMIT_INFO),.commandBufferCount=1,.pCommandBuffers=&cb};
    OK(vkQueueSubmit(q,1,&submit,VK_NULL_HANDLE));OK(vkQueueWaitIdle(q));
    void *ptr;OK(vkMapMemory(d,bm,0,VK_WHOLE_SIZE,0,&ptr));
    uint8_t *pix=ptr;unsigned red=0,green=0;
    for(unsigned i=0;i<512;i++){
        red+=pix[4*i]==255&&pix[4*i+1]==0;
        green+=pix[4*i]==0&&pix[4*i+1]==255;
    }
    printf("FC_PIPELINE_SCOPE restore=%u red=%u green=%u of 512\n",restore,red,green);
    if(mode==3)assert(red==256&&green==256);
    else assert(restore?green==512:red==512);
    if(mode>=2)printf("FC148_PREBOUND mode=%u red=%u green=%u (no game draw capture)\n",mode,red,green);
    vkUnmapMemory(d,bm);vkDestroyCommandPool(d,pool,NULL);
    vkDestroyPipeline(d,original,NULL);vkDestroyPipeline(d,twin,NULL);vkDestroyPipelineLayout(d,layout,NULL);
    for(unsigned i=0;i<2;i++)vkDestroyShaderModule(d,stages[i].module,NULL);
    vkDestroyFramebuffer(d,fb,NULL);vkDestroyRenderPass(d,rp,NULL);
    vkDestroyImageView(d,view,NULL);vkDestroyImage(d,img,NULL);vkFreeMemory(d,im,NULL);
    vkDestroyBuffer(d,buf,NULL);vkFreeMemory(d,bm,NULL);

}
int main(void){
    VkApplicationInfo app={INFO(APPLICATION_INFO),.apiVersion=VK_API_VERSION_1_1};
    VkInstanceCreateInfo ic={INFO(INSTANCE_CREATE_INFO),.pApplicationInfo=&app};
    VkInstance instance;OK(vkCreateInstance(&ic,NULL,&instance));
    VkPhysicalDevice pd;uint32_t count=1;OK(vkEnumeratePhysicalDevices(instance,&count,&pd));
    const float priority=1;
    VkDeviceQueueCreateInfo qi={INFO(DEVICE_QUEUE_CREATE_INFO),.queueCount=1,.pQueuePriorities=&priority};
    VkDeviceCreateInfo di={INFO(DEVICE_CREATE_INFO),.queueCreateInfoCount=1,.pQueueCreateInfos=&qi};
    VkDevice d;OK(vkCreateDevice(pd,&di,NULL,&d));VkQueue q;vkGetDeviceQueue(d,0,0,&q);
    VkPhysicalDeviceProperties props;vkGetPhysicalDeviceProperties(pd,&props);printf("GPU=%s driver=%x\n",props.deviceName,props.driverVersion);
    exercise(d,pd,q,0);exercise(d,pd,q,1);exercise(d,pd,q,2);exercise(d,pd,q,3);
    puts("PASS physical Vulkan pipeline persistence: original restored on pass exit");
    vkDestroyDevice(d,NULL);vkDestroyInstance(instance,NULL);return 0;
}
