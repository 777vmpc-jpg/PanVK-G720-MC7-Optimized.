/* SPDX-License-Identifier: GPL-3.0-or-later
 * P98's histogram module on the first Vulkan device against plain counting done here, with the
 * bindings the replaced shader has. test_p98_run [write-dir]: also writes the module, for spirv-val. */
#include <vulkan/vulkan.h>
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include "mc7_p97_exposure.h"
#define OK(x) do{VkResult r_=(x);if(r_){fprintf(stderr,"%s = %d\n",#x,r_);exit(3);}}while(0)

static VkDevice d;static VkPhysicalDevice pd;static VkQueue Q;static VkCommandBuffer cb;
static uint32_t memtype(uint32_t bits,VkMemoryPropertyFlags f){
 VkPhysicalDeviceMemoryProperties p;vkGetPhysicalDeviceMemoryProperties(pd,&p);
 for(uint32_t i=0;i<p.memoryTypeCount;i++)if(bits>>i&1&&(p.memoryTypes[i].propertyFlags&f)==f)return i;
 exit(4);
}
typedef struct{VkBuffer b;void *p;}buf;
static buf mkbuf(VkDeviceSize n,VkBufferUsageFlags u){
 buf r;VkBufferCreateInfo bi={VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,.size=n,.usage=u};OK(vkCreateBuffer(d,&bi,0,&r.b));
 VkMemoryRequirements q;vkGetBufferMemoryRequirements(d,r.b,&q);VkDeviceMemory m;
 VkMemoryAllocateInfo mi={VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,.allocationSize=q.size,.memoryTypeIndex=memtype(q.memoryTypeBits,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)};
 OK(vkAllocateMemory(d,&mi,0,&m));OK(vkBindBufferMemory(d,r.b,m,0));OK(vkMapMemory(d,m,0,VK_WHOLE_SIZE,0,&r.p));memset(r.p,0,(size_t)n);return r;
}
static VkImage mkimg(uint32_t w,uint32_t h,VkImageUsageFlags u,VkImageView *v){
 VkImage i;VkImageCreateInfo ii={VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,.imageType=VK_IMAGE_TYPE_2D,.format=VK_FORMAT_R32_SFLOAT,.extent={w,h,1},.mipLevels=1,.arrayLayers=1,.samples=1,.usage=u};
 OK(vkCreateImage(d,&ii,0,&i));VkMemoryRequirements q;vkGetImageMemoryRequirements(d,i,&q);VkDeviceMemory m;
 VkMemoryAllocateInfo mi={VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,.allocationSize=q.size,.memoryTypeIndex=memtype(q.memoryTypeBits,0)};
 OK(vkAllocateMemory(d,&mi,0,&m));OK(vkBindImageMemory(d,i,m,0));
 VkImageViewCreateInfo vi={VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,.image=i,.viewType=VK_IMAGE_VIEW_TYPE_2D,.format=ii.format,.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1}};
 OK(vkCreateImageView(d,&vi,0,v));return i;
}
static void layout(VkImage i,VkImageLayout o,VkImageLayout n){
 VkImageMemoryBarrier b={VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,.srcAccessMask=VK_ACCESS_MEMORY_WRITE_BIT,.dstAccessMask=VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT,.oldLayout=o,.newLayout=n,.image=i,.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1}};
 vkCmdPipelineBarrier(cb,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,0,0,0,0,1,&b);
}
static void begin(void){VkCommandBufferBeginInfo b={VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};OK(vkBeginCommandBuffer(cb,&b));}
static void submit(void){OK(vkEndCommandBuffer(cb));VkSubmitInfo s={VK_STRUCTURE_TYPE_SUBMIT_INFO,.commandBufferCount=1,.pCommandBuffers=&cb};OK(vkQueueSubmit(Q,1,&s,0));OK(vkQueueWaitIdle(Q));OK(vkResetCommandBuffer(cb,0));}
static uint32_t rnd=4711;static uint32_t r32(void){rnd=rnd*1664525u+1013904223u;return rnd>>8;}
enum{WMAX=256,HMAX=144};
int main(int c,char **v){
 if(c>1){char p[512];snprintf(p,sizeof p,"%s/p98.spv",v[1]);FILE *f=fopen(p,"wb");assert(f&&fwrite(p97_hist_spv,4,sizeof p97_hist_spv/4,f)==sizeof p97_hist_spv/4);fclose(f);}
 const p97_swap *sw=&p97_swaps[2];
 size_t on=0;uint32_t add=7,*o=p97_exposure(sw->hash,sw->words,&on,1024,&add);
 assert(o&&on==sizeof p97_hist_spv/4&&!memcmp(o,p97_hist_spv,on*4)&&!add);free(o);
 assert(!p97_exposure(sw->hash,sw->words+1,&on,1024,&add)&&!p97_exposure(sw->hash^1,sw->words,&on,1024,&add));
 VkApplicationInfo ai={VK_STRUCTURE_TYPE_APPLICATION_INFO,.apiVersion=VK_API_VERSION_1_1};VkInstanceCreateInfo ici={VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,.pApplicationInfo=&ai};VkInstance in;OK(vkCreateInstance(&ici,0,&in));
 uint32_t n=1;VkResult er=vkEnumeratePhysicalDevices(in,&n,&pd);assert(er>=0&&n);
 float q=1;VkDeviceQueueCreateInfo qi={VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,.queueCount=1,.pQueuePriorities=&q};
 VkDeviceCreateInfo di={VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,.queueCreateInfoCount=1,.pQueueCreateInfos=&qi};OK(vkCreateDevice(pd,&di,0,&d));vkGetDeviceQueue(d,0,0,&Q);
 VkCommandPoolCreateInfo ci={VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,.flags=VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT};VkCommandPool C;OK(vkCreateCommandPool(d,&ci,0,&C));
 VkCommandBufferAllocateInfo ca={VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,.commandPool=C,.commandBufferCount=1};OK(vkAllocateCommandBuffers(d,&ca,&cb));
 /* bindings of the replaced shader: 0 host support, 1 mask, 2 values, 3 histogram, 4 and 5 constants */
 buf sup=mkbuf(65536,VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT),k3=mkbuf(65536,VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT),k0=mkbuf(65536,VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT),
     out=mkbuf(4096,VK_BUFFER_USAGE_STORAGE_BUFFER_BIT),um=mkbuf(WMAX*HMAX*4,VK_BUFFER_USAGE_TRANSFER_SRC_BIT),uv=mkbuf(WMAX*HMAX*4,VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
 VkImageView mv,vv;VkImage mi=mkimg(WMAX,HMAX,VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT,&mv),vi=mkimg(WMAX,HMAX,VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT,&vv);
 VkSamplerCreateInfo sc={VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};VkSampler sm;OK(vkCreateSampler(d,&sc,0,&sm));
 VkDescriptorSetLayoutBinding lb[6];for(uint32_t i=0;i<6;i++)lb[i]=(VkDescriptorSetLayoutBinding){i,i==1||i==2?VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER:i==3?VK_DESCRIPTOR_TYPE_STORAGE_BUFFER:VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,1,32,0};
 VkDescriptorSetLayoutCreateInfo li={VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,.bindingCount=6,.pBindings=lb};VkDescriptorSetLayout L;OK(vkCreateDescriptorSetLayout(d,&li,0,&L));
 VkPipelineLayoutCreateInfo pi={VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,.setLayoutCount=1,.pSetLayouts=&L};VkPipelineLayout P;OK(vkCreatePipelineLayout(d,&pi,0,&P));
 VkDescriptorPoolSize ps[3]={{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1},{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,2},{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,3}};
 VkDescriptorPoolCreateInfo dp={VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,.maxSets=1,.poolSizeCount=3,.pPoolSizes=ps};VkDescriptorPool D;OK(vkCreateDescriptorPool(d,&dp,0,&D));
 VkDescriptorSetAllocateInfo da={VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,.descriptorPool=D,.descriptorSetCount=1,.pSetLayouts=&L};VkDescriptorSet s;OK(vkAllocateDescriptorSets(d,&da,&s));
 VkDescriptorBufferInfo bi[6]={{sup.b,0,VK_WHOLE_SIZE},{0},{0},{out.b,0,VK_WHOLE_SIZE},{k3.b,0,VK_WHOLE_SIZE},{k0.b,0,VK_WHOLE_SIZE}};
 VkDescriptorImageInfo ii[2]={{sm,mv,VK_IMAGE_LAYOUT_GENERAL},{sm,vv,VK_IMAGE_LAYOUT_GENERAL}};
 VkWriteDescriptorSet w[6];for(uint32_t i=0;i<6;i++)w[i]=(VkWriteDescriptorSet){VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,0,s,i,0,1,lb[i].descriptorType,i==1||i==2?&ii[i-1]:0,i==1||i==2?0:&bi[i],0};
 vkUpdateDescriptorSets(d,6,w,0,0);
 VkShaderModuleCreateInfo si={VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,.codeSize=sizeof p97_hist_spv,.pCode=p97_hist_spv};VkShaderModule M;OK(vkCreateShaderModule(d,&si,0,&M));
 VkComputePipelineCreateInfo cp={VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO,.stage={VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,.stage=32,.module=M,.pName="main"},.layout=P};VkPipeline X;OK(vkCreateComputePipelines(d,0,1,&cp,0,&X));
 /* screen sizes (groups partly outside), a render scale of one half, and a half-size mask */
 static const struct{uint32_t w,h,values;float scale,ms;}t[]={{256,144,256,1,.5f},{40,23,5,1,1},{250,141,256,1,1},{64,48,2,1,.5f},{96,80,7,.5f,1},{16,16,1,1,1},{17,1,256,1,1}};
 unsigned bad=0;bool laid=false;
 for(unsigned k=0;k<sizeof t/sizeof *t;k++){
  const uint32_t W=t[k].w,H=t[k].h,base=0x4000u+16u*k;
  uint32_t *m=um.p,*val=uv.p;
  for(uint32_t y=0;y<HMAX;y++)for(uint32_t x=0;x<WMAX;x++){
   const uint32_t r=r32()%8;const float mf=r==0?1.0f:r==1?1e-30f:r==2?-1.0f:r==3?NAN:0.0f;
   memcpy(&m[y*WMAX+x],&mf,4);val[y*WMAX+x]=(r32()*37u)%t[k].values;
  }
  float *sf=(float *)sup.p;for(int i=0;i<73;i++)sf[(192+16*i)/4]=t[k].scale;
  float *f3=k3.p;memcpy(&f3[0],&W,4);memcpy(&f3[1],&H,4);f3[2]=t[k].ms;f3[3]=t[k].ms;
  memcpy((uint32_t *)k0.p+196,&base,4);memset(out.p,0,4096);
  begin();
  if(!laid){layout(mi,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_GENERAL);layout(vi,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_GENERAL);laid=true;}
  VkBufferImageCopy cr={.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1},.imageExtent={WMAX,HMAX,1}};
  vkCmdCopyBufferToImage(cb,um.b,mi,VK_IMAGE_LAYOUT_GENERAL,1,&cr);vkCmdCopyBufferToImage(cb,uv.b,vi,VK_IMAGE_LAYOUT_GENERAL,1,&cr);
  layout(mi,VK_IMAGE_LAYOUT_GENERAL,VK_IMAGE_LAYOUT_GENERAL);layout(vi,VK_IMAGE_LAYOUT_GENERAL,VK_IMAGE_LAYOUT_GENERAL);
  vkCmdBindPipeline(cb,VK_PIPELINE_BIND_POINT_COMPUTE,X);vkCmdBindDescriptorSets(cb,VK_PIPELINE_BIND_POINT_COMPUTE,P,0,1,&s,0,0);vkCmdDispatch(cb,(W+15)/16,(H+15)/16,1);
  submit();
  uint32_t want[256]={0};
  for(uint32_t y=0;y<H;y++)for(uint32_t x=0;x<W;x++){
   uint32_t mx=(uint32_t)truncf((float)x*t[k].ms),my=(uint32_t)truncf((float)y*t[k].ms),vx=x,vy=y;
   if(t[k].scale!=1){mx=(uint32_t)((float)mx*t[k].scale);my=(uint32_t)((float)my*t[k].scale);vx=(uint32_t)((float)vx*t[k].scale);vy=(uint32_t)((float)vy*t[k].scale);}
   float mf;memcpy(&mf,&m[my*WMAX+mx],4);
   want[mf>0?0:val[vy*WMAX+vx]]++;
  }
  const uint32_t *got=(const uint32_t *)out.p+(base&63)/4;unsigned wrong=0;uint32_t total=0;
  for(int i=0;i<256;i++)wrong+=got[i]!=want[i],total+=got[i];
  printf("P98 %ux%u: %u pixels, %u wrong bins\n",W,H,total,wrong);bad+=wrong||total!=W*H;
 }
 printf("P98 histogram: %u wrong sizes of %zu\n",bad,sizeof t/sizeof *t);
 return bad!=0;
}
