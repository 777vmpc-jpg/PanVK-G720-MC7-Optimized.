/* SPDX-License-Identifier: GPL-3.0-or-later
 * P154 (118.40.215). argv: out-prefix, then modules (vertex or compute, test_p154.comp's bindings). Each runs as it is and as P154 leaves it, on a software driver, over
 * random buffers that begin at any multiple of 4 past a multiple of 64 (the matrices at multiples of 16): every buffer must be the same to the bit afterwards. Matrices
 * that begin 4 bytes past must show in the joined reads and must not in the rows alone. Modules cut short or with random words in them are never read outside. */
#include <assert.h>
#include <stdio.h>
#include <vulkan/vulkan.h>
#include "mc7_p154_geometry.h"
#define CK(x) do{const VkResult r_=(x);if(r_){printf("%s = %d\n",#x,r_);exit(1);}}while(0)
enum { BUFS=6,CB=4096,SB=1u<<18,VERTS=4096 };
static VkPhysicalDevice pd;static VkDevice dev;static VkQueue queue;static VkCommandPool pool;static VkDescriptorSet set;static VkPipelineLayout lay;static VkBuffer buf[BUFS];static uint32_t *map[BUFS];
static uint32_t *load(const char *p,size_t *n){FILE *f=fopen(p,"rb");assert(f);fseek(f,0,SEEK_END);*n=(size_t)ftell(f)/4;rewind(f);uint32_t *w=malloc(*n*4);assert(w&&fread(w,4,*n,f)==*n);fclose(f);return w;}
static void setup(void){
    VkApplicationInfo ai={.sType=VK_STRUCTURE_TYPE_APPLICATION_INFO,.apiVersion=VK_API_VERSION_1_3};VkInstanceCreateInfo ic={.sType=VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,.pApplicationInfo=&ai};VkInstance in;CK(vkCreateInstance(&ic,NULL,&in));
    uint32_t n=1;vkEnumeratePhysicalDevices(in,&n,&pd);assert(n);const float one=1;VkDeviceQueueCreateInfo qc={.sType=VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,.queueCount=1,.pQueuePriorities=&one};
    VkPhysicalDeviceVulkan13Features f3={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES,.dynamicRendering=VK_TRUE};
    VkPhysicalDeviceFeatures f={.robustBufferAccess=VK_TRUE,.vertexPipelineStoresAndAtomics=VK_TRUE};
    VkDeviceCreateInfo dc={.sType=VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,.pNext=&f3,.queueCreateInfoCount=1,.pQueueCreateInfos=&qc,.pEnabledFeatures=&f};CK(vkCreateDevice(pd,&dc,NULL,&dev));vkGetDeviceQueue(dev,0,0,&queue);
    VkCommandPoolCreateInfo pc={.sType=VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};CK(vkCreateCommandPool(dev,&pc,NULL,&pool));
    VkPhysicalDeviceMemoryProperties mp;vkGetPhysicalDeviceMemoryProperties(pd,&mp);VkDescriptorSetLayoutBinding b[BUFS];
    for(uint32_t i=0;i<BUFS;i++){VkBufferCreateInfo c={.sType=VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,.size=i?SB:CB,.usage=i?VK_BUFFER_USAGE_STORAGE_BUFFER_BIT:VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT};CK(vkCreateBuffer(dev,&c,NULL,&buf[i]));
        VkMemoryRequirements r;vkGetBufferMemoryRequirements(dev,buf[i],&r);uint32_t t=0;while(!((r.memoryTypeBits>>t&1)&&(mp.memoryTypes[t].propertyFlags&6)==6))t++;
        VkMemoryAllocateInfo a={.sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,.allocationSize=r.size,.memoryTypeIndex=t};VkDeviceMemory m;CK(vkAllocateMemory(dev,&a,NULL,&m));CK(vkBindBufferMemory(dev,buf[i],m,0));CK(vkMapMemory(dev,m,0,VK_WHOLE_SIZE,0,(void **)&map[i]));
        b[i]=(VkDescriptorSetLayoutBinding){i,i?VK_DESCRIPTOR_TYPE_STORAGE_BUFFER:VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,1,VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_COMPUTE_BIT,NULL};}
    VkDescriptorSetLayoutCreateInfo lc={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,.bindingCount=BUFS,.pBindings=b};VkDescriptorSetLayout sl;CK(vkCreateDescriptorSetLayout(dev,&lc,NULL,&sl));
    VkDescriptorPoolSize ps[2]={{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,1},{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,BUFS-1}};VkDescriptorPoolCreateInfo po={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,.maxSets=1,.poolSizeCount=2,.pPoolSizes=ps};VkDescriptorPool dp;CK(vkCreateDescriptorPool(dev,&po,NULL,&dp));
    VkDescriptorSetAllocateInfo da={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,.descriptorPool=dp,.descriptorSetCount=1,.pSetLayouts=&sl};CK(vkAllocateDescriptorSets(dev,&da,&set));
    for(uint32_t i=0;i<BUFS;i++){VkDescriptorBufferInfo bi={buf[i],0,VK_WHOLE_SIZE};VkWriteDescriptorSet w={.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,.dstSet=set,.dstBinding=i,.descriptorCount=1,.descriptorType=b[i].descriptorType,.pBufferInfo=&bi};vkUpdateDescriptorSets(dev,1,&w,0,NULL);}
    VkPipelineLayoutCreateInfo pl={.sType=VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,.setLayoutCount=1,.pSetLayouts=&sl};CK(vkCreatePipelineLayout(dev,&pl,NULL,&lay));
}
static VkPipeline pipeline(const uint32_t *w,size_t n,bool compute){
    VkShaderModuleCreateInfo c={.sType=VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,.codeSize=n*4,.pCode=w};VkShaderModule m;CK(vkCreateShaderModule(dev,&c,NULL,&m));VkPipeline p;
    VkPipelineShaderStageCreateInfo st={.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,.stage=compute?VK_SHADER_STAGE_COMPUTE_BIT:VK_SHADER_STAGE_VERTEX_BIT,.module=m,.pName="main"};
    if(compute){VkComputePipelineCreateInfo cc={.sType=VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO,.stage=st,.layout=lay};CK(vkCreateComputePipelines(dev,VK_NULL_HANDLE,1,&cc,NULL,&p));return p;}
    VkPipelineVertexInputStateCreateInfo vi={.sType=VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};VkPipelineInputAssemblyStateCreateInfo ia={.sType=VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,.topology=VK_PRIMITIVE_TOPOLOGY_POINT_LIST};
    VkPipelineRasterizationStateCreateInfo rs={.sType=VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,.rasterizerDiscardEnable=VK_TRUE,.lineWidth=1};VkPipelineRenderingCreateInfo rc={.sType=VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
    VkGraphicsPipelineCreateInfo gc={.sType=VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,.pNext=&rc,.stageCount=1,.pStages=&st,.pVertexInputState=&vi,.pInputAssemblyState=&ia,.pRasterizationState=&rs,.layout=lay};CK(vkCreateGraphicsPipelines(dev,VK_NULL_HANDLE,1,&gc,NULL,&p));return p;
}
static uint32_t seed;static uint32_t rnd(void){seed=seed*1664525u+1013904223u;return seed>>8;}
static void run(VkPipeline p,bool compute,uint32_t turn,uint32_t rest,uint8_t *out){
    seed=turn*7919u+3u;
    for(int i=0;i<BUFS;i++)for(uint32_t k=0;k<(i?SB:CB)/4u;k++){const float f=(float)(rnd()&0xffff)/32768.f-.7f;if(i==2||i==4)map[i][k]=rnd();else memcpy(map[i]+k,&f,4);}
    map[0][0]=VERTS-turn;map[0][1]=turn;map[0][2]=turn%3*12;
    map[0][4]=0x7a5c0000u+rest;for(uint32_t i=2;i<BUFS;i++)map[0][i*4]=0x115000c0u*i+turn*i%16*4;                    /* where the game's buffers begin */
    for(uint32_t i=2;i<BUFS;i++)map[0][i*4]&=~3u;
    VkCommandBufferAllocateInfo a={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,.commandPool=pool,.commandBufferCount=1};VkCommandBuffer c;CK(vkAllocateCommandBuffers(dev,&a,&c));
    VkCommandBufferBeginInfo b={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};CK(vkBeginCommandBuffer(c,&b));const VkPipelineBindPoint bp=compute?VK_PIPELINE_BIND_POINT_COMPUTE:VK_PIPELINE_BIND_POINT_GRAPHICS;
    vkCmdBindPipeline(c,bp,p);vkCmdBindDescriptorSets(c,bp,lay,0,1,&set,0,NULL);
    if(compute)vkCmdDispatch(c,VERTS/64,1,1);
    else{VkRenderingInfo ri={.sType=VK_STRUCTURE_TYPE_RENDERING_INFO,.renderArea={{0,0},{16,16}},.layerCount=1};vkCmdBeginRendering(c,&ri);vkCmdDraw(c,VERTS,1,0,0);vkCmdEndRendering(c);}
    CK(vkEndCommandBuffer(c));VkSubmitInfo s={.sType=VK_STRUCTURE_TYPE_SUBMIT_INFO,.commandBufferCount=1,.pCommandBuffers=&c};CK(vkQueueSubmit(queue,1,&s,VK_NULL_HANDLE));CK(vkQueueWaitIdle(queue));vkFreeCommandBuffers(dev,pool,1,&c);
    for(int i=1;i<BUFS;i++)memcpy(out+(size_t)(i-1)*SB,map[i],SB);
}
static void hurt(const uint32_t *w,size_t n,uint32_t stage){                              /* cut short or with random words in it: never read outside */
    size_t on;unsigned r,q,u,g;
    for(size_t k=0;k<n;k+=k<400?1:7){uint32_t *s=malloc(k?k*4:4);memcpy(s,w,k*4);free(p154_geometry(s,k,stage,&on,&r,&q,&u,&g));free(s);}
    uint32_t *s=malloc(n*4);srand(1);
    for(int t=0;t<3000;t++){memcpy(s,w,n*4);for(int j=0;j<3;j++)s[3+(size_t)rand()%(n-3)]=t&1?(uint32_t)rand():w[5+(size_t)rand()%(n-5)];free(p154_geometry(s,n,stage,&on,&r,&q,&u,&g));}
    free(s);assert(!p154_geometry(w,n,5-stage,&on,&r,&q,&u,&g)&&!on&&!r&&!q&&!u&&!g&&!p154_geometry(w,n,4,&on,&r,&q,&u,&g)&&!p154_geometry(NULL,9,stage,&on,&r,&q,&u,&g)&&!p154_rows(w,4,stage,&on,&u,&g));
}
int main(int c,char **v){
    assert(c>2);setup();const size_t all=(size_t)SB*(BUFS-1);uint8_t *a=malloc(all),*b=malloc(all);
    for(int i=2;i<c;i++){
        size_t n,on,nn;unsigned r,q,u,g,u2,g2;uint32_t *w=load(v[i],&n),stage=9;for(size_t k=5;k<n;k+=w[k]>>16)if((w[k]&65535u)==S140_ENTRY)stage=w[k+1];
        uint32_t *was=malloc(n*4);memcpy(was,w,n*4);uint32_t *o=p154_geometry(w,n,stage,&on,&r,&q,&u,&g),*rows=p154_rows(w,n,stage,&nn,&u2,&g2);
        assert(o&&rows&&!memcmp(w,was,n*4));printf("P154 %s: %u reads made %u; %u reads and writes in %u rows (%u in %u without the joined reads)\n",v[i],r,q,u,g,u2,g2);
        assert(r>=24&&q*4==r&&u>=12&&g>=4&&u2>=r&&g2>=6);
        for(int k=0;k<2;k++){char nm[512];snprintf(nm,sizeof nm,"%s%d-%d.spv",v[1],i-2,k);FILE *f=fopen(nm,"wb");assert(f&&fwrite(k?rows:o,4,k?nn:on,f)==(k?nn:on));fclose(f);}
        const bool cs=stage==5;const VkPipeline p0=pipeline(w,n,cs),p1=pipeline(o,on,cs),p2=pipeline(rows,nn,cs);bool shows=false;
        for(uint32_t t=0;t<12;t++){
            run(p0,cs,t,t%4*16,a);run(p1,cs,t,t%4*16,b);assert(!memcmp(a,b,all));run(p2,cs,t,t%4*16,b);assert(!memcmp(a,b,all));
            run(p0,cs,t,4,a);run(p1,cs,t,4,b);shows=shows||memcmp(a,b,all);run(p2,cs,t,4,b);assert(!memcmp(a,b,all));
        }
        assert(shows);hurt(w,n,stage);free(o);free(rows);free(w);free(was);
    }
    free(a);free(b);puts("P154 PASS");return 0;
}
