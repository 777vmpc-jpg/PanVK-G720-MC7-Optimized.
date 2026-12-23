/* SPDX-License-Identifier: GPL-3.0-or-later
 * P97's two modules on the first Vulkan device against plain averages computed here, with the
 * bindings the replaced shaders have. test_p97_run [write-dir]: also writes the modules, for spirv-val. */
#include <vulkan/vulkan.h>
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include "mc7_p97_exposure.h"
#define OK(x) do{VkResult r_=(x);if(r_){fprintf(stderr,"%s = %d\n",#x,r_);exit(3);}}while(0)
enum{W=1024,H=576,TX=16,TY=9};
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
 VkImage i;VkImageCreateInfo ii={VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,.imageType=VK_IMAGE_TYPE_2D,.format=VK_FORMAT_R32G32B32A32_SFLOAT,.extent={w,h,1},.mipLevels=1,.arrayLayers=1,.samples=1,.usage=u};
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
static void dispatch(const uint32_t *spv,size_t n,VkDescriptorType t2,VkBuffer tiles,const VkBuffer c[3],VkDescriptorImageInfo im,uint32_t gx,uint32_t gy,bool bar,VkBuffer after,VkImage from){
 VkDescriptorSetLayoutBinding lb[5]={{1,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1,32,0},{2,t2,1,32,0},{3,VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,1,32,0},{4,VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,1,32,0},{5,VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,1,32,0}};
 VkDescriptorSetLayoutCreateInfo li={VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,.bindingCount=5,.pBindings=lb};VkDescriptorSetLayout L;OK(vkCreateDescriptorSetLayout(d,&li,0,&L));
 VkPipelineLayoutCreateInfo pi={VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,.setLayoutCount=1,.pSetLayouts=&L};VkPipelineLayout P;OK(vkCreatePipelineLayout(d,&pi,0,&P));
 VkDescriptorPoolSize ps[3]={{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1},{t2,1},{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,3}};VkDescriptorPoolCreateInfo dp={VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,.maxSets=1,.poolSizeCount=3,.pPoolSizes=ps};VkDescriptorPool D;OK(vkCreateDescriptorPool(d,&dp,0,&D));
 VkDescriptorSetAllocateInfo da={VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,.descriptorPool=D,.descriptorSetCount=1,.pSetLayouts=&L};VkDescriptorSet s;OK(vkAllocateDescriptorSets(d,&da,&s));
 VkDescriptorBufferInfo bi[4]={{tiles,0,VK_WHOLE_SIZE},{c[0],0,VK_WHOLE_SIZE},{c[1],0,VK_WHOLE_SIZE},{c[2],0,VK_WHOLE_SIZE}};
 VkWriteDescriptorSet w[3]={{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,0,s,1,0,1,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,0,&bi[0],0},{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,0,s,2,0,1,t2,&im,0,0},{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,0,s,3,0,3,VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,0,&bi[1],0}};
 vkUpdateDescriptorSets(d,3,w,0,0);
 VkShaderModuleCreateInfo si={VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,.codeSize=n*4,.pCode=spv};VkShaderModule M;OK(vkCreateShaderModule(d,&si,0,&M));
 VkComputePipelineCreateInfo cp={VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO,.stage={VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,.stage=32,.module=M,.pName="main"},.layout=P};VkPipeline X;OK(vkCreateComputePipelines(d,0,1,&cp,0,&X));
 begin();if(bar)layout(im.sampler?0:from,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_GENERAL);
 vkCmdBindPipeline(cb,VK_PIPELINE_BIND_POINT_COMPUTE,X);vkCmdBindDescriptorSets(cb,VK_PIPELINE_BIND_POINT_COMPUTE,P,0,1,&s,0,0);vkCmdDispatch(cb,gx,gy,1);
 if(after){layout(from,VK_IMAGE_LAYOUT_GENERAL,VK_IMAGE_LAYOUT_GENERAL);VkBufferImageCopy r={.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1},.imageExtent={1,1,1}};vkCmdCopyImageToBuffer(cb,from,VK_IMAGE_LAYOUT_GENERAL,after,1,&r);}
 submit();
}
static uint32_t rnd=4711;static float r01(void){rnd=rnd*1664525u+1013904223u;return (float)(rnd>>8)/16777216.0f;}
/* mean.comp's GRASS: the dim without grass, in stops */
static double step_(double a,double b,double x){x=(x-a)/(b-a);x=x<0?0:x>1?1:x;return x*x*(3-2*x);}
static double lum_(const double *m){return m[0]*.2126+m[1]*.7152+m[2]*.0722;}
static double darker(const double m[4],double expo){return 1.2*step_(.2,1,log(fmax(lum_(m),1.9073486328125e-06))-m[3]-expo)*step_(5,6,m[3]);}
/* log of the frame's exposure: the least of log luminance less w */
static double expo_(const float *t,uint32_t n){double e=100;for(uint32_t j=0;j<n;j++){const double c[3]={t[j*4],t[j*4+1],t[j*4+2]},l=lum_(c);if(l>1e-4&&t[j*4+3]>-13&&log(l)-t[j*4+3]<e)e=log(l)-t[j*4+3];}return e;}
/* how much of a tile is grass */
static double green(const float *t){
 if(!(t[0]>0&&t[1]>1.02*t[0]&&t[2]>=0&&t[2]<.8*t[1]))return 0;
 return step_(1.02,1.12,t[1]/t[0])*(1-step_(.6,.8,t[2]/t[1]));
}
/* what the module should hand on: m the plain means, t the tiles */
static void metered(const float *t,uint32_t n,const double m[4],double o[4]){
 double g[3]={0};for(uint32_t j=0;j<n;j++){const double k=green(t+j*4),c[3]={t[j*4],t[j*4+1],t[j*4+2]};if(k>0){g[0]+=k*lum_(c);g[1]+=k*t[j*4+3];g[2]+=k;}}
 double ev=darker(m,expo_(t,n)),el=ev;const double share=step_(.01,.08,g[2]/n);
 if(share>0){double a=log2(g[0]/g[2]/lum_(m)),b=(g[1]/g[2]-m[3])/log(2);a=a>0?.85*a:a;b=b>0?.85*b:b;a=a>3?3:a<-3?-3:a;b=b>3?3:b<-3?-3:b;ev+=share*(a-ev);el+=share*(b-el);}
 for(int k=0;k<3;k++)o[k]=m[k]*exp2(ev);
 o[3]=m[3]+el*log(2);
}
static bool near_(double a,double b){return fabs(a-b)<=2e-5*(fabs(b)+1.0);}
int main(int c,char **v){
 if(c>1){char p[512];snprintf(p,sizeof p,"%s/p97-grass.spv",v[1]);FILE *f=fopen(p,"wb");assert(f&&fwrite(p97_grass_spv,1,sizeof p97_grass_spv,f)==sizeof p97_grass_spv);fclose(f);}
 if(c>1)for(int i=0;i<2;i++){char p[512];snprintf(p,sizeof p,"%s/p97-%d.spv",v[1],i);FILE *f=fopen(p,"wb");assert(f&&fwrite(p97_swaps[i].spv,4,p97_swaps[i].n,f)==p97_swaps[i].n);fclose(f);}
 /* the table: exact modules only, and the shared bytes come out right */
 size_t on=0;uint32_t add=0,*o=p97_exposure(p97_swaps[0].hash,p97_swaps[0].words,&on,1280,&add);
 assert(o&&on==p97_swaps[0].n&&!memcmp(o,p97_swaps[0].spv,on*4)&&1280+add==p97_swaps[0].shared);free(o);
 assert(!p97_exposure(p97_swaps[0].hash,p97_swaps[0].words+1,&on,1280,&add)&&!p97_exposure(p97_swaps[0].hash^1,p97_swaps[0].words,&on,1280,&add)&&
        !p97_exposure(p97_swaps[0].hash,p97_swaps[1].words,&on,1280,&add));
 /* 177: only the mean module changes with the setting; its second sum needs 4 KiB more */
 p97_grass=true;
 for(unsigned i=0;i<3;i++){
  o=p97_exposure(p97_swaps[i].hash,p97_swaps[i].words,&on,p97_swaps[i].shared,&add);assert(o&&add==(i==1?4096u:0u));
  if(i==1)assert(on==sizeof p97_grass_spv/4&&!memcmp(o,p97_grass_spv,on*4));else assert(on==p97_swaps[i].n&&!memcmp(o,p97_swaps[i].spv,on*4));
  free(o);
 }
 p97_grass=false;
 VkApplicationInfo ai={VK_STRUCTURE_TYPE_APPLICATION_INFO,.apiVersion=VK_API_VERSION_1_1};VkInstanceCreateInfo ici={VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,.pApplicationInfo=&ai};VkInstance in;OK(vkCreateInstance(&ici,0,&in));
 uint32_t n=1;VkResult er=vkEnumeratePhysicalDevices(in,&n,&pd);assert(er>=0&&n);
 VkPhysicalDeviceFeatures fe={.shaderStorageImageWriteWithoutFormat=VK_TRUE};float q=1;VkDeviceQueueCreateInfo qi={VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,.queueCount=1,.pQueuePriorities=&q};
 VkDeviceCreateInfo di={VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,.queueCreateInfoCount=1,.pQueueCreateInfos=&qi,.pEnabledFeatures=&fe};OK(vkCreateDevice(pd,&di,0,&d));vkGetDeviceQueue(d,0,0,&Q);
 VkCommandPoolCreateInfo ci={VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,.flags=VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT};VkCommandPool C;OK(vkCreateCommandPool(d,&ci,0,&C));
 VkCommandBufferAllocateInfo ca={VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,.commandPool=C,.commandBufferCount=1};OK(vkAllocateCommandBuffers(d,&ca,&cb));
 buf up=mkbuf(W*H*16,VK_BUFFER_USAGE_TRANSFER_SRC_BIT),tiles=mkbuf(16384,VK_BUFFER_USAGE_STORAGE_BUFFER_BIT),back=mkbuf(16,VK_BUFFER_USAGE_TRANSFER_DST_BIT);
 buf k3=mkbuf(65536,VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT),k0=mkbuf(65536,VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT),k1=mkbuf(65536,VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
 float *px=up.p;
 for(int y=0;y<H;y++)for(int x=0;x<W;x++)for(int k=0;k<4;k++)px[(y*W+x)*4+k]=r01()*(1.0f+7.0f*(float)y/H);
 px[4]=NAN;px[9]=-3.0f;px[4*(5*W+70)]=1e6f;   /* not a number, below zero and above the clamp: 0, 0 and the clamp */
 VkImageView sv,rv;VkImage src=mkimg(W,H,VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT,&sv),res=mkimg(1,1,VK_IMAGE_USAGE_STORAGE_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT,&rv);
 begin();layout(src,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_GENERAL);VkBufferImageCopy cr={.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1},.imageExtent={W,H,1}};
 vkCmdCopyBufferToImage(cb,up.b,src,VK_IMAGE_LAYOUT_GENERAL,1,&cr);layout(src,VK_IMAGE_LAYOUT_GENERAL,VK_IMAGE_LAYOUT_GENERAL);submit();
 VkSamplerCreateInfo sc={VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,.addressModeU=2,.addressModeV=2,.addressModeW=2};VkSampler sm;OK(vkCreateSampler(d,&sc,0,&sm));
 float *f3=k3.p,*f1=k1.p;const float clampv=1000.0f,lw[3]={.2126f,.7152f,.0722f};const uint32_t base=0x12340020u,width=TX;
 for(int k=0;k<3;k++)f3[k]=clampv,f3[4+k]=lw[k];
 f3[12]=1.0f/W;f3[13]=1.0f/H;f3[14]=.5f/W;f3[15]=.5f/H;memcpy(&f3[16],&width,4);memcpy((uint32_t *)k0.p+196,&base,4);f1[0]=0.69314718f;
 VkBuffer tc[3]={k3.b,k1.b,k0.b},mc[3]={k3.b,k0.b,k1.b};
 dispatch(p97_tile_spv,sizeof p97_tile_spv/4,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,tiles.b,tc,(VkDescriptorImageInfo){sm,sv,VK_IMAGE_LAYOUT_GENERAL},TX,TY,false,0,0);
 const float *t=(const float *)tiles.p+(base&63)/4;unsigned bad=0;
 for(int ty=0;ty<TY;ty++)for(int tx=0;tx<TX;tx++){
  double s[4]={0};
  /* the pixels one group reads: even columns and rows of the tile's 64x64 */
  for(int y=0;y<64;y+=2)for(int x=0;x<64;x+=2){
   const float *p=px+((ty*64+y)*W+tx*64+x)*4;double l=0;
   for(int k=0;k<3;k++){double a=isnan(p[k])||p[k]<0?0:p[k]>clampv?clampv:p[k];s[k]+=a;l+=a*lw[k];}
   s[3]+=log(l>1.9073486328125e-06?l:1.9073486328125e-06);
  }
  for(int k=0;k<4;k++)bad+=!near_(t[(ty*TX+tx)*4+k],s[k]/1024);
 }
 printf("P97 tiles: %u wrong of %u\n",bad,TX*TY*4);
 static const uint32_t counts[]={192,128,144,64,33,32,20,256};float *tw=(float *)tiles.p;unsigned mbad=0;
 double most=0,least=9;
 for(unsigned i=0;i<4*sizeof counts/4;i++){
  /* tiles of a scene: an even picture, then more and more of it bright, and last a mean log above the mean's log */
  const unsigned scene=i/(sizeof counts/4);
  for(int j=0;j<256;j++){const float l=(j%8<(int)scene*2?6.0f+r01():0.2f+0.02f*r01())*(scene==3&&j%8<6?4.0f:1.0f);for(int k=0;k<3;k++)tw[(base&63)/4+j*4+k]=l;tw[(base&63)/4+j*4+3]=8+(scene==2&&j<4?9.0f:logf(l));}
  const uint32_t N=counts[i%(sizeof counts/4)],use=N<32?N:N&~31u;memcpy(&f3[3],&N,4);
  dispatch(p97_mean_spv,sizeof p97_mean_spv/4,VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,tiles.b,mc,(VkDescriptorImageInfo){0,rv,VK_IMAGE_LAYOUT_GENERAL},1,1,true,back.b,res);
  for(int k=0;k<4;k++){double s=0;for(uint32_t j=0;j<use;j++)s+=t[j*4+(uint32_t)k];mbad+=!near_(((float *)back.p)[k],s/use);}
  dispatch(p97_grass_spv,sizeof p97_grass_spv/4,VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,tiles.b,mc,(VkDescriptorImageInfo){0,rv,VK_IMAGE_LAYOUT_GENERAL},1,1,true,back.b,res);
  double a[4];for(int k=0;k<4;k++){a[k]=0;for(uint32_t j=0;j<use;j++)a[k]+=t[j*4+(uint32_t)k];a[k]/=use;}
  const double e=darker(a,expo_(t,use));most=e>most?e:most;least=e<least?e:least;
  for(int k=0;k<4;k++)mbad+=!near_(((float *)back.p)[k],k<3?a[k]*exp2(e):a[k]+e*log(2));
 }
 printf("P97 mean: %u wrong of %zu (as metered, and %.2f to %.2f stops darker by scene)\n",mbad,sizeof counts*8,least,most);
 if(least>0||most<1.1)return 1;
 /* one pitch in the shots of the 182 and 183 photos: tiles of 256 that are grass, how bright the rest is. The frame holds the colours exposed and the
  * logs as the scene has them (host logs 174, 175), so each shot is read at two exposures. The reading is the pitch's own in each, 15 % short of it before a dark stand */
 static const struct{unsigned of256;float rest;const char *what;double lo,hi;}shots[]={{256,.16f,"play",1,1},{192,.05f,"corner",.93,1.03},{64,.005f,"replay, black stand",.55,.75},
  {24,.05f,"goal, a strip of grass",.8,.95},{64,1.6f,"behind the goal, sky",.97,1.03},{0,.05f,"even stand, no grass",0,9},{0,-1,"stand and sky, no grass",0,9},{0,-2,"the same in a room",0,9}};
 double first=0;
 for(unsigned s=0;s<8;s++){double seen=0;for(int e=0;e<2;e++){
  const double scene=shots[s].rest==-2?5.0:9.2,expo=-scene;const float held=e?2.5f:1.0f;rnd=99;   /* the same scene, held 2.5 times as bright in the frame */
  for(int j=0;j<256;j++){const bool g=(unsigned)(j*37&255)<shots[s].of256;const float rest=shots[s].rest>0?shots[s].rest:j&1?.02f:2.0f,l=(g?.16f:rest)*(1+.1f*r01());float *o=tw+(base&63)/4+j*4;
   o[0]=g?l*.74f:l;o[1]=g?l*1.12f:l;o[2]=g?l*.3f:l;o[3]=(float)(log(o[0]*.2126+o[1]*.7152+o[2]*.0722)-(j%8==1?0:.05)-expo);for(int k=0;k<3;k++)o[k]*=held;}
  const uint32_t N=256;memcpy(&f3[3],&N,4);
  dispatch(p97_grass_spv,sizeof p97_grass_spv/4,VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,tiles.b,mc,(VkDescriptorImageInfo){0,rv,VK_IMAGE_LAYOUT_GENERAL},1,1,true,back.b,res);
  double a[4],w[4];for(int k=0;k<4;k++){a[k]=0;for(uint32_t j=0;j<N;j++)a[k]+=t[j*4+(uint32_t)k];a[k]/=N;}
  metered(t,N,a,w);for(int k=0;k<4;k++)mbad+=!near_(((float *)back.p)[k],w[k]);
  const float *b=back.p;const double log_=exp(b[3]+expo),dim=(b[3]-a[3])/log(2);if(!s)first=log_;
  if(e&&fabs(log_/seen-1)>1e-3){printf("P97 %s: %.4f, %.4f at another exposure\n",shots[s].what,seen,log_);return 1;}
  seen=log_;if(e)continue;
  printf("P97 %s: log %.3f (%.2f of play), plain %.3f, %.2f stops darker\n",shots[s].what,log_,log_/first,exp(a[3]+expo),dim);
  if(log_/first<shots[s].lo||log_/first>shots[s].hi)return 1;
  if(!shots[s].of256&&(shots[s].rest==-1?dim<1.1:fabs(dim)>1e-3))return 1;
 }}
 /* tiles that are not numbers are not grass and do not spread */
 {float *o=tw+(base&63)/4;o[0]=NAN;o[5]=NAN;assert(!green(o)&&!green(o+4));}
 return bad||mbad;
}
