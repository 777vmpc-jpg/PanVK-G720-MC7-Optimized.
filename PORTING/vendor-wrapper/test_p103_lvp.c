/* SPDX-License-Identifier: GPL-3.0-or-later
 * P103 (mc7_p103_present.h) and P101 (mc7_p101_scene.h) on a software Vulkan device: the curve in a real pixel shader against
 * the same curve in C, for each depth, and what the zoomed viewport shows where; the pass sequence without a device.
 * argv: test_p101.vert.spv test_p101.frag.spv, a two-colour shader, the file for the patched shader; then, when at hand, the
 * host's own present shaders in the order of p103_known (SGSR, RCAS, EASU, CRT, turned copy) and a directory for them patched. */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include "mc7_p101_scene.h"
#include "mc7_p119_shade.h"
#define W 320
#define H 180
#define CK(x) do{VkResult r_=(x);if(r_){printf("FAIL %s = %d (line %d)\n",#x,r_,__LINE__);exit(1);}}while(0)
static VkDevice dev;static VkPhysicalDevice pd;static VkQueue q;static VkRenderPass rp;static VkFramebuffer fb;static VkPipelineLayout pl;
static VkImage img;static VkBuffer rb;static float *px;static VkCommandPool cp;static VkDescriptorSet set;static VkBuffer tb;static VkImage tex;static float *texel;
static uint32_t first_instance;static float *kept;static uint64_t kept_at;   /* P106: levels held, by address; 80 bytes each since 231 */
static uint32_t told=2;   /* 214: beside replay or play, what the compute shader hears of the picture: 2 a scene was drawn for it, 4 none for half a second, 8 a menu */
#define TW 40
#define TH 24
static uint32_t *load(const char *p,size_t *n){FILE *f=fopen(p,"rb");assert(f);uint32_t *w=calloc(65536,4);assert(w);*n=fread(w,4,65536,f);fclose(f);assert(*n>5);return w;}
static uint32_t mem(uint32_t bits,VkMemoryPropertyFlags want){VkPhysicalDeviceMemoryProperties m;vkGetPhysicalDeviceMemoryProperties(pd,&m);
 for(uint32_t i=0;i<m.memoryTypeCount;i++)if((bits>>i&1)&&(m.memoryTypes[i].propertyFlags&want)==want)return i;
 abort();}
static VkShaderModule mod(const uint32_t *w,size_t n){VkShaderModuleCreateInfo c={.sType=VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,.codeSize=n*4,.pCode=w};VkShaderModule m;CK(vkCreateShaderModule(dev,&c,NULL,&m));return m;}
static VkPipeline pipe_(VkShaderModule v,VkShaderModule f){
 VkPipelineShaderStageCreateInfo st[2]={{.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,.stage=VK_SHADER_STAGE_VERTEX_BIT,.module=v,.pName="main"},
  {.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,.stage=VK_SHADER_STAGE_FRAGMENT_BIT,.module=f,.pName="main"}};
 VkPipelineVertexInputStateCreateInfo vi={.sType=VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
 VkPipelineInputAssemblyStateCreateInfo ia={.sType=VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,.topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST};
 VkRect2D sc={{0,0},{W,H}};
 VkPipelineViewportStateCreateInfo vp={.sType=VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,.viewportCount=1,.scissorCount=1,.pScissors=&sc};
 VkPipelineRasterizationStateCreateInfo rs={.sType=VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,.lineWidth=1};
 VkPipelineMultisampleStateCreateInfo ms={.sType=VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,.rasterizationSamples=VK_SAMPLE_COUNT_1_BIT};
 VkPipelineColorBlendAttachmentState ba={.colorWriteMask=15};
 VkPipelineColorBlendStateCreateInfo cb={.sType=VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,.attachmentCount=1,.pAttachments=&ba};
 VkDynamicState d=VK_DYNAMIC_STATE_VIEWPORT;VkPipelineDynamicStateCreateInfo ds={.sType=VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,.dynamicStateCount=1,.pDynamicStates=&d};
 VkGraphicsPipelineCreateInfo c={.sType=VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,.stageCount=2,.pStages=st,.pVertexInputState=&vi,.pInputAssemblyState=&ia,.pViewportState=&vp,
  .pRasterizationState=&rs,.pMultisampleState=&ms,.pColorBlendState=&cb,.pDynamicState=&ds,.layout=pl,.renderPass=rp};
 VkPipeline p;CK(vkCreateGraphicsPipelines(dev,VK_NULL_HANDLE,1,&c,NULL,&p));return p;
}
static uint32_t push[20];
static VkPipeline light_cs;static VkPipelineLayout light_pl;static VkDescriptorSetLayout set_layout;   /* 190: when set, the picture is measured by the compute shader before the pass */
#define P106_STAGES (VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_COMPUTE_BIT)
static void draw(VkPipeline p,int what,VkViewport v){
 if(what>=0)push[0]=(uint32_t)what;
 VkCommandBufferAllocateInfo ai={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,.commandPool=cp,.commandBufferCount=1};VkCommandBuffer cb;CK(vkAllocateCommandBuffers(dev,&ai,&cb));
 VkCommandBufferBeginInfo bi={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};CK(vkBeginCommandBuffer(cb,&bi));
 VkClearValue cv={.color={{9,9,9,9}}};
 VkRenderPassBeginInfo r={.sType=VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,.renderPass=rp,.framebuffer=fb,.renderArea={{0,0},{W,H}},.clearValueCount=1,.pClearValues=&cv};
 vkCmdBindPipeline(cb,VK_PIPELINE_BIND_POINT_GRAPHICS,p);
 if(light_cs){const uint32_t close=first_instance|told;vkCmdBindPipeline(cb,VK_PIPELINE_BIND_POINT_COMPUTE,light_cs);vkCmdBindDescriptorSets(cb,VK_PIPELINE_BIND_POINT_COMPUTE,light_pl,0,1,&set,0,NULL);   /* the driver's order (p106_sets) */
  vkCmdPushConstants(cb,light_pl,VK_SHADER_STAGE_COMPUTE_BIT,0,4,&close);vkCmdDispatch(cb,1,1,1);
  const VkMemoryBarrier mb={.sType=VK_STRUCTURE_TYPE_MEMORY_BARRIER,.srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT,.dstAccessMask=VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT};
  vkCmdPipelineBarrier(cb,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_VERTEX_SHADER_BIT|VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,0,1,&mb,0,NULL,0,NULL);}
 vkCmdBeginRenderPass(cb,&r,VK_SUBPASS_CONTENTS_INLINE);vkCmdSetViewport(cb,0,1,&v);
 vkCmdBindDescriptorSets(cb,VK_PIPELINE_BIND_POINT_GRAPHICS,pl,0,1,&set,0,NULL);vkCmdPushConstants(cb,pl,VK_SHADER_STAGE_FRAGMENT_BIT|VK_SHADER_STAGE_VERTEX_BIT,0,sizeof push,push);vkCmdDraw(cb,3,1,0,first_instance);vkCmdEndRenderPass(cb);
 VkBufferImageCopy bc={.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1},.imageExtent={W,H,1}};
 vkCmdCopyImageToBuffer(cb,img,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,rb,1,&bc);CK(vkEndCommandBuffer(cb));
 VkSubmitInfo si={.sType=VK_STRUCTURE_TYPE_SUBMIT_INFO,.commandBufferCount=1,.pCommandBuffers=&cb};CK(vkQueueSubmit(q,1,&si,VK_NULL_HANDLE));CK(vkQueueWaitIdle(q));vkFreeCommandBuffers(dev,cp,1,&cb);
}
static void device(void){
 VkApplicationInfo app={.sType=VK_STRUCTURE_TYPE_APPLICATION_INFO,.apiVersion=VK_API_VERSION_1_2};VkInstanceCreateInfo ic={.sType=VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,.pApplicationInfo=&app};
 VkInstance in;CK(vkCreateInstance(&ic,NULL,&in));uint32_t n=1;VkResult e=vkEnumeratePhysicalDevices(in,&n,&pd);assert((e==VK_SUCCESS||e==VK_INCOMPLETE)&&n);
 float pr=1;VkDeviceQueueCreateInfo qc={.sType=VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,.queueCount=1,.pQueuePriorities=&pr};
 VkPhysicalDeviceVulkan12Features f12={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES,.bufferDeviceAddress=VK_TRUE};const VkPhysicalDeviceFeatures f1={.fragmentStoresAndAtomics=VK_TRUE};
 VkDeviceCreateInfo dc={.sType=VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,.pNext=&f12,.pEnabledFeatures=&f1,.queueCreateInfoCount=1,.pQueueCreateInfos=&qc};CK(vkCreateDevice(pd,&dc,NULL,&dev));vkGetDeviceQueue(dev,0,0,&q);
 const VkFormat F=VK_FORMAT_R32G32B32A32_SFLOAT;
 VkImageCreateInfo ii={.sType=VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,.imageType=VK_IMAGE_TYPE_2D,.format=F,.extent={W,H,1},.mipLevels=1,.arrayLayers=1,.samples=1,.usage=VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT};
 CK(vkCreateImage(dev,&ii,NULL,&img));VkMemoryRequirements r;vkGetImageMemoryRequirements(dev,img,&r);
 VkMemoryAllocateInfo ma={.sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,.allocationSize=r.size,.memoryTypeIndex=mem(r.memoryTypeBits,0)};VkDeviceMemory m;CK(vkAllocateMemory(dev,&ma,NULL,&m));CK(vkBindImageMemory(dev,img,m,0));
 VkImageViewCreateInfo vc={.sType=VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,.image=img,.viewType=VK_IMAGE_VIEW_TYPE_2D,.format=F,.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1}};VkImageView iv;CK(vkCreateImageView(dev,&vc,NULL,&iv));
 VkAttachmentDescription at={.format=F,.samples=1,.loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR,.storeOp=VK_ATTACHMENT_STORE_OP_STORE,.stencilLoadOp=VK_ATTACHMENT_LOAD_OP_DONT_CARE,.stencilStoreOp=VK_ATTACHMENT_STORE_OP_DONT_CARE,.finalLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL};
 VkAttachmentReference ar={0,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};VkSubpassDescription sd={.colorAttachmentCount=1,.pColorAttachments=&ar};
 VkSubpassDependency dp={0,VK_SUBPASS_EXTERNAL,VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,VK_ACCESS_TRANSFER_READ_BIT,0};
 VkRenderPassCreateInfo rc={.sType=VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO,.attachmentCount=1,.pAttachments=&at,.subpassCount=1,.pSubpasses=&sd,.dependencyCount=1,.pDependencies=&dp};CK(vkCreateRenderPass(dev,&rc,NULL,&rp));
 VkFramebufferCreateInfo fc={.sType=VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO,.renderPass=rp,.attachmentCount=1,.pAttachments=&iv,.width=W,.height=H,.layers=1};CK(vkCreateFramebuffer(dev,&fc,NULL,&fb));
 ii.extent=(VkExtent3D){TW,TH,1};ii.usage=VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT;CK(vkCreateImage(dev,&ii,NULL,&tex));vkGetImageMemoryRequirements(dev,tex,&r);
 ma.allocationSize=r.size;ma.memoryTypeIndex=mem(r.memoryTypeBits,0);CK(vkAllocateMemory(dev,&ma,NULL,&m));CK(vkBindImageMemory(dev,tex,m,0));vc.image=tex;VkImageView tv;CK(vkCreateImageView(dev,&vc,NULL,&tv));
 VkBufferCreateInfo tc={.sType=VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,.size=TW*TH*16,.usage=VK_BUFFER_USAGE_TRANSFER_SRC_BIT};CK(vkCreateBuffer(dev,&tc,NULL,&tb));vkGetBufferMemoryRequirements(dev,tb,&r);
 ma.allocationSize=r.size;ma.memoryTypeIndex=mem(r.memoryTypeBits,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);CK(vkAllocateMemory(dev,&ma,NULL,&m));CK(vkBindBufferMemory(dev,tb,m,0));CK(vkMapMemory(dev,m,0,VK_WHOLE_SIZE,0,(void **)&texel));
 VkSamplerCreateInfo sm={.sType=VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,.magFilter=VK_FILTER_LINEAR,.minFilter=VK_FILTER_LINEAR,.addressModeU=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,.addressModeV=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,.addressModeW=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE};VkSampler sa;CK(vkCreateSampler(dev,&sm,NULL,&sa));
 VkDescriptorSetLayoutBinding lb={0,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_FRAGMENT_BIT|P106_STAGES,NULL};VkDescriptorSetLayoutCreateInfo slc={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,.bindingCount=1,.pBindings=&lb};VkDescriptorSetLayout sl;CK(vkCreateDescriptorSetLayout(dev,&slc,NULL,&sl));CK(vkCreateDescriptorSetLayout(dev,&slc,NULL,&set_layout));   /* another one just like it, as in the driver */
 VkDescriptorPoolSize ps={VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1};VkDescriptorPoolCreateInfo dpc={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,.maxSets=1,.poolSizeCount=1,.pPoolSizes=&ps};VkDescriptorPool dpl;CK(vkCreateDescriptorPool(dev,&dpc,NULL,&dpl));
 VkDescriptorSetAllocateInfo da={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,.descriptorPool=dpl,.descriptorSetCount=1,.pSetLayouts=&sl};CK(vkAllocateDescriptorSets(dev,&da,&set));
 VkDescriptorImageInfo di={sa,tv,VK_IMAGE_LAYOUT_GENERAL};VkWriteDescriptorSet ws={.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,.dstSet=set,.descriptorCount=1,.descriptorType=VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,.pImageInfo=&di};vkUpdateDescriptorSets(dev,1,&ws,0,NULL);
 VkPushConstantRange pr_={VK_SHADER_STAGE_FRAGMENT_BIT|VK_SHADER_STAGE_VERTEX_BIT,0,sizeof push};VkPipelineLayoutCreateInfo lc={.sType=VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,.setLayoutCount=1,.pSetLayouts=&sl,.pushConstantRangeCount=1,.pPushConstantRanges=&pr_};CK(vkCreatePipelineLayout(dev,&lc,NULL,&pl));
 VkBufferCreateInfo bc={.sType=VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,.size=W*H*16,.usage=VK_BUFFER_USAGE_TRANSFER_DST_BIT};CK(vkCreateBuffer(dev,&bc,NULL,&rb));vkGetBufferMemoryRequirements(dev,rb,&r);
 ma.allocationSize=r.size;ma.memoryTypeIndex=mem(r.memoryTypeBits,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);CK(vkAllocateMemory(dev,&ma,NULL,&m));CK(vkBindBufferMemory(dev,rb,m,0));CK(vkMapMemory(dev,m,0,VK_WHOLE_SIZE,0,(void **)&px));
 VkBufferCreateInfo kc={.sType=VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,.size=320,.usage=VK_BUFFER_USAGE_STORAGE_BUFFER_BIT|VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT};VkBuffer kb;CK(vkCreateBuffer(dev,&kc,NULL,&kb));vkGetBufferMemoryRequirements(dev,kb,&r);
 VkMemoryAllocateFlagsInfo kf={.sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO,.flags=VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT};ma.pNext=&kf;
 ma.allocationSize=r.size;ma.memoryTypeIndex=mem(r.memoryTypeBits,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);CK(vkAllocateMemory(dev,&ma,NULL,&m));CK(vkBindBufferMemory(dev,kb,m,0));CK(vkMapMemory(dev,m,0,VK_WHOLE_SIZE,0,(void **)&kept));memset(kept,0,256);
 const VkBufferDeviceAddressInfo ki={.sType=VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO,.buffer=kb};kept_at=vkGetBufferDeviceAddress(dev,&ki);assert(kept_at&&!(kept_at&15));
 VkCommandPoolCreateInfo pc={.sType=VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};CK(vkCreateCommandPool(dev,&pc,NULL,&cp));
}
#define NEAR(a,b,e) (fabs((double)(a)-(double)(b))<=(e))
static void passes(void){
 const uint32_t play=p101_kind(VK_FORMAT_B10G11R11_UFLOAT_PACK32,true,VK_FORMAT_D32_SFLOAT,true),close=p101_kind(VK_FORMAT_B10G11R11_UFLOAT_PACK32,true,VK_FORMAT_D32_SFLOAT,false),
  menu=p101_kind(VK_FORMAT_B10G11R11_UFLOAT_PACK32,true,VK_FORMAT_D32_SFLOAT_S8_UINT,false),pre=p101_kind(VK_FORMAT_UNDEFINED,false,VK_FORMAT_D32_SFLOAT,false),
  half=p101_kind(VK_FORMAT_UNDEFINED,false,VK_FORMAT_D32_SFLOAT,true),more=p101_kind(VK_FORMAT_B10G11R11_UFLOAT_PACK32,false,VK_FORMAT_D32_SFLOAT_S8_UINT,false),
  taa=p101_kind(VK_FORMAT_B10G11R11_UFLOAT_PACK32,false,VK_FORMAT_UNDEFINED,false),ldr=p101_kind(VK_FORMAT_R8G8B8A8_UNORM,false,VK_FORMAT_UNDEFINED,false),ui=p101_kind(VK_FORMAT_R8G8B8A8_UNORM,false,VK_FORMAT_D24_UNORM_S8_UINT,false);
 assert(play<256&&close<256&&menu<256&&ldr<256&&ui<256);
 p101_seq s={0};
#define ST(k,w) p101_step(&s,k,w)
 for(int i=0;i<3;i++){   /* frames of the 178 profile */
  assert(ST(play,1000)==P101_SCENE_PLAY&&!ST(taa,1000)&&ST(ldr,1920)==P101_SHOW&&s.shown==P101_SCENE_PLAY&&!ST(ui,1920)&&!ST(ldr,1920));
  assert(!ST(pre,1000)&&ST(close,1000)==P101_SCENE_CLOSE&&!ST(half,960)&&!ST(taa,1000)&&!ST(ldr,320)&&ST(ldr,1920)==P101_SHOW&&s.shown==P101_SCENE_CLOSE&&!ST(ui,1920)&&!ST(ldr,1920));
  assert(ST(menu,1920)==P101_SCENE_MENU&&!ST(more,1920)&&!ST(taa,1920)&&!ST(ldr,660)&&ST(ldr,1920)==P101_SHOW&&s.shown==P101_SCENE_MENU&&!ST(ui,1920)&&!ST(ldr,1920));
 }
 assert(!ST(pre,640)&&ST(play,1000)==P101_SCENE_PLAY);
 /* the depth pass must be the scene's own size, at 720p's smallest too */
 assert(!ST(pre,667)&&ST(close,667)==P101_SCENE_CLOSE&&!ST(pre,960)&&ST(play,1280)==P101_SCENE_PLAY);
 /* the replays' share: at once, then gone over eight frames; a shot whose prepass comes and goes stays near it */
 float g=0;g=p101_weight(g,P101_SCENE_PLAY);assert(g==0);g=p101_weight(g,P101_SCENE_CLOSE);assert(g==1);g=p101_weight(g,P101_SCENE_PLAY);assert(g==.875f);
 for(int i=0;i<7;i++)g=p101_weight(g,P101_SCENE_PLAY);
 assert(g==0&&p101_weight(1,P101_SCENE_MENU)==0);
 assert(p101_zoom_percent(NULL)==127&&p101_zoom_percent("0")==100&&p101_zoom_percent("115")==115&&p101_zoom_percent("900")==160&&p101_zoom_percent("x")==127);
 assert(p101_top(NULL)==52&&!p101_top("0")&&!p101_top("100")&&p101_top("70")==70&&p101_top("5")==50&&p101_top("x")==52);
 /* the present: a curve for a match scene shown a moment ago, none for menus, videos and before any scene */
 assert(p103_depth(P101_SCENE_PLAY,0,1000,1010,1)==P101_Z_PLAY&&p103_depth(P101_SCENE_CLOSE,1,1000,1500,99)==P101_Z_PLAY+P101_Z_SPAN&&p103_depth(P101_SCENE_CLOSE,1,1000,1501,99)==0);
 /* 186: a clock read before the scene was noted, and a stall of the game, keep the curve; a video or loading screen does not */
 assert(p103_depth(P101_SCENE_PLAY,0,1001,1000,1)==P101_Z_PLAY&&p103_depth(P101_SCENE_PLAY,0,1000,3400,1)==P101_Z_PLAY&&p103_depth(P101_SCENE_PLAY,0,1000,3400,P103_PICTURES)==P101_Z_PLAY&&p103_depth(P101_SCENE_PLAY,0,1000,3400,P103_PICTURES+1)==0);
 assert(p103_depth(P101_SCENE_MENU,0,1000,1010,1)==0&&p103_depth(0,1,0,10,1)==0&&NEAR(p103_depth(P101_SCENE_PLAY,.5f,5,5,1),.65,1e-6));
 assert(NEAR(p101_screen(.72f),.865,.001)&&NEAR(p101_screen(1),1,1e-6));
 assert(!p101_replay(NULL)&&!p101_replay("0")&&!p101_replay("100")&&p101_replay("5")==40&&p101_replay("60")==60&&!p101_replay("x"));
 /* the defaults: one curve for both, white at 191 of 255, the pitch below the knee */
 {const p101_bend a=p101_play(p101_top(NULL)),b=p101_close(p101_top(NULL),p101_replay(NULL));assert(a.k==b.k&&a.a==b.a&&NEAR(p101_curve(1,a)*255,191,.6)&&p101_curve(.42f,a)==.42f);}
 assert(p106_level(NULL)==73&&!p106_level("0")&&p106_level("5")==40&&p106_level("120")==120&&p106_level("900")==160&&p106_level("x")==73);
 assert(p106_scene(NULL)==74&&p106_scene("0")==100&&p106_scene("60")==60&&p106_scene("5")==40&&p106_scene("900")==130&&p106_scene("x")==74&&p106_scene("-3")==74);
}
/* a small picture in a sampled image, read through a linear filter that stops at its edges */
static void picture(void){
 const VkImageSubresourceRange all={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
 VkCommandBufferAllocateInfo ai={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,.commandPool=cp,.commandBufferCount=1};VkCommandBuffer cb;CK(vkAllocateCommandBuffers(dev,&ai,&cb));
 VkCommandBufferBeginInfo bi={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};CK(vkBeginCommandBuffer(cb,&bi));
 VkImageMemoryBarrier b={.sType=VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,.dstAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT,.newLayout=VK_IMAGE_LAYOUT_GENERAL,.srcQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED,.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED,.image=tex,.subresourceRange=all};
 vkCmdPipelineBarrier(cb,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,NULL,0,NULL,1,&b);
 VkBufferImageCopy bc={.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1},.imageExtent={TW,TH,1}};vkCmdCopyBufferToImage(cb,tb,tex,VK_IMAGE_LAYOUT_GENERAL,1,&bc);
 CK(vkEndCommandBuffer(cb));VkSubmitInfo si={.sType=VK_STRUCTURE_TYPE_SUBMIT_INFO,.commandBufferCount=1,.pCommandBuffers=&cb};CK(vkQueueSubmit(q,1,&si,VK_NULL_HANDLE));CK(vkQueueWaitIdle(q));vkFreeCommandBuffers(dev,cp,1,&cb);
}
/* a shader as it was, then patched at each depth; what: test_p101.frag's, or -1 = the push constants as they are. 1 = wrong */
static int compare(const char *name,VkShaderModule vs,const uint32_t *fw,size_t fn,const uint32_t *o,size_t on,int what){
 static float was[W*H*4];const VkViewport full={0,0,W,H,0,1};VkPipeline a=pipe_(vs,mod(fw,fn)),b=pipe_(vs,mod(o,on));
 draw(a,what,full);memcpy(was,px,sizeof was);
 /* the depths a host gives (0 to 1, all at 0, all at 1): the picture as it was */
 static const struct{float lo,hi,h;}at[]={{0,1,-1},{0,0,-1},{1,1,-1},{P101_Z_PLAY,P101_Z_PLAY,0},{P101_Z_PLAY+P101_Z_SPAN,P101_Z_PLAY+P101_Z_SPAN,1},{P101_Z_PLAY+.5f*P101_Z_SPAN,P101_Z_PLAY+.5f*P101_Z_SPAN,.5f}};
 const p101_bend bp=p101_play(72),bc=p101_close(72,72);
 for(unsigned m=0;m<sizeof at/sizeof *at;m++){
  VkViewport vp=full;vp.minDepth=at[m].lo;vp.maxDepth=at[m].hi;draw(b,what,vp);
  const float h=at[m].h;const p101_bend bd=h<0?p101_bend_of(.5f,1):(p101_bend){bp.k+h*(bc.k-bp.k),bp.a+h*(bc.a-bp.a)};
  unsigned bad=0,same=0,held=0;float top=0;
  for(int i=0;i<W*H;i++){
   const float *p=was+i*4,*g=px+i*4;const float l=.2126f*p[0]+.7152f*p[1]+.0722f*p[2];
   if(l!=l){bad+=!(g[1]==p[1]&&g[2]==p[2]);continue;}
   const float k=l>0?p101_curve(l,bd)/l:1;for(int j=0;j<3;j++){bad+=!NEAR(g[j],p[j]*k,3e-5);if(fabsf(p[0]-p[2])<.02f&&g[j]>top)top=g[j];}
   bad+=g[3]!=p[3];if(h<0||l<=bd.k)same++;else held++;
  }
  printf("P103 %s, depth %.2f to %.2f: %u wrong, %u pixels as they were, %u held, white %.3f\n",name,at[m].lo,at[m].hi,bad,same,held,(double)top);
  if(bad||!same||(h>=0&&!held)||!NEAR(top,h<0?1:h==0?.865:h==1?.72:top,.012))return 1;
 }
 return 0;
}
/* P119 (118.40.196): a shader as it was, then with the lighter dark tones, against the same in C. 1 = wrong */
static int shade(const char *name,VkShaderModule vs,const uint32_t *fw,size_t fn,uint32_t percent,int what,const char *file){
 static float was[W*H*4];const VkViewport full={0,0,W,H,0,1};size_t on=0;uint32_t *o=p119_shade(fw,fn,percent,&on);assert(o);
 if(file){FILE *h=fopen(file,"wb");assert(h&&fwrite(o,4,on,h)==on);fclose(h);}
 if(!vs){printf("P119 %s: %zu -> %zu words\n",name,fn,on);free(o);return 0;}
 draw(pipe_(vs,mod(fw,fn)),what,full);memcpy(was,px,sizeof was);draw(pipe_(vs,mod(o,on)),what,full);free(o);
 unsigned bad=0,more=0,white=0,nan=0;
 for(int i=0;i<W*H;i++){
  const float *p=was+i*4,*g=px+i*4;
  if(p[0]!=p[0]){const float a=p119_factor(fmaxf(p[1],p[2]),percent);nan++;bad+=!((g[1]==p[1]&&g[2]==p[2])||(NEAR(g[1],p[1]*a,3e-5)&&NEAR(g[2],p[2]*a,3e-5)));continue;}
  const float m=fmaxf(p[0],fmaxf(p[1],p[2])),f=p119_factor(m,percent);
  for(int j=0;j<3;j++)bad+=!NEAR(g[j],p[j]*f,3e-5)||g[j]<p[j]-1e-6f||(p[j]<=1&&g[j]>1.00001f);
  bad+=g[3]!=p[3];more+=f>1.02f;white+=m>=1&&g[0]==p[0]&&g[1]==p[1];
 }
 printf("P119 %s, %u %%: %u wrong, %u pixels lighter, %u whites as they were, %u not a number\n",name,percent,bad,more,white,nan);
 return bad||!more;
}
/* P106: what level.vert must find, in C */
static double st(double a,double b,double x){double t=(x-a)/(b-a);t=t<0?0:t>1?1:t;return t*t*(3-2*t);}
static double hold(double m,double t){if(!(m>t))return 1;const double M=pow(m,1/2.2),T=pow(t,1/2.2);return sqrt(T*(1-M)/fmax(M*(1-T),1e-6));}   /* 200: white stays white */
static double lift_;   /* 199: a dark pitch brought up to this part of the light; 0 as before */
static double rise(double m,double t,double cap){if(!(m<t)||!(m>0))return 1;const double M=pow(m,1/2.2),T=pow(t,1/2.2),r=sqrt(T*(1-M)/(M*(1-T)));return 1+st(.015,.045,m)*((r>cap?cap:r)-1);}   /* 211: 1.5 for a pitch, 1.4 without */
static bool graphics_;   /* 207, the compute shader: bright points exactly as the one beside them (in the 12 of one invocation) count for nothing */
static double field_;   /* 212: the pitch's own level; level_of: one for the whole picture, as the vertex stage alone has it */
static double others_;  /* and that of all else */
static double own_light=.155,own_n;   /* 214 (P153): the pitch's light in this match's play, and how many pictures said so */
static double ratio(double m,double t){const double M=pow(m,1/2.2),T=pow(t,1/2.2);return sqrt(T*(1-M)/(M*(1-T)));}
static double level_of(double tone){
 double mid=0,most=0,pitch=0,w=0,blaze=0,lit=0,side=0,sides=0;static double at[27][48][3];
 for(int y=0;y<27;y++)for(int x=0;x<48;x++){
  const double fx=(x+.5)/48*TW-.5,fy=(y+.5)/27*TH-.5;const int ix=(int)floor(fx),iy=(int)floor(fy);
  for(int j=0;j<3;j++){double s=0;for(int k=0;k<4;k++){int px_=ix+(k&1),py=iy+(k>>1);px_=px_<0?0:px_>=TW?TW-1:px_;py=py<0?0:py>=TH?TH-1:py;
    s+=((k&1)?fx-ix:1-fx+ix)*((k>>1)?fy-iy:1-fy+iy)*(double)texel[(py*TW+px_)*4+j];}
   at[y][x][j]=s;}
 }
 for(int y=0;y<27;y++)for(int x=0;x<48;x++){
  double c[3],of=1;for(int j=0;j<3;j++)c[j]=at[y][x][j]<=.04045?at[y][x][j]/12.92:pow((at[y][x][j]+.055)/1.055,2.4);
  for(int d=-1;d<=1&&graphics_;d+=2){if((d<0&&x%12==0)||(d>0&&x%12==11))continue;double p=0,q=0,e=0;
   for(int j=0;j<3;j++){p=fmax(p,at[y][x][j]);q=fmax(q,at[y][x+d][j]);e=fmax(e,fabs(at[y][x][j]-at[y][x+d][j]));}if(p>=.55&&q>=.55&&e<=.0045)of=0;}
  const double l=.2126*c[0]+.7152*c[1]+.0722*c[2],gr=c[1]/fmax(c[0],1e-4),bg=c[2]/fmax(c[1],1e-4),
   w_=st(.7,.9,l),green=of*st(1.08-.06*w_,1.3-.18*w_,gr)*(1-st(2.2,3,gr))*(1-st(.36+.12*w_,.5+.14*w_,bg))*st(.004,.012,l),h=green*st(.55,.7,l),k=green-h;
  const double u=of*(1-st(.30,.50,l));mid+=u*l;most+=u;side+=u*(1-green)*l;sides+=u*(1-green);pitch+=k*l;w+=k;blaze+=h*l;lit+=h;
 }
 const double board=st(.03,.10,lit/1296);pitch+=blaze*board;w+=lit*board;
 mid/=fmax(most,1e-3);pitch/=fmax(w,1e-3);const double sh=st(.06,.3,w/1296),up=fmin(lift_,tone),tr=st(.04,.12,most/1296),
  own=hold(mid,.110*tone)*rise(mid,.093*up,1.4),g=hold(pitch,.135*tone)*rise(pitch,.135*up,1.5),s=(1-sh)*(1+tr*(own-1))+sh*g;
 /* the compute shader's two, 214 */
 double aim=.150*pow(own_light/.155,.7*fmin(own_n/90,1));aim=(aim<.105?.105:aim>.21?.21:aim)*tone/1.15;const double like=sqrt(aim/.155),re=fmin(up/1.08,1),v=aim*pow(fmax(pitch,1e-4)/aim,.2);
 double g2=pitch>aim?hold(pitch,v):rise(pitch,v*re,1.35);g2=g2<.30?.30:g2>1.5?1.5:g2;const double o2=hold(mid,.110*tone*like)*rise(mid,.087*up*like,1.3);
 const double n=(1-sh)*(1+tr*(o2-1))+sh*(g2<1?pow(g2,.15)*fmax(o2,1):fmax(g2,o2)),f=st(.03,.10,w/1296);
 others_=n<.45?.45:n>1.5?1.5:n;
 /* 213, P152: the points that are neither pitch nor bright, towards one light */
 side/=fmax(sides,1e-3);double to_=.0713*tone*like;to_*=pow(fmax(side,1e-4)/to_,.3);double even_=1;
 if(side>to_)even_=hold(side,to_);else if(lift_>0&&side>0)even_=1+st(.006,.020,side)*(fmin(ratio(side,to_),1.25)-1);
 const double low=fmin(others_,.85);even_=fmax(even_,low+(others_-low)*st(.48,.58,w/1296));others_+=(even_-others_)*st(.12,.26,sides/1296);others_=others_<.45?.45:others_>1.5?1.5:others_;
 field_=(1-f)*(1+tr*(others_-1))+f*g2;field_=field_<.30?.30:field_>1.5?1.5:field_;return s<.45?.45:s>1.5?1.5:s;
}
/* A shot: grass of this green over the lower part (rows of 24), a stand above, white shirts in both */
static void shot(int rows,float lawn,float stand){
 for(int y=0;y<TH;y++)for(int x=0;x<TW;x++){float *t=texel+(y*TW+x)*4;const bool g=y>=TH-rows;const float s=stand*(x%3==y%2?1.4f:.7f),green=lawn*(1+.008f*(float)((x*5+y*3)%7-3));
  t[0]=g?green*.83f:s;t[1]=g?green:s*.95f;t[2]=g?green*.45f:s*1.05f;t[3]=1;if(x%13==5&&y%7==3)t[0]=t[1]=t[2]=.97f;for(int j=0;j<3;j++)t[j]=t[j]>1?1:t[j];}
 picture();
}
/* host pixel shader i with P106 in front, against the same picture without: the tone, then the curve, in C */
static int level(const char *name,const uint32_t *hv,size_t hvn,const uint32_t *hw,size_t hn,uint32_t percent,double *pitch){
 size_t vn=0,pn=0;uint32_t *vv=p106_vertex(hv,hvn,percent,80,0,&vn),*p=p103_curve_level(hw,hn,p101_top(NULL),0,true,0,&pn);assert(vv&&p);
 static float was[W*H*4];const VkViewport full={0,0,W,H,0,1};VkViewport at=full;
 draw(pipe_(mod(hv,hvn),mod(hw,hn)),-1,full);memcpy(was,px,sizeof was);
 VkPipeline b=pipe_(mod(vv,vn),mod(p,pn));
 draw(b,-1,full);for(int i=0;i<W*H*4;i++)if(!NEAR(px[i],was[i],2e-5)){printf("FAIL %s: a menu changed\n",name);return 1;}
 at.minDepth=at.maxDepth=P101_Z_PLAY;draw(b,-1,at);
 const double s=level_of(percent/100.0);const p101_bend bd=p101_play(p101_top(NULL));unsigned bad=0;double sum=0;int n=0;
 for(int i=0;i<W*H;i++){const float *q=was+i*4,*g=px+i*4;const float l=.2126f*q[0]+.7152f*q[1]+.0722f*q[2],m=p101_curve(p106_tone(l,(float)s),bd),k=l>0?m/l:1;
  for(int j=0;j<3;j++)bad+=!NEAR(g[j],q[j]*k,1.5e-3);
  if(g[1]>1.1f*g[0]&&g[0]>1.2f*g[2]){sum+=.2126*g[0]+.7152*g[1]+.0722*g[2];n++;}}
 *pitch=n?sum/n*255:0;printf("P106 %s, %u %%: level %.3f, %u wrong, pitch %.0f, white %.0f\n",name,percent,s,bad,*pitch,255*(double)p101_curve(p106_tone(1,(float)s),bd));
 free(vv);free(p);return bad>W*H/500;
}
/* 197: the level alone, no bend for the whites, then the lighter dark tones; menus with those only. 198: P122's light mixed with them */
static int even(const char *name,const uint32_t *hv,size_t hvn,const uint32_t *hw,size_t hn,uint32_t look,double *before,double *after){
 size_t vn=0,pn=0;uint32_t *vv=p106_vertex(hv,hvn,P119_EVEN|P106_LIFT(lift_*100+.5),100,0,&vn),*p=p119_last(hw,hn,1,0,P119_SHADE,look,&pn);assert(vv&&p);
 static float was[W*H*4];const VkViewport full={0,0,W,H,0,1};draw(pipe_(mod(hv,hvn),mod(hw,hn)),-1,full);memcpy(was,px,sizeof was);
 const VkPipeline b=pipe_(mod(vv,vn),mod(p,pn));free(vv);free(p);const double s=level_of(P119_EVEN/100.0);unsigned bad=0,n=0,reds=0,others=0;double x=0,y=0,white=0;
 for(int menu=2;menu>=0;menu--){VkViewport at=full;if(menu<2)at.minDepth=at.maxDepth=menu?P101_Z_PLAY+P101_Z_SPAN:P101_Z_PLAY;draw(b,-1,at);
  for(int i=0;i<W*H;i++){const float *q=was+i*4,*g=px+i*4;const float l=.2126f*q[0]+.7152f*q[1]+.0722f*q[2],k=menu>1||!(l>0)?1:p106_tone(l,(float)s)/l,m=k*fmaxf(q[0],fmaxf(q[1],q[2])),mix=menu>1?0:(float)look/100,lead=p152_grass(q[0],q[1],q[2]),light_=p145_factor(m)*(1-lead)+p122_factor(m)*lead,f=k*(light_*mix+(menu>1?p119_factor(m,P119_SHADE):p119_factor(fminf(m,1),P119_SHADE))*(1-mix)),red=menu>1?1:p122_red(q[0],q[1],q[2],look,(float)s);
   others+=!menu&&lead<=0;
   float want[3];for(int j=0;j<3;j++)want[j]=q[j]*f*(j?1:red);
   if(menu<2)p153_soften(want,q[0],q[1],q[2],look);
   for(int j=0;j<3;j++)bad+=!NEAR(g[j],want[j],1.5e-3);
   reds+=red<.96f;if(!menu&&g[0]>white)white=g[0];
   if(!menu&&g[1]>1.1f*g[0]&&g[0]>1.2f*g[2]){x+=(double)l;y+=.2126*g[0]+.7152*g[1]+.0722*g[2];n++;}}}
 *before=n?x/n*255:0;*after=n?y/n*255:0;printf("P119 %s, look %u: level %.3f, %u wrong, pitch %.0f -> %.0f, white %.0f, %u greens with less red, %u not green\n",name,look,s,bad,*before,*after,255*white,reds,others);
 return bad>W*H/250||(look==100&&(white>.885||(n>W*H/4&&!reds)))||(!look&&reds);
}
/* 188, 189: the level held. A picture's own level at a cut, the same one while the picture trembles, close behind when the game's own light
 * moves; the scenes' share at a cut and slowly inside a shot. */
static double held_draw(VkPipeline p,uint32_t scene){VkViewport at={0,0,W,H,P101_Z_PLAY,P101_Z_PLAY};first_instance=scene;draw(p,-1,at);first_instance=0;return px[(20*W+7)*4+1];}
static VkPipeline light_pipe(uint32_t percent,uint32_t scene,uint64_t at){
 if(!light_pl){const VkPushConstantRange r={VK_SHADER_STAGE_COMPUTE_BIT,0,4};const VkPipelineLayoutCreateInfo li={.sType=VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,.setLayoutCount=1,.pSetLayouts=&set_layout,.pushConstantRangeCount=1,.pPushConstantRanges=&r};CK(vkCreatePipelineLayout(dev,&li,NULL,&light_pl));}
 size_t n=0;uint32_t *w=p106_light(percent,scene,at,&n);assert(w);
 const VkComputePipelineCreateInfo ci={.sType=VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO,.stage={.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,.stage=VK_SHADER_STAGE_COMPUTE_BIT,.module=mod(w,n),.pName="main"},.layout=light_pl};
 VkPipeline p;CK(vkCreateComputePipelines(dev,VK_NULL_HANDLE,1,&ci,NULL,&p));free(w);return p;
}
/* 190: 189's way and the compute shader side by side, each picture measured afresh (since 207 they follow at another speed): the same kind, each its level by C (213: a
 * stand has one of its own in the compute shader, P152), and without a pitch the picture on the screen is what that level makes of the plain one */
static int same(const char *name,const uint32_t *hv,size_t hvn,const uint32_t *hw,size_t hn){
 size_t vn=0,pn=0;uint32_t *vv=p106_vertex(hv,hvn,73|P106_LIFT(70),74,kept_at+160,&vn),*p=p103_curve_level(hw,hn,p101_top(NULL),0,true,kept_at+160,&pn);assert(vv&&p);const VkPipeline a=pipe_(mod(vv,vn),mod(p,pn));free(vv);free(p);
 vv=p106_vertex_seen(hv,hvn,kept_at+80,&vn);p=p103_curve_level(hw,hn,p101_top(NULL),0,2,0,&pn);assert(vv&&p);const VkPipeline b=pipe_(mod(vv,vn),mod(p,pn));free(vv);free(p);
 const VkPipeline cs=light_pipe(73|P106_LIFT(70),74,kept_at+80),plain_=pipe_(mod(hv,hvn),mod(hw,hn));static float was[W*H*4];double stands=0,shown=0;unsigned cuts=0,seed=7,lawns=0;int rows=0;
 for(int i=0;i<120;i++){
  memset(kept+20,0,160);
  seed=seed*1103515245u+12345u;const unsigned n=seed>>16;
  if(i%17==0||i%29==0){rows=(int)(n%4)*6;rows+=rows?5:0;shot(rows,.30f+.05f*(float)(n%9),.2f+.05f*(float)(n%11));
   for(int q=0;q<TW*TH;q++)for(int j=0;j<3;j++)texel[q*4+j]=fminf(.95f,texel[q*4+j])*(rows?j==2?1.f-.95f*(float)(q%TW)/TW:1:q%TW%3==j?.9f:1);}   /* no two points alike side by side, whatever is mixed: no graphic */
  else for(int j=0;j<TW*TH*4;j++)if(j%4<3)texel[j]=fminf(1,texel[j]*(1.f+.002f*(float)((int)((n+(unsigned)j)%7)-3)));
  picture();
  const uint32_t scene=i/20%2;
  held_draw(a,scene);draw(plain_,-1,(VkViewport){0,0,W,H,0,1});memcpy(was,px,sizeof was);light_cs=cs;held_draw(b,scene);light_cs=VK_NULL_HANDLE;
  cuts+=kept[41]<2;lawns+=rows>0;
  const double t=.73*(scene?.74:1);lift_=.70;graphics_=false;const double u=level_of(t);graphics_=true;(void)level_of(t);lift_=0;stands=fmax(stands,fabs(others_-u));
  if(!NEAR(kept[40],u,1e-3)||!NEAR(kept[26],field_,1e-3)||!NEAR(kept[20],others_,1e-3)||!NEAR(kept[41],kept[21],3e-3)){printf("FAIL %s: picture %d (%d rows), %.5f %.5f %.5f, by C %.5f %.5f %.5f, kinds %.3f %.3f\n",name,i,rows,kept[40],kept[26],kept[20],u,field_,others_,kept[41],kept[21]);return 1;}
  if(!rows){const p101_bend bd=p101_play(p101_top(NULL));unsigned off=0;for(int j=0;j<W*H;j++){const float *x=was+j*4,*g=px+j*4;const float l=.2126f*x[0]+.7152f*x[1]+.0722f*x[2],e=l>0?p101_curve(p106_tone(l,kept[20]),bd)/l:1;
   for(int c=0;c<3;c++){off+=!NEAR(g[c],x[c]*e,2e-3);shown=fmax(shown,fabs(g[c]-x[c]*e));}}
   if(off>W*H/250){printf("FAIL %s: picture %d, %u values on the screen are not C's, at most %.4f off\n",name,i,off,shown);return 1;}}
 }
 printf("P106 %s: vertex stage and compute shader side by side, 120 pictures, %u afresh, %u with a pitch: each as C has it, up to %.3f apart; on the screen at most %.4f from C\n",name,cuts,lawns,stands,shown);
 if(cuts!=120||lawns<20||lawns>100)return 1;
 const float bad[4]={NAN,0,0,0};memset(kept+20,0,80);memcpy(kept+20,bad,16);draw(b,-1,(VkViewport){0,0,W,H,P101_Z_PLAY,P101_Z_PLAY});for(int j=0;j<W*H*4;j++)if(!(px[j]==px[j])){puts("FAIL not a number shown");return 1;}
 return 0;
}
/* 212: of the compute shader's two levels the pitch's is the one these follow */
#define PITCH_AT 6
/* 199: a dark pitch brought up: steady while the picture trembles, never lighter while the game takes the light away, at once at a cut */
static int raised(const char *name,const uint32_t *hv,size_t hvn,const uint32_t *hw,size_t hn){
 size_t vn=0,pn=0;const uint64_t at=kept_at+80;const float *k=kept+20;
 uint32_t *vv=p106_vertex_seen(hv,hvn,at,&vn),*p=p119_last(hw,hn,2,0,P119_SHADE,100,&pn);assert(vv&&p);const VkPipeline b=pipe_(mod(vv,vn),mod(p,pn));free(vv);free(p);
 light_cs=light_pipe(P119_EVEN|P106_LIFT(P124_RAISE),100,at);memset(kept+20,0,80);lift_=P124_RAISE/100.0;const double tone=P119_EVEN/100.0;
 shot(20,.36f,.2f);held_draw(b,1);double lo=9,hi=0,mlo=9,mhi=0;const double first=k[PITCH_AT];int bad=!NEAR(first,(level_of(tone),field_),2e-3)||first<1.05||first>1.29;
 for(int i=0;i<30;i++){shot(20,.36f+.0028f*(float)((i*7)%5-2),.2f);(void)level_of(tone);const double m=field_;held_draw(b,1);lo=fmin(lo,k[PITCH_AT]);hi=fmax(hi,k[PITCH_AT]);mlo=fmin(mlo,m);mhi=fmax(mhi,m);}
 bad+=!(mhi-mlo>.008&&hi-lo<.2*(mhi-mlo));double was=2,up=0;
 for(int i=0;i<=20;i++){shot(20,.36f*(1-.05f*(float)i),.2f*(1-.05f*(float)i));const double g=held_draw(b,1);up=fmax(up,g-was);was=g;}
 bad+=up>1/255.||was>.01;   /* less than one step of the screen */held_draw(b,1);shot(20,.45f,.3f);   /* (black for a second picture, then the cut) */
 held_draw(b,1);bad+=!NEAR(k[PITCH_AT],(level_of(tone),field_),2e-3);
 printf("P124 %s: raised to %.3f, measured %.4f to %.4f, shown %.4f to %.4f; fading out at most %.4f lighter\n",name,first,mlo,mhi,lo,hi,up);light_cs=VK_NULL_HANDLE;lift_=0;
 if(bad)puts("FAIL P124");
 return bad;
}
/* 202: a picture without a pitch: brought up when dark; as light with a white sky over it as without; a white card over it changes nothing; never lighter while it fades out */
static void stand_(float s,int sky){for(int y=0;y<TH;y++)for(int x=0;x<TW;x++){float *t=texel+(y*TW+x)*4;const float v=y<sky?.97f:s*(x%3==y%2?1.4f:.7f);t[0]=v;t[1]=y<sky?v:v*.95f;t[2]=y<sky?v:v*1.05f;t[3]=1;}picture();}
#define SKY 16   /* rows; its edge falls between two rows of points */
static int plain(const char *name,const uint32_t *hv,size_t hvn,const uint32_t *hw,size_t hn){
 size_t vn=0,pn=0;const uint64_t at=kept_at+80;const float *k=kept+20;
 uint32_t *vv=p106_vertex_seen(hv,hvn,at,&vn),*p=p119_last(hw,hn,2,0,P119_SHADE,100,&pn);assert(vv&&p);const VkPipeline b=pipe_(mod(vv,vn),mod(p,pn));free(vv);free(p);
 light_cs=light_pipe(P119_EVEN|P106_LIFT(P124_RAISE),100,at);lift_=P124_RAISE/100.0;const double tone=P119_EVEN/100.0;double g[5];int bad=0;
#define FRESH(s,sky) (memset(kept+20,0,80),stand_(s,sky),held_draw(b,1),(double)k[0])
 g[0]=FRESH(.29f,0);(void)level_of(tone);bad+=!NEAR(g[0],others_,2e-3)||g[0]<1.05;g[1]=FRESH(.29f,SKY);(void)level_of(tone);bad+=!NEAR(g[1],others_,2e-3)||!NEAR(g[1],g[0],.02);
 g[2]=FRESH(.55f,0);g[3]=FRESH(.55f,SKY);bad+=g[2]>.95||!NEAR(g[2],g[3],.02);
 (void)FRESH(.29f,SKY);const float was=k[0];stand_(.29f,TH);held_draw(b,1);held_draw(b,1);bad+=fabsf(k[0]-was)>1e-4f;g[4]=k[0];
 (void)FRESH(.29f,0);double last=2,up=0;for(int i=0;i<=20;i++){stand_(.29f*(1-.05f*(float)i),0);const double v=held_draw(b,1);up=fmax(up,v-last);last=v;}bad+=up>1/255.||last>.01;
#undef FRESH
#undef SKY
 printf("P106 %s, no pitch: dark %.3f, with a white sky %.3f; light %.3f, with it %.3f; a white card %.3f; fading out at most %.4f lighter\n",name,g[0],g[1],g[2],g[3],g[4],up);light_cs=VK_NULL_HANDLE;lift_=0;
 if(bad){puts("FAIL P106 without a pitch");return bad;}
 /* 213, P152: the same pitch before stands from .22 to .52 of the screen: shown nearer to one another; and in play (the pitch two thirds of the picture) no stand goes down */
 light_cs=light_pipe(P119_EVEN|P106_LIFT(P124_RAISE),100,at);lift_=P124_RAISE/100.0;double lo=9,hi=0;float least=9;
 for(int i=0;i<=10;i++)for(int play=0;play<2;play++){const float s=.22f+.03f*(float)i;shot(play?17:12,.36f,s);picture();memset(kept+20,0,80);held_draw(b,1);(void)level_of(tone);
  if(!NEAR(k[0],others_,2e-3)||!NEAR(k[PITCH_AT],field_,2e-3)){printf("FAIL P152 %s: a stand at %.2f, %d: %.4f %.4f, by C %.4f %.4f\n",name,s,play,k[0],k[PITCH_AT],others_,field_);bad++;}
  if(play)least=fminf(least,k[0]);else{const double o=pow(p106_tone((float)pow(s,2.2),k[0]),1/2.2);lo=fmin(lo,o);hi=fmax(hi,o);}}
 printf("P152 %s: stands from .22 to .52 of the screen, 1 to %.2f: shown as 1 to %.2f; in play the least level %.3f\n",name,.52/.22,hi/lo,least);light_cs=VK_NULL_HANDLE;lift_=0;
 bad+=hi/lo>1.95||least<.98f;if(bad)puts("FAIL P152");
 return bad;
}
/* what is due to the level followed: the pitch's own with the compute shader */
static const float *due_k;static unsigned at_;   /* 214: without a pitch in view the pitch's level stays where it is: there all else's is followed */
static double due(bool cs,double tone){if(due_k&&due_k[9]>0){own_light=due_k[8];own_n=due_k[9];}const double one=level_of(tone);own_light=.155;own_n=0;return !cs?one:at_?field_:others_;}
static int held(const char *name,const uint32_t *hv,size_t hvn,const uint32_t *hw,size_t hn,unsigned slot,bool cs){
 size_t vn=0,pn=0;const uint64_t at=kept_at+80*slot;const float *k=kept+20*slot;
 uint32_t *vv=cs?p106_vertex_seen(hv,hvn,at,&vn):p106_vertex(hv,hvn,70,80,at,&vn),*p=p103_curve_level(hw,hn,p101_top(NULL),0,cs?2:1,cs?0:at,&pn);assert(vv&&p);
 light_cs=cs?light_pipe(70,80,at):VK_NULL_HANDLE;memset(kept+20*slot,0,80);
 const VkPipeline b=pipe_(mod(vv,vn),mod(p,pn));free(vv);free(p);
 const float other=kept[20*(slot^1)];
#define AGE (floor(k[1]/2))
#define KIND (k[1]-2*AGE)
#define STEP .0121                       /* level.vert's STEP, and what 32 bits add */
 graphics_=cs;due_k=cs?k:NULL;at_=cs?PITCH_AT:0;const double fast=cs?.12:STEP;          /* 207: the compute shader closes a lasting difference by half a picture */
#define WANT(x) do{if(!(x)){printf("FAIL %s held: %s (level %.4f, age %.0f, kind %.3f, measured %.4f, line %d)\n",name,#x,k[at_],AGE,KIND,due(cs,.7),__LINE__);return 1;}}while(0)
 shot(20,.50f,.3f);const double a=due(cs,.7);held_draw(b,0);WANT(NEAR(k[at_],a,2e-3)&&k[1]==0);
 double lo=9,hi=0,mlo=9,mhi=0;                                    /* a trembling picture: about 1.5 % of light each way */
 for(int i=0;i<30;i++){shot(20,.50f+.004f*(float)((i*7)%5-2),.3f);const double m=due(cs,.7);held_draw(b,0);lo=fmin(lo,k[at_]);hi=fmax(hi,k[at_]);mlo=fmin(mlo,m);mhi=fmax(mhi,m);}
 printf("P106 %s held: measured %.4f to %.4f, shown %.4f to %.4f\n",name,mlo,mhi,lo,hi);WANT(AGE==30&&KIND==0&&mhi-mlo>.008&&(hi-lo)<.2*(mhi-mlo));
 shot(20,.62f,.3f);const double cut=due(cs,.7);held_draw(b,0);WANT(NEAR(k[at_],cut,2e-3)&&AGE==0&&cut<a-.03);       /* a cut: at once */
 double far=0,was=k[at_],most=0,step=0;int age=0;
 for(int r=0;r<2;r++)for(int i=1;i<=16;i++){                              /* the game's own light, down and up in a quarter of a second, no cut */
  shot(20,r?.46f+.01f*(float)i:.62f-.01f*(float)i,.3f);held_draw(b,0);far=fmax(far,fabs(k[at_]-due(cs,.7)));step=fmax(step,fabs(k[at_]-was));was=k[at_];WANT(AGE==++age);}
 printf("P106 %s held: the game's light moving, at most %.4f from the measured, %.4f a picture\n",name,far,step);WANT(far<.14&&step<(cs?.016:STEP));   /* 211: the compute shader comes up faster */
 for(int i=0;i<80;i++)held_draw(b,0);
 WANT(NEAR(k[at_],due(cs,.7),4e-3));                                       /* and none of it left */
 at_=0;shot(0,0,.75f);held_draw(b,0);const double play=k[at_],scene=due(cs,.7*.8);WANT(NEAR(play,due(cs,.7),2e-3)&&AGE==0);
 held_draw(b,1);WANT(AGE==1&&KIND==1&&play-k[at_]<fast&&play>scene+.03);      /* a replay named one picture late: it comes, and does not jump (200) */
 for(int i=0;i<90;i++)held_draw(b,1);
 WANT(NEAR(k[at_],scene,4e-3));
 for(int i=0;i<3;i++)held_draw(b,0);
 WANT(fabs(k[at_]-scene)<.006&&KIND>.9);for(int i=0;i<3;i++)held_draw(b,1);WANT(KIND==1&&fabs(k[at_]-scene)<.006);   /* the kind gone for three pictures: nothing seen */
 was=k[at_];for(int i=0;i<200;i++){held_draw(b,0);most=fmax(most,fabs(k[at_]-was));was=k[at_];}
 WANT(KIND==0&&most<STEP&&NEAR(k[at_],play,4e-3));                         /* gone for good without a cut: no jump, and there in the end */
 was=k[at_];shot(0,0,.71f);held_draw(b,1);WANT(AGE==0&&KIND==1&&fabs(k[at_]-was)<STEP);   /* a cut to much the same light, the kind due */
 shot(0,0,.75f);held_draw(b,0);WANT(AGE==0&&KIND==0);
 at_=cs?PITCH_AT:0;
 /* 200: a dissolve over 24 pictures and a bright board wiped over the picture in 12 and off again: what is measured jumps about, the level walks */
 {static float x[TW*TH*4],y[TW*TH*4];double jump=0,m=0,mw=0;
 shot(20,.40f,.25f);memcpy(x,texel,sizeof x);for(int i=0;i<3;i++)held_draw(b,0);WANT(AGE>=1);shot(4,.55f,.75f);memcpy(y,texel,sizeof y);
 memcpy(texel,x,sizeof x);picture();for(int i=0;i<90;i++)held_draw(b,0);
 was=k[at_];mw=due(cs,.7);
 for(int i=0;i<=48;i++){
  if(i<=24)for(int j=0;j<TW*TH*4;j++)texel[j]=x[j]+(y[j]-x[j])*(float)i/24;
  else for(int n=0;n<TW*TH;n++){const int e=i<=36?(i-24)*TW/12:TW-(i-36)*TW/12;for(int j=0;j<4;j++)texel[n*4+j]=n%TW<e?.95f:y[n*4+j];}
  picture();held_draw(b,0);const double g=due(cs,.7);m=fmax(m,fabs(g-mw));mw=g;jump=fmax(jump,fabs(k[at_]-was));was=k[at_];}
 printf("P106 %s held: a dissolve and a wipe, measured %.4f from one picture to the next, shown %.4f\n",name,m,jump);WANT(jump<fast&&m>2*STEP);
 for(int i=0;i<90;i++)held_draw(b,0);
 WANT(NEAR(k[at_],due(cs,.7),4e-3));shot(20,.62f,.2f);held_draw(b,0);WANT(AGE==0&&NEAR(k[at_],due(cs,.7),2e-3));shot(0,0,.75f);held_draw(b,0);held_draw(b,0);for(int i=0;i<90;i++)held_draw(b,0);}
 /* 207: the pitch twice as bright while the picture still moves, so no cut is seen: a white blaze of some 35 pictures before, over in 8 now (the stand darker, so that it is not the same picture lighter all over: that is met at once, 216, settles()); and a wiped card alone is no reason for anything */
 if(cs){
  shot(20,.40f,.25f);for(int i=0;i<90;i++)held_draw(b,0);
  const double from=k[at_];shot(20,.50f,.25f);held_draw(b,0);shot(20,.80f,.10f);int n=0;held_draw(b,0);const double want=due(cs,.7);WANT(AGE==0&&k[at_]-want>.08);
  while(n<40&&k[at_]>want*1.08){held_draw(b,0);n++;}
  printf("P106 %s held: a brighter pitch seen moving, %.3f to %.3f: within 8 %% after %d more pictures\n",name,from,want,n);WANT(n<=10);
  for(int i=0;i<90;i++)held_draw(b,0);
  WANT(NEAR(k[at_],want,4e-3));
  shot(20,.40f,.25f);for(int i=0;i<90;i++)held_draw(b,0);
  static float y[TW*TH*4];memcpy(y,texel,sizeof y);const double steady=k[at_];double off=0;
  for(int i=1;i<=12;i++){for(int q=0;q<TW*TH;q++)if(q%TW<i*TW/16)for(int j=0;j<3;j++)texel[q*4+j]=.97f;picture();held_draw(b,0);off=fmax(off,fabs(k[at_]-steady));}
  printf("P106 %s held: a white card wiped over three quarters of it: at most %.4f\n",name,off);WANT(off<.04);
  shot(0,0,.75f);held_draw(b,0);held_draw(b,0);for(int i=0;i<90;i++)held_draw(b,0);}
 at_=0;for(int j=0;j<20;j++)kept[20*slot+j]=NAN;
 held_draw(b,0);WANT(NEAR(k[at_],due(cs,.7),2e-3)&&k[1]==0);
 WANT(!memcmp(&other,&kept[20*(slot^1)],4));                                /* no other pair's place */
 light_cs=VK_NULL_HANDLE;return 0;
}
/* 212: a pitch the game puts on the screen near white, a stand as always behind it (a replay of the 211 run): the pitch as in play, all else hardly darker, by the pixel and in C; skin
 * less near white; and bright green on a board is no pitch */
static int blazing(const char *name,const uint32_t *hv,size_t hvn,const uint32_t *hw,size_t hn){
 size_t vn=0,pn=0,on=0;const uint64_t at=kept_at+80;const float *k=kept+20;static float was[W*H*4];int bad=0;
 const VkViewport full={0,0,W,H,0,1};const VkPipeline plain_=pipe_(mod(hv,hvn),mod(hw,hn));
 uint32_t *vv=p106_vertex_seen(hv,hvn,at,&vn),*p=p119_last(hw,hn,2,0,P119_SHADE,100|P145_SKIN(P145_SKIN_DEFAULT),&pn);assert(vv&&p);const VkPipeline b=pipe_(mod(vv,vn),mod(p,pn));free(vv);free(p);
 assert(!p119_last(hw,hn,2,at,60,100,&on)&&!p119_last(hw,hn,3,0,60,100,&on)&&!p119_last(hw,hn,2,0,60,100|P145_SKIN(21),&on));
 const VkPipeline cs=light_pipe(P119_EVEN|P106_LIFT(P124_RAISE),100,at);lift_=P124_RAISE/100.0;const double tone=P119_EVEN/100.0;double lo=999,hi=0,stand=9;
 for(int i=0;i<8;i++){
  const float lawn[8]={.28f,.40f,.50f,.62f,.78f,.90f,.96f,.99f};shot(i==5?8:14,lawn[i],.40f);
  for(int q=0;q<TW*TH/3;q++)if(q%5==2){texel[q*4]=1;texel[q*4+1]=.82f;texel[q*4+2]=.62f;}   /* faces */
  picture();light_cs=VK_NULL_HANDLE;draw(plain_,-1,full);memcpy(was,px,sizeof was);
  light_cs=cs;memset(kept+20,0,80);held_draw(b,1);(void)level_of(tone);double sum=0,all=0,dark=0;int n=0,m_=0;unsigned off=0;
  bad+=!NEAR(k[0],others_,2e-3)||!NEAR(k[PITCH_AT],field_,2e-3)||k[0]<.80;
  for(int j=0;j<W*H;j++){const float *x=was+j*4,*g=px+j*4;const float l=.2126f*x[0]+.7152f*x[1]+.0722f*x[2],lead=p152_grass(x[0],x[1],x[2]),e=(float)others_+((float)field_-(float)others_)*lead,f1=l>0?p106_tone(l,e)/l:1,m=f1*fmaxf(x[0],fmaxf(x[1],x[2])),
    f=f1*(p145_factor(m)*p145_skin_factor(p145_skin(x[0],x[1],x[2]),m,P145_SKIN_DEFAULT)*(1-lead)+p122_factor(m)*lead);
   float want[3];for(int c=0;c<3;c++)want[c]=x[c]*f*(c?1:p122_red(x[0],x[1],x[2],100,(float)field_));
   p153_soften(want,x[0],x[1],x[2],100);for(int c=0;c<3;c++)off+=!NEAR(g[c],want[c],2e-3);
   const double o=255*(.2126*g[0]+.7152*g[1]+.0722*g[2]);if(lead>=1&&x[0]>1.2f*x[2]){sum+=o;n++;}else if(l<.6f&&lead<=0){dark+=o/255;all+=l;m_++;}}
  if(off>W*H/250){printf("FAIL %s: %u values are not C's\n",name,off);bad++;}
  if(n<W*H/8){puts("FAIL no pitch in it");bad++;}
  sum/=n;lo=fmin(lo,sum);hi=fmax(hi,sum);stand=fmin(stand,dark/all);
 }
 printf("P147 %s: the pitch from .28 to .99 of the game's green: shown at %.0f to %.0f of 255; the stand at least %.2f of what the game had\n",name,lo,hi,stand);
 bad+=hi>112||lo<70||stand<.90;
 /* washed out by the game, with a little of its green left: still a pitch; a yellow shirt washed out as far: none */
 {double e[2];for(int y_=0;y_<2;y_++){shot(14,.9f,.40f);for(int q=0;q<TW*TH;q++)if(q/TW>=TH-14){texel[q*4]=y_?.99f:.94f;texel[q*4+1]=.99f;texel[q*4+2]=y_?.75f:.64f;}
   for(int q=0;q<TW*TH;q++)if(q%2)texel[q*4+2]-=.02f;
   picture();memset(kept+20,0,80);held_draw(b,1);(void)level_of(tone);bad+=!NEAR(k[0],others_,2e-3)||!NEAR(k[PITCH_AT],field_,2e-3);e[y_]=k[PITCH_AT];}
  printf("P147 %s: washed out with some green left %.3f, with none %.3f\n",name,e[0],e[1]);bad+=e[0]>.45||e[1]<.7;}
 /* a lime board over 2 %% of the picture, a face, a white kit, a red graphic */
 shot(0,0,.40f);for(int y=10;y<12;y++)for(int x=0;x<TW/4;x++){float *t=texel+(y*TW+x)*4;t[0]=.75f;t[1]=.98f;t[2]=.40f;}picture();memset(kept+20,0,80);held_draw(b,1);(void)level_of(tone);bad+=!NEAR(k[PITCH_AT],k[0],.05)||!NEAR(k[0],others_,2e-3);
 printf("P147 %s: a lime board without a pitch: levels %.3f and %.3f\n",name,k[0],k[PITCH_AT]);light_cs=VK_NULL_HANDLE;lift_=0;
 if(bad)puts("FAIL P147");
 return bad;
}
/* 221 (P161): replays and scenes softer: play not a bit different from what it was; a scene as the rule in C has it, darker everywhere it was light, by the pixel */
static int softer(const char *name,const uint32_t *hv,size_t hvn,const uint32_t *hw,size_t hn){
 size_t vn=0,on=0;const uint64_t at=kept_at+80;static float was[W*H*4],old[2][W*H*4];int bad=0;const float *k=kept+20;const VkViewport full={0,0,W,H,0,1};
 const VkPipeline plain_=pipe_(mod(hv,hvn),mod(hw,hn));uint32_t *vv=p106_vertex_seen(hv,hvn,at,&vn);VkPipeline b[2],cs[2];
 for(int i=0;i<2;i++){size_t pn=0;uint32_t *p=p119_last(hw,hn,2,0,P119_SHADE,100|P145_SKIN(P145_SKIN_DEFAULT)|P161_SOFT(i?P161_SOFT_DEFAULT:0),&pn);assert(vv&&p);b[i]=pipe_(mod(vv,vn),mod(p,pn));free(p);cs[i]=light_pipe(P119_EVEN|P106_LIFT(P124_RAISE),i?P161_SCENE_DEFAULT:100,at);}
 free(vv);assert(!p119_last(hw,hn,2,0,60,100|P161_SOFT(P161_MOST+1),&on)&&!p119_last(hw,hn,1,at,60,100|P161_SOFT(4),&on));
 double white[2]={0,0},all[2]={0,0};lift_=P124_RAISE/100.0;
 for(int i=0;i<6;i++){
  const float lawn[6]={.28f,.40f,.50f,.62f,.78f,.96f};shot(i%3?14:8,lawn[i],.40f);
  for(int q=0;q<TW*TH/3;q++){if(q%5==2){texel[q*4]=1;texel[q*4+1]=.82f;texel[q*4+2]=.62f;}if(q%7==3)texel[q*4]=texel[q*4+1]=texel[q*4+2]=.97f;}   /* faces, white shirts */
  picture();light_cs=VK_NULL_HANDLE;draw(plain_,-1,full);memcpy(was,px,sizeof was);
  for(uint32_t scene=0;scene<2;scene++){
   for(int v=0;v<2;v++){light_cs=cs[v];memset(kept+20,0,80);held_draw(b[v],scene);if(!v)memcpy(old[scene],px,sizeof old[0]);}
   if(!scene){if(memcmp(old[0],px,sizeof old[0])){for(int j=0;j<W*H*4;j++)if(!NEAR(old[0][j],px[j],1e-6)){printf("FAIL %s: play is not as it was\n",name);bad++;break;}}continue;}
   if(k[1]-2*floorf(k[1]/2)!=1){puts("FAIL not a scene");bad++;}
   unsigned off=0,up=0;
   for(int j=0;j<W*H;j++){const float *x=was+j*4,*g=px+j*4,*o=old[1]+j*4;const float l=.2126f*x[0]+.7152f*x[1]+.0722f*x[2],lead=p152_grass(x[0],x[1],x[2]),e=k[0]+(k[PITCH_AT]-k[0])*lead,f1=l>0?p106_tone(l,e)/l:1,m=f1*fmaxf(x[0],fmaxf(x[1],x[2])),
     f=f1*(p145_factor(m)*p161_factor(p145_skin(x[0],x[1],x[2]),m,P145_SKIN_DEFAULT,1,P161_SOFT_DEFAULT)*(1-lead)+p122_factor(m)*lead);
    float want[3];for(int c=0;c<3;c++)want[c]=x[c]*f*(c?1:p122_red(x[0],x[1],x[2],100,k[PITCH_AT]));
    p153_soften(want,x[0],x[1],x[2],100);for(int c=0;c<3;c++){off+=!NEAR(g[c],want[c],2e-3);up+=g[c]>o[c]+2e-3f;}
    if(x[0]>.94f&&x[2]>.94f){white[0]+=o[1];white[1]+=g[1];}all[0]+=o[1];all[1]+=g[1];}
   if(off>W*H/250||up>W*H/250){printf("FAIL %s: %u values are not C's, %u lighter than before\n",name,off,up);bad++;}
  }
 }
 light_cs=VK_NULL_HANDLE;lift_=0;
 printf("P161 %s: a scene is at %.1f %% of the screen value it had, its whites at %.1f %%; play the same\n",name,100*all[1]/all[0],100*white[1]/white[0]);
 bad+=!(all[1]/all[0]>.90&&all[1]/all[0]<.98&&white[1]/white[0]>.80&&white[1]/white[0]<.93);
 if(bad)puts("FAIL P161");
 return bad;
}
/* 214, P153: the pitch has the light of its own match, and the other cameras of that match come near it; a menu forgets it */
static double lawn_seen(void){double s=0;int n=0;for(int y=H*4/5;y<H;y++)for(int x=0;x<W;x++){s+=px[(y*W+x)*4+1];n++;}return s/n*255;}
static int hours(const char *name,const uint32_t *hv,size_t hvn,const uint32_t *hw,size_t hn){
 size_t vn=0,pn=0;const uint64_t at=kept_at+80;const float *k=kept+20;int bad=0;double shown[4][3],own[4];
 uint32_t *vv=p106_vertex_seen(hv,hvn,at,&vn),*p=p119_last(hw,hn,2,0,P119_SHADE,100|P145_SKIN(16),&pn);assert(vv&&p);const VkPipeline b=pipe_(mod(vv,vn),mod(p,pn));free(vv);free(p);
 light_cs=light_pipe(P119_EVEN|P106_LIFT(P124_RAISE),100,at);memset(kept+20,0,80);
 for(int h=0;h<4;h++){const float lawn[4]={.38f,.43f,.48f,.54f};
  told=8;shot(0,0,.3f);held_draw(b,0);bad+=k[9]!=0;told=2;
  shot(20,lawn[h],.3f);for(int i=0;i<(h?200:640);i++)held_draw(b,0);
  shown[h][0]=lawn_seen();own[h]=k[8];bad+=k[9]!=(h?195:600);
  shot(12,lawn[h]*1.45f,.4f);for(int i=0;i<3;i++)held_draw(b,1);shown[h][1]=lawn_seen();shot(20,lawn[h]*.8f,.3f);held_draw(b,1);shown[h][2]=lawn_seen();
  printf("P153 %s: a pitch of light %.3f in play: shown at %.0f; a corner 1.45 as bright at %.0f, a replay at 0.8 at %.0f\n",name,own[h],shown[h][0],shown[h][1],shown[h][2]);
  bad+=!(shown[h][1]>=shown[h][0]&&shown[h][1]<1.17*shown[h][0]&&shown[h][2]<=shown[h][0]&&shown[h][2]>.90*shown[h][0]);
  if(h)bad+=!(own[h]>own[h-1]&&shown[h][0]>shown[h-1][0]+1.5);}
 bad+=!(shown[3][0]>1.10*shown[0][0]&&shown[3][0]<125);light_cs=VK_NULL_HANDLE;if(bad)puts("FAIL P153 hours");return bad;
}
/* 231, P171: one pitch in one match: what the 230 run's cameras made of it (light of the screen's green, red and blue over green), shown by 230's numbers and with SAME */
static void turf_(float g,float r,float b,int rows,float sky){shot(rows,g,sky);for(int y=TH-rows;y<TH;y++)for(int x=0;x<TW;x++){float *t=texel+(y*TW+x)*4;const float f=1.f+.01f*(float)((x*7+y*3)%5-2);t[0]=g*r*f;t[1]=g*f;t[2]=g*b*f;}picture();}
static void turf_seen(double *o){double s[3]={0};for(int y=H*4/5;y<H;y++)for(int x=0;x<W;x++)for(int j=0;j<3;j++)s[j]+=px[(y*W+x)*4+j];o[0]=s[1]/(W*(H-H*4/5))*255;o[1]=s[0]/s[1];o[2]=s[2]/s[1];}
static int one_pitch(const char *name,const uint32_t *hv,size_t hvn,const uint32_t *hw,size_t hn){
 static const float cam[][3]={{.32f,.81f,.305f},{.36f,.82f,.325f},{.41f,.832f,.337f},{.44f,.832f,.35f},{.47f,.842f,.42f},{.45f,.74f,.478f},{.55f,.71f,.463f},{.64f,.85f,.431f},{.69f,.857f,.40f}};
 enum{CAMS=sizeof cam/sizeof *cam};size_t vn=0,pn=0;const uint64_t at=kept_at+80;const float *k=kept+20;int bad=0;static float top[2][CAMS][W*8*4];
 uint32_t *vv=p106_vertex_seen(hv,hvn,at,&vn),*p=p119_last(hw,hn,2,0,P119_SHADE,100|P145_SKIN(P145_SKIN_DEFAULT)|P161_SOFT(P161_SOFT_DEFAULT),&pn);assert(vv&&p);const VkPipeline b=pipe_(mod(vv,vn),mod(p,pn));free(vv);free(p);
 for(int same=0;same<2;same++){
  light_cs=light_pipe(P119_EVEN|P106_LIFT(P124_RAISE),P161_SCENE_DEFAULT|P171_SAME(same*P171_SAME_DEFAULT),at);memset(kept+20,0,80);told=2;
  turf_(.505f,.832f,.377f,12,.3f);held_draw(b,1);bad+=k[18]!=1||k[19]!=1;           /* before play was seen: its own colour */
  double play[3],o[3],lo[3]={999,9,9},hi[3]={0};turf_(.505f,.832f,.377f,20,.3f);for(int i=0;i<200;i++)held_draw(b,0);turf_seen(play);
  for(int c=0;c<CAMS;c++){turf_(cam[c][0],cam[c][1],cam[c][2],14,(c<5?c%2:c%2==0)?.65f:.35f);held_draw(b,1);memcpy(top[same][c],px,sizeof top[0][0]);turf_seen(o);
   const float t[2]={k[18],k[19]};const double g=o[0];for(int i=0;i<30;i++)held_draw(b,1);turf_seen(o);bad+=!NEAR(g,o[0],c==5?3:1.5)||!NEAR(t[0],k[18],.004)||!NEAR(t[1],k[19],.004);   /* at once, and it stays; the sixth differs from the one before in the pitch alone */
   for(int j=0;j<3;j++){lo[j]=fmin(lo[j],o[j]/play[j]);hi[j]=fmax(hi[j],o[j]/play[j]);}}
  turf_(.505f,.832f,.377f,20,.3f);for(int i=0;i<30;i++)held_draw(b,0);turf_seen(o);for(int j=0;j<3;j++)bad+=!NEAR(o[j],play[j],j?.004:1.5);   /* play as it was */
  printf("P171 %s, SAME %d: play %.0f, red %.3f, blue %.3f of green; nine cameras of one match, over play's: light %.2f to %.2f, red %.2f to %.2f, blue %.2f to %.2f\n",name,same,play[0],play[1],play[2],lo[0],hi[0],lo[1],hi[1],lo[2],hi[2]);
  if(same)bad+=!(lo[0]>.95&&hi[0]<1.05&&lo[1]>.96&&hi[1]<1.04&&lo[2]>.92&&hi[2]<1.08);
  /* the light sinks into shade inside one shot, and the colour with it: no jump */
  turf_(.64f,.85f,.431f,14,.35f);held_draw(b,1);double was=k[19],step=0;for(int i=0;i<60;i++){const float f=(float)i/59;turf_(.64f-.19f*f,.85f-.11f*f,.431f+.047f*f,14,.35f);held_draw(b,1);if(i>4)step=fmax(step,fabs(k[19]-was));was=k[19];}bad+=step>.0101;
  told=8;turf_(.45f,.74f,.478f,14,.3f);held_draw(b,0);told=2;held_draw(b,1);bad+=k[9]!=0;turf_(.36f,.82f,.325f,14,.3f);held_draw(b,1);bad+=k[18]!=1||k[19]!=1;   /* a menu: another match */
 }
 double off=0;for(int c=0;c<CAMS;c++)for(int i=0;i<W*8*4;i++)off=fmax(off,fabs(top[0][c][i]-top[1][c][i]));
 printf("P171 %s: what is not pitch at most %.5f from 230's\n",name,off);bad+=off>1e-3;
 light_cs=VK_NULL_HANDLE;if(bad)puts("FAIL P171");return bad;
}
/* 214: a menu laid over the match and gone again: the pitch's level stays; and the match's last picture, which the game holds while it draws nothing, keeps its light, darkened or not, until
 * another picture comes: that one is as a menu's */
static int last_picture(const char *name,const uint32_t *hv,size_t hvn,const uint32_t *hw,size_t hn){
 size_t vn=0,pn=0;const uint64_t at=kept_at+80;const float *k=kept+20;int bad=0;static float x[TW*TH*4],a[W*H*4];
 uint32_t *vv=p106_vertex_seen(hv,hvn,at,&vn),*p=p119_last(hw,hn,2,0,P119_SHADE,100|P145_SKIN(16),&pn);assert(vv&&p);const VkPipeline b=pipe_(mod(vv,vn),mod(p,pn));free(vv);free(p);
 light_cs=light_pipe(P119_EVEN|P106_LIFT(P124_RAISE),100,at);memset(kept+20,0,80);told=2;
 shot(9,.70f,.30f);memcpy(x,texel,sizeof x);held_draw(b,0);for(int i=0;i<40;i++)held_draw(b,0);
 const float level_=k[PITCH_AT],all=k[0];const double lit=lawn_seen();float lo=9,hi=0,top=0;double most=0;
 for(int i=0;i<=80;i++){const float o=i<=8?(float)i/8:i<72?1:(float)(80-i)/8;static const float over[3]={.27f,.30f,.45f};
  for(int j=0;j<TW*TH*4;j++)if(j%4<3)texel[j]=x[j]*(1-.6f*o)+over[j%4]*.6f*o;
  picture();held_draw(b,0);bad+=k[1]<2;lo=fminf(lo,k[PITCH_AT]);hi=fmaxf(hi,k[PITCH_AT]);top=fmaxf(top,k[0]);if(i>=75)most=fmax(most,lawn_seen()-lit);}
 printf("P153 %s: a menu over the match: the pitch's level %.3f, %.3f to %.3f meanwhile, all else %.3f, at most %.3f; the pitch at %.0f, at most %.1f lighter when it goes\n",name,level_,lo,hi,all,top,lit,most);
 bad+=hi-lo>.055||top>fmaxf(all,1)+.02f||most>6;
 const VkViewport rest={0,0,W,H,0,P101_Z_PLAY},none={0,0,W,H,0,0};
 for(int i=0;i<30;i++)held_draw(b,0);
 memcpy(a,px,sizeof a);told=4;double off=0;for(int i=0;i<30;i++){draw(b,-1,rest);for(int j=0;j<W*H*4;j++)off=fmax(off,fabsf(px[j]-a[j]));}bad+=off>1/255.;
 double darker=9,lighter=0;for(int i=1;i<=10;i++){for(int j=0;j<TW*TH*4;j++)if(j%4<3)texel[j]=x[j]*(1-.09f*(float)i);picture();const double was=lawn_seen();draw(b,-1,rest);bad+=k[10]!=0;darker=lawn_seen();lighter=fmax(lighter,darker-was);}
 memcpy(texel,x,sizeof x);picture();draw(b,-1,rest);bad+=k[10]!=0;double back=0;for(int j=0;j<W*H*4;j++)back=fmax(back,fabsf(px[j]-a[j]));bad+=back>2/255.||lighter>0||darker>.3*lit;
 /* a loading picture: flat, another colour; then a video */
 for(int r=0;r<2;r++){if(!r)for(int j=0;j<TW*TH;j++){texel[j*4]=.28f;texel[j*4+1]=.26f;texel[j*4+2]=.42f;}else for(int y=0;y<TH;y++)for(int c=0;c<TW;c++)for(int j=0;j<3;j++)texel[(y*TW+c)*4+j]=(y<TH/2)==(c<TW/2)?.7f:.1f;
  picture();for(int i=0;i<3;i++){draw(b,-1,rest);bad+=k[10]!=1;}memcpy(a,px,sizeof a);told=8;draw(b,-1,none);told=4;double d=0;for(int j=0;j<W*H*4;j++)d=fmax(d,fabsf(px[j]-a[j]));bad+=d>1e-5;}
 told=2;memcpy(texel,x,sizeof x);picture();held_draw(b,0);held_draw(b,0);bad+=k[10]!=0||fabs(lawn_seen()-lit)>2;
 printf("P153 %s: the last picture held: at most %.4f off, darkened never lighter, back again %.4f off; a loading picture and a video as a menu's\n",name,off,back);
 light_cs=VK_NULL_HANDLE;if(bad)printf("FAIL P153 the last picture (%d)\n",bad);
 return bad;
}
/* 235: the game draws no scene any more and goes over to a menu, without a cut: no picture may differ from the one before by much more than the game's own do; and a level above 1 that is held comes
 * down slowly when what follows asks for less */
static int leaves(const char *name,const uint32_t *hv,size_t hvn,const uint32_t *hw,size_t hn){
 size_t vn=0,pn=0;const uint64_t at=kept_at+80;const float *k=kept+20;int bad=0;static float x[TW*TH*4],a[W*H*4];
 uint32_t *vv=p106_vertex_seen(hv,hvn,at,&vn),*p=p119_last(hw,hn,2,0,P119_SHADE,100|P145_SKIN(16),&pn);assert(vv&&p);const VkPipeline b=pipe_(mod(vv,vn),mod(p,pn));free(vv);free(p);
 const VkViewport rest={0,0,W,H,0,P101_Z_PLAY};double most=0,own=0;int pictures=0;
 light_cs=light_pipe(P119_EVEN|P106_LIFT(P124_RAISE),100,at);memset(kept+20,0,80);told=2;
 shot(9,.33f,.22f);memcpy(x,texel,sizeof x);for(int i=0;i<41;i++)held_draw(b,0);
 const float from=k[0];memcpy(a,px,sizeof a);told=4;enum{N=60};float way=0;
 for(int i=1;i<=N+10;i++){const float o=i<N?(float)i/N:1;
  for(int j=0;j<TW*TH;j++)for(int c=0;c<3;c++){const float to=(j/TW<TH/2)==(j%TW<TW/2)?.62f:.12f;texel[j*4+c]=x[j*4+c]*(1-o)+to*o;}
  picture();draw(b,-1,rest);double d=0;for(int j=0;j<W*H;j++)for(int c=0;c<3;c++)d+=px[j*4+c]-a[j*4+c];d=fabs(d)/(W*H*3);memcpy(a,px,sizeof a);   /* the whole picture's step: a blink */
  bad+=k[10]<way||k[10]>way+.21f;if(k[10]>0&&k[10]<1)pictures++;way=k[10];most=fmax(most,d);}
 for(int j=0;j<TW*TH*4;j++)if(j%4<3)own+=texel[j]-x[j];
 own=fabs(own)/(TW*TH*3)/N;
 bad+=k[10]!=1||pictures!=4||most>.011;
 told=2;memcpy(texel,x,sizeof x);picture();held_draw(b,0);bad+=k[10]!=0;for(int i=0;i<40;i++)held_draw(b,0);   /* the match again: at once */
 const float held=k[0];float lo=held,step=0,last=held;told=4;
 for(int j=0;j<TW*TH*4;j++)if(j%4<3)texel[j]=x[j]*1.35f+.02f;
 picture();for(int i=0;i<30;i++){draw(b,-1,rest);if(k[10]==0){step=fmaxf(step,last-k[0]);bad+=k[0]>last;}last=k[0];lo=fminf(lo,last);}
 bad+=k[10]!=0||step>.0245f||lo<fminf(held,1)||!(lo<held-.05f);
 printf("P235 %s: from a match (level %.3f) to a menu without a cut: the whole picture by at most %.1f of 255 from one to the next (234: 8.7), the game's own %.1f; a held level %.3f comes down to %.3f, at most %.3f a picture\n",name,from,255*most,255*own,held,lo,step);
 light_cs=VK_NULL_HANDLE;if(bad)printf("FAIL P235 (%d)\n",bad);return bad;
}
/* 216: a cut, and the game's exposure finding its place over the next pictures, up or down: the level is what each of them asks for, so that nothing blinks. The picture moves a little. */
static int settles(const char *name,const uint32_t *hv,size_t hvn,const uint32_t *hw,size_t hn){
 size_t vn=0,pn=0;const uint64_t at=kept_at+80;const float *k=kept+20;int bad=0;const double tone=P119_EVEN/100.0;
 uint32_t *vv=p106_vertex_seen(hv,hvn,at,&vn),*p=p119_last(hw,hn,2,0,P119_SHADE,100|P145_SKIN(16),&pn);assert(vv&&p);const VkPipeline b=pipe_(mod(vv,vn),mod(p,pn));free(vv);free(p);
 light_cs=light_pipe(P119_EVEN|P106_LIFT(P124_RAISE),100,at);told=2;lift_=P124_RAISE/100.0;
 for(int r=0;r<4;r++){static const float way[2][8]={{.74f,.96f,1.08f,1.14f,1.16f,1.16f,1.16f,1.16f},{1.25f,1.08f,.99f,.95f,.94f,.94f,.94f,.94f}};double far=0,wide=0;
  memset(kept+20,0,80);shot(18,.40f,.55f);for(int i=0;i<20;i++)held_draw(b,1);
  for(int i=0;i<8;i++){const float g=way[r&1][i];shot(r<2?11:0,.52f*g,(r<2?.30f:.45f)*(g+.006f*(float)(i%3-1)));held_draw(b,1);own_light=k[8];own_n=k[9];(void)level_of(tone);own_light=.155;own_n=0;
   if(!i)bad+=k[1]>=2;
   far=fmax(far,k[0]-others_);wide=fmax(wide,others_-k[0]);if(r<2){far=fmax(far,k[PITCH_AT]-field_);wide=fmax(wide,field_-k[PITCH_AT]);}}
  printf("P106 %s, after a cut%s, the game's exposure going %s: at most %.3f over what each picture asks for, %.3f under\n",name,r<2?"":" (no pitch)",r&1?"down":"up",far,wide);
  bad+=far>.035||((r&1)&&r<2&&wide>.06);}
 light_cs=VK_NULL_HANDLE;lift_=0;if(bad)printf("FAIL 216 after a cut (%d)\n",bad);return bad;
}
/* 230: a cut, and the lawn, washed out in the shot's first picture, seen for a pitch from the second on, as light as before: neither a cut nor the same picture lighter all over, and what is asked for is less, and is met at once. Later in a shot it comes down as before. */
static void washed(float lawn){shot(20,lawn,.24f);for(int y=TH-20;y<TH;y++)for(int x=0;x<TW;x++){float *t=texel+(y*TW+x)*4;if(t[1]<.9f)t[0]=t[1]*.985f;}picture();}
static int early(const char *name,const uint32_t *hv,size_t hvn,const uint32_t *hw,size_t hn){
 size_t vn=0,pn=0;const uint64_t at=kept_at+80;const float *k=kept+20;int bad=0;const double tone=P119_EVEN/100.0;
 uint32_t *vv=p106_vertex_seen(hv,hvn,at,&vn),*p=p119_last(hw,hn,2,0,P119_SHADE,100|P145_SKIN(16),&pn);assert(vv&&p);const VkPipeline b=pipe_(mod(vv,vn),mod(p,pn));free(vv);free(p);
 light_cs=light_pipe(P119_EVEN|P106_LIFT(P124_RAISE),100,at);told=2;lift_=P124_RAISE/100.0;double over[2]={0,0},step=0;
 for(int r=0;r<2;r++){
  memset(kept+20,0,80);shot(4,.40f,.75f);for(int i=0;i<20;i++)held_draw(b,1);
  for(int i=0;i<(r?20:1);i++){washed(.72f);held_draw(b,1);}
  const double from=k[PITCH_AT];
  for(int i=0;i<4;i++){const float was=k[1];shot(20,.72f,.24f);held_draw(b,1);own_light=k[8];own_n=k[9];(void)level_of(tone);own_light=.155;own_n=0;bad+=k[1]<=was;if(!i)step=from-field_;over[r]=fmax(over[r],k[PITCH_AT]-field_);}
 }
 printf("P106 %s, a pitch told a picture late: %.3f less asked for; at most %.3f too light just after a cut, %.3f later in a shot\n",name,step,over[0],over[1]);
 bad+=step<.05||over[0]>.02||over[1]<.03;
 light_cs=VK_NULL_HANDLE;lift_=0;if(bad)printf("FAIL 230 just after a cut (%d)\n",bad);return bad;
}
int main(int c,char **v){
 assert(c==5||c==13);size_t vn,fn,tn,on=0;uint32_t *vw=load(v[1],&vn),*fw=load(v[2],&fn),*tw=load(v[3],&tn);
 passes();
 uint32_t *o=p103_curve(fw,fn,72,72,&on);assert(o&&on>fn);
 FILE *f=fopen(v[4],"wb");assert(f&&fwrite(o,4,on,f)==on);fclose(f);
 size_t z=0;assert(!p103_curve(fw,fn,100,72,&z)&&!p103_curve(fw,fn,0,0,&z)&&!p103_curve(fw,fn,0,30,&z)&&!p103_curve(vw,vn,80,72,&z)&&!p103_curve(fw,4,80,72,&z));
 uint32_t *two=p103_curve(tw,tn,80,72,&z);if(two){printf("the two-colour shader: output 0 alone patched, %zu words\n",z);free(two);}   /* (P119 asks below whether there was one) */
 assert(!p103_present(fw,fn)&&!p103_present(tw,tn)&&!p103_present(vw,vn));
 device();VkShaderModule vs=mod(vw,vn);
 if(compare("curve",vs,fw,fn,o,on,0))return 1;
 VkPipeline a=pipe_(vs,mod(fw,fn));const VkViewport full={0,0,W,H,0,1};
 /* play off, replays on: play as the host has it */
 {static float was[W*H*4];draw(a,0,full);memcpy(was,px,sizeof was);VkViewport vp=full;vp.minDepth=vp.maxDepth=P101_Z_PLAY;
 size_t rn2=0;uint32_t *ro=p103_curve(fw,fn,0,72,&rn2);assert(ro);draw(pipe_(vs,mod(ro,rn2)),0,vp);
 for(int i=0;i<W*H*4;i++)if(px[i]==px[i]&&!NEAR(px[i],was[i],2e-5)){puts("FAIL play changed");return 1;}
 free(ro);}
 /* the zoom: what the picture's own coordinates are at the frame's edges and middle, both viewport directions */
 for(int flip=0;flip<2;flip++){
  const VkViewport n=flip?(VkViewport){0,H,W,-H,0,1}:full;draw(a,1,p101_zoom(n,127));
#define AT(x,y,j) px[((y)*W+(x))*4+(j)]
  const double l=AT(0,90,0),r=AT(W-1,90,0),t=flip?1-AT(160,0,1):AT(160,0,1),d=flip?1-AT(160,H-1,1):AT(160,H-1,1);
  printf("P101 zoom%s: shows %.3f to %.3f across, %.3f to %.3f down\n",flip?", flipped":"",l,r,t,d);
  /* sides of the 16:9 scene: 0.795 of the frame's half */
  if(!(l>.1025&&NEAR(l+r,1,.005)&&t>0&&d<1&&1-d<t&&NEAR((r-l)*W/(W-1),1/1.27,.002)&&NEAR((d-t)*H/(H-1),1/1.27,.002)))return 1;
 }
 free(o);
 if(c==13){
  /* a small picture in screen values: a ramp to white, hard edges, a hue */
  for(int y=0;y<TH;y++)for(int x=0;x<TW;x++){float *t=texel+(y*TW+x)*4;const float k=y<8?(float)x/(TW-1):x/5%2?1:.1f;t[0]=k;t[1]=y<16?k:k*.6f;t[2]=y<16?k:k*.2f;t[3]=1;}
  picture();
  for(int i=0;i<5;i++){
   size_t hn,pn=0;const uint32_t *hw=load(v[5+i],&hn);const char *w=p103_present(hw,hn);assert(w&&w==p103_known[i].what);
   uint32_t *p=p103_curve(hw,hn,72,72,&pn);assert(p);char fnm[600];snprintf(fnm,sizeof fnm,"%s/p103-host-%d.spv",v[10],i);
   FILE *h=fopen(fnm,"wb");assert(h&&fwrite(p,4,pn,h)==pn);fclose(h);
   printf("P103 host shader %s: %zu -> %zu words\n",w,hn,pn);
   snprintf(fnm,sizeof fnm,"%s/p119-host-%d.spv",v[10],i);
   const int32_t m[6]={1,0,0,1,0,0};memset(push,0,sizeof push);
   if(i==0){const float q_[10]={W,H,0,0,1,1,1.0f/TW,1.0f/TH,TW,TH};memcpy(push,m,sizeof m);memcpy(push+6,q_,sizeof q_);if(compare("SGSR 1",vs,hw,hn,p,pn,-1)||shade("SGSR 1",vs,hw,hn,P119_SHADE,-1,fnm))return 1;}
   else if(shade(w,VK_NULL_HANDLE,hw,hn,P119_SHADE,-1,fnm))return 1;
   free(p);
  }
  /* P106 with the host's own vertex shaders: SGSR 1 behind fsr.vert, the turned copy behind rot.vert */
  /* 197: the level and the lighter dark tones in one shader, for each of the host's */
  for(int i=0;i<5;i++)for(int m=0;m<6;m++){size_t hn,on2=0;const uint32_t *hw=load(v[5+i],&hn);uint32_t *o2=p119_last(hw,hn,m&1?1:2,m&1?kept_at:0,m&2?60:0,m>3?100|P145_SKIN(16):0,&on2);assert(o2&&on2>hn);char fnm[600];snprintf(fnm,sizeof fnm,"%s/p119-last-%d%d.spv",v[10],i,m);FILE *h=fopen(fnm,"wb");assert(h&&fwrite(o2,4,on2,h)==on2);fclose(h);free(o2);}
  size_t fvn,rvn,sn,cn;const uint32_t *fv=load(v[11],&fvn),*rv=load(v[12],&rvn),*sw=load(v[5],&sn),*cw=load(v[9],&cn);
  size_t z2=0;assert(!p106_vertex(fv,fvn,0,80,0,&z2)&&!p106_vertex(sw,sn,100,80,0,&z2)&&!p106_vertex(fv,fvn-1,100,80,0,&z2));
  for(int i=0;i<4;i++){const uint64_t at=i>1?kept_at:0;size_t vn2=0;uint32_t *o2=p106_vertex(i&1?rv:fv,i&1?rvn:fvn,100,80,at,&vn2);assert(o2);char fnm[600];snprintf(fnm,sizeof fnm,"%s/p106-v%d.spv",v[10],i);FILE *h=fopen(fnm,"wb");assert(h&&fwrite(o2,4,vn2,h)==vn2);fclose(h);free(o2);
   size_t pn2=0;uint32_t *p2=p103_curve_level(i&1?cw:sw,i&1?cn:sn,52,0,true,at,&pn2);assert(p2);snprintf(fnm,sizeof fnm,"%s/p106-f%d.spv",v[10],i);h=fopen(fnm,"wb");assert(h&&fwrite(p2,4,pn2,h)==pn2);fclose(h);free(p2);}
  {size_t n=0;uint32_t *o2=p106_light(100,80,kept_at,&n);assert(o2&&!p106_light(0,80,kept_at,&z2)&&!p106_light(100,80,0,&z2)&&!p106_vertex_seen(sw,sn,kept_at,&z2)&&!p106_vertex_seen(fv,fvn,0,&z2));   /* 190 */
   for(int i=4;i<7;i++){if(i>4)o2=p106_vertex_seen(i==5?fv:rv,i==5?fvn:rvn,kept_at,&n);assert(o2);char fnm[600];snprintf(fnm,sizeof fnm,"%s/p106-v%d.spv",v[10],i);FILE *h=fopen(fnm,"wb");assert(h&&fwrite(o2,4,n,h)==n);fclose(h);free(o2);}}
  static const struct{const char *what;int rows;float green,stand;double lo,hi;}shots[]={{"play",22,.45f,.3f,98,107},{"broadcast view",21,.62f,.3f,92,107},{"corner",15,.70f,.45f,92,107},{"dark pitch",20,.30f,.2f,60,75},{"close, no grass",0,0,.55f,0,0}};
  for(unsigned i=0;i<sizeof shots/sizeof *shots;i++){
   shot(shots[i].rows,shots[i].green,shots[i].stand);double g;printf("%s: ",shots[i].what);
   const int32_t m[6]={1,0,0,1,0,0};const float q_[10]={W,H,0,0,1,1,1.0f/TW,1.0f/TH,TW,TH},r_[6]={1,0,0,1,0,0};
   memset(push,0,sizeof push);memcpy(push,m,sizeof m);memcpy(push+6,q_,sizeof q_);if(level("SGSR 1",fv,fvn,sw,sn,100,&g))return 1;
   if(shots[i].rows&&!(g>=shots[i].lo&&g<=shots[i].hi)){puts("FAIL pitch out of range");return 1;}
   {double b4,now;for(uint32_t l=50;l<=100;l+=50){if(even("SGSR 1",fv,fvn,sw,sn,l,&b4,&now))return 1;if(l==100&&shots[i].rows&&(now>101||now>b4+3||now<.7*fmin(b4,118))){puts("FAIL P122's pitch");return 1;}}if(even("SGSR 1",fv,fvn,sw,sn,0,&b4,&now))return 1;if(shots[i].rows&&(now>127||(b4<112&&now<b4))){puts("FAIL a pitch brighter than play, or a dark one darker");return 1;}
    /* 199: raised: the pitch of every shot within a few steps, nothing for a shot without one */
    static double least=999,most=0;lift_=P124_RAISE/100.0;const double s=level_of(P119_EVEN/100.0);if(even("SGSR 1, raised",fv,fvn,sw,sn,100,&b4,&now))return 1;
    if(shots[i].rows){least=fmin(least,now);most=fmax(most,now);if(most-least>12||now>101||(shots[i].green<.35f&&s<1.05)){printf("FAIL the pitch of the shots: %.0f to %.0f\n",least,most);return 1;}}else if(s>1){puts("FAIL raised without a pitch");return 1;}
    lift_=0;}
   memset(push,0,sizeof push);memcpy(push,r_,sizeof r_);{double b4,now;lift_=P124_RAISE/100.0;if(even("turned copy, raised",rv,rvn,cw,cn,100,&b4,&now))return 1;lift_=0;if(even("turned copy",rv,rvn,cw,cn,100,&b4,&now)||even("turned copy",rv,rvn,cw,cn,0,&b4,&now))return 1;}
   if(level("turned copy",rv,rvn,cw,cn,100,&g)||level("turned copy",rv,rvn,cw,cn,130,&g))return 1;
  }
  memset(push,0,sizeof push);{const int32_t m[6]={1,0,0,1,0,0};const float q_[10]={W,H,0,0,1,1,1.0f/TW,1.0f/TH,TW,TH};memcpy(push,m,sizeof m);memcpy(push+6,q_,sizeof q_);}
  if(held("SGSR 1",fv,fvn,sw,sn,0,false)||held("SGSR 1, compute",fv,fvn,sw,sn,0,true)||same("SGSR 1",fv,fvn,sw,sn)||raised("SGSR 1",fv,fvn,sw,sn)||plain("SGSR 1",fv,fvn,sw,sn)||blazing("SGSR 1",fv,fvn,sw,sn)||softer("SGSR 1",fv,fvn,sw,sn)||hours("SGSR 1",fv,fvn,sw,sn)||last_picture("SGSR 1",fv,fvn,sw,sn)||leaves("SGSR 1",fv,fvn,sw,sn)||settles("SGSR 1",fv,fvn,sw,sn)||early("SGSR 1",fv,fvn,sw,sn)||one_pitch("SGSR 1",fv,fvn,sw,sn))return 1;
  {const float r_[6]={1,0,0,1,0,0};memset(push,0,sizeof push);memcpy(push,r_,sizeof r_);}
  if(held("turned copy",rv,rvn,cw,cn,1,false)||held("turned copy, compute",rv,rvn,cw,cn,1,true)||same("turned copy",rv,rvn,cw,cn)||raised("turned copy",rv,rvn,cw,cn)||plain("turned copy",rv,rvn,cw,cn)||blazing("turned copy",rv,rvn,cw,cn)||softer("turned copy",rv,rvn,cw,cn)||hours("turned copy",rv,rvn,cw,cn)||last_picture("turned copy",rv,rvn,cw,cn)||leaves("turned copy",rv,rvn,cw,cn)||settles("turned copy",rv,rvn,cw,cn)||early("turned copy",rv,rvn,cw,cn)||one_pitch("turned copy",rv,rvn,cw,cn))return 1;
 }
 {/* P119: the values, that they rise with the input at every strength, and refusals */
  assert(p119_even(NULL)==115&&!p119_even("0")&&p119_even("5")==40&&p119_even("999")==160&&p119_even("x")==115);
  assert(p124_raise(NULL)==108&&!p124_raise("0")&&p124_raise("5")==40&&p124_raise("999")==150&&p124_raise("x")==108);
  assert(p119_percent(NULL)==60&&!p119_percent("0")&&p119_percent("35")==35&&p119_percent("900")==100&&p119_percent("x")==60&&p119_percent("-4")==60);
  static const int in[6]={10,80,118,200,255,0},out[6]={15,96,129,201,255,0};for(int i=0;i<6;i++)assert(NEAR((float)in[i]*p119_factor((float)in[i]/255,60),out[i],.6));
  for(uint32_t k=1;k<=100;k++){float last=-1;for(int i=0;i<=1000;i++){const float y=(float)i/1000,g=y*p119_factor(y,k);assert(g>last&&g>=y&&g<=1);last=g;}}
  size_t z=0;assert(!p119_shade(fw,fn,0,&z)&&!p119_shade(fw,fn,101,&z)&&!p119_shade(fw,4,60,&z)&&!p119_shade(vw,vn,60,&z));uint32_t *t2=p119_shade(tw,tn,60,&z);assert(!t2==!two);free(t2);
  if(shade("the test's shader, ramp and hue",vs,fw,fn,60,0,NULL)||shade("the test's shader, ramp and hue",vs,fw,fn,100,0,NULL)||shade("the test's shader, two ways out",vs,fw,fn,25,1,NULL))return 1;
  /* P122: the setting, the values, that they rise with the input at every share, and that it asks for gl_FragCoord */
  assert(p122_percent(NULL)==100&&!p122_percent("0")&&p122_percent("35")==35&&p122_percent("900")==100&&p122_percent("x")==100&&p122_percent("-4")==100);
  static const int i2[6]={10,30,119,200,255,0},o2[6]={19,46,103,168,224,0};for(int i=0;i<6;i++)assert(NEAR((float)i2[i]*p122_factor((float)i2[i]/255),o2[i],1));
  /* 211: what is not green: lighter than the pitch's curve everywhere but at white, and nowhere the other way round, however far green leads */
  static const int i3[8]={10,26,51,100,128,178,230,255},o3[8]={20,46,74,109,127,163,205,224};for(int i=0;i<8;i++)assert(NEAR((float)i3[i]*p145_factor((float)i3[i]/255),o3[i],1));
  for(uint32_t q=0;q<=10;q++)for(uint32_t l=0;l<=100;l+=5)for(uint32_t k=0;k<=100;k+=20){const float a=(float)l/100,w=(float)q/10;float last=-1;for(int i=0;i<=1000;i++){const float y=(float)i/1000,g=y*((p145_factor(y)*(1-w)+p122_factor(y)*w)*a+p119_factor(y,k)*(1-a));assert(g>last&&g<=1);last=g;}}
  for(int i=0;i<=1000;i++)assert(p145_factor((float)i/1000)>=p122_factor((float)i/1000)-1e-6f);
  assert(p145_lead(.4f,.5f,.2f,P145_LEAD)==1&&p145_lead(.5f,.4f,.2f,P145_LEAD)==0&&p145_lead(.48f,.5f,.2f,P145_LEAD)<.51f&&p145_lead(0,0,0,P145_LEAD)==1);
  assert(p122_red(.4f,.5f,.2f,100,1)<.951f&&p122_red(.4f,.5f,.2f,100,1.4f)>.949f&&p122_red(.4f,.5f,.2f,100,.6f)<.903f&&p122_red(.5f,.4f,.2f,100,1)==1&&p122_red(.1f,.4f,.4f,100,1)==1&&p122_red(.4f,.5f,.2f,0,1)==1&&p122_red(.7f,.7f,.7f,100,1)==1);
  /* 213, P152: grass, also washed out by the game (.65 of blue); teal, a pure green, a green board and white are none */
  assert(p152_grass(.40f,.50f,.20f)==1&&p152_grass(.55f,.70f,.45f)==1&&p152_grass(.27f,.37f,.13f)==1&&p152_grass(.1f,.5f,.5f)==0&&p152_grass(.1f,.6f,.1f)==0&&p152_grass(.45f,.75f,.62f)==0&&p152_grass(1,1,1)==0&&p152_grass(0,0,0)==0);
  /* 212: skin: which colours, and that it rises with the input at every strength */
  assert(p145_skin_percent(NULL)==16&&!p145_skin_percent("0")&&p145_skin_percent("90")==20&&p145_skin_percent("x")==16&&p145_skin_percent("-1")==16);
  assert(p145_skin(1,.82f,.62f)==1&&p145_skin(.91f,.86f,.32f)==0&&p145_skin(1,.6f,.9f)==0&&p145_skin(1,.95f,.88f)==0&&p145_skin(.87f,.65f,.34f)==1&&p145_skin(.95f,.94f,.90f)==0&&p145_skin(1,.32f,.30f)==0&&p145_skin(.4f,.5f,.9f)==0&&p145_skin(1,1,1)==0&&p145_skin(0,0,0)==0);
  for(uint32_t a=0;a<=20;a+=4)for(uint32_t q=0;q<=10;q++){float last=-1;for(int i=0;i<=1000;i++){const float y=(float)i/1000,g=y*p145_factor(y)*p145_skin_factor((float)q/10,y,a);assert(g>last);last=g;}}
  /* 221: in a scene as well, whatever the two add up to */
  for(uint32_t a=0;a<=20;a+=4)for(uint32_t t=0;t<=P161_MOST;t+=2)for(uint32_t q=0;q<=10;q+=2)for(uint32_t kd=0;kd<=4;kd++){float last=-1;for(int i=0;i<=1000;i++){const float y=(float)i/1000,g=y*p145_factor(y)*p161_factor((float)q/10,y,a,(float)kd/4,t);assert(g>last);last=g;}}
  assert(p161_percent(NULL,60,110,90)==90&&p161_percent("0",60,110,90)==100&&p161_percent("0",0,20,12)==0&&p161_percent("30",60,110,90)==60&&p161_percent("200",60,110,90)==110&&p161_percent("x",60,110,90)==90&&p161_percent("85",60,110,90)==85&&p161_percent("-3",0,20,12)==12);
  puts("P119 PASS");
 }
 puts("P103 PASS");return 0;
}
