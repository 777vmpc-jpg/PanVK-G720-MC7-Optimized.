/* B19 synthetic RGBA16F 256x1 target, matching observed attachment format and flipped viewport. Tests P68 numerical behavior, NOT game shader or actual Mali. */
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>
#include <stdatomic.h>
#include <vulkan/vulkan.h>
#include "mc7_nan_keep.h"
#include "mc7_nan_hold.h"
#define CK(x) do{VkResult e=(x);if(e!=VK_SUCCESS){fprintf(stderr,"%s: %d\n",#x,e);exit(1);}}while(0)
#define REQUIRE(x) do{if(!(x)){fprintf(stderr,"failed: %s\n",#x);exit(1);}}while(0)
static uint32_t *readspv(const char *path,size_t *n){
    FILE *f=fopen(path,"rb");REQUIRE(f);REQUIRE(!fseek(f,0,SEEK_END));long z=ftell(f);
    REQUIRE(z>=20&&z%4==0);rewind(f);uint32_t *w=malloc((size_t)z);REQUIRE(w);
    REQUIRE(fread(w,1,(size_t)z,f)==(size_t)z);fclose(f);*n=(size_t)z/4;return w;
}
static uint32_t mt(VkPhysicalDevice p,uint32_t bits,VkMemoryPropertyFlags f){
    VkPhysicalDeviceMemoryProperties m;vkGetPhysicalDeviceMemoryProperties(p,&m);
    for(uint32_t i=0;i<m.memoryTypeCount;i++)if((bits&(1u<<i))&&(m.memoryTypes[i].propertyFlags&f)==f)return i;
    REQUIRE(false);return 0;
}
static VkShaderModule mod(VkDevice d,const uint32_t *w,size_t n){
    VkShaderModuleCreateInfo c={.sType=VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,.codeSize=n*4,.pCode=w};
    VkShaderModule m;CK(vkCreateShaderModule(d,&c,NULL,&m));return m;
}
int main(int argc,char **argv){
    REQUIRE(argc==4);
    size_t vn,fn,kn,hn;unsigned held=0,sites=0;struct mc7_nk_stats stats;
    uint32_t *v=readspv(argv[1],&vn),*f=readspv(argv[2],&fn);
    uint32_t *k=mc7_nk_apply(f,fn,&kn,&stats);REQUIRE(k);
    uint32_t *h=mc7_nan_hold(k,kn,&hn,&held,&sites);REQUIRE(h&&held==1&&sites==1);
    FILE *out=fopen(argv[3],"wb");REQUIRE(out);REQUIRE(fwrite(h,4,hn,out)==hn);REQUIRE(!fclose(out));
    VkApplicationInfo ai={.sType=VK_STRUCTURE_TYPE_APPLICATION_INFO,.apiVersion=VK_API_VERSION_1_2};
    VkInstanceCreateInfo ici={.sType=VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,.pApplicationInfo=&ai};
    VkInstance inst;CK(vkCreateInstance(&ici,NULL,&inst));uint32_t n=1;VkPhysicalDevice p;
    CK(vkEnumeratePhysicalDevices(inst,&n,&p));REQUIRE(n==1);
    VkPhysicalDeviceFloatControlsProperties fc={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FLOAT_CONTROLS_PROPERTIES};
    VkPhysicalDeviceProperties2 props={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2,.pNext=&fc};vkGetPhysicalDeviceProperties2(p,&props);
    REQUIRE(fc.shaderSignedZeroInfNanPreserveFloat32);
    uint32_t nq=0;vkGetPhysicalDeviceQueueFamilyProperties(p,&nq,NULL);REQUIRE(nq);
    VkQueueFamilyProperties *qprops=calloc(nq,sizeof *qprops);REQUIRE(qprops);
    vkGetPhysicalDeviceQueueFamilyProperties(p,&nq,qprops);uint32_t qi=0;
    while(qi<nq&&!(qprops[qi].queueFlags&VK_QUEUE_GRAPHICS_BIT))qi++;
    free(qprops);REQUIRE(qi<nq);
    float priority=1;VkDeviceQueueCreateInfo qci={.sType=VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,.queueFamilyIndex=qi,.queueCount=1,.pQueuePriorities=&priority};
    VkDeviceCreateInfo dci={.sType=VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,.queueCreateInfoCount=1,.pQueueCreateInfos=&qci};
    VkDevice d;CK(vkCreateDevice(p,&dci,NULL,&d));VkQueue q;vkGetDeviceQueue(d,qi,0,&q);
    VkImageCreateInfo ii={.sType=VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,.imageType=VK_IMAGE_TYPE_2D,.format=VK_FORMAT_R16G16B16A16_SFLOAT,.extent={256,1,1},.mipLevels=1,.arrayLayers=1,.samples=VK_SAMPLE_COUNT_1_BIT,.tiling=VK_IMAGE_TILING_OPTIMAL,.usage=VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT};
    VkImage im;CK(vkCreateImage(d,&ii,NULL,&im));VkMemoryRequirements req;vkGetImageMemoryRequirements(d,im,&req);
    VkMemoryAllocateInfo ma={.sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,.allocationSize=req.size,.memoryTypeIndex=mt(p,req.memoryTypeBits,0)};
    VkDeviceMemory mi;CK(vkAllocateMemory(d,&ma,NULL,&mi));CK(vkBindImageMemory(d,im,mi,0));
    VkImageViewCreateInfo vi={.sType=VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,.image=im,.viewType=VK_IMAGE_VIEW_TYPE_2D,.format=VK_FORMAT_R16G16B16A16_SFLOAT,.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1}};
    VkImageView view;CK(vkCreateImageView(d,&vi,NULL,&view));
    VkBufferCreateInfo bi={.sType=VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,.size=2048,.usage=VK_BUFFER_USAGE_TRANSFER_DST_BIT};
    VkBuffer buf;CK(vkCreateBuffer(d,&bi,NULL,&buf));vkGetBufferMemoryRequirements(d,buf,&req);
    ma.allocationSize=req.size;ma.memoryTypeIndex=mt(p,req.memoryTypeBits,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    VkDeviceMemory mb;CK(vkAllocateMemory(d,&ma,NULL,&mb));CK(vkBindBufferMemory(d,buf,mb,0));
    void *map;CK(vkMapMemory(d,mb,0,VK_WHOLE_SIZE,0,&map));
    VkAttachmentDescription at={.format=VK_FORMAT_R16G16B16A16_SFLOAT,.samples=VK_SAMPLE_COUNT_1_BIT,.loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR,.storeOp=VK_ATTACHMENT_STORE_OP_STORE,.stencilLoadOp=VK_ATTACHMENT_LOAD_OP_DONT_CARE,.stencilStoreOp=VK_ATTACHMENT_STORE_OP_DONT_CARE,.initialLayout=VK_IMAGE_LAYOUT_UNDEFINED,.finalLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL};
    VkAttachmentReference ar={0,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkSubpassDescription sub={.pipelineBindPoint=VK_PIPELINE_BIND_POINT_GRAPHICS,.colorAttachmentCount=1,.pColorAttachments=&ar};
    VkSubpassDependency dep={0,VK_SUBPASS_EXTERNAL,VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,VK_ACCESS_TRANSFER_READ_BIT,0};
    VkRenderPassCreateInfo ri={.sType=VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO,.attachmentCount=1,.pAttachments=&at,.subpassCount=1,.pSubpasses=&sub,.dependencyCount=1,.pDependencies=&dep};
    VkRenderPass rp;CK(vkCreateRenderPass(d,&ri,NULL,&rp));
    VkFramebufferCreateInfo fi={.sType=VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO,.renderPass=rp,.attachmentCount=1,.pAttachments=&view,.width=256,.height=1,.layers=1};
    VkFramebuffer fb;CK(vkCreateFramebuffer(d,&fi,NULL,&fb));
    VkPipelineLayoutCreateInfo li={.sType=VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};VkPipelineLayout pl;CK(vkCreatePipelineLayout(d,&li,NULL,&pl));
    VkShaderModule vs=mod(d,v,vn),fs[2]={mod(d,k,kn),mod(d,h,hn)};free(v);free(f);free(k);free(h);
    VkPipelineShaderStageCreateInfo stages[2]={{.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,.stage=VK_SHADER_STAGE_VERTEX_BIT,.module=vs,.pName="main"},{.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,.stage=VK_SHADER_STAGE_FRAGMENT_BIT,.pName="main"}};
    VkPipelineVertexInputStateCreateInfo vin={.sType=VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    VkPipelineInputAssemblyStateCreateInfo ia2={.sType=VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,.topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST};
    VkViewport vp={0,1,256,-1,0,1};VkRect2D sc={{0,0},{256,1}};
    VkPipelineViewportStateCreateInfo vps={.sType=VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,.viewportCount=1,.pViewports=&vp,.scissorCount=1,.pScissors=&sc};
    VkPipelineRasterizationStateCreateInfo rs={.sType=VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,.polygonMode=VK_POLYGON_MODE_FILL,.cullMode=VK_CULL_MODE_NONE,.lineWidth=1};
    VkPipelineMultisampleStateCreateInfo ms={.sType=VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,.rasterizationSamples=VK_SAMPLE_COUNT_1_BIT};
    VkPipelineColorBlendAttachmentState ba={.colorWriteMask=VK_COLOR_COMPONENT_R_BIT|VK_COLOR_COMPONENT_G_BIT|VK_COLOR_COMPONENT_B_BIT|VK_COLOR_COMPONENT_A_BIT};
    VkPipelineColorBlendStateCreateInfo bs={.sType=VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,.attachmentCount=1,.pAttachments=&ba};
    VkGraphicsPipelineCreateInfo pi={.sType=VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,.stageCount=2,.pStages=stages,.pVertexInputState=&vin,.pInputAssemblyState=&ia2,.pViewportState=&vps,.pRasterizationState=&rs,.pMultisampleState=&ms,.pColorBlendState=&bs,.layout=pl,.renderPass=rp};
    VkCommandPoolCreateInfo pci={.sType=VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,.queueFamilyIndex=qi};
    VkCommandPool pool;CK(vkCreateCommandPool(d,&pci,NULL,&pool));
    for(unsigned pass=0;pass<2;pass++){
        stages[1].module=fs[pass];VkPipeline pipeline;CK(vkCreateGraphicsPipelines(d,VK_NULL_HANDLE,1,&pi,NULL,&pipeline));
        VkCommandBufferAllocateInfo ca={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,.commandPool=pool,.commandBufferCount=1};
        VkCommandBuffer cb;CK(vkAllocateCommandBuffers(d,&ca,&cb));
        VkCommandBufferBeginInfo cbbi={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
        CK(vkBeginCommandBuffer(cb,&cbbi));VkClearValue clear={.color={{0.75f,0,0,0}}};
        VkRenderPassBeginInfo rb={.sType=VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,.renderPass=rp,.framebuffer=fb,.renderArea={{0,0},{256,1}},.clearValueCount=1,.pClearValues=&clear};
        vkCmdBeginRenderPass(cb,&rb,VK_SUBPASS_CONTENTS_INLINE);vkCmdBindPipeline(cb,VK_PIPELINE_BIND_POINT_GRAPHICS,pipeline);
        vkCmdDraw(cb,3,1,0,0);vkCmdEndRenderPass(cb);
        VkBufferImageCopy copy={.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1},.imageExtent={256,1,1}};
        vkCmdCopyImageToBuffer(cb,im,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,buf,1,&copy);
        VkMemoryBarrier bar={.sType=VK_STRUCTURE_TYPE_MEMORY_BARRIER,.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT,.dstAccessMask=VK_ACCESS_HOST_READ_BIT};
        vkCmdPipelineBarrier(cb,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,1,&bar,0,NULL,0,NULL);
        CK(vkEndCommandBuffer(cb));VkSubmitInfo si={.sType=VK_STRUCTURE_TYPE_SUBMIT_INFO,.commandBufferCount=1,.pCommandBuffers=&cb};
        CK(vkQueueSubmit(q,1,&si,VK_NULL_HANDLE));CK(vkQueueWaitIdle(q));
        const uint16_t *px=map;
        for(unsigned x=0;x<256;x++){
            const uint16_t *z=px+4*x;
            /* First 128 pixels are legitimate HDR/negative finite values.
             * Next 128 contain NaN in R, while GBA are ordinary finite.
             * A discarded invocation retains all four clear components. */
            bool ok=x<128?(z[0]==0x4000u&&z[1]==0xb800u&&z[2]==0x3800u&&z[3]==0x3c00u):
                pass?(z[0]==0x3a00u&&z[1]==0&&z[2]==0&&z[3]==0):
                ((z[0]&0x7c00u)==0x7c00u&&(z[0]&0x03ffu)&&z[1]==0xb800u&&z[2]==0x3800u&&z[3]==0x3c00u);
            if(!ok){fprintf(stderr,"RGBA16F pass %u pixel %u = %04x %04x %04x %04x\n",pass,x,z[0],z[1],z[2],z[3]);return 1;}
        }
        printf("RGBA16F 256x1 flipped viewport pass %u: 128 HDR finite pixels preserved; 128 %s PASS\n",pass,pass?"held pixels":"NaN pixels");
        vkFreeCommandBuffers(d,pool,1,&cb);vkDestroyPipeline(d,pipeline,NULL);
    }
    vkDestroyCommandPool(d,pool,NULL);vkDestroyShaderModule(d,vs,NULL);vkDestroyShaderModule(d,fs[0],NULL);vkDestroyShaderModule(d,fs[1],NULL);
    vkDestroyPipelineLayout(d,pl,NULL);vkDestroyFramebuffer(d,fb,NULL);vkDestroyRenderPass(d,rp,NULL);vkDestroyImageView(d,view,NULL);vkDestroyImage(d,im,NULL);vkFreeMemory(d,mi,NULL);
    vkUnmapMemory(d,mb);vkDestroyBuffer(d,buf,NULL);vkFreeMemory(d,mb,NULL);vkDestroyDevice(d,NULL);vkDestroyInstance(inst,NULL);return 0;
}
