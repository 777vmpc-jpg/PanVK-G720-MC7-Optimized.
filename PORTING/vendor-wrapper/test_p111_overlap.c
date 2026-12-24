/* SPDX-License-Identifier: GPL-3.0-or-later
 * Test of mc7_p111_overlap.h (118.40.193) on a real Vulkan implementation (lavapipe in CI): a random run of what the host records (passes that end in its barrier,
 * draws whose vertex shader reads an image, writes memory or reads the texture pool, sets and pushed descriptors, pipelines made of libraries, queries, dispatches,
 * copies, clears, several command buffers a submission). Every byte of every image and buffer goes to a file: with and without P111 the two must be equal. Run with
 * synchronization validation, a vertex shader that reads what no barrier has made ready is a message.
 * argv: out-file seed classic(0/1) push(0/1) queries(0/1/2) and the SPIR-V of test_p111_draw.glsl: V 0..3, F 0..1, C. queries 2: also around draws that read what is owed. */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <stdarg.h>
#include <vulkan/vulkan.h>
#define CK(x) do{VkResult r_=(x);if(r_){printf("FAIL %s = %d (line %d)\n",#x,r_,__LINE__);exit(1);}}while(0)
#define CHECK(x) do{if(!(x)){printf("FAIL %s (line %d)\n",#x,__LINE__);exit(1);}}while(0)
static void LOGI(const char *f,...){if(getenv("T_LOG")){va_list a;va_start(a,f);vprintf(f,a);va_end(a);puts("");}}
static bool nx_compat_mode(void){return true;}
static bool p1_title(const char *t){return !strcmp(t,"/0100C49025D3E000");}
#include "mc7_p111_overlap.h"
enum { NC=6,ND=2,W=64,SLOTS=64,SLOT=256 };
static uint64_t rng;
static uint32_t rnd(uint32_t n){rng^=rng<<13;rng^=rng>>7;rng^=rng<<17;return (uint32_t)((rng>>20)%n);}
static VkDevice dev;static VkPhysicalDeviceMemoryProperties mp;
/* the driver below P111, counted */
static unsigned long n_wide,n_all,n_begin;
static PFN_vkCmdPipelineBarrier real_bar;static PFN_vkCmdBeginRendering real_br;static PFN_vkCmdBeginRenderPass real_brp;
static VKAPI_ATTR void VKAPI_CALL c_bar(VkCommandBuffer cb,VkPipelineStageFlags s,VkPipelineStageFlags d,VkDependencyFlags f,uint32_t nm,const VkMemoryBarrier *m,uint32_t nb,
    const VkBufferMemoryBarrier *b,uint32_t ni,const VkImageMemoryBarrier *i){n_all++;n_wide+=!!(d&VK_PIPELINE_STAGE_ALL_COMMANDS_BIT);real_bar(cb,s,d,f,nm,m,nb,b,ni,i);}
static VKAPI_ATTR void VKAPI_CALL c_br(VkCommandBuffer cb,const VkRenderingInfo *i){n_begin++;real_br(cb,i);}
static VKAPI_ATTR void VKAPI_CALL c_brp(VkCommandBuffer cb,const VkRenderPassBeginInfo *i,VkSubpassContents s){n_begin++;real_brp(cb,i,s);}
static PFN_vkVoidFunction get(const char *n){
    PFN_vkVoidFunction f=vkGetDeviceProcAddr(dev,n);CHECK(f);
    if(!strcmp(n,"vkCmdPipelineBarrier")){real_bar=(PFN_vkCmdPipelineBarrier)f;f=(PFN_vkVoidFunction)c_bar;}
    if(!strcmp(n,"vkCmdBeginRendering")){real_br=(PFN_vkCmdBeginRendering)f;f=(PFN_vkVoidFunction)c_br;}
    if(!strcmp(n,"vkCmdBeginRenderPass")){real_brp=(PFN_vkCmdBeginRenderPass)f;f=(PFN_vkVoidFunction)c_brp;}
    return p111_route(n,f);
}
#define FNS(X) X(vkCmdPipelineBarrier) X(vkCmdBeginRendering) X(vkCmdEndRendering) X(vkCmdBeginRenderPass) X(vkCmdEndRenderPass) X(vkCmdBindDescriptorSets) X(vkCmdBindPipeline) \
    X(vkCmdBeginQuery) X(vkCmdEndQuery) X(vkCmdDraw) X(vkCmdDrawIndexed) X(vkCmdDrawIndirect) X(vkCmdDispatch) X(vkBeginCommandBuffer) X(vkEndCommandBuffer) X(vkCreateImageView) \
    X(vkCreateDescriptorSetLayout) X(vkCreatePipelineLayout) X(vkAllocateDescriptorSets) X(vkUpdateDescriptorSets) X(vkCreateShaderModule) X(vkCreateGraphicsPipelines) X(vkCreateComputePipelines) \
    X(vkCreateRenderPass) X(vkDestroyRenderPass) X(vkCmdPushDescriptorSetKHR) X(vkCmdCopyImage) X(vkCmdClearColorImage) X(vkCmdResetQueryPool) X(vkCmdBindIndexBuffer) X(vkCmdCopyImageToBuffer)
#define D(n) static PFN_##n f_##n;
FNS(D)
static VkDeviceMemory mem_for(VkMemoryRequirements q,VkMemoryPropertyFlags want){
    for(uint32_t i=0;i<mp.memoryTypeCount;i++)if((q.memoryTypeBits>>i&1)&&(mp.memoryTypes[i].propertyFlags&want)==want){
        VkMemoryAllocateInfo a={.sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,.allocationSize=q.size,.memoryTypeIndex=i};VkDeviceMemory m;CK(vkAllocateMemory(dev,&a,NULL,&m));return m;}
    printf("FAIL no memory type\n");exit(1);
}
static VkBuffer buffer(VkDeviceSize n,uint8_t **p){
    VkBufferCreateInfo i={.sType=VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,.size=n,.usage=VK_BUFFER_USAGE_TRANSFER_SRC_BIT|VK_BUFFER_USAGE_TRANSFER_DST_BIT|VK_BUFFER_USAGE_STORAGE_BUFFER_BIT|
        VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT|VK_BUFFER_USAGE_INDEX_BUFFER_BIT|VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT};
    VkBuffer b;CK(vkCreateBuffer(dev,&i,NULL,&b));VkMemoryRequirements q;vkGetBufferMemoryRequirements(dev,b,&q);
    VkDeviceMemory m=mem_for(q,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);CK(vkBindBufferMemory(dev,b,m,0));
    CK(vkMapMemory(dev,m,0,VK_WHOLE_SIZE,0,(void **)p));memset(*p,0,n);return b;
}
static VkImage img[NC+ND];static VkImageView view[NC+ND];
static uint32_t *spv[7];static size_t spvn[7];
static VkShaderModule mod[7];
static VkDescriptorSetLayout dsl[4][2],dslc,dslp;static VkPipelineLayout pl[4][2],plc;
static VkPipeline pipe[4][2][2][2],pipec;      /* vertex kind, fragment kind, targets 1/2, depth */
static VkRenderPass rp[2][2][2];               /* targets, depth, clear */
static VkFramebuffer fb[2][2];
static VkDescriptorPool pool;static VkDescriptorSet poolset;
static VkBuffer ub,sb,ib,arg;static uint8_t *ubp,*sbp,*ibp,*argp;static uint32_t ubn;
static VkQueryPool qp;
static bool classic,push;static int queries;
static const VkFormat CF=VK_FORMAT_R8G8B8A8_UNORM,DF=VK_FORMAT_D32_SFLOAT;
static void files(char **a){for(int i=0;i<7;i++){FILE *f=fopen(a[i],"rb");CHECK(f);fseek(f,0,SEEK_END);spvn[i]=(size_t)ftell(f);rewind(f);spv[i]=malloc(spvn[i]);CHECK(fread(spv[i],1,spvn[i],f)==spvn[i]);fclose(f);
    VkShaderModuleCreateInfo c={.sType=VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,.codeSize=spvn[i],.pCode=spv[i]};CK(f_vkCreateShaderModule(dev,&c,NULL,&mod[i]));}}
static VkRenderPass make_rp(uint32_t n,bool d,bool clear){
    VkAttachmentDescription at[3];VkAttachmentReference r[2],dr={n,VK_IMAGE_LAYOUT_GENERAL};
    for(uint32_t i=0;i<n+d;i++){at[i]=(VkAttachmentDescription){0,i<n?CF:DF,1,clear?VK_ATTACHMENT_LOAD_OP_CLEAR:VK_ATTACHMENT_LOAD_OP_LOAD,VK_ATTACHMENT_STORE_OP_STORE,VK_ATTACHMENT_LOAD_OP_DONT_CARE,
        VK_ATTACHMENT_STORE_OP_DONT_CARE,VK_IMAGE_LAYOUT_GENERAL,VK_IMAGE_LAYOUT_GENERAL};if(i<n)r[i]=(VkAttachmentReference){i,VK_IMAGE_LAYOUT_GENERAL};}
    VkSubpassDescription sd={.colorAttachmentCount=n,.pColorAttachments=r,.pDepthStencilAttachment=d?&dr:NULL};
    VkRenderPassCreateInfo c={.sType=VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO,.attachmentCount=n+d,.pAttachments=at,.subpassCount=1,.pSubpasses=&sd};VkRenderPass o;CK(f_vkCreateRenderPass(dev,&c,NULL,&o));return o;
}
static VkPipeline make_pipe(int v,int f,uint32_t n,bool d,bool library){
    VkPipelineShaderStageCreateInfo st[2]={{.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,.stage=VK_SHADER_STAGE_VERTEX_BIT,.module=mod[v],.pName="main"},
        {.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,.stage=VK_SHADER_STAGE_FRAGMENT_BIT,.module=mod[4+f],.pName="main"}};
    VkShaderModuleCreateInfo in={.sType=VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,.codeSize=spvn[v],.pCode=spv[v]};
    if(rnd(2)&&library){st[0].module=VK_NULL_HANDLE;st[0].pNext=&in;}
    VkPipelineVertexInputStateCreateInfo vi={.sType=VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    VkPipelineInputAssemblyStateCreateInfo ia={.sType=VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,.topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP};
    VkViewport vp={0,0,W,W,0,1};VkRect2D sc={{0,0},{W,W}};
    VkPipelineViewportStateCreateInfo vs={.sType=VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,.viewportCount=1,.pViewports=&vp,.scissorCount=1,.pScissors=&sc};
    VkPipelineRasterizationStateCreateInfo rs={.sType=VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,.lineWidth=1};
    VkPipelineMultisampleStateCreateInfo ms={.sType=VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,.rasterizationSamples=1};
    VkPipelineDepthStencilStateCreateInfo ds={.sType=VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO,.depthTestEnable=d,.depthWriteEnable=d,.depthCompareOp=VK_COMPARE_OP_LESS_OR_EQUAL};
    VkPipelineColorBlendAttachmentState ba[2]={{.colorWriteMask=15},{.colorWriteMask=15}};
    VkPipelineColorBlendStateCreateInfo cb={.sType=VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,.attachmentCount=n,.pAttachments=ba};
    const VkFormat cf[2]={CF,CF};
    VkPipelineRenderingCreateInfo ri={.sType=VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO,.colorAttachmentCount=n,.pColorAttachmentFormats=cf,.depthAttachmentFormat=d?DF:VK_FORMAT_UNDEFINED};
    VkGraphicsPipelineCreateInfo c={.sType=VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,.pNext=classic?NULL:&ri,.stageCount=2,.pStages=st,.pVertexInputState=&vi,.pInputAssemblyState=&ia,.pViewportState=&vs,
        .pRasterizationState=&rs,.pMultisampleState=&ms,.pDepthStencilState=&ds,.pColorBlendState=&cb,.layout=pl[v][f],.renderPass=classic?rp[n-1][d][0]:VK_NULL_HANDLE};
    VkPipeline o;
    if(!library){CK(f_vkCreateGraphicsPipelines(dev,VK_NULL_HANDLE,1,&c,NULL,&o));return o;}
    VkPipeline part[4];
    for(int k=0;k<4;k++){
        VkGraphicsPipelineLibraryCreateInfoEXT gl={.sType=VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_LIBRARY_CREATE_INFO_EXT,.pNext=(void *)c.pNext,.flags=1u<<k};
        VkGraphicsPipelineCreateInfo q=c;q.pNext=&gl;q.flags=VK_PIPELINE_CREATE_LIBRARY_BIT_KHR;q.stageCount=k==1||k==2;q.pStages=k==2?st+1:st;
        if(k!=0){q.pVertexInputState=NULL;q.pInputAssemblyState=NULL;}
        if(k!=1){q.pViewportState=NULL;q.pRasterizationState=NULL;}
        if(k!=2)q.pDepthStencilState=NULL;
        if(k!=3)q.pColorBlendState=NULL;
        if(k!=3&&k!=2)q.pMultisampleState=NULL;
        CK(f_vkCreateGraphicsPipelines(dev,VK_NULL_HANDLE,1,&q,NULL,&part[k]));
    }
    VkPipelineLibraryCreateInfoKHR li={.sType=VK_STRUCTURE_TYPE_PIPELINE_LIBRARY_CREATE_INFO_KHR,.libraryCount=4,.pLibraries=part};
    VkGraphicsPipelineCreateInfo q={.sType=VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,.pNext=&li,.layout=pl[v][f]};
    CK(f_vkCreateGraphicsPipelines(dev,VK_NULL_HANDLE,1,&q,NULL,&o));return o;
}
static void barrier(VkCommandBuffer cb,VkPipelineStageFlags s,VkAccessFlags sa){   /* the host's: to everything */
    VkMemoryBarrier m={.sType=VK_STRUCTURE_TYPE_MEMORY_BARRIER,.srcAccessMask=sa,.dstAccessMask=VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT};
    f_vkCmdPipelineBarrier(cb,s,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,1,&m,0,NULL,0,NULL);
}
static void full(VkCommandBuffer cb){barrier(cb,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_ACCESS_MEMORY_WRITE_BIT);}
/* what a draw is given; the last pushes, for partial ones */
struct uni { float rect[4],col[4];uint32_t n[4]; };
static VkDescriptorImageInfo ii(int i){return (VkDescriptorImageInfo){VK_NULL_HANDLE,view[i],VK_IMAGE_LAYOUT_GENERAL};}
static struct { VkPipelineLayout l;int vimg,fimg,vs,fs; } last;
static void draw_state(VkCommandBuffer cb,int v,int f,uint32_t n,bool d,int vimg,int fimg,int vs,int fs,VkDescriptorSet *again){
    const uint32_t uo=(ubn++%4096)*256;struct uni u={.n={rnd(1000),rnd(16)}};
    u.rect[0]=(float)rnd(100)/64-1;u.rect[1]=(float)rnd(100)/64-1;u.rect[2]=u.rect[0]+(float)rnd(100)/64+.1f;u.rect[3]=u.rect[1]+(float)rnd(100)/64+.1f;
    for(int k=0;k<4;k++)u.col[k]=(float)rnd(256)/255;
    memcpy(ubp+uo,&u,sizeof u);
    VkDescriptorBufferInfo b0={ub,uo,256},b2={sb,(VkDeviceSize)vs*SLOT,SLOT},b7={sb,(VkDeviceSize)fs*SLOT,SLOT};VkDescriptorImageInfo i1=ii(vimg),i6=ii(fimg);
    VkWriteDescriptorSet w[5];uint32_t k=0;const VkPipelineLayout l=pl[v][f];
#define WR(b,t,pi,pb) w[k++]=(VkWriteDescriptorSet){VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,NULL,VK_NULL_HANDLE,b,0,1,t,pi,pb,NULL}
    const bool part=push&&last.l==l&&rnd(2);
    WR(0,VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,NULL,&b0);
    if(v==1&&!(part&&last.vimg==vimg))WR(1,VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,&i1,NULL);
    if(v==2&&!(part&&last.vs==vs))WR(2,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,NULL,&b2);
    if(!(part&&last.fimg==fimg))WR(256,VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,&i6,NULL);
    if(f==1&&!(part&&last.fs==fs))WR(257,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,NULL,&b7);
    const bool first=rnd(2);
    if(first)f_vkCmdBindPipeline(cb,VK_PIPELINE_BIND_POINT_GRAPHICS,pipe[v][f][n-1][d]);
    if(push){f_vkCmdPushDescriptorSetKHR(cb,VK_PIPELINE_BIND_POINT_GRAPHICS,l,0,k,w);last.l=l;last.vimg=vimg;last.fimg=fimg;last.vs=vs;last.fs=fs;}
    else{
        VkDescriptorSet s;VkDescriptorSetAllocateInfo a={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,.descriptorPool=pool,.descriptorSetCount=1,.pSetLayouts=&dsl[v][f]};
        CK(f_vkAllocateDescriptorSets(dev,&a,&s));for(uint32_t i=0;i<k;i++)w[i].dstSet=s;
        f_vkUpdateDescriptorSets(dev,k,w,0,NULL);f_vkCmdBindDescriptorSets(cb,VK_PIPELINE_BIND_POINT_GRAPHICS,l,0,1,&s,0,NULL);*again=s;
    }
    if(v==3)f_vkCmdBindDescriptorSets(cb,VK_PIPELINE_BIND_POINT_GRAPHICS,l,1,1,&poolset,0,NULL);
    if(!first)f_vkCmdBindPipeline(cb,VK_PIPELINE_BIND_POINT_GRAPHICS,pipe[v][f][n-1][d]);
}
static void draw(VkCommandBuffer cb){
    const uint32_t k=rnd(8);
    if(k<3)f_vkCmdDraw(cb,4,1,0,0);
    else if(k<7){f_vkCmdBindIndexBuffer(cb,ib,0,VK_INDEX_TYPE_UINT16);f_vkCmdDrawIndexed(cb,4,1,0,0,0);}
    else f_vkCmdDrawIndirect(cb,arg,0,1,16);
}
static int pick(uint32_t not,int n){int i;do i=(int)rnd((uint32_t)n);while(not>>i&1);return i;}
/* A few passes the run repeats, as a frame does: targets, depth, what the vertex shader reads. */
static struct { int a,b,d,v; } shape[6];
static uint32_t nq;
static void pass(VkCommandBuffer cb){
    const int q=(int)rnd(6),a=shape[q].a,b=shape[q].b,d=shape[q].d;const uint32_t n=b>=0?2:1;const bool clear=rnd(3)==0;
    const uint32_t mine=1u<<a|(b>=0?1u<<b:0);
    uint64_t written=0;bool wrote=false,asked=false;
    VkClearValue cv[3];for(int i=0;i<3;i++)cv[i]=(VkClearValue){.color={.float32={(float)rnd(256)/255,0,1,.5f}}};
    cv[n].depthStencil=(VkClearDepthStencilValue){1,0};
    const VkImageView at[3]={view[a],n>1?view[b]:view[NC+(d>0?d:0)],view[NC+(d>0?d:0)]};
    if(classic){
        VkRenderPassAttachmentBeginInfo ab={.sType=VK_STRUCTURE_TYPE_RENDER_PASS_ATTACHMENT_BEGIN_INFO,.attachmentCount=n+(d>=0),.pAttachments=at};
        VkRenderPassBeginInfo r={.sType=VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,.pNext=&ab,.renderPass=rp[n-1][d>=0][clear],.framebuffer=fb[n-1][d>=0],.renderArea={{0,0},{W,W}},.clearValueCount=n+(d>=0),.pClearValues=cv};
        f_vkCmdBeginRenderPass(cb,&r,VK_SUBPASS_CONTENTS_INLINE);
    }else{
        VkRenderingAttachmentInfo c[2],z={.sType=VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,.imageView=view[NC+(d>0?d:0)],.imageLayout=VK_IMAGE_LAYOUT_GENERAL,.loadOp=clear?VK_ATTACHMENT_LOAD_OP_CLEAR:VK_ATTACHMENT_LOAD_OP_LOAD,
            .storeOp=VK_ATTACHMENT_STORE_OP_STORE,.clearValue=cv[n]};
        for(uint32_t i=0;i<n;i++){c[i]=z;c[i].imageView=at[i];c[i].clearValue=cv[i];}
        VkRenderingInfo r={.sType=VK_STRUCTURE_TYPE_RENDERING_INFO,.renderArea={{0,0},{W,W}},.layerCount=1,.colorAttachmentCount=n,.pColorAttachments=c,.pDepthAttachment=d>=0?&z:NULL};
        f_vkCmdBeginRendering(cb,&r);
    }
    const uint32_t nd=1+rnd(4);bool open=false;VkDescriptorSet again=VK_NULL_HANDLE;
    for(uint32_t i=0;i<nd;i++){
        int v=rnd(3)?0:shape[q].v,f=(int)rnd(2);
        if(v==3&&(mine&1))v=0;                                         /* (the pool holds image 0) */
        if(queries&&!open&&rnd(3)==0&&nq<1024&&(queries==2||v==0||v==1)){
            /* the host's queries hold draws of all kinds; those of queries 1 none that has to wait, so nothing is late */
            if(queries==2||v==0){f_vkCmdBeginQuery(cb,qp,nq,0);open=true;}
        }
        if(open&&queries==1)v=0;
        int vs=0,fs=0;
        if(v==2){do vs=(int)rnd(SLOTS);while(written>>vs&1);written|=1ull<<vs;wrote=true;}
        if(f==1)do fs=(int)rnd(SLOTS);while(written>>fs&1);
        if(v==1||v==3)asked=true;
        draw_state(cb,v,f,n,d>=0,pick(mine,NC),pick(mine,NC),vs,fs,&again);
        draw(cb);
        if(!push&&v!=2&&rnd(4)==0)draw(cb);
        if(open&&rnd(2)){f_vkCmdEndQuery(cb,qp,nq++);open=false;}
    }
    (void)asked;
    if(open)f_vkCmdEndQuery(cb,qp,nq++);
    if(classic)f_vkCmdEndRenderPass(cb);else f_vkCmdEndRendering(cb);
    barrier(cb,VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT|(d>=0?VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT|VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT:0)|(wrote?VK_PIPELINE_STAGE_ALL_GRAPHICS_BIT:0),
        VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT|(d>=0?VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT:0)|(wrote?VK_ACCESS_SHADER_WRITE_BIT:0));
}
static void dispatch(VkCommandBuffer cb){
    const int s=(int)rnd(NC),t=pick(1u<<s,NC);const uint32_t uo=(ubn++%4096)*256;struct uni u={.col={.1f,.2f,(float)rnd(256)/255,.4f}};memcpy(ubp+uo,&u,sizeof u);
    VkDescriptorBufferInfo b0={ub,uo,256};VkDescriptorImageInfo i1=ii(s),i2=ii(t);VkDescriptorSet d;
    VkDescriptorSetAllocateInfo a={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,.descriptorPool=pool,.descriptorSetCount=1,.pSetLayouts=&dslc};CK(f_vkAllocateDescriptorSets(dev,&a,&d));
    VkWriteDescriptorSet w[3];uint32_t k=0;WR(0,VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,NULL,&b0);WR(1,VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,&i1,NULL);WR(2,VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,&i2,NULL);
    for(uint32_t i=0;i<k;i++)w[i].dstSet=d;
    f_vkUpdateDescriptorSets(dev,k,w,0,NULL);
    f_vkCmdBindPipeline(cb,VK_PIPELINE_BIND_POINT_COMPUTE,pipec);f_vkCmdBindDescriptorSets(cb,VK_PIPELINE_BIND_POINT_COMPUTE,plc,0,1,&d,0,NULL);
    f_vkCmdDispatch(cb,W/8,W/8,1);barrier(cb,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_ACCESS_SHADER_WRITE_BIT);
}
static const VkImageSubresourceLayers L0={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};static const VkImageSubresourceRange R0={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
static void other(VkCommandBuffer cb){
    switch(rnd(6)){
    case 0:case 1:dispatch(cb);break;
    case 2:{const int s=(int)rnd(NC),t=pick(1u<<s,NC);VkImageCopy c={L0,{0,0,0},L0,{8,8,0},{W-8,W-8,1}};f_vkCmdCopyImage(cb,img[s],VK_IMAGE_LAYOUT_GENERAL,img[t],VK_IMAGE_LAYOUT_GENERAL,1,&c);
        barrier(cb,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_ACCESS_TRANSFER_WRITE_BIT);break;}
    case 3:{VkClearColorValue v={.float32={.2f,(float)rnd(256)/255,.6f,1}};f_vkCmdClearColorImage(cb,img[rnd(NC)],VK_IMAGE_LAYOUT_GENERAL,&v,1,&R0);
        barrier(cb,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_ACCESS_TRANSFER_WRITE_BIT);break;}
    case 4:full(cb);break;
    default:{   /* what P110 records below P111 */
        VkMemoryBarrier m={.sType=VK_STRUCTURE_TYPE_MEMORY_BARRIER,.srcAccessMask=VK_ACCESS_MEMORY_WRITE_BIT,.dstAccessMask=VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT};
        c_bar(cb,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,1,&m,0,NULL,0,NULL);p111_covered(cb);}
    }
}
static VkInstance inst;
static void setup(char **files_){
    VkApplicationInfo ai={.sType=VK_STRUCTURE_TYPE_APPLICATION_INFO,.apiVersion=VK_API_VERSION_1_3};
    VkInstanceCreateInfo ic={.sType=VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,.pApplicationInfo=&ai};CK(vkCreateInstance(&ic,NULL,&inst));
    uint32_t n=1;VkPhysicalDevice pd;VkResult r=vkEnumeratePhysicalDevices(inst,&n,&pd);CHECK(n==1&&(r==VK_SUCCESS||r==VK_INCOMPLETE));vkGetPhysicalDeviceMemoryProperties(pd,&mp);
    float one=1;VkDeviceQueueCreateInfo qi={.sType=VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,.queueCount=1,.pQueuePriorities=&one};
    VkPhysicalDeviceGraphicsPipelineLibraryFeaturesEXT fg={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_GRAPHICS_PIPELINE_LIBRARY_FEATURES_EXT,.graphicsPipelineLibrary=VK_TRUE};
    VkPhysicalDeviceVulkan13Features f3={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES,.pNext=&fg,.dynamicRendering=VK_TRUE};
    VkPhysicalDeviceVulkan12Features f2={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES,.pNext=&f3,.imagelessFramebuffer=VK_TRUE};
    VkPhysicalDeviceFeatures2 f={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2,.pNext=&f2,.features={.vertexPipelineStoresAndAtomics=VK_TRUE}};
    const char *ext[]={"VK_KHR_push_descriptor","VK_KHR_pipeline_library","VK_EXT_graphics_pipeline_library"};
    VkDeviceCreateInfo dc={.sType=VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,.pNext=&f,.queueCreateInfoCount=1,.pQueueCreateInfos=&qi,.enabledExtensionCount=3,.ppEnabledExtensionNames=ext};
    CK(vkCreateDevice(pd,&dc,NULL,&dev));
#define G(n) f_##n=(PFN_##n)get(#n);
    FNS(G)
    files(files_);
    for(int i=0;i<NC+ND;i++){
        const VkImageUsageFlags u=i<NC?VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_STORAGE_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT:
            VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        VkImageCreateInfo c={.sType=VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,.imageType=VK_IMAGE_TYPE_2D,.format=i<NC?CF:DF,.extent={W,W,1},.mipLevels=1,.arrayLayers=1,.samples=1,.usage=u};
        CK(vkCreateImage(dev,&c,NULL,&img[i]));VkMemoryRequirements q;vkGetImageMemoryRequirements(dev,img[i],&q);CK(vkBindImageMemory(dev,img[i],mem_for(q,0),0));
        VkImageViewCreateInfo v={.sType=VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,.image=img[i],.viewType=VK_IMAGE_VIEW_TYPE_2D,.format=c.format,.subresourceRange={i<NC?VK_IMAGE_ASPECT_COLOR_BIT:VK_IMAGE_ASPECT_DEPTH_BIT,0,1,0,1}};
        CK(f_vkCreateImageView(dev,&v,NULL,&view[i]));
    }
    ub=buffer(4096*256,&ubp);sb=buffer(SLOTS*SLOT,&sbp);ib=buffer(16,&ibp);arg=buffer(16,&argp);
    static const uint16_t ix[4]={0,1,2,3};memcpy(ibp,ix,8);static const VkDrawIndirectCommand dr={4,1,0,0};memcpy(argp,&dr,16);
    VkDescriptorSetLayoutBinding pb={0,VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,1,VK_SHADER_STAGE_ALL,NULL};
    VkDescriptorSetLayoutCreateInfo lc={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,.bindingCount=1,.pBindings=&pb};CK(f_vkCreateDescriptorSetLayout(dev,&lc,NULL,&dslp));
    for(int v=0;v<4;v++)for(int k=0;k<2;k++){
        VkDescriptorSetLayoutBinding b[5];uint32_t m=0;b[m++]=(VkDescriptorSetLayoutBinding){0,VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,1,VK_SHADER_STAGE_VERTEX_BIT,NULL};
        if(v==1)b[m++]=(VkDescriptorSetLayoutBinding){1,VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,1,VK_SHADER_STAGE_VERTEX_BIT,NULL};
        if(v==2)b[m++]=(VkDescriptorSetLayoutBinding){2,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1,VK_SHADER_STAGE_VERTEX_BIT,NULL};
        b[m++]=(VkDescriptorSetLayoutBinding){256,VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,1,VK_SHADER_STAGE_FRAGMENT_BIT,NULL};
        if(k)b[m++]=(VkDescriptorSetLayoutBinding){257,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1,VK_SHADER_STAGE_FRAGMENT_BIT,NULL};
        lc.bindingCount=m;lc.pBindings=b;lc.flags=push?VK_DESCRIPTOR_SET_LAYOUT_CREATE_PUSH_DESCRIPTOR_BIT_KHR:0;CK(f_vkCreateDescriptorSetLayout(dev,&lc,NULL,&dsl[v][k]));
        const VkDescriptorSetLayout two[2]={dsl[v][k],dslp};VkPipelineLayoutCreateInfo p={.sType=VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,.setLayoutCount=v==3?2:1,.pSetLayouts=two};
        CK(f_vkCreatePipelineLayout(dev,&p,NULL,&pl[v][k]));
    }
    VkDescriptorSetLayoutBinding cb[3]={{0,VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,1,VK_SHADER_STAGE_COMPUTE_BIT,NULL},{1,VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,1,VK_SHADER_STAGE_COMPUTE_BIT,NULL},{2,VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,1,VK_SHADER_STAGE_COMPUTE_BIT,NULL}};
    lc.bindingCount=3;lc.pBindings=cb;lc.flags=0;CK(f_vkCreateDescriptorSetLayout(dev,&lc,NULL,&dslc));
    VkPipelineLayoutCreateInfo p={.sType=VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,.setLayoutCount=1,.pSetLayouts=&dslc};CK(f_vkCreatePipelineLayout(dev,&p,NULL,&plc));
    VkComputePipelineCreateInfo cc={.sType=VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO,.stage={.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,.stage=VK_SHADER_STAGE_COMPUTE_BIT,.module=mod[6],.pName="main"},.layout=plc};
    CK(f_vkCreateComputePipelines(dev,VK_NULL_HANDLE,1,&cc,NULL,&pipec));
    for(uint32_t a=1;a<3;a++)for(int d=0;d<2;d++){
        for(int c=0;c<2;c++)rp[a-1][d][c]=make_rp(a,d,c);
        VkFramebufferAttachmentImageInfo fi[3];const VkFormat ff[2]={CF,DF};
        for(uint32_t i=0;i<a+(uint32_t)d;i++)fi[i]=(VkFramebufferAttachmentImageInfo){VK_STRUCTURE_TYPE_FRAMEBUFFER_ATTACHMENT_IMAGE_INFO,NULL,0,i<a?0x1fu&~8u:0x23u,W,W,1,1,&ff[i>=a]};
        VkFramebufferAttachmentsCreateInfo fa={VK_STRUCTURE_TYPE_FRAMEBUFFER_ATTACHMENTS_CREATE_INFO,NULL,a+(uint32_t)d,fi};
        for(uint32_t i=0;i<a;i++)fi[i].usage=VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_STORAGE_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        VkFramebufferCreateInfo c={VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO,&fa,VK_FRAMEBUFFER_CREATE_IMAGELESS_BIT,rp[a-1][d][0],a+(uint32_t)d,NULL,W,W,1};CK(vkCreateFramebuffer(dev,&c,NULL,&fb[a-1][d]));
    }
    for(int v=0;v<4;v++)for(int k=0;k<2;k++)for(uint32_t a=1;a<3;a++)for(int d=0;d<2;d++)pipe[v][k][a-1][d]=make_pipe(v,k,a,d,(v+k+(int)a+d)%3==0);
    VkDescriptorPoolSize ps[4]={{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,8192},{VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,16384},{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,16384},{VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,8192}};
    VkDescriptorPoolCreateInfo pc={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,.maxSets=8192,.poolSizeCount=4,.pPoolSizes=ps};CK(vkCreateDescriptorPool(dev,&pc,NULL,&pool));
    VkDescriptorPool keep;pc.maxSets=1;CK(vkCreateDescriptorPool(dev,&pc,NULL,&keep));
    VkDescriptorSetAllocateInfo a={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,.descriptorPool=keep,.descriptorSetCount=1,.pSetLayouts=&dslp};CK(f_vkAllocateDescriptorSets(dev,&a,&poolset));
    VkDescriptorImageInfo i0=ii(0);VkWriteDescriptorSet w[1];uint32_t k=0;WR(0,VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,&i0,NULL);w[0].dstSet=poolset;f_vkUpdateDescriptorSets(dev,1,w,0,NULL);
    VkQueryPoolCreateInfo qc={.sType=VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO,.queryType=VK_QUERY_TYPE_OCCLUSION,.queryCount=1024};CK(vkCreateQueryPool(dev,&qc,NULL,&qp));
}
int main(int argc,char **argv){
    CHECK(argc==13);rng=strtoull(argv[2],NULL,0)*0x9e3779b97f4a7c15ull+1;classic=atoi(argv[3]);push=atoi(argv[4]);queries=atoi(argv[5]);
    setenv("DM_TEMP","/tmp",1);setvbuf(stdout,NULL,_IOLBF,0);
    setup(argv+6);
    for(int i=0;i<6;i++){shape[i].a=(int)rnd(NC);shape[i].b=rnd(2)?-1:pick(1u<<shape[i].a,NC);shape[i].d=(int)rnd(3)-1;shape[i].v=(int)rnd(4);}
    VkQueue queue;vkGetDeviceQueue(dev,0,0,&queue);
    VkCommandPoolCreateInfo pi={.sType=VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,.flags=VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT};VkCommandPool cp;CK(vkCreateCommandPool(dev,&pi,NULL,&cp));
    VkCommandBuffer cb[4];VkCommandBufferAllocateInfo ca={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,.commandPool=cp,.commandBufferCount=4};CK(vkAllocateCommandBuffers(dev,&ca,cb));
    VkCommandBufferBeginInfo bi={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
    uint8_t *out;const size_t each=W*W*4;VkBuffer rb=buffer(each*(NC+ND),&out);
    for(int frame=0;frame<12;frame++){
        const uint32_t ncb=1+rnd(4);
        for(uint32_t c=0;c<ncb;c++){
            CK(f_vkBeginCommandBuffer(cb[c],&bi));last.l=VK_NULL_HANDLE;
            if(!frame&&!c){
                VkImageMemoryBarrier b[NC+ND];
                for(int i=0;i<NC+ND;i++)b[i]=(VkImageMemoryBarrier){VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,NULL,0,VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_GENERAL,
                    VK_QUEUE_FAMILY_IGNORED,VK_QUEUE_FAMILY_IGNORED,img[i],{i<NC?VK_IMAGE_ASPECT_COLOR_BIT:VK_IMAGE_ASPECT_DEPTH_BIT,0,1,0,1}};
                f_vkCmdPipelineBarrier(cb[c],VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,0,NULL,0,NULL,NC+ND,b);
                f_vkCmdResetQueryPool(cb[c],qp,0,1024);
                VkClearColorValue v={.float32={.3f,.5f,.7f,1}};for(int i=0;i<NC;i++)f_vkCmdClearColorImage(cb[c],img[i],VK_IMAGE_LAYOUT_GENERAL,&v,1,&R0);
                VkClearDepthStencilValue z={1,0};const VkImageSubresourceRange rz={VK_IMAGE_ASPECT_DEPTH_BIT,0,1,0,1};
                for(int i=NC;i<NC+ND;i++)vkCmdClearDepthStencilImage(cb[c],img[i],VK_IMAGE_LAYOUT_GENERAL,&z,1,&rz);
                full(cb[c]);
            }
            const uint32_t ops=4+rnd(20);for(uint32_t i=0;i<ops;i++){if(rnd(5))pass(cb[c]);else other(cb[c]);}
            if(frame==11&&c==ncb-1){
                full(cb[c]);
                for(int i=0;i<NC+ND;i++){VkBufferImageCopy r={each*(VkDeviceSize)i,0,0,{i<NC?VK_IMAGE_ASPECT_COLOR_BIT:VK_IMAGE_ASPECT_DEPTH_BIT,0,0,1},{0,0,0},{W,W,1}};f_vkCmdCopyImageToBuffer(cb[c],img[i],VK_IMAGE_LAYOUT_GENERAL,rb,1,&r);}
                VkMemoryBarrier m={.sType=VK_STRUCTURE_TYPE_MEMORY_BARRIER,.srcAccessMask=VK_ACCESS_MEMORY_WRITE_BIT,.dstAccessMask=VK_ACCESS_HOST_READ_BIT};
                f_vkCmdPipelineBarrier(cb[c],VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,1,&m,0,NULL,0,NULL);
            }
            CK(f_vkEndCommandBuffer(cb[c]));
        }
        VkSubmitInfo si={.sType=VK_STRUCTURE_TYPE_SUBMIT_INFO,.commandBufferCount=ncb,.pCommandBuffers=cb};CK(vkQueueSubmit(queue,1,&si,VK_NULL_HANDLE));CK(vkQueueWaitIdle(queue));
        CK(vkResetDescriptorPool(dev,pool,0));
    }
    FILE *f=fopen(argv[1],"wb");CHECK(f&&fwrite(out,1,each*(NC+ND),f)==each*(NC+ND)&&fwrite(sbp,1,SLOTS*SLOT,f)==SLOTS*SLOT&&!fclose(f));
    printf("overlap %d: barriers %lu, to every stage %lu; passes begun %lu; narrowed %llu, at the end %llu, before a pass %llu, again %llu, late %llu\n",p111_on(),n_all,n_wide,n_begin,
        (unsigned long long)p111_narrowed,(unsigned long long)p111_ended,(unsigned long long)p111_first,(unsigned long long)p111_again,(unsigned long long)p111_late);
    CHECK(!p111_off);if(p111_on()){CHECK(p111_narrowed);if(queries!=2)CHECK(!p111_late);}else CHECK(!p111_narrowed);
    return 0;
}
