/* SPDX-License-Identifier: GPL-3.0-or-later
 * Runs a P96 test shader on the first Vulkan device and compares every word with values computed here.
 * test_p96_run <module.spv> <votes|reduce|after> */
#include <vulkan/vulkan.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define OK(x) do{VkResult r_=(x);if(r_){fprintf(stderr,"%s = %d\n",#x,r_);exit(3);}}while(0)
static uint32_t *load(const char*p,size_t*n){FILE*f=fopen(p,"rb");if(!f)exit(4);fseek(f,0,2);*n=ftell(f);rewind(f);uint32_t*w=malloc(*n);if(fread(w,1,*n,f)!=*n)exit(4);fclose(f);return w;}
int main(int c,char**v){(void)c;
 int votes=!strcmp(v[2],"votes");uint32_t G=votes?8:1,OUT=votes?16384:1024;
 VkApplicationInfo ai={VK_STRUCTURE_TYPE_APPLICATION_INFO,.apiVersion=VK_API_VERSION_1_1};VkInstanceCreateInfo ici={VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,.pApplicationInfo=&ai};VkInstance in;OK(vkCreateInstance(&ici,0,&in));
 uint32_t n=1;VkPhysicalDevice pd;vkEnumeratePhysicalDevices(in,&n,&pd);
 VkPhysicalDeviceSubgroupProperties sp={VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_PROPERTIES};VkPhysicalDeviceProperties2 pp={VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2,&sp};vkGetPhysicalDeviceProperties2(pd,&pp);
 float q=1;VkDeviceQueueCreateInfo qi={VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,.queueCount=1,.pQueuePriorities=&q};VkDeviceCreateInfo di={VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,.queueCreateInfoCount=1,.pQueueCreateInfos=&qi};VkDevice d;OK(vkCreateDevice(pd,&di,0,&d));VkQueue Q;vkGetDeviceQueue(d,0,0,&Q);
 VkBuffer b[2];VkDeviceMemory m[2];uint32_t*p[2];
 for(int i=0;i<2;i++){VkBufferCreateInfo bi={VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,.size=i?OUT*4:1024,.usage=VK_BUFFER_USAGE_STORAGE_BUFFER_BIT};OK(vkCreateBuffer(d,&bi,0,&b[i]));VkMemoryRequirements r;vkGetBufferMemoryRequirements(d,b[i],&r);
  VkMemoryAllocateInfo mi={VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,.allocationSize=r.size};OK(vkAllocateMemory(d,&mi,0,&m[i]));OK(vkBindBufferMemory(d,b[i],m[i],0));OK(vkMapMemory(d,m[i],0,VK_WHOLE_SIZE,0,(void**)&p[i]));}
 uint32_t h[256],s=12345;for(int i=0;i<256;i++){s=s*1664525u+1013904223u;h[i]=p[0][i]=(s>>8)&0xffff;}memset(p[1],0xee,OUT*4);
 VkDescriptorSetLayoutBinding lb[2]={{0,7,1,32},{1,7,1,32}};VkDescriptorSetLayoutCreateInfo li={VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,.bindingCount=2,.pBindings=lb};VkDescriptorSetLayout L;OK(vkCreateDescriptorSetLayout(d,&li,0,&L));
 VkPushConstantRange pr={32,0,4};VkPipelineLayoutCreateInfo pi={VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,.setLayoutCount=1,.pSetLayouts=&L,.pushConstantRangeCount=1,.pPushConstantRanges=&pr};VkPipelineLayout P;OK(vkCreatePipelineLayout(d,&pi,0,&P));
 VkDescriptorPoolSize ps={7,2};VkDescriptorPoolCreateInfo dp={VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,.maxSets=1,.poolSizeCount=1,.pPoolSizes=&ps};VkDescriptorPool D;OK(vkCreateDescriptorPool(d,&dp,0,&D));VkDescriptorSetAllocateInfo da={VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,.descriptorPool=D,.descriptorSetCount=1,.pSetLayouts=&L};VkDescriptorSet ds;OK(vkAllocateDescriptorSets(d,&da,&ds));
 VkDescriptorBufferInfo bi[2]={{b[0],0,VK_WHOLE_SIZE},{b[1],0,VK_WHOLE_SIZE}};VkWriteDescriptorSet ws={VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,.dstSet=ds,.descriptorCount=2,.descriptorType=7,.pBufferInfo=bi};vkUpdateDescriptorSets(d,1,&ws,0,0);
 size_t wn;uint32_t*w=load(v[1],&wn);VkShaderModuleCreateInfo si={VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,.codeSize=wn,.pCode=w};VkShaderModule M;OK(vkCreateShaderModule(d,&si,0,&M));
 VkComputePipelineCreateInfo cp={VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO,.stage={VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,.stage=32,.module=M,.pName="main"},.layout=P};VkPipeline X;OK(vkCreateComputePipelines(d,0,1,&cp,0,&X));
 VkCommandPoolCreateInfo ci={VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};VkCommandPool C;OK(vkCreateCommandPool(d,&ci,0,&C));VkCommandBufferAllocateInfo ca={VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,.commandPool=C,.commandBufferCount=1};VkCommandBuffer B;OK(vkAllocateCommandBuffers(d,&ca,&B));
 VkCommandBufferBeginInfo be={VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};vkBeginCommandBuffer(B,&be);vkCmdBindPipeline(B,1,X);vkCmdBindDescriptorSets(B,1,P,0,1,&ds,0,0);uint32_t N=6;vkCmdPushConstants(B,P,32,0,4,&N);vkCmdDispatch(B,G,1,1);vkEndCommandBuffer(B);
 VkSubmitInfo su={VK_STRUCTURE_TYPE_SUBMIT_INFO,.commandBufferCount=1,.pCommandBuffers=&B};OK(vkQueueSubmit(Q,1,&su,0));OK(vkQueueWaitIdle(Q));
 uint32_t*o=p[1],bad=0;
 if(!strcmp(v[2],"after")){uint32_t a[64];for(int i=0;i<64;i++){a[i]=h[i];for(uint32_t k=0;k<(h[i]&7);k++)a[i]=a[i]*3+k;if(h[i]&8)a[i]^=5;else a[i]+=2;}
  for(int i=0;i<64;i++)bad+=o[i]!=a[((i&31)^9)|(i&32)];printf("%u wrong of 64\n",bad);return bad!=0;}
 if(!votes){uint32_t tot=0,ws_[8]={0};for(uint32_t i=0;i<256;i++)tot+=h[i]*i,ws_[i/32]+=h[i]*i;
  for(uint32_t i=0,bf=0;i<256;i++){if(i&&!(i&31))bf+=ws_[i/32-1];bad+=o[i]!=bf;bad+=o[256+i]!=tot;bad+=o[512+i]!=ws_[i/32];bad+=o[768+i]!=(i&31);}
  printf("group size of the device %u; total %u, wanted %u; ",sp.subgroupSize,o[256],tot);
 }else for(uint32_t g=0;g<G;g++)for(uint32_t i=0;i<256;i++){uint32_t*r=o+g*2048,a=0,l=i&31,e=1u<<l;
  for(uint32_t k=0;k<N;k++){uint32_t bm=0;for(uint32_t j=0;j<32;j++)bm|=(h[((i&~31u)+j+k)&255]&1u)<<j;a=a*7+bm;if(k==3)break;}
  if(h[i]&2)a+=5;bad+=r[i]!=a;bad+=r[256+i]!=e;bad+=r[512+i]!=e-1;bad+=r[768+i]!=(e|(e-1));bad+=r[1024+i]!=~(e-1);bad+=r[1280+i]!=~(e|(e-1));
  bad+=r[1536+i]!=h[(i&~31u)|7];bad+=r[1792+i]!=h[(i&~31u)|(l^24)];}
 printf("%u wrong of %u words\n",bad,OUT);return bad!=0;}
