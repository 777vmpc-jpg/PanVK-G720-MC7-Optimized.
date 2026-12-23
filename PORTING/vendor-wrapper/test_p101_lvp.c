/* SPDX-License-Identifier: GPL-3.0-or-later
 * P101 (mc7_p101_tone.h, mc7_p101_scene.h) on a software Vulkan device: the tone curve in a real pixel shader against
 * the same curve in C, and what the zoomed viewport shows where; then the pass sequence and the pace without a device.
 * argv: test_p101.vert.spv test_p101.frag.spv, a two-colour shader to refuse, and the file for the patched shader. */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include "mc7_p101_tone.h"
#include "mc7_p101_scene.h"
#define W 320
#define H 180
#define CK(x) do{VkResult r_=(x);if(r_){printf("FAIL %s = %d (line %d)\n",#x,r_,__LINE__);exit(1);}}while(0)
static VkDevice dev;static VkPhysicalDevice pd;static VkQueue q;static VkRenderPass rp;static VkFramebuffer fb;static VkPipelineLayout pl;
static VkImage img;static VkBuffer rb;static float *px;static VkCommandPool cp;
static uint32_t *load(const char *p,size_t *n){FILE *f=fopen(p,"rb");assert(f);static uint32_t b[4][65536];static int k;uint32_t *w=b[k++];*n=fread(w,4,65536,f);fclose(f);assert(*n>5);return w;}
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
static void draw(VkPipeline p,int what,VkViewport v){
 VkCommandBufferAllocateInfo ai={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,.commandPool=cp,.commandBufferCount=1};VkCommandBuffer cb;CK(vkAllocateCommandBuffers(dev,&ai,&cb));
 VkCommandBufferBeginInfo bi={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};CK(vkBeginCommandBuffer(cb,&bi));
 VkClearValue cv={.color={{9,9,9,9}}};
 VkRenderPassBeginInfo r={.sType=VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,.renderPass=rp,.framebuffer=fb,.renderArea={{0,0},{W,H}},.clearValueCount=1,.pClearValues=&cv};
 vkCmdBeginRenderPass(cb,&r,VK_SUBPASS_CONTENTS_INLINE);vkCmdBindPipeline(cb,VK_PIPELINE_BIND_POINT_GRAPHICS,p);vkCmdSetViewport(cb,0,1,&v);
 vkCmdPushConstants(cb,pl,VK_SHADER_STAGE_FRAGMENT_BIT,0,4,&what);vkCmdDraw(cb,3,1,0,0);vkCmdEndRenderPass(cb);
 VkBufferImageCopy bc={.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1},.imageExtent={W,H,1}};
 vkCmdCopyImageToBuffer(cb,img,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,rb,1,&bc);CK(vkEndCommandBuffer(cb));
 VkSubmitInfo si={.sType=VK_STRUCTURE_TYPE_SUBMIT_INFO,.commandBufferCount=1,.pCommandBuffers=&cb};CK(vkQueueSubmit(q,1,&si,VK_NULL_HANDLE));CK(vkQueueWaitIdle(q));vkFreeCommandBuffers(dev,cp,1,&cb);
}
static void device(void){
 VkApplicationInfo app={.sType=VK_STRUCTURE_TYPE_APPLICATION_INFO,.apiVersion=VK_API_VERSION_1_1};VkInstanceCreateInfo ic={.sType=VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,.pApplicationInfo=&app};
 VkInstance in;CK(vkCreateInstance(&ic,NULL,&in));uint32_t n=1;VkResult e=vkEnumeratePhysicalDevices(in,&n,&pd);assert((e==VK_SUCCESS||e==VK_INCOMPLETE)&&n);
 float pr=1;VkDeviceQueueCreateInfo qc={.sType=VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,.queueCount=1,.pQueuePriorities=&pr};
 VkDeviceCreateInfo dc={.sType=VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,.queueCreateInfoCount=1,.pQueueCreateInfos=&qc};CK(vkCreateDevice(pd,&dc,NULL,&dev));vkGetDeviceQueue(dev,0,0,&q);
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
 VkPushConstantRange pr_={VK_SHADER_STAGE_FRAGMENT_BIT,0,4};VkPipelineLayoutCreateInfo lc={.sType=VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,.pushConstantRangeCount=1,.pPushConstantRanges=&pr_};CK(vkCreatePipelineLayout(dev,&lc,NULL,&pl));
 VkBufferCreateInfo bc={.sType=VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,.size=W*H*16,.usage=VK_BUFFER_USAGE_TRANSFER_DST_BIT};CK(vkCreateBuffer(dev,&bc,NULL,&rb));vkGetBufferMemoryRequirements(dev,rb,&r);
 ma.allocationSize=r.size;ma.memoryTypeIndex=mem(r.memoryTypeBits,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);CK(vkAllocateMemory(dev,&ma,NULL,&m));CK(vkBindBufferMemory(dev,rb,m,0));CK(vkMapMemory(dev,m,0,VK_WHOLE_SIZE,0,(void **)&px));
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
  assert(ST(play,1000)==P101_SCENE_PLAY&&!ST(taa,1000)&&!ST(ldr,1920)&&!ST(ui,1920)&&!ST(ldr,1920));
  assert(!ST(pre,1000)&&ST(close,1000)==P101_SCENE_CLOSE&&!ST(half,960)&&!ST(taa,1000)&&!ST(ldr,1920)&&!ST(ui,1920));
  assert(ST(menu,1920)==P101_SCENE_MENU&&!ST(more,1920)&&!ST(taa,1920)&&!ST(ldr,660)&&ST(ldr,1920)==P101_SHOW&&!ST(ui,1920)&&!ST(ldr,1920));
 }
 assert(!ST(pre,640)&&ST(play,1000)==P101_SCENE_PLAY);
 /* the pace against a GPU of 10 ms and 4 ms a megapixel, and a game that keeps what it is shown at 31 ms */
 for(int c=0;c<2;c++){
  p101_pace p;p101_pace_init(&p);double w=1000,now=1000,mp=c?9:4,base=c?17:10;uint32_t pct=180,lowest=300;double fps=0,sum=0,ws=0;unsigned n=0;
  for(int i=0;i<60*240;i++){
   const double ms=base+mp*w*w*.5625/1e6,ft=fmax(16.67,ms*1.06);now+=ft;
   pct=p101_frame(&p,(uint32_t)w,c,(uint64_t)now);lowest=pct<lowest?pct:lowest;
   if(ms*pct/100>33)w=fmax(1000,w-2);else if(ms*pct/100<29)w=fmin(1920,w+1);
   if(i>60*120){sum+=ft;ws+=w;n++;}
  }
  fps=1000.0*n/sum;ws/=n;printf("P101 pace %s: %.1f fps, %.0f wide, factor %u (lowest %u)\n",c?"replay":"play",fps,ws,pct,lowest);
  assert(c?fps>28&&ws>1100:fps>54&&ws>1250);
 }
 p101_pace p;p101_pace_init(&p);uint64_t now=1;for(int i=0;i<400;i++){now+=100;p101_frame(&p,1000,false,now);}assert(p.pct[0]==180&&p.pct[1]==130);   /* loading: no change */
 for(int i=0;i<5;i++)assert(p101_frame(&p,1000,true,now+=16)==180);
 assert(p101_frame(&p,1000,true,now+=16)==130);
 assert(p101_zoom_percent(NULL)==127&&p101_zoom_percent("0")==100&&p101_zoom_percent("115")==115&&p101_zoom_percent("900")==160&&p101_zoom_percent("x")==127);
 assert(p101_top(NULL)==80&&!p101_top("0")&&!p101_top("100")&&p101_top("70")==70&&p101_top("5")==60&&p101_top("x")==80);
}
int main(int c,char **v){
 assert(c==5);size_t vn,fn,tn,on=0;uint32_t *vw=load(v[1],&vn),*fw=load(v[2],&fn),*tw=load(v[3],&tn);
 passes();
 uint32_t *o=p101_tone(fw,fn,80,&on);assert(o&&on>fn);
 FILE *f=fopen(v[4],"wb");assert(f&&fwrite(o,4,on,f)==on);fclose(f);
 size_t z=0;assert(!p101_tone(fw,fn,100,&z)&&!p101_tone(vw,vn,80,&z)&&!p101_tone(fw,4,80,&z));
 uint32_t *two=p101_tone(tw,tn,80,&z);if(two){printf("the two-colour shader: output 0 alone patched, %zu words\n",z);free(two);}
 device();VkShaderModule vs=mod(vw,vn);VkPipeline a=pipe_(vs,mod(fw,fn)),b=pipe_(vs,mod(o,on));
 static float was[W*H*4];const VkViewport full={0,0,W,H,0,1};
 draw(a,0,full);memcpy(was,px,sizeof was);draw(b,0,full);
 unsigned bad=0,same=0,held=0;float top=0;
 for(int i=0;i<W*H;i++){
  const float *p=was+i*4,*g=px+i*4;const float l=.2126f*p[0]+.7152f*p[1]+.0722f*p[2];
  if(l!=l){bad+=!(g[1]==p[1]&&g[2]==p[2]);continue;}
  const float k=l>0?p101_curve(l,80)/l:1;for(int j=0;j<3;j++){bad+=!NEAR(g[j],p[j]*k,1e-5);if(p[0]==p[2]&&g[j]>top)top=g[j];}
  bad+=g[3]!=p[3];if(l<=.55f)same++;else held++;
 }
 printf("P101 tone: %u wrong, %u pixels as they were, %u held, white %.3f\n",bad,same,held,(double)top);
 if(bad||!same||!held||!NEAR(top,.8,.01))return 1;
 /* the zoom: what the picture's own coordinates are at the frame's edges and middle, both viewport directions */
 for(int flip=0;flip<2;flip++){
  const VkViewport n=flip?(VkViewport){0,H,W,-H,0,1}:full;draw(a,1,p101_zoom(n,127));
#define AT(x,y,j) px[((y)*W+(x))*4+(j)]
  const double l=AT(0,90,0),r=AT(W-1,90,0),t=flip?1-AT(160,0,1):AT(160,0,1),d=flip?1-AT(160,H-1,1):AT(160,H-1,1);
  printf("P101 zoom%s: shows %.3f to %.3f across, %.3f to %.3f down\n",flip?", flipped":"",l,r,t,d);
  /* sides of the 16:9 scene: 0.795 of the frame's half */
  if(!(l>.1025&&NEAR(l+r,1,.005)&&t>0&&d<1&&1-d<t&&NEAR((r-l)*W/(W-1),1/1.27,.002)&&NEAR((d-t)*H/(H-1),1/1.27,.002)))return 1;
 }
 free(o);puts("P101 PASS");return 0;
}
