/* SPDX-License-Identifier: GPL-3.0-or-later
 * P62 (mc7_fc_bg_fill.h) run on a real Vulkan implementation (lavapipe in
 * CI): boxes drawn with the original and the patched vertex shader into a
 * 160x90 target, counting the covered columns of row 45 and rows of column
 * 80. A 16:9 picture fitted in 20:9 (x +-0.8 w, full height) must cover the
 * frame once patched, with w 1 or not, also half a pixel inside and with a
 * flipped viewport; a narrower panel, a box short of the frame's height, a
 * box outside the band, the full frame and 3D with vertex attributes must
 * stay as drawn.
 * argv: test_bg_2d.spv test_bg_pull.spv test_bg_3d.spv test_bg_frag.spv
 * (test_uw_2d.vert, test_bg_pull.vert, test_bg_3d.vert, test_bg.frag). */
#include <stdatomic.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <vulkan/vulkan_core.h>
#define LOGI(...) (printf(__VA_ARGS__),printf("\n"))
static bool nx_compat_mode(void){return true;}
static PFN_vkVoidFunction vendor_device_proc(VkDevice d,const char *n){(void)d;(void)n;return NULL;}
#include "mc7_p1_host.h"
#include "mc7_fc_bg_fill.h"
#define W 160
#define H 90
#define CK(x) do{VkResult r_=(x);if(r_){printf("FAIL %s = %d (line %d)\n",#x,r_,__LINE__);exit(1);}}while(0)
static VkDevice dev;static VkPhysicalDevice pd;static VkQueue q;static uint32_t qf;
static uint32_t *load(const char *p,size_t *n){
    FILE *f=fopen(p,"rb");if(!f){printf("cannot read %s\n",p);exit(2);}
    fseek(f,0,SEEK_END);long b=ftell(f);fseek(f,0,SEEK_SET);
    uint32_t *w=malloc((size_t)b);if(fread(w,1,(size_t)b,f)!=(size_t)b)exit(2);fclose(f);*n=(size_t)b/4;return w;
}
static uint32_t memtype(uint32_t bits,VkMemoryPropertyFlags want){
    VkPhysicalDeviceMemoryProperties mp;vkGetPhysicalDeviceMemoryProperties(pd,&mp);
    for(uint32_t i=0;i<mp.memoryTypeCount;i++)if((bits&(1u<<i))&&(mp.memoryTypes[i].propertyFlags&want)==want)return i;
    printf("no memory type\n");exit(1);
}
static VkBuffer mkbuf(VkDeviceSize sz,VkBufferUsageFlags u,VkDeviceMemory *m,void **map){
    VkBufferCreateInfo bi={.sType=VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,.size=sz,.usage=u};
    VkBuffer b;CK(vkCreateBuffer(dev,&bi,NULL,&b));
    VkMemoryRequirements r;vkGetBufferMemoryRequirements(dev,b,&r);
    VkMemoryAllocateInfo ai={.sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,.allocationSize=r.size,
        .memoryTypeIndex=memtype(r.memoryTypeBits,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)};
    CK(vkAllocateMemory(dev,&ai,NULL,m));CK(vkBindBufferMemory(dev,b,*m,0));CK(vkMapMemory(dev,*m,0,VK_WHOLE_SIZE,0,map));
    return b;
}
static VkImage img;static VkImageView view;static VkRenderPass rp;static VkFramebuffer fb;static VkPipelineLayout pl;
static VkBuffer vb,rb;static void *vmap,*rmap;static VkCommandPool cp;static VkShaderModule fsm;
enum { S_2D, S_PULL, S_3D };
static VkShaderModule mkmod(const uint32_t *w,size_t n){
    VkShaderModuleCreateInfo ci={.sType=VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,.codeSize=n*4,.pCode=w};
    VkShaderModule m;CK(vkCreateShaderModule(dev,&ci,NULL,&m));return m;
}
static VkPipeline mkpipe(VkShaderModule vs,int kind){
    VkPipelineShaderStageCreateInfo st[2]={{.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,.stage=VK_SHADER_STAGE_VERTEX_BIT,.module=vs,.pName="main"},
        {.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,.stage=VK_SHADER_STAGE_FRAGMENT_BIT,.module=fsm,.pName="main"}};
    VkVertexInputBindingDescription bd={0,24,VK_VERTEX_INPUT_RATE_VERTEX};
    VkVertexInputAttributeDescription ad[2]={{0,0,VK_FORMAT_R32G32B32A32_SFLOAT,0},{1,0,VK_FORMAT_R32G32_SFLOAT,16}};
    VkPipelineVertexInputStateCreateInfo vi={.sType=VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO,
        .vertexBindingDescriptionCount=kind==S_PULL?0:1,.pVertexBindingDescriptions=&bd,
        .vertexAttributeDescriptionCount=kind==S_2D?2:kind==S_3D?1:0,.pVertexAttributeDescriptions=ad};
    VkPipelineInputAssemblyStateCreateInfo ia={.sType=VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,.topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST};
    VkPipelineViewportStateCreateInfo vp={.sType=VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,.viewportCount=1,.scissorCount=1};
    VkPipelineRasterizationStateCreateInfo rs={.sType=VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,.polygonMode=VK_POLYGON_MODE_FILL,.cullMode=VK_CULL_MODE_NONE,.lineWidth=1.0f};
    VkPipelineMultisampleStateCreateInfo ms={.sType=VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,.rasterizationSamples=VK_SAMPLE_COUNT_1_BIT};
    VkPipelineColorBlendAttachmentState ba={.colorWriteMask=0xf};
    VkPipelineColorBlendStateCreateInfo cb={.sType=VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,.attachmentCount=1,.pAttachments=&ba};
    VkDynamicState dy[2]={VK_DYNAMIC_STATE_VIEWPORT,VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo ds={.sType=VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,.dynamicStateCount=2,.pDynamicStates=dy};
    VkGraphicsPipelineCreateInfo ci={.sType=VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,.stageCount=2,.pStages=st,.pVertexInputState=&vi,
        .pInputAssemblyState=&ia,.pViewportState=&vp,.pRasterizationState=&rs,.pMultisampleState=&ms,.pColorBlendState=&cb,.pDynamicState=&ds,
        .layout=pl,.renderPass=rp};
    VkPipeline p;CK(vkCreateGraphicsPipelines(dev,VK_NULL_HANDLE,1,&ci,NULL,&p));return p;
}
/* draw a box x0..x1, y0..y1 at w (clip = ndc * w); returns covered columns of row 45 and rows of column 80 */
static void draw(VkPipeline p,int kind,float x0,float x1,float y0,float y1,float wv,bool flip,int *cols,int *rows){
    float v[6][6];float c[6][2]={{x0,y0},{x1,y0},{x1,y1},{x0,y0},{x1,y1},{x0,y1}};
    for(int i=0;i<6;i++){v[i][0]=c[i][0]*wv;v[i][1]=c[i][1]*wv;v[i][2]=0.5f*wv;v[i][3]=wv;v[i][4]=0;v[i][5]=0;}
    memcpy(vmap,v,sizeof v);
    float pcv[24];for(int i=0;i<6;i++)memcpy(pcv+4*i,v[i],16);
    float ident[16]={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    VkCommandBufferAllocateInfo ai={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,.commandPool=cp,.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY,.commandBufferCount=1};
    VkCommandBuffer cb;CK(vkAllocateCommandBuffers(dev,&ai,&cb));
    VkCommandBufferBeginInfo bi={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
    CK(vkBeginCommandBuffer(cb,&bi));
    VkClearValue cv={.color={{0,0,0,0}}};
    VkRenderPassBeginInfo rbi={.sType=VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,.renderPass=rp,.framebuffer=fb,.renderArea={{0,0},{W,H}},.clearValueCount=1,.pClearValues=&cv};
    vkCmdBeginRenderPass(cb,&rbi,VK_SUBPASS_CONTENTS_INLINE);
    vkCmdBindPipeline(cb,VK_PIPELINE_BIND_POINT_GRAPHICS,p);
    VkViewport vpt=flip?(VkViewport){0,H,W,-H,0,1}:(VkViewport){0,0,W,H,0,1};
    VkRect2D sc={{0,0},{W,H}};
    vkCmdSetViewport(cb,0,1,&vpt);vkCmdSetScissor(cb,0,1,&sc);
    VkDeviceSize off=0;if(kind!=S_PULL)vkCmdBindVertexBuffers(cb,0,1,&vb,&off);
    if(kind==S_PULL)vkCmdPushConstants(cb,pl,VK_SHADER_STAGE_VERTEX_BIT,0,96,pcv);
    if(kind==S_3D)vkCmdPushConstants(cb,pl,VK_SHADER_STAGE_VERTEX_BIT,0,64,ident);
    vkCmdDraw(cb,6,1,0,0);
    vkCmdEndRenderPass(cb);
    VkBufferImageCopy bc={.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1},.imageExtent={W,H,1}};
    vkCmdCopyImageToBuffer(cb,img,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,rb,1,&bc);
    CK(vkEndCommandBuffer(cb));
    VkSubmitInfo si={.sType=VK_STRUCTURE_TYPE_SUBMIT_INFO,.commandBufferCount=1,.pCommandBuffers=&cb};
    CK(vkQueueSubmit(q,1,&si,VK_NULL_HANDLE));CK(vkQueueWaitIdle(q));
    vkFreeCommandBuffers(dev,cp,1,&cb);
    const uint8_t *px=rmap;int nc=0,nr=0;
    for(int x=0;x<W;x++)if(px[(45*W+x)*4]>128)nc++;
    for(int y=0;y<H;y++)if(px[(y*W+80)*4]>128)nr++;
    *cols=nc;*rows=nr;
}
int main(int argc,char **argv){
    if(argc<5)return 2;
    setenv("PN_BUILD_ID","464512b32a94dd3b6517a5b5d711d0d0",1);setenv("DM_ASPECT_PLAN",mc7_fc_camera_plan,1);
    setenv("DM_BUILD_COMMIT","663e598b3c93",1);   /* 118.40.116: P62 fill is 0.1.11-only */
    if(mc7_bg_on()!=1){printf("FAIL: P62 off\n");return 1;}
    VkApplicationInfo app={.sType=VK_STRUCTURE_TYPE_APPLICATION_INFO,.apiVersion=VK_API_VERSION_1_1};
    VkInstanceCreateInfo ici={.sType=VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,.pApplicationInfo=&app};
    VkInstance inst;CK(vkCreateInstance(&ici,NULL,&inst));
    uint32_t n=1;VkResult er=vkEnumeratePhysicalDevices(inst,&n,&pd);
    if((er!=VK_SUCCESS&&er!=VK_INCOMPLETE)||!n){printf("FAIL: no Vulkan device (%d)\n",er);return 1;}
    VkPhysicalDeviceProperties pp;vkGetPhysicalDeviceProperties(pd,&pp);printf("device: %s\n",pp.deviceName);
    float pr=1;VkDeviceQueueCreateInfo qci={.sType=VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,.queueFamilyIndex=0,.queueCount=1,.pQueuePriorities=&pr};
    qf=0;VkDeviceCreateInfo dci={.sType=VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,.queueCreateInfoCount=1,.pQueueCreateInfos=&qci};
    CK(vkCreateDevice(pd,&dci,NULL,&dev));vkGetDeviceQueue(dev,qf,0,&q);
    VkImageCreateInfo ii={.sType=VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,.imageType=VK_IMAGE_TYPE_2D,.format=VK_FORMAT_R8G8B8A8_UNORM,.extent={W,H,1},
        .mipLevels=1,.arrayLayers=1,.samples=VK_SAMPLE_COUNT_1_BIT,.tiling=VK_IMAGE_TILING_OPTIMAL,
        .usage=VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT};
    CK(vkCreateImage(dev,&ii,NULL,&img));
    VkMemoryRequirements mr;vkGetImageMemoryRequirements(dev,img,&mr);
    VkMemoryAllocateInfo mai={.sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,.allocationSize=mr.size,.memoryTypeIndex=memtype(mr.memoryTypeBits,0)};
    VkDeviceMemory im;CK(vkAllocateMemory(dev,&mai,NULL,&im));CK(vkBindImageMemory(dev,img,im,0));
    VkImageViewCreateInfo vci={.sType=VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,.image=img,.viewType=VK_IMAGE_VIEW_TYPE_2D,.format=VK_FORMAT_R8G8B8A8_UNORM,
        .subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1}};
    CK(vkCreateImageView(dev,&vci,NULL,&view));
    VkAttachmentDescription at={.format=VK_FORMAT_R8G8B8A8_UNORM,.samples=VK_SAMPLE_COUNT_1_BIT,.loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR,
        .storeOp=VK_ATTACHMENT_STORE_OP_STORE,.stencilLoadOp=VK_ATTACHMENT_LOAD_OP_DONT_CARE,.stencilStoreOp=VK_ATTACHMENT_STORE_OP_DONT_CARE,
        .initialLayout=VK_IMAGE_LAYOUT_UNDEFINED,.finalLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL};
    VkAttachmentReference ar={0,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkSubpassDescription sd={.pipelineBindPoint=VK_PIPELINE_BIND_POINT_GRAPHICS,.colorAttachmentCount=1,.pColorAttachments=&ar};
    VkSubpassDependency dep={0,VK_SUBPASS_EXTERNAL,VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,
        VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,VK_ACCESS_TRANSFER_READ_BIT,0};
    VkRenderPassCreateInfo rci={.sType=VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO,.attachmentCount=1,.pAttachments=&at,.subpassCount=1,.pSubpasses=&sd,
        .dependencyCount=1,.pDependencies=&dep};
    CK(vkCreateRenderPass(dev,&rci,NULL,&rp));
    VkFramebufferCreateInfo fci={.sType=VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO,.renderPass=rp,.attachmentCount=1,.pAttachments=&view,.width=W,.height=H,.layers=1};
    CK(vkCreateFramebuffer(dev,&fci,NULL,&fb));
    VkPushConstantRange pcr={VK_SHADER_STAGE_VERTEX_BIT,0,96};
    VkPipelineLayoutCreateInfo lci={.sType=VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,.pushConstantRangeCount=1,.pPushConstantRanges=&pcr};
    CK(vkCreatePipelineLayout(dev,&lci,NULL,&pl));
    VkDeviceMemory vm,rm;vb=mkbuf(4096,VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,&vm,&vmap);rb=mkbuf(W*H*4,VK_BUFFER_USAGE_TRANSFER_DST_BIT,&rm,&rmap);
    VkCommandPoolCreateInfo pci={.sType=VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,.queueFamilyIndex=qf};
    CK(vkCreateCommandPool(dev,&pci,NULL,&cp));
    size_t fn=0;uint32_t *fw=load(argv[4],&fn);fsm=mkmod(fw,fn);
    const char *names[3]={argv[1],argv[2],argv[3]};
    VkPipeline po[3],pp2[3];int cls[3];
    for(int k=0;k<3;k++){
        size_t wn=0,on=0;uint32_t *w=load(names[k],&wn);
        uint32_t *o=mc7_bg_vs(w,wn,&on,&cls[k]);
        po[k]=mkpipe(mkmod(w,wn),k);
        pp2[k]=o?mkpipe(mkmod(o,on),k):po[k];
        printf("%s: class %d\n",names[k],cls[k]);
    }
    struct { const char *what;int kind;float x0,x1,y0,y1,w;bool flip;int want_o,want_p; } t[]={
        {"2D picture fitted 16:9 in 20:9 (x +-0.8, full height)",S_2D,-0.8f,0.8f,-1,1,1,false,128,160},
        {"2D same, viewport flipped (negative height)",S_2D,-0.8f,0.8f,-1,1,1,true,128,160},
        {"2D same, half a pixel inside (x +-0.7984, y +-0.9978)",S_2D,-0.7984f,0.7984f,-0.9978f,0.9978f,1,false,128,160},
        {"2D panel x +-0.5, full height (stays)",S_2D,-0.5f,0.5f,-1,1,1,false,80,80},
        {"2D box x +-0.8, y +-0.9 (not full height: stays)",S_2D,-0.8f,0.8f,-0.9f,0.9f,1,false,128,128},
        {"2D box x +-0.81 (outside the band: stays)",S_2D,-0.81f,0.81f,-1,1,1,false,130,130},
        {"pulled projected, w 2 (FC 27 UI with w not 1)",S_PULL,-0.8f,0.8f,-1,1,2,false,128,160},
        {"pulled projected, w 1",S_PULL,-0.8f,0.8f,-1,1,1,false,128,160},
        {"pulled projected, w 0.37",S_PULL,-0.8f,0.8f,-1,1,0.37f,false,128,160},
        {"3D with attributes (left as drawn)",S_3D,-0.8f,0.8f,-1,1,1,false,128,128},
        {"2D full frame (stays)",S_2D,-1,1,-1,1,1,false,160,160},
    };
    int fails=0;
    for(size_t i=0;i<sizeof t/sizeof t[0];i++){
        int co,ro,cp_,rp_;
        draw(po[t[i].kind],t[i].kind,t[i].x0,t[i].x1,t[i].y0,t[i].y1,t[i].w,t[i].flip,&co,&ro);
        draw(pp2[t[i].kind],t[i].kind,t[i].x0,t[i].x1,t[i].y0,t[i].y1,t[i].w,t[i].flip,&cp_,&rp_);
        bool ok=co==t[i].want_o&&cp_==t[i].want_p&&ro==rp_;
        if(!ok)fails++;
        printf("%-58s original %3d cols %2d rows, patched %3d cols %2d rows: %s\n",t[i].what,co,ro,cp_,rp_,ok?"ok":"FAIL");
    }
    if(cls[S_2D]!=2||cls[S_PULL]!=1||cls[S_3D]!=0){printf("FAIL: classes %d %d %d\n",cls[0],cls[1],cls[2]);fails++;}
    if(fails)printf("FAIL (%d)\n",fails);else printf("PASS\n");
    (void)mc7_uw_route;(void)mc7_uw_forget;(void)mc7_uw_remember;(void)mc7_uw_gate_module;(void)mc7_uw_vs;(void)mc7_uw_fs;(void)mc7_bg_note;
    return fails?1:0;
}
