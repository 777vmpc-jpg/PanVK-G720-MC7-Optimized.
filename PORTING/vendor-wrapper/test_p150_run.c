/* SPDX-License-Identifier: GPL-3.0-or-later
 * P150 (118.40.213). argv: vertex.spv pixel.spv patched.spv. The numbers that reach the driver, with functions that only write them down; then on a real device (lavapipe) a leaning post
 * drawn into the shadow map and looked up: with the game's own map the patched words give the same picture bit for bit, with the larger one a truer post at the same place. */
#include <assert.h>
#include <math.h>
#include <stdio.h>
static char said[16][256];static int nsaid;
#define P150_LOG(...) (void)(nsaid<16&&snprintf(said[nsaid++],256,__VA_ARGS__))
#include "mc7_p150_shadow_size.h"
#define CK(x) do{const VkResult r_=(x);if(r_){printf("line %d: %d\n",__LINE__,r_);exit(1);}}while(0)
/* ---- written down */
static VkImageCreateInfo m_ic;static VkFramebufferCreateInfo m_fc[4];static uint32_t m_fw[4];static int nfb,ndfb,nrun;static VkRenderPassBeginInfo m_b;static VkRenderingInfo m_r;
static VkViewport m_v;static VkRect2D m_s;static VkClearRect m_c;static VkImageCopy m_i;static VkImageBlit m_l;static uint32_t m_n;static uintptr_t next_=0x100;static bool full_;
static VKAPI_ATTR VkResult VKAPI_CALL f_ci(VkDevice d,const VkImageCreateInfo *c,const VkAllocationCallbacks *a,VkImage *o){(void)d;(void)a;m_ic=*c;if(full_&&c->extent.width>1024)return VK_ERROR_OUT_OF_DEVICE_MEMORY;*o=(VkImage)next_++;return VK_SUCCESS;}
static VKAPI_ATTR void VKAPI_CALL f_di(VkDevice d,VkImage i,const VkAllocationCallbacks *a){(void)d;(void)i;(void)a;}
static VKAPI_ATTR VkResult VKAPI_CALL f_cv(VkDevice d,const VkImageViewCreateInfo *c,const VkAllocationCallbacks *a,VkImageView *o){(void)d;(void)c;(void)a;*o=(VkImageView)next_++;return VK_SUCCESS;}
static VKAPI_ATTR void VKAPI_CALL f_dv(VkDevice d,VkImageView i,const VkAllocationCallbacks *a){(void)d;(void)i;(void)a;}
static VKAPI_ATTR VkResult VKAPI_CALL f_cf(VkDevice d,const VkFramebufferCreateInfo *c,const VkAllocationCallbacks *a,VkFramebuffer *o){(void)d;(void)a;const VkFramebufferAttachmentsCreateInfo *n=c->pNext;m_fw[nfb&3]=n?n->pAttachmentImageInfos->width:0;m_fc[nfb++&3]=*c;*o=(VkFramebuffer)next_++;return VK_SUCCESS;}
static VKAPI_ATTR void VKAPI_CALL f_df(VkDevice d,VkFramebuffer i,const VkAllocationCallbacks *a){(void)d;(void)i;(void)a;ndfb++;}
static VKAPI_ATTR void VKAPI_CALL f_b(VkCommandBuffer c,const VkRenderPassBeginInfo *b,VkSubpassContents s){(void)c;(void)s;m_b=*b;}
static VKAPI_ATTR void VKAPI_CALL f_e(VkCommandBuffer c){(void)c;}
static VKAPI_ATTR void VKAPI_CALL f_br(VkCommandBuffer c,const VkRenderingInfo *b){(void)c;m_r=*b;}
static VKAPI_ATTR void VKAPI_CALL f_v(VkCommandBuffer c,uint32_t f,uint32_t n,const VkViewport *v){(void)c;(void)f;m_v=v[n-1];nrun++;}
static VKAPI_ATTR void VKAPI_CALL f_s(VkCommandBuffer c,uint32_t f,uint32_t n,const VkRect2D *v){(void)c;(void)f;m_s=v[n-1];nrun++;}
static VKAPI_ATTR void VKAPI_CALL f_ca(VkCommandBuffer c,uint32_t n,const VkClearAttachment *a,uint32_t k,const VkClearRect *r){(void)c;(void)n;(void)a;m_n+=k;m_c=r[k-1];}
static VKAPI_ATTR void VKAPI_CALL f_co(VkCommandBuffer c,VkImage s,VkImageLayout sl,VkImage t,VkImageLayout tl,uint32_t n,const VkImageCopy *r){(void)c;(void)s;(void)sl;(void)t;(void)tl;m_n+=n;m_i=r[n-1];}
static VKAPI_ATTR void VKAPI_CALL f_bl(VkCommandBuffer c,VkImage s,VkImageLayout sl,VkImage t,VkImageLayout tl,uint32_t n,const VkImageBlit *r,VkFilter f){(void)c;(void)s;(void)sl;(void)t;(void)tl;(void)f;m_n+=n;m_l=r[n-1];}
#define RECT(r,X,Y,W,H) assert((r).offset.x==(X)&&(r).offset.y==(Y)&&(r).extent.width==(W)&&(r).extent.height==(H))
static void written(void){
#define R(n,f) const PFN_##n n##_=(PFN_##n)p150_route(#n,(PFN_vkVoidFunction)f,true);assert((PFN_vkVoidFunction)n##_!=(PFN_vkVoidFunction)f)
 assert(p150_route("vkCreateImage",(PFN_vkVoidFunction)f_ci,false)==(PFN_vkVoidFunction)f_ci&&!p150_route("vkCreateImage",NULL,true)&&p150_route("vkCmdDraw",(PFN_vkVoidFunction)f_ci,true)==(PFN_vkVoidFunction)f_ci);
 R(vkCreateImage,f_ci);R(vkDestroyImage,f_di);R(vkCreateImageView,f_cv);R(vkDestroyImageView,f_dv);R(vkCreateFramebuffer,f_cf);R(vkDestroyFramebuffer,f_df);R(vkCmdBeginRenderPass,f_b);R(vkCmdEndRenderPass,f_e);
 R(vkCmdSetViewport,f_v);R(vkCmdSetScissor,f_s);R(vkCmdClearAttachments,f_ca);R(vkCmdCopyImage,f_co);R(vkCmdBlitImage,f_bl);R(vkCmdBeginRendering,f_br);R(vkCmdEndRendering,f_e);
 const VkDevice d=NULL;const VkCommandBuffer cb=(VkCommandBuffer)(uintptr_t)0x10,other=(VkCommandBuffer)(uintptr_t)0x20;
 VkImageCreateInfo c={.sType=VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,.imageType=VK_IMAGE_TYPE_2D,.format=VK_FORMAT_D16_UNORM,.extent={1024,1024,1},.mipLevels=1,.arrayLayers=2,.samples=1,.usage=VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT|VK_IMAGE_USAGE_SAMPLED_BIT};
 VkImage big,small,twin;vkCreateImage_(d,&c,NULL,&big);assert(m_ic.extent.width==1536&&m_ic.extent.height==1536&&m_ic.arrayLayers==2&&nsaid==1);vkCreateImage_(d,&c,NULL,&twin);
 /* everything else as the host has it */
 VkImageCreateInfo o[8];for(int i=0;i<8;i++)o[i]=c;o[0].format=VK_FORMAT_D32_SFLOAT;o[1].extent.width=2048;o[2].mipLevels=2;o[3].samples=4;o[4].usage=VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;o[5].usage=VK_IMAGE_USAGE_SAMPLED_BIT;o[6].flags=VK_IMAGE_CREATE_ALIAS_BIT;o[7].extent.height=512;
 for(int i=0;i<8;i++){vkCreateImage_(d,o+i,NULL,&small);assert(m_ic.extent.width==o[i].extent.width&&m_ic.extent.height==o[i].extent.height);}
 VkImage poor;full_=true;CK(vkCreateImage_(d,&c,NULL,&poor));full_=false;assert(m_ic.extent.width==1024&&!p150_get(&p150_images,P150_H(poor)));   /* no memory for it: the game's own */
 VkImageViewCreateInfo vc={.image=big};VkImageView bv,sv,tv;vkCreateImageView_(d,&vc,NULL,&bv);vc.image=small;vkCreateImageView_(d,&vc,NULL,&sv);vc.image=twin;vkCreateImageView_(d,&vc,NULL,&tv);
 /* a framebuffer that names its image only at the pass: two are made, and which is taken depends on the image */
 VkFramebufferAttachmentImageInfo ai={.usage=c.usage,.width=1024,.height=1024,.layerCount=1};VkFramebufferAttachmentsCreateInfo an={.sType=VK_STRUCTURE_TYPE_FRAMEBUFFER_ATTACHMENTS_CREATE_INFO,.attachmentImageInfoCount=1,.pAttachmentImageInfos=&ai};
 VkFramebufferCreateInfo fc={.sType=VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO,.pNext=&an,.flags=VK_FRAMEBUFFER_CREATE_IMAGELESS_BIT,.attachmentCount=1,.width=1024,.height=1024,.layers=1};VkFramebuffer fb,wide,named;
 vkCreateFramebuffer_(d,&fc,NULL,&fb);assert(nfb==2&&m_fc[0].width==1024&&m_fw[0]==1024&&m_fc[1].width==1536&&m_fc[1].height==1536&&m_fw[1]==1536);
 fc.width=2048;ai.width=2048;vkCreateFramebuffer_(d,&fc,NULL,&wide);assert(nfb==3);
 fc=(VkFramebufferCreateInfo){.sType=VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO,.attachmentCount=1,.pAttachments=&bv,.width=1024,.height=1024,.layers=1};vkCreateFramebuffer_(d,&fc,NULL,&named);assert(nfb==4&&m_fc[3].width==1536);
 VkRenderPassAttachmentBeginInfo ba={.sType=VK_STRUCTURE_TYPE_RENDER_PASS_ATTACHMENT_BEGIN_INFO,.attachmentCount=1,.pAttachments=&bv};VkRenderPassBeginInfo b={.sType=VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,.pNext=&ba,.framebuffer=fb,.renderArea={{0,0},{1024,1024}}};
 const VkViewport v0={0,1024,1024,-1024,0,1};const VkRect2D s0={{0,0},{1024,1024}};const VkClearAttachment ca={.aspectMask=VK_IMAGE_ASPECT_DEPTH_BIT};
 vkCmdSetViewport_(cb,0,1,&v0);vkCmdSetScissor_(cb,0,1,&s0);RECT(m_s,0,0,1024,1024);
 vkCmdBeginRenderPass_(cb,&b,VK_SUBPASS_CONTENTS_INLINE);assert(m_b.framebuffer!=fb);RECT(m_b.renderArea,0,0,1536,1536);RECT(m_s,0,0,1536,1536);assert(m_v.y==1536&&m_v.width==1536&&m_v.height==-1536&&m_v.maxDepth==1);
 const VkRect2D s1={{11,3},{101,7}};vkCmdSetScissor_(cb,0,1,&s1);RECT(m_s,16,4,152,11);   /* 16.5 to 168, 4.5 to 15: nothing of it left out */
 const VkViewport v1={512,0,512,512,0,1};vkCmdSetViewport_(cb,0,1,&v1);assert(m_v.x==768&&m_v.width==768);const VkRect2D all={{0,0},{INT32_MAX,INT32_MAX}};vkCmdSetScissor_(cb,0,1,&all);RECT(m_s,0,0,INT32_MAX,INT32_MAX);vkCmdSetScissor_(cb,0,1,&s1);
 VkClearRect cr[70];for(int i=0;i<70;i++)cr[i]=(VkClearRect){{{i,0},{2,1024}},0,1};m_n=0;vkCmdClearAttachments_(cb,1,&ca,70,cr);assert(m_n==70);RECT(m_c.rect,103,0,4,1536);
 vkCmdSetScissor_(other,0,1,&s1);RECT(m_s,11,3,101,7);vkCmdSetViewport_(cb,0,1,&v1);vkCmdSetScissor_(cb,0,1,&s1);   /* (one recorder at a time; another command buffer is outside) */
 vkCmdBeginRenderPass_(cb,&b,VK_SUBPASS_CONTENTS_INLINE);vkCmdSetViewport_(cb,0,1,&v1);vkCmdSetScissor_(cb,0,1,&s1);RECT(m_s,16,4,152,11);
 vkCmdEndRenderPass_(cb);RECT(m_s,11,3,101,7);assert(m_v.x==512&&m_v.width==512);
 /* the same framebuffer with an image of the game's size; another size; the image named beforehand; dynamic rendering */
 ba.pAttachments=&sv;nrun=0;vkCmdBeginRenderPass_(cb,&b,VK_SUBPASS_CONTENTS_INLINE);assert(m_b.framebuffer==fb&&!nrun);RECT(m_b.renderArea,0,0,1024,1024);vkCmdSetScissor_(cb,0,1,&s1);RECT(m_s,11,3,101,7);vkCmdEndRenderPass_(cb);assert(nrun==1);
 ba.pAttachments=&bv;b.framebuffer=wide;vkCmdBeginRenderPass_(cb,&b,VK_SUBPASS_CONTENTS_INLINE);assert(m_b.framebuffer==wide);vkCmdEndRenderPass_(cb);
 VkRenderingAttachmentInfo ra={.imageView=tv};VkRenderingInfo ri={.renderArea={{0,0},{1024,1024}},.pDepthAttachment=&ra};vkCmdBeginRendering_(cb,&ri);RECT(m_r.renderArea,0,0,1536,1536);RECT(m_s,16,4,152,11);vkCmdEndRendering_(cb);RECT(m_s,11,3,101,7);
 ra.imageView=sv;vkCmdBeginRendering_(cb,&ri);RECT(m_r.renderArea,0,0,1024,1024);vkCmdEndRendering_(cb);ra.imageView=tv;ri.colorAttachmentCount=1;vkCmdBeginRendering_(cb,&ri);RECT(m_r.renderArea,0,0,1024,1024);vkCmdEndRendering_(cb);
 /* copies and blits */
 VkImageCopy ic={.extent={1024,1024,1}};vkCmdCopyImage_(cb,big,1,twin,1,1,&ic);assert(m_i.extent.width==1536&&m_i.extent.height==1536&&m_i.extent.depth==1);
 ic.srcOffset.x=ic.dstOffset.x=1023;ic.extent.width=1;vkCmdCopyImage_(cb,big,1,twin,1,1,&ic);assert(m_i.srcOffset.x==1534&&m_i.extent.width==2&&m_i.dstOffset.x==1534);
 nsaid=0;ic.extent.width=5;vkCmdCopyImage_(cb,small,1,big,1,1,&ic);assert(m_i.extent.width==5&&nsaid==1);
 VkImageBlit bl={.srcOffsets={{0,0,0},{1024,1024,1}},.dstOffsets={{0,0,0},{256,256,1}}};vkCmdBlitImage_(cb,big,1,small,1,1,&bl,VK_FILTER_NEAREST);assert(m_l.srcOffsets[1].x==1536&&m_l.dstOffsets[1].x==256);
 vkCmdBlitImage_(cb,small,1,big,1,1,&bl,VK_FILTER_NEAREST);assert(m_l.srcOffsets[1].x==1024&&m_l.dstOffsets[1].x==384);vkCmdBlitImage_(cb,small,1,small,1,1,&bl,VK_FILTER_NEAREST);assert(m_l.dstOffsets[1].x==256);
 /* gone: both framebuffers, and handles used again are nobody's */
 ndfb=0;vkDestroyFramebuffer_(d,fb,NULL);assert(ndfb==2);vkDestroyFramebuffer_(d,named,NULL);assert(ndfb==3);vkDestroyFramebuffer_(d,wide,NULL);assert(ndfb==4);
 vkDestroyImageView_(d,bv,NULL);vkDestroyImage_(d,big,NULL);assert(!p150_get(&p150_views,P150_H(bv))&&!p150_get(&p150_images,P150_H(big))&&p150_get(&p150_images,P150_H(twin)));vkDestroyImageView_(d,tv,NULL);vkDestroyImage_(d,twin,NULL);
 /* full of them: the game's own size, no error */
 VkImage many[P150_KEPT+2];for(int i=0;i<P150_KEPT+2;i++){CK(vkCreateImage_(d,&c,NULL,many+i));assert((m_ic.extent.width==1536)==(i<P150_KEPT));}for(int i=0;i<P150_KEPT+2;i++)vkDestroyImage_(d,many[i],NULL);
#undef R
#define Z(n) atomic_store(&p150_n_##n,NULL);
 P150_CALLS(Z)
#undef Z
 memset(&p150_cb,0,sizeof p150_cb);
}
/* ---- drawn */
enum { SIDE=256 };
static VkDevice dev;static VkPhysicalDeviceMemoryProperties mp;static VkQueue queue;static uint32_t family;
static uint32_t *load(const char *p,size_t *n){FILE *f=fopen(p,"rb");assert(f);fseek(f,0,SEEK_END);*n=(size_t)ftell(f);rewind(f);uint32_t *w=malloc(*n);assert(w&&fread(w,1,*n,f)==*n);fclose(f);return w;}
static VkShaderModule module(const uint32_t *w,size_t bytes){const VkShaderModuleCreateInfo c={.sType=VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,.codeSize=bytes,.pCode=w};VkShaderModule m;CK(vkCreateShaderModule(dev,&c,NULL,&m));return m;}
static VkDeviceMemory room(VkMemoryRequirements r,bool seen){uint32_t t=0;const VkMemoryPropertyFlags f=seen?VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT:0;while(!(r.memoryTypeBits>>t&1)||(mp.memoryTypes[t].propertyFlags&f)!=f)t++;
 const VkMemoryAllocateInfo a={.sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,.allocationSize=r.size,.memoryTypeIndex=t};VkDeviceMemory m;CK(vkAllocateMemory(dev,&a,NULL,&m));return m;}
static VkBuffer buffer(size_t n,VkBufferUsageFlags u,void **p){const VkBufferCreateInfo c={.sType=VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,.size=n,.usage=u};VkBuffer b;CK(vkCreateBuffer(dev,&c,NULL,&b));VkMemoryRequirements r;vkGetBufferMemoryRequirements(dev,b,&r);const VkDeviceMemory m=room(r,true);CK(vkBindBufferMemory(dev,b,m,0));CK(vkMapMemory(dev,m,0,n,0,p));return b;}
static VkRenderPass pass(VkFormat f,bool depth,VkImageLayout end){
 const VkAttachmentDescription a={.format=f,.samples=1,.loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR,.storeOp=VK_ATTACHMENT_STORE_OP_STORE,.stencilLoadOp=VK_ATTACHMENT_LOAD_OP_DONT_CARE,.stencilStoreOp=VK_ATTACHMENT_STORE_OP_DONT_CARE,.finalLayout=end};
 const VkAttachmentReference r={0,depth?VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL:VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};const VkSubpassDescription s={.colorAttachmentCount=depth?0:1,.pColorAttachments=depth?NULL:&r,.pDepthStencilAttachment=depth?&r:NULL};
 const VkPipelineStageFlags all=VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;const VkAccessFlags rw=VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT;const VkSubpassDependency d[2]={{VK_SUBPASS_EXTERNAL,0,all,all,rw,rw,0},{0,VK_SUBPASS_EXTERNAL,all,all,rw,rw,0}};
 const VkRenderPassCreateInfo c={.sType=VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO,.attachmentCount=1,.pAttachments=&a,.subpassCount=1,.pSubpasses=&s,.dependencyCount=2,.pDependencies=d};VkRenderPass p;CK(vkCreateRenderPass(dev,&c,NULL,&p));return p;}
static VkPipeline pipeline(VkRenderPass rp,VkPipelineLayout l,VkShaderModule v,VkShaderModule f,bool depth){
 const VkPipelineShaderStageCreateInfo st[2]={{.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,.stage=VK_SHADER_STAGE_VERTEX_BIT,.module=v,.pName="main"},{.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,.stage=VK_SHADER_STAGE_FRAGMENT_BIT,.module=f,.pName="main"}};
 const VkPipelineVertexInputStateCreateInfo vi={.sType=VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};const VkPipelineInputAssemblyStateCreateInfo ia={.sType=VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,.topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP};
 const VkPipelineViewportStateCreateInfo vp={.sType=VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,.viewportCount=1,.scissorCount=1};const VkPipelineRasterizationStateCreateInfo rs={.sType=VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,.lineWidth=1};
 const VkPipelineMultisampleStateCreateInfo ms={.sType=VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,.rasterizationSamples=1};const VkPipelineDepthStencilStateCreateInfo ds={.sType=VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO,.depthTestEnable=depth,.depthWriteEnable=depth,.depthCompareOp=VK_COMPARE_OP_LESS};
 const VkPipelineColorBlendAttachmentState ba={.colorWriteMask=15};const VkPipelineColorBlendStateCreateInfo cb={.sType=VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,.attachmentCount=depth?0:1,.pAttachments=&ba};
 const VkDynamicState dy[2]={VK_DYNAMIC_STATE_VIEWPORT,VK_DYNAMIC_STATE_SCISSOR};const VkPipelineDynamicStateCreateInfo y={.sType=VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,.dynamicStateCount=2,.pDynamicStates=dy};
 const VkGraphicsPipelineCreateInfo c={.sType=VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,.stageCount=depth?1:2,.pStages=st,.pVertexInputState=&vi,.pInputAssemblyState=&ia,.pViewportState=&vp,.pRasterizationState=&rs,.pMultisampleState=&ms,.pDepthStencilState=&ds,.pColorBlendState=&cb,.pDynamicState=&y,.layout=l,.renderPass=rp};
 VkPipeline p;CK(vkCreateGraphicsPipelines(dev,VK_NULL_HANDLE,1,&c,NULL,&p));return p;}
/* with the driver's calls behind P150 or without */
static void picture(bool larger,VkShaderModule vs,VkShaderModule fs,float *out){
#define G(n) const PFN_##n n##_=larger?(PFN_##n)p150_route(#n,vkGetDeviceProcAddr(dev,#n),true):(PFN_##n)vkGetDeviceProcAddr(dev,#n)
 G(vkCreateImage);G(vkCreateImageView);G(vkCreateFramebuffer);G(vkCmdBeginRenderPass);G(vkCmdEndRenderPass);G(vkCmdSetViewport);G(vkCmdSetScissor);G(vkCmdClearAttachments);
 const VkImageUsageFlags zu=VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT|VK_IMAGE_USAGE_SAMPLED_BIT;VkImage im[2];VkImageView vw[3];VkFramebuffer fb[2];VkMemoryRequirements mr[2];
 for(int i=0;i<2;i++){const VkImageCreateInfo c={.sType=VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,.imageType=VK_IMAGE_TYPE_2D,.format=i?VK_FORMAT_R32G32B32A32_SFLOAT:VK_FORMAT_D16_UNORM,.extent={i?SIDE:1024,i?SIDE:1024,1},.mipLevels=1,.arrayLayers=1,.samples=1,.usage=i?VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT:zu};
  CK(vkCreateImage_(dev,&c,NULL,im+i));vkGetImageMemoryRequirements(dev,im[i],mr+i);CK(vkBindImageMemory(dev,im[i],room(mr[i],false),0));}
 assert(mr[0].size>=(larger?p150_size()*p150_size()*2u:1024u*1024u*2u)&&(larger||mr[0].size<1536u*1536u*2u));
 for(int i=0;i<3;i++){const VkImageViewCreateInfo c={.sType=VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,.image=im[i==1],.viewType=i==2?VK_IMAGE_VIEW_TYPE_2D_ARRAY:VK_IMAGE_VIEW_TYPE_2D,.format=i==1?VK_FORMAT_R32G32B32A32_SFLOAT:VK_FORMAT_D16_UNORM,.subresourceRange={i==1?VK_IMAGE_ASPECT_COLOR_BIT:VK_IMAGE_ASPECT_DEPTH_BIT,0,1,0,1}};CK(vkCreateImageView_(dev,&c,NULL,vw+i));}
 const VkRenderPass rp[2]={pass(VK_FORMAT_D16_UNORM,true,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL),pass(VK_FORMAT_R32G32B32A32_SFLOAT,false,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL)};
 const VkFormat zf=VK_FORMAT_D16_UNORM;const VkFramebufferAttachmentImageInfo ai={.sType=VK_STRUCTURE_TYPE_FRAMEBUFFER_ATTACHMENT_IMAGE_INFO,.usage=zu,.width=1024,.height=1024,.layerCount=1,.viewFormatCount=1,.pViewFormats=&zf};
 const VkFramebufferAttachmentsCreateInfo an={.sType=VK_STRUCTURE_TYPE_FRAMEBUFFER_ATTACHMENTS_CREATE_INFO,.attachmentImageInfoCount=1,.pAttachmentImageInfos=&ai};
 for(int i=0;i<2;i++){const VkFramebufferCreateInfo c={.sType=VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO,.pNext=i?NULL:&an,.flags=i?0:VK_FRAMEBUFFER_CREATE_IMAGELESS_BIT,.renderPass=rp[i],.attachmentCount=1,.pAttachments=i?vw+1:NULL,.width=i?SIDE:1024,.height=i?SIDE:1024,.layers=1};CK(vkCreateFramebuffer_(dev,&c,NULL,fb+i));}
 VkSampler smp;const VkSamplerCreateInfo sc={.sType=VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,.addressModeU=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,.addressModeV=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,.compareEnable=VK_TRUE,.compareOp=VK_COMPARE_OP_LESS};CK(vkCreateSampler(dev,&sc,NULL,&smp));
 float *u;const VkBuffer ub=buffer(128,VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,(void **)&u);memset(u,0,128);for(int r=3;r<6;r+=2){u[4*r]=1024;u[4*r+1]=.25f;u[4*r+2]=1.f/1024;}u[16]=.5f;{const uint32_t whole=1024;memcpy(u+24,&whole,4);}
 float *px;const VkBuffer rb=buffer(SIDE*SIDE*16,VK_BUFFER_USAGE_TRANSFER_DST_BIT,(void **)&px);
 VkDescriptorSetLayoutBinding bi[3];for(uint32_t i=0;i<3;i++)bi[i]=(VkDescriptorSetLayoutBinding){i,i<2?VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER:VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,1,VK_SHADER_STAGE_FRAGMENT_BIT,NULL};
 const VkDescriptorSetLayoutCreateInfo lc={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,.bindingCount=3,.pBindings=bi};VkDescriptorSetLayout dl;CK(vkCreateDescriptorSetLayout(dev,&lc,NULL,&dl));
 const VkPipelineLayoutCreateInfo pc={.sType=VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,.setLayoutCount=1,.pSetLayouts=&dl};VkPipelineLayout pl;CK(vkCreatePipelineLayout(dev,&pc,NULL,&pl));
 const VkDescriptorPoolSize ps[2]={{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,2},{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,1}};const VkDescriptorPoolCreateInfo dc={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,.maxSets=1,.poolSizeCount=2,.pPoolSizes=ps};VkDescriptorPool dp;CK(vkCreateDescriptorPool(dev,&dc,NULL,&dp));
 const VkDescriptorSetAllocateInfo da={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,.descriptorPool=dp,.descriptorSetCount=1,.pSetLayouts=&dl};VkDescriptorSet ds;CK(vkAllocateDescriptorSets(dev,&da,&ds));
 const VkDescriptorImageInfo ii[2]={{smp,vw[2],VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},{smp,vw[0],VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL}};const VkDescriptorBufferInfo bu={ub,0,128};VkWriteDescriptorSet w[3];
 for(uint32_t i=0;i<3;i++)w[i]=(VkWriteDescriptorSet){.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,.dstSet=ds,.dstBinding=i,.descriptorCount=1,.descriptorType=bi[i].descriptorType,.pImageInfo=i<2?ii+i:NULL,.pBufferInfo=&bu};vkUpdateDescriptorSets(dev,3,w,0,NULL);
 const VkPipeline pz=pipeline(rp[0],pl,vs,VK_NULL_HANDLE,true),pp=pipeline(rp[1],pl,vs,fs,false);
 const VkCommandPoolCreateInfo cp={.sType=VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,.queueFamilyIndex=family};VkCommandPool pool;CK(vkCreateCommandPool(dev,&cp,NULL,&pool));const VkCommandBufferAllocateInfo ca={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,.commandPool=pool,.commandBufferCount=1};VkCommandBuffer cb;CK(vkAllocateCommandBuffers(dev,&ca,&cb));
 const VkCommandBufferBeginInfo bg={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};CK(vkBeginCommandBuffer(cb,&bg));
 const VkViewport vp={0,0,1024,1024,0,1};const VkRect2D sr={{0,0},{1024,1024}};vkCmdSetViewport_(cb,0,1,&vp);vkCmdSetScissor_(cb,0,1,&sr);
 const VkClearValue far_={.depthStencil={0,0}},none={.color={{0}}};const VkRenderPassAttachmentBeginInfo at={.sType=VK_STRUCTURE_TYPE_RENDER_PASS_ATTACHMENT_BEGIN_INFO,.attachmentCount=1,.pAttachments=vw};
 VkRenderPassBeginInfo rb_={.sType=VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,.pNext=&at,.renderPass=rp[0],.framebuffer=fb[0],.renderArea=sr,.clearValueCount=1,.pClearValues=&far_};
 vkCmdBeginRenderPass_(cb,&rb_,VK_SUBPASS_CONTENTS_INLINE);const VkClearAttachment cl={.aspectMask=VK_IMAGE_ASPECT_DEPTH_BIT,.clearValue={.depthStencil={1,0}}};const VkClearRect cr={sr,0,1};vkCmdClearAttachments_(cb,1,&cl,1,&cr);   /* all of it, by a rectangle */
 vkCmdBindPipeline(cb,VK_PIPELINE_BIND_POINT_GRAPHICS,pz);vkCmdDraw(cb,4,1,0,0);vkCmdEndRenderPass_(cb);
 const VkRect2D full={{0,0},{SIDE,SIDE}};const VkViewport fv={0,0,SIDE,SIDE,0,1};rb_=(VkRenderPassBeginInfo){.sType=VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,.renderPass=rp[1],.framebuffer=fb[1],.renderArea=full,.clearValueCount=1,.pClearValues=&none};
 vkCmdBeginRenderPass_(cb,&rb_,VK_SUBPASS_CONTENTS_INLINE);vkCmdSetViewport_(cb,0,1,&fv);vkCmdSetScissor_(cb,0,1,&full);vkCmdBindPipeline(cb,VK_PIPELINE_BIND_POINT_GRAPHICS,pp);vkCmdBindDescriptorSets(cb,VK_PIPELINE_BIND_POINT_GRAPHICS,pl,0,1,&ds,0,NULL);vkCmdDraw(cb,3,1,0,1);vkCmdEndRenderPass_(cb);
 const VkBufferImageCopy rc={.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1},.imageExtent={SIDE,SIDE,1}};vkCmdCopyImageToBuffer(cb,im[1],VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,rb,1,&rc);CK(vkEndCommandBuffer(cb));
 const VkSubmitInfo si={.sType=VK_STRUCTURE_TYPE_SUBMIT_INFO,.commandBufferCount=1,.pCommandBuffers=&cb};CK(vkQueueSubmit(queue,1,&si,VK_NULL_HANDLE));CK(vkQueueWaitIdle(queue));memcpy(out,px,SIDE*SIDE*16);
}
/* light left on a pixel by the post itself, 0 in its middle */
static float post(int x,int y){const float px=.44f+((float)x+.5f)/SIDE*.02f,py=.49f+((float)y+.5f)/SIDE*.02f,c=.40f+.10f*py;return fabsf(px-c)<1.25f/1024?0.f:1.f;}
int main(int c,char **v){
 assert(c==4||c==5);if(c==5)setenv("MC7_FC_SHADOW_SIZE",v[4],1);else unsetenv("MC7_FC_SHADOW_SIZE");   /* 1536: the numbers that reach the driver, written out for that size */
 assert(p150_size_of(NULL)==2048&&p150_size_of("")==2048&&p150_size_of("0")==1024&&p150_size_of("1024")==1024&&p150_size_of("1300")==1280&&p150_size_of("9999")==2048&&p150_size_of("-1")==2048&&p150_size_of("x")==2048);
 if(p150_size()==1536)written();
 size_t vn,fn,on=0;unsigned reads=0;uint32_t *vw=load(v[1],&vn),*fw=load(v[2],&fn),*o=p150_lookup(fw,fn/4,&on,&reads),*was=malloc(fn);memcpy(was,fw,fn);
 assert(o&&(reads>=10||reads==1)&&!p150_lookup(vw,vn/4,&on,&reads));FILE *f=fopen(v[3],"wb");assert(f&&fwrite(o,4,on,f)==on);fclose(f);
 unsigned k;size_t n2;uint32_t *again=p150_lookup(o,on,&n2,&k);assert(!again);          /* nothing left of the constants */
 for(size_t n=0;n<fn/4;n+=3){uint32_t *s=malloc(n?n*4:4);memcpy(s,fw,n*4);free(p150_lookup(s,n,&n2,&k));free(s);}srand(1);for(int t=0;t<6000;t++){memcpy(was,fw,fn);for(int j=0;j<4;j++)was[5+(size_t)rand()%(fn/4-5)]=(uint32_t)rand();free(p150_lookup(was,fn/4,&n2,&k));}
 const VkApplicationInfo ap={.sType=VK_STRUCTURE_TYPE_APPLICATION_INFO,.apiVersion=VK_API_VERSION_1_2};const VkInstanceCreateInfo ic={.sType=VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,.pApplicationInfo=&ap};VkInstance in;CK(vkCreateInstance(&ic,NULL,&in));
 uint32_t n=1;VkPhysicalDevice pd;const VkResult e=vkEnumeratePhysicalDevices(in,&n,&pd);assert(n&&(e==VK_SUCCESS||e==VK_INCOMPLETE));vkGetPhysicalDeviceMemoryProperties(pd,&mp);
 const float one=1;const VkDeviceQueueCreateInfo qc={.sType=VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,.queueCount=1,.pQueuePriorities=&one};VkPhysicalDeviceVulkan12Features f12={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES,.imagelessFramebuffer=VK_TRUE};
 const VkPhysicalDeviceFeatures ff={.shaderImageGatherExtended=VK_TRUE};const VkDeviceCreateInfo di={.sType=VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,.pNext=&f12,.queueCreateInfoCount=1,.pQueueCreateInfos=&qc,.pEnabledFeatures=&ff};CK(vkCreateDevice(pd,&di,NULL,&dev));vkGetDeviceQueue(dev,0,0,&queue);
 static float a[SIDE*SIDE*4],b[SIDE*SIDE*4],g[SIDE*SIDE*4];const VkShaderModule vs=module(vw,vn),fs=module(fw,fn),fp=module(o,on*4);
 picture(false,vs,fs,a);picture(false,vs,fp,b);picture(true,vs,fp,g);
 assert(!memcmp(a,b,sizeof a));                                                         /* the game's own map: the same bits */
 double far1[2]={0},far2[2]={0},m1[2]={0},m2[2]={0},s1[2]={0},s2[2]={0};
 for(int i=0;i<SIDE*SIDE;i++)for(int j=0;j<2;j++){const float w=post(i%SIDE,i/SIDE),p=a[i*4+j],q=g[i*4+j];far1[j]+=(p-w)*(p-w);far2[j]+=(q-w)*(q-w);m1[j]+=(1-p)*(float)(i%SIDE);s1[j]+=1-p;m2[j]+=(1-q)*(float)(i%SIDE);s2[j]+=1-q;}
 for(int i=0;i<SIDE*SIDE;i++)assert(a[i*4+2]==.25f&&g[i*4+2]==(float)p150_size()/4096&&a[i*4+3]==.75f&&g[i*4+3]==.75f);   /* its size asked of the texture; other constants read as before */
 for(int j=0;j<2;j++){printf("P150 filter %d: off the post's own shape by %.4f, larger %.4f; its middle at %.2f, larger %.2f; its shadow %.0f, larger %.0f\n",j,sqrt(far1[j]/SIDE/SIDE),sqrt(far2[j]/SIDE/SIDE),m1[j]/s1[j],m2[j]/s2[j],s1[j],s2[j]);
  assert(far2[j]<.85*far1[j]&&fabs(m1[j]/s1[j]-m2[j]/s2[j])<1.5&&fabs(s2[j]/s1[j]-1)<.08);}
 free(o);free(fw);free(vw);free(was);puts("P150 PASS");return 0;
}
