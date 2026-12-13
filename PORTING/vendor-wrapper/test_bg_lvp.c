/* SPDX-License-Identifier: GPL-3.0-or-later
 * P62 (mc7_fc_bg_fill.h) run on a real Vulkan implementation (lavapipe in
 * CI): boxes drawn with the original and the patched vertex shader into a
 * 160x90 target, counting the covered columns of row 45 and rows of column
 * 80. A 16:9 picture fitted in 20:9 (x +-0.8 w, full height) must cover the
 * frame once patched, with w 1 or not, also half a pixel inside and with a
 * flipped viewport; a narrower panel, a box short of the frame's height, a
 * box outside the band, the full frame and 3D with vertex attributes must
 * stay as drawn.
 * P69 (118.40.123): the same shaders with the P69 band. The 113 menu's tilted
 * picture (sides at 0.7928 at the top, 0.8107 at the bottom, also with w
 * changing from top to bottom) must cover every column of the top, middle
 * and bottom rows once patched (P62 leaves it with its bars); a narrower
 * panel, a box outside the band, short of the frame's height or far beyond
 * it, the full frame and 3D with vertex attributes stay as drawn.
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
#include "mc7_nan_hold.h"
#include "mc7_nan_guard.h"
#include "mc7_nan_bits.h"
static bool hdr_readback,display_readback;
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
    VkPipeline p;
    if(display_readback)CK(mc7_uw_pipelines(dev,VK_NULL_HANDLE,1,&ci,NULL,&p));
    else CK(vkCreateGraphicsPipelines(dev,VK_NULL_HANDLE,1,&ci,NULL,&p));
    return p;
}
/* draw a quad: its top side x xt0..xt1 at y y0 and w wt, its bottom side xb0..xb1 at y1 and w wb (clip = ndc * w);
 * returns covered columns of rows 2, 45 and 87 and rows of column 80 */
static void draw4(VkPipeline p,int kind,float xt0,float xt1,float xb0,float xb1,float y0,float y1,float wt,float wb,bool flip,int cols[3],int *rows){
    float v[6][6];float c[6][3]={{xt0,y0,wt},{xt1,y0,wt},{xb1,y1,wb},{xt0,y0,wt},{xb1,y1,wb},{xb0,y1,wb}};
    for(int i=0;i<6;i++){const float wv=c[i][2];v[i][0]=c[i][0]*wv;v[i][1]=c[i][1]*wv;v[i][2]=0.5f*wv;v[i][3]=wv;v[i][4]=0;v[i][5]=0;}
    memcpy(vmap,v,sizeof v);
    float pcv[24];for(int i=0;i<6;i++)memcpy(pcv+4*i,v[i],16);
    float ident[16]={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    VkCommandBufferAllocateInfo ai={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,.commandPool=cp,.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY,.commandBufferCount=1};
    VkCommandBuffer cb;CK(vkAllocateCommandBuffers(dev,&ai,&cb));
    VkCommandBufferBeginInfo bi={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
    CK(vkBeginCommandBuffer(cb,&bi));
    VkClearValue cv={.color={{0,0,0,0}}};
    if(hdr_readback)for(int i=0;i<4;i++)cv.color.float32[i]=1;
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
    if(hdr_readback)return;
    const uint8_t *px=rmap;int nr=0;const int ry[3]={2,45,87};
    for(int k=0;k<3;k++){int nc=0;for(int x=0;x<W;x++)if(px[(ry[k]*W+x)*4]>128)nc++;cols[k]=nc;}
    for(int y=0;y<H;y++)if(px[(y*W+80)*4]>128)nr++;
    *rows=nr;
}
static void draw(VkPipeline p,int kind,float x0,float x1,float y0,float y1,float wv,bool flip,int *cols,int *rows){
    int c3[3];draw4(p,kind,x0,x1,x0,x1,y0,y1,wv,wv,flip,c3,rows);*cols=c3[1];
}
/* Reuse the quad and copy path to check actual HDR pixels. A clear of
 * one distinguishes discarding a fragment from replacing a channel. */
static int test_hdr_pixels(const char *vert,const char *frag,VkFormat fmt){
    unsigned lanes=fmt==VK_FORMAT_R16_SFLOAT?1:fmt==VK_FORMAT_R16G16_SFLOAT?2:fmt==VK_FORMAT_R16G16B16_SFLOAT?3:4;
    bool packed=fmt==VK_FORMAT_B10G11R11_UFLOAT_PACK32;
    size_t vn,fn,mn,bn;
    uint32_t *v=load(vert,&vn),*f=load(frag,&fn);
    unsigned checked,sites,rewrites;
    uint32_t *m=packed?mc7_nan_guard_ex(f,fn,&mn,&checked,true):
        mc7_nan_hold_lanes(f,fn,&mn,&checked,&sites,true,lanes);
    if(!m||checked!=1)return 1;
    uint32_t *b=mc7_nan_bits(m,mn,&bn,&rewrites);
    if(!b||rewrites!=2)return 1;
    fsm=mkmod(b,bn);
    VkPipeline pipe=mkpipe(mkmod(v,vn),S_2D);
    free(v);free(f);free(m);free(b);
    draw4(pipe,S_2D,-1,1,-1,1,-1,1,1,1,false,NULL,NULL);
    for(unsigned x=0;x<4;x++){
        if(packed){
            /* 4, 2 and 0.5 in unsigned 11/11/10 floats. Ignore alpha. */
            uint32_t want=(x==1?0:17u<<6)|(x==2?0:16u<<17)|(14u<<27);
            if(((uint32_t *)rmap)[x]!=want){
                printf("packed HDR x=%u got=%08x expected=%08x\n",x,((uint32_t *)rmap)[x],want);return 1;
            }
        }else{
            static const uint16_t finite[]={0x4400,0x4000,0x3800,0x4800};
            bool discard=x==1||(x==2&&lanes>=2)||(x==3&&lanes==4);
            for(unsigned k=0;k<lanes;k++){
                uint16_t want=discard?0x3c00:finite[k],got=((uint16_t *)rmap)[x*lanes+k];
                if(got!=want){printf("HDR x=%u lane=%u got=%04x expected=%04x\n",x,k,got,want);return 1;}
            }
        }
    }
    printf("HDR VkFormat=%d finite, NaN, +Inf, -Inf readback PASS\n",fmt);
    return 0;
}
/* The logical 160x90 frame is fitted to 200x90. A central object must
 * cover 64 * 1.25 = 80 columns, and a full-screen backdrop all 200. */
static int test_wide_pixels(const char *const names[3]){
    if(!mc7_uw_on()||!mc7_uw_ui_on())return 1;
    atomic_store(&mc7_uw_pipes_next,vkCreateGraphicsPipelines);
    for(int k=0;k<3;k++){
        size_t n=0,on=0;int cls=0;
        uint32_t *w=load(names[k],&n),*o=mc7_uw_vs(w,n,&on,&cls);
        if(!o||!cls)return 1;
        VkShaderModule vs=mkmod(o,on);mc7_uw_remember(vs,cls);
        VkPipeline normal=mkpipe(vs,k),wide=mc7_uw_twin(normal);
        mc7_uw_forget(vs);vkDestroyShaderModule(dev,vs,NULL);
        free(o);free(w);
        if(!wide)return 1;
        int c,r,h,hr;
        draw(normal,k,-.5f,.5f,-1,1,1,false,&c,&r);
        draw(wide,k,-.5f,.5f,-1,1,1,false,&h,&hr);
        printf("20:9 class %d, normal=%dx%d wide=%dx%d\n",cls,c,r,h,hr);
        if(c!=80||h!=64||r!=H||hr!=H)return 1;
        if(k==S_2D){
            draw(wide,k,-1,1,-1,1,1,false,&h,&hr);
            if(h!=W||hr!=H)return 1;
        }
        if(mc7_uw_pair_take(normal)!=wide)return 1;
        vkDestroyPipeline(dev,normal,NULL);vkDestroyPipeline(dev,wide,NULL);
    }
    puts("20:9 geometry, HUD and full-screen backdrop readback PASS");
    return 0;
}
int main(int argc,char **argv){
    (void)mc7_nan_guard;
    hdr_readback=argc==4;
    if(argc<4)return 2;
    VkFormat fmt=hdr_readback?(VkFormat)atoi(argv[3]):VK_FORMAT_R8G8B8A8_UNORM;
    bool half=hdr_readback&&strstr(argv[2],"half")!=NULL;
    setenv("PN_BUILD_ID","464512b32a94dd3b6517a5b5d711d0d0",1);setenv("DM_ASPECT_PLAN",mc7_fc_camera_plan,1);
    display_readback=argc==6&&!strcmp(argv[5],"wide");
    if(display_readback){
        unsetenv("DM_ASPECT_PLAN");unsetenv("PN_BUILD_ID");
        setenv("DM_TEMP","/t/01003D100E9C6000",1);
        setenv("DM_BUILD_COMMIT","8d8214e74b60",1);
    }
    if(!display_readback&&mc7_bg_on()!=1){printf("FAIL: P62 off\n");return 1;}
    VkApplicationInfo app={.sType=VK_STRUCTURE_TYPE_APPLICATION_INFO,.apiVersion=VK_API_VERSION_1_1};
    VkInstanceCreateInfo ici={.sType=VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,.pApplicationInfo=&app};
    VkInstance inst;CK(vkCreateInstance(&ici,NULL,&inst));
    uint32_t n=1;VkResult er=vkEnumeratePhysicalDevices(inst,&n,&pd);
    if((er!=VK_SUCCESS&&er!=VK_INCOMPLETE)||!n){printf("FAIL: no Vulkan device (%d)\n",er);return 1;}
    VkPhysicalDeviceProperties pp;vkGetPhysicalDeviceProperties(pd,&pp);printf("device: %s\n",pp.deviceName);
    float pr=1;VkDeviceQueueCreateInfo qci={.sType=VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,.queueFamilyIndex=0,.queueCount=1,.pQueuePriorities=&pr};
    qf=0;VkDeviceCreateInfo dci={.sType=VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,.queueCreateInfoCount=1,.pQueueCreateInfos=&qci};
    VkPhysicalDevice16BitStorageFeatures storage={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_16BIT_STORAGE_FEATURES};
    if(hdr_readback){
        VkFormatProperties caps;vkGetPhysicalDeviceFormatProperties(pd,fmt,&caps);
        if(!(caps.optimalTilingFeatures&VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT)){
            printf("SKIP no color attachment support for VkFormat=%d\n",fmt);
            return fmt==VK_FORMAT_R16G16B16_SFLOAT?0:1;
        }
        if(half){
            VkPhysicalDeviceFeatures2 f={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2,.pNext=&storage};
            vkGetPhysicalDeviceFeatures2(pd,&f);
            if(!storage.storageInputOutput16){puts("SKIP no storageInputOutput16");return 0;}
            dci.pNext=&storage;
        }
    }
    CK(vkCreateDevice(pd,&dci,NULL,&dev));vkGetDeviceQueue(dev,qf,0,&q);
    VkImageCreateInfo ii={.sType=VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,.imageType=VK_IMAGE_TYPE_2D,.format=fmt,.extent={W,H,1},
        .mipLevels=1,.arrayLayers=1,.samples=VK_SAMPLE_COUNT_1_BIT,.tiling=VK_IMAGE_TILING_OPTIMAL,
        .usage=VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT};
    CK(vkCreateImage(dev,&ii,NULL,&img));
    VkMemoryRequirements mr;vkGetImageMemoryRequirements(dev,img,&mr);
    VkMemoryAllocateInfo mai={.sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,.allocationSize=mr.size,.memoryTypeIndex=memtype(mr.memoryTypeBits,0)};
    VkDeviceMemory im;CK(vkAllocateMemory(dev,&mai,NULL,&im));CK(vkBindImageMemory(dev,img,im,0));
    VkImageViewCreateInfo vci={.sType=VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,.image=img,.viewType=VK_IMAGE_VIEW_TYPE_2D,.format=fmt,
        .subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1}};
    CK(vkCreateImageView(dev,&vci,NULL,&view));
    VkAttachmentDescription at={.format=fmt,.samples=VK_SAMPLE_COUNT_1_BIT,.loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR,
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
    VkDeviceMemory vm,rm;vb=mkbuf(4096,VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,&vm,&vmap);rb=mkbuf(W*H*8,VK_BUFFER_USAGE_TRANSFER_DST_BIT,&rm,&rmap);
    VkCommandPoolCreateInfo pci={.sType=VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,.queueFamilyIndex=qf};
    CK(vkCreateCommandPool(dev,&pci,NULL,&cp));
    if(hdr_readback)return test_hdr_pixels(argv[1],argv[2],fmt);
    size_t fn=0;uint32_t *fw=load(argv[4],&fn);fsm=mkmod(fw,fn);
    const char *names[3]={argv[1],argv[2],argv[3]};
    if(display_readback)return test_wide_pixels(names);
    VkPipeline po[3],pp2[3],p69[3];int cls[3],cls69[3];
    for(int k=0;k<3;k++){
        size_t wn=0,on=0,on69=0;uint32_t *w=load(names[k],&wn);
        uint32_t *o=mc7_bg_vs(w,wn,&on,&cls[k]);
        uint32_t *o69=mc7_bg_vs_ex(w,wn,&on69,&cls69[k],&mc7_bg_band_p69);
        po[k]=mkpipe(mkmod(w,wn),k);
        pp2[k]=o?mkpipe(mkmod(o,on),k):po[k];
        p69[k]=o69?mkpipe(mkmod(o69,on69),k):po[k];
        printf("%s: class %d (P69 %d)\n",names[k],cls[k],cls69[k]);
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
    if(cls69[S_2D]!=2||cls69[S_PULL]!=1||cls69[S_3D]!=0){printf("FAIL: P69 classes %d %d %d\n",cls69[0],cls69[1],cls69[2]);fails++;}
    /* P69: fill = every column of rows 2, 45 and 87 covered once patched; else the patched draw = the original */
    struct { const char *what;int kind;float xt,xb,y,wt,wb;bool flip,fill,p62_fills; } u[]={
        {"113 menu picture, tilted (top +-0.7928, bottom +-0.8107)",S_2D,0.7928f,0.8107f,1,1,1,false,true,false},
        {"same, viewport flipped",S_2D,0.7928f,0.8107f,1,1,1,true,true,false},
        {"same, pulled projected, w 2 at the top, 1.2 at the bottom",S_PULL,0.7928f,0.8107f,1,2,1.2f,false,true,false},
        {"same, pulled projected, w 1",S_PULL,0.7928f,0.8107f,1,1,1,false,true,false},
        {"tilted the other way (top +-0.82, bottom +-0.78)",S_2D,0.82f,0.78f,1,1,1,false,true,false},
        {"flat 16:9 picture (+-0.8)",S_2D,0.8f,0.8f,1,1,1,false,true,true},
        {"flat, its corners 1 % past the frame (y +-1.01)",S_PULL,0.8f,0.8f,1.01f,1,1,false,true,false},
        {"panel +-0.5, full height (stays)",S_2D,0.5f,0.5f,1,1,1,false,false,false},
        {"panel +-0.86, full height (outside the band: stays)",S_2D,0.86f,0.86f,1,1,1,false,false,false},
        {"panel +-0.76, full height (outside the band: stays)",S_PULL,0.76f,0.76f,1,1,1,false,false,false},
        {"box +-0.8, y +-0.9 (short of the frame: stays)",S_2D,0.8f,0.8f,0.9f,1,1,false,false,false},
        {"box +-0.8 reaching y +-1.2 (far past the frame: stays)",S_PULL,0.8f,0.8f,1.2f,1,1,false,false,false},
        {"full frame (stays)",S_2D,1,1,1,1,1,false,false,false},
        {"3D with attributes, tilted picture (stays)",S_3D,0.7928f,0.8107f,1,1,1,false,false,false},
    };
    for(size_t i=0;i<sizeof u/sizeof u[0];i++){
        int co[3],cp_[3],c62[3],ro,rp_,r62;
        draw4(po[u[i].kind],u[i].kind,-u[i].xt,u[i].xt,-u[i].xb,u[i].xb,-u[i].y,u[i].y,u[i].wt,u[i].wb,u[i].flip,co,&ro);
        draw4(p69[u[i].kind],u[i].kind,-u[i].xt,u[i].xt,-u[i].xb,u[i].xb,-u[i].y,u[i].y,u[i].wt,u[i].wb,u[i].flip,cp_,&rp_);
        draw4(pp2[u[i].kind],u[i].kind,-u[i].xt,u[i].xt,-u[i].xb,u[i].xb,-u[i].y,u[i].y,u[i].wt,u[i].wb,u[i].flip,c62,&r62);
        bool ok=ro==rp_;
        for(int k=0;k<3;k++)ok=ok&&(u[i].fill?cp_[k]==W&&co[k]<W:cp_[k]==co[k]);
        /* P62 (the 122 build) leaves a tilted picture with its bars */
        if(u[i].fill&&!u[i].p62_fills&&u[i].kind!=S_3D)ok=ok&&(c62[0]<W||c62[2]<W);
        if(!ok)fails++;
        printf("P69 %-58s original %3d/%3d/%3d, P62 %3d/%3d/%3d, P69 %3d/%3d/%3d cols, rows %d %d: %s\n",u[i].what,
               co[0],co[1],co[2],c62[0],c62[1],c62[2],cp_[0],cp_[1],cp_[2],ro,rp_,ok?"ok":"FAIL");
    }
    if(fails)printf("FAIL (%d)\n",fails);else printf("PASS\n");
    (void)mc7_uw_route;(void)mc7_uw_forget;(void)mc7_uw_remember;(void)mc7_uw_gate_module;(void)mc7_uw_vs;(void)mc7_uw_fs;(void)mc7_bg_note;
    (void)mc7_bg69_on;(void)mc7_bg69_put;(void)mc7_bg69_forget;(void)mc7_bg69_words;
    return fails?1:0;
}
