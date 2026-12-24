/* SPDX-License-Identifier: GPL-3.0-or-later
 * P131 on the first Vulkan device: the game's module (argument 1, never in the repository) and the one P131 makes of it draw the same pictures, bit for bit.
 * test_p131_run <module.spv> [out.spv]. Without arguments: only that other modules are refused. */
#include <vulkan/vulkan.h>
#include <math.h>
#include <stdio.h>
#include "mc7_p131_gather.h"
#define OK(x) do{VkResult r_=(x);if(r_){fprintf(stderr,"%s = %d\n",#x,r_);exit(3);}}while(0)
static VkDevice d;static VkPhysicalDevice pd;static VkQueue Q;static VkCommandBuffer cb;
static uint32_t rnd=4711;static uint32_t rn(void){rnd=rnd*1664525u+1013904223u;return rnd>>8;}static float r01(void){return (float)rn()/16777216.0f;}
static uint32_t memtype(uint32_t bits,VkMemoryPropertyFlags f){VkPhysicalDeviceMemoryProperties p;vkGetPhysicalDeviceMemoryProperties(pd,&p);for(uint32_t i=0;i<p.memoryTypeCount;i++)if(bits>>i&1&&(p.memoryTypes[i].propertyFlags&f)==f)return i;exit(4);}
typedef struct{VkBuffer b;void *p;}buf;typedef struct{VkImage i;VkImageView v;uint32_t w,h;}pic;
static buf mkbuf(VkDeviceSize n,VkBufferUsageFlags u){
 buf r;VkBufferCreateInfo bi={VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,.size=n,.usage=u};OK(vkCreateBuffer(d,&bi,0,&r.b));VkMemoryRequirements q;vkGetBufferMemoryRequirements(d,r.b,&q);VkDeviceMemory m;
 VkMemoryAllocateInfo mi={VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,.allocationSize=q.size,.memoryTypeIndex=memtype(q.memoryTypeBits,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)};
 OK(vkAllocateMemory(d,&mi,0,&m));OK(vkBindBufferMemory(d,r.b,m,0));OK(vkMapMemory(d,m,0,VK_WHOLE_SIZE,0,&r.p));memset(r.p,0,(size_t)n);return r;}
static pic mkpic(uint32_t w,uint32_t h){
 pic p={.w=w,.h=h};VkImageCreateInfo ii={VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,.imageType=VK_IMAGE_TYPE_2D,.format=VK_FORMAT_R32G32B32A32_SFLOAT,.extent={w,h,1},.mipLevels=1,.arrayLayers=1,.samples=1,
  .usage=VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_STORAGE_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT};OK(vkCreateImage(d,&ii,0,&p.i));
 VkMemoryRequirements q;vkGetImageMemoryRequirements(d,p.i,&q);VkDeviceMemory m;VkMemoryAllocateInfo mi={VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,.allocationSize=q.size,.memoryTypeIndex=memtype(q.memoryTypeBits,0)};
 OK(vkAllocateMemory(d,&mi,0,&m));OK(vkBindImageMemory(d,p.i,m,0));VkImageViewCreateInfo vi={VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,.image=p.i,.viewType=VK_IMAGE_VIEW_TYPE_2D,.format=ii.format,.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1}};
 OK(vkCreateImageView(d,&vi,0,&p.v));return p;}
static void all(void){VkMemoryBarrier b={VK_STRUCTURE_TYPE_MEMORY_BARRIER,.srcAccessMask=VK_ACCESS_MEMORY_WRITE_BIT,.dstAccessMask=VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT};vkCmdPipelineBarrier(cb,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,1,&b,0,0,0,0);}
static void lay(VkImage i){VkImageMemoryBarrier b={VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,.dstAccessMask=VK_ACCESS_MEMORY_WRITE_BIT,.newLayout=VK_IMAGE_LAYOUT_GENERAL,.image=i,.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1}};vkCmdPipelineBarrier(cb,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,0,0,0,0,1,&b);}
static void begin(void){VkCommandBufferBeginInfo b={VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};OK(vkBeginCommandBuffer(cb,&b));}
static void submit(void){OK(vkEndCommandBuffer(cb));VkSubmitInfo s={VK_STRUCTURE_TYPE_SUBMIT_INFO,.commandBufferCount=1,.pCommandBuffers=&cb};OK(vkQueueSubmit(Q,1,&s,0));OK(vkQueueWaitIdle(Q));OK(vkResetCommandBuffer(cb,0));}
enum{W=100,H=76,GX=13,GY=10,PX=W*H*16};
int main(int c,char **v){
 static uint32_t w[P131_WORDS+8];size_t n=0,on=0;w[0]=0x07230203u;
 if(p131_direct(w,P131_WORDS,&on)||p131_direct(w,40,&on)||on)return 1;
 if(c<2){puts("P131 PASS (refuses other modules)");return 0;}
 FILE *f=fopen(v[1],"rb");if(!f)return 2;n=fread(w,4,P131_WORDS+8,f);fclose(f);
 uint32_t *o=p131_direct(w,n,&on);if(!o){puts("P131: not the module");return 2;}
 if(c>2){f=fopen(v[2],"wb");if(!f||fwrite(o,4,on,f)!=on)return 2;fclose(f);}
 w[77]^=1;size_t z;if(p131_direct(w,n,&z))return 1;w[77]^=1;
 VkApplicationInfo ai={VK_STRUCTURE_TYPE_APPLICATION_INFO,.apiVersion=VK_API_VERSION_1_1};VkInstanceCreateInfo ici={VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,.pApplicationInfo=&ai};VkInstance in;OK(vkCreateInstance(&ici,0,&in));
 uint32_t one=1;if(vkEnumeratePhysicalDevices(in,&one,&pd)<0||!one)return 3;
 VkPhysicalDeviceFeatures fe={.shaderStorageImageWriteWithoutFormat=VK_TRUE,.shaderImageGatherExtended=VK_TRUE};float q=1;VkDeviceQueueCreateInfo qi={VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,.queueCount=1,.pQueuePriorities=&q};
 VkDeviceCreateInfo di={VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,.queueCreateInfoCount=1,.pQueueCreateInfos=&qi,.pEnabledFeatures=&fe};OK(vkCreateDevice(pd,&di,0,&d));vkGetDeviceQueue(d,0,0,&Q);
 VkCommandPoolCreateInfo ci={VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,.flags=VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT};VkCommandPool C;OK(vkCreateCommandPool(d,&ci,0,&C));
 VkCommandBufferAllocateInfo ca={VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,.commandPool=C,.commandBufferCount=1};OK(vkAllocateCommandBuffers(d,&ca,&cb));
 VkDescriptorSetLayoutBinding lb[14];uint32_t nb=0,kind[14];
 for(size_t i=5;i<n;i+=w[i]>>16)if((w[i]&0xffff)==71&&w[i+2]==33){lb[nb]=(VkDescriptorSetLayoutBinding){w[i+3],0,1,32,0};nb++;}      /* every binding once: textures 1 to 6, images 7 and 8, the rest uniform */
 for(uint32_t i=0;i<nb;i++){const uint32_t b=lb[i].binding;kind[i]=b>=1&&b<=6?0:b==7||b==8?1:2;lb[i].descriptorType=kind[i]==0?VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER:kind[i]==1?VK_DESCRIPTOR_TYPE_STORAGE_IMAGE:VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;}
 VkDescriptorSetLayoutCreateInfo li={VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,.bindingCount=nb,.pBindings=lb};VkDescriptorSetLayout L;OK(vkCreateDescriptorSetLayout(d,&li,0,&L));
 VkPipelineLayoutCreateInfo pi={VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,.setLayoutCount=1,.pSetLayouts=&L};VkPipelineLayout P;OK(vkCreatePipelineLayout(d,&pi,0,&P));
 VkPipeline X[2];for(int i=0;i<2;i++){VkShaderModuleCreateInfo si={VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,.codeSize=(i?on:n)*4,.pCode=i?o:w};VkShaderModule M;OK(vkCreateShaderModule(d,&si,0,&M));
  VkComputePipelineCreateInfo cp={VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO,.stage={VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,.stage=32,.module=M,.pName="main"},.layout=P};OK(vkCreateComputePipelines(d,0,1,&cp,0,&X[i]));}
 VkDescriptorPoolSize ps[3]={{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,16},{VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,8},{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,16}};VkDescriptorPoolCreateInfo dp={VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,.maxSets=2,.poolSizeCount=3,.pPoolSizes=ps};VkDescriptorPool D;OK(vkCreateDescriptorPool(d,&dp,0,&D));
 VkDescriptorSet s[2];for(int i=0;i<2;i++){VkDescriptorSetAllocateInfo da={VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,.descriptorPool=D,.descriptorSetCount=1,.pSetLayouts=&L};OK(vkAllocateDescriptorSets(d,&da,&s[i]));}
 pic tex[7],out[2][2];for(int i=1;i<7;i++)tex[i]=mkpic(W,H);
 for(int i=0;i<2;i++)for(int j=0;j<2;j++)out[i][j]=mkpic(W,H);
 buf up=mkbuf(PX,VK_BUFFER_USAGE_TRANSFER_SRC_BIT|VK_BUFFER_USAGE_TRANSFER_DST_BIT),back[2][2],ub[14];for(int i=0;i<4;i++)back[i/2][i%2]=mkbuf(PX,VK_BUFFER_USAGE_TRANSFER_DST_BIT);
 for(uint32_t i=0;i<nb;i++)if(kind[i]==2)ub[i]=mkbuf(65536,VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
 VkSampler sm[2];for(int i=0;i<2;i++){VkSamplerCreateInfo sc={VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,.magFilter=i,.minFilter=i,.addressModeU=2,.addressModeV=2,.addressModeW=2};OK(vkCreateSampler(d,&sc,0,&sm[i]));}
 for(int i=0;i<2;i++)for(uint32_t j=0;j<nb;j++){const uint32_t b=lb[j].binding;VkDescriptorImageInfo ii={sm[b>1],kind[j]?out[i][b==8].v:tex[b<7?b:1].v,VK_IMAGE_LAYOUT_GENERAL};VkDescriptorBufferInfo bi={kind[j]==2?ub[j].b:0,0,VK_WHOLE_SIZE};
  VkWriteDescriptorSet ws={VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,0,s[i],b,0,1,lb[j].descriptorType,kind[j]<2?&ii:0,kind[j]==2?&bi:0,0};vkUpdateDescriptorSets(d,1,&ws,0,0);}
 begin();for(int i=1;i<7;i++)lay(tex[i].i);
 for(int i=0;i<4;i++)lay(out[i/2][i%2].i);
 submit();
 const VkBufferImageCopy cr={.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1},.imageExtent={W,H,1}};
 unsigned bad=0,kept=0,distinct=0;
 for(int round=0;round<24;round++){
  for(int i=1;i<7;i++){float *p=up.p;const float top=i==4||i==6?(round&1?8.0f:1.0f):1.0f;for(int k=0;k<W*H*4;k++)p[k]=i==2?(r01()-.5f)*.02f:r01()*top;
   if(i==4&&round==5)for(int k=0;k<40;k++)p[rn()%(W*H*4)]=k&1?INFINITY:NAN;
   begin();vkCmdCopyBufferToImage(cb,up.b,tex[i].i,VK_IMAGE_LAYOUT_GENERAL,1,&cr);all();submit();}
  /* c1 to c5 as a frame's: scales about 1, one texel, a window of the picture that starts anywhere, clamps inside it */
  for(uint32_t j=0;j<nb;j++)if(kind[j]==2){float *p=ub[j].p;const uint32_t b=lb[j].binding;
   for(int k=0;k<16384;k++)p[k]=r01()*(k&1?.5f:1.0f);
   if(b==9){const float ox=(float)(rn()%5),oy=(float)(rn()%5);
    p[16]=1;p[17]=1;p[18]=1.0f/W;p[19]=1.0f/H;p[16]=(float)W;p[17]=(float)H;p[30]=1.0f/W;p[31]=1.0f/H;p[0]=1;p[4]=.04f;p[8]=p[9]=1;p[10]=p[11]=0;p[20]=(float)W;p[21]=(float)H;p[22]=1.0f/W;p[23]=1.0f/H;p[24]=p[25]=0;p[26]=p[27]=1;p[12]=.5f;p[13]=-.5f;p[14]=p[15]=.5f;p[32]=ox;p[33]=oy;p[34]=(float)W;p[35]=(float)H;p[36]=p[37]=p[38]=.01f;}
   if(b==11){int32_t *q2=ub[j].p;const int m=round%3;q2[0]=round%7==6;q2[4]=m*3;q2[5]=m*2;q2[8]=W-1-m*5;q2[9]=H-1-m*4;}
   if(b==12&&round%4){memset(p+117*4,0,64);p[117*4]=p[118*4+1]=p[120*4+3]=1;p[119*4]=p[119*4+1]=.01f*(float)(round%3);}   /* the last frame's camera: near this one's */
   if(b==0){float *g=ub[j].p;for(int k=0;k<16384;k++)g[k]=1.0f;}
  }
  begin();
  for(int i=0;i<2;i++){const VkClearColorValue z0={.float32={-7,-7,-7,-7}};const VkImageSubresourceRange sr={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};for(int j=0;j<2;j++)vkCmdClearColorImage(cb,out[i][j].i,VK_IMAGE_LAYOUT_GENERAL,&z0,1,&sr);
   all();vkCmdBindPipeline(cb,VK_PIPELINE_BIND_POINT_COMPUTE,X[i]);vkCmdBindDescriptorSets(cb,VK_PIPELINE_BIND_POINT_COMPUTE,P,0,1,&s[i],0,0);vkCmdDispatch(cb,GX,GY,1);all();
   for(int j=0;j<2;j++)vkCmdCopyImageToBuffer(cb,out[i][j].i,VK_IMAGE_LAYOUT_GENERAL,back[i][j].b,1,&cr);}
  all();submit();
  for(int j=0;j<2;j++){const uint32_t *a=back[0][j].p,*b=back[1][j].p;const float *g=back[0][j].p,*g1=back[1][j].p;
   for(int k=0;k<W*H*4;k++){if(a[k]!=b[k]&&!(isnan(g[k])&&isnan(g1[k]))){if(!bad++)printf("round %d picture %d texel %d,%d.%d: %g and %g\n",round,j,k/4%W,k/4/W,k%4,(double)g[k],(double)g1[k]);}if(g[k]==-7)kept++;else if(k>=4&&a[k]!=a[k-4])distinct++;}}
 }
 printf("P131 %zu -> %zu words; 24 rounds of two pictures %dx%d: %u values differ (%u untouched, %u unlike their neighbour)\n",n,on,W,H,bad,kept,distinct);
 if(bad||distinct<24*W*H*2)return 1;
 puts("P131 PASS");free(o);return 0;
}
