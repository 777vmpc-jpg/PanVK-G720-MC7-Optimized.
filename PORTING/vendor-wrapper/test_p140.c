/* SPDX-License-Identifier: GPL-3.0-or-later
 * P140 (118.40.208). argv: vertex.spv out-prefix pixel.spv... Every pixel shader is drawn as it is and with its reads joined, on a software driver, over random buffers that
 * begin 0, 16, 32 and 48 bytes past a multiple of 64: every value of both pictures, and what the shader wrote, must be the same to the bit. A buffer that begins 4 bytes
 * past must show (else the pictures would prove nothing). Modules cut short or with random words in them are never read outside. */
#include <assert.h>
#include <stdio.h>
#include <vulkan/vulkan.h>
#include "mc7_p140_wide_reads.h"
#ifndef T_FILL
#define T_FILL(b,turn) (void)(b),(void)(turn)      /* test_p163.c draws with this file too */
#endif
#define CK(x) do{const VkResult r_=(x);if(r_){printf("%s = %d\n",#x,r_);exit(1);}}while(0)
enum { N=64,OUTS=2,PIX=N*N*16,CB=4096,SB=1u<<21 };
static VkPhysicalDevice pd;static VkDevice dev;static VkQueue queue;static VkCommandPool pool;static VkDescriptorSet set;static VkPipelineLayout lay;
static VkBuffer buf[5];static void *map[5];static VkImage img[OUTS];static VkImageView view[OUTS];
static uint32_t *load(const char *p,size_t *n){FILE *f=fopen(p,"rb");assert(f);fseek(f,0,SEEK_END);*n=(size_t)ftell(f)/4;rewind(f);uint32_t *w=malloc(*n*4);assert(w&&fread(w,4,*n,f)==*n);fclose(f);return w;}
static uint32_t memtype(uint32_t bits,VkMemoryPropertyFlags want){VkPhysicalDeviceMemoryProperties m;vkGetPhysicalDeviceMemoryProperties(pd,&m);
    for(uint32_t i=0;i<m.memoryTypeCount;i++)if((bits>>i&1)&&(m.memoryTypes[i].propertyFlags&want)==want)return i;
    abort();}
static VkDeviceMemory mem(VkMemoryRequirements r,VkMemoryPropertyFlags want){VkMemoryAllocateInfo a={.sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,.allocationSize=r.size,.memoryTypeIndex=memtype(r.memoryTypeBits,want)};VkDeviceMemory m;CK(vkAllocateMemory(dev,&a,NULL,&m));return m;}
static VkShaderModule module(const uint32_t *w,size_t n){VkShaderModuleCreateInfo c={.sType=VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,.codeSize=n*4,.pCode=w};VkShaderModule m;CK(vkCreateShaderModule(dev,&c,NULL,&m));return m;}
static void setup(void){
    VkApplicationInfo ai={.sType=VK_STRUCTURE_TYPE_APPLICATION_INFO,.apiVersion=VK_API_VERSION_1_3};VkInstanceCreateInfo ic={.sType=VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,.pApplicationInfo=&ai};VkInstance in;CK(vkCreateInstance(&ic,NULL,&in));
    uint32_t n=1;vkEnumeratePhysicalDevices(in,&n,&pd);assert(n);const float one=1;VkDeviceQueueCreateInfo qc={.sType=VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,.queueCount=1,.pQueuePriorities=&one};
    VkPhysicalDeviceVulkan13Features f3={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES,.dynamicRendering=VK_TRUE};
    VkPhysicalDeviceVulkan12Features f2={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES,.pNext=&f3,.scalarBlockLayout=VK_TRUE};
    VkPhysicalDeviceFeatures f={.robustBufferAccess=VK_TRUE,.fragmentStoresAndAtomics=VK_TRUE};
    VkDeviceCreateInfo dc={.sType=VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,.pNext=&f2,.queueCreateInfoCount=1,.pQueueCreateInfos=&qc,.pEnabledFeatures=&f};CK(vkCreateDevice(pd,&dc,NULL,&dev));vkGetDeviceQueue(dev,0,0,&queue);
    VkCommandPoolCreateInfo pc={.sType=VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};CK(vkCreateCommandPool(dev,&pc,NULL,&pool));
    for(int i=0;i<5;i++){VkBufferCreateInfo c={.sType=VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,.size=i?SB:CB,.usage=VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT|VK_BUFFER_USAGE_STORAGE_BUFFER_BIT|VK_BUFFER_USAGE_TRANSFER_DST_BIT};CK(vkCreateBuffer(dev,&c,NULL,&buf[i]));
        VkMemoryRequirements r;vkGetBufferMemoryRequirements(dev,buf[i],&r);const VkDeviceMemory m=mem(r,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);CK(vkBindBufferMemory(dev,buf[i],m,0));CK(vkMapMemory(dev,m,0,VK_WHOLE_SIZE,0,&map[i]));}
    for(int i=0;i<OUTS;i++){VkImageCreateInfo c={.sType=VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,.imageType=VK_IMAGE_TYPE_2D,.format=VK_FORMAT_R32G32B32A32_SFLOAT,.extent={N,N,1},.mipLevels=1,.arrayLayers=1,.samples=1,.usage=VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT};
        CK(vkCreateImage(dev,&c,NULL,&img[i]));VkMemoryRequirements r;vkGetImageMemoryRequirements(dev,img[i],&r);CK(vkBindImageMemory(dev,img[i],mem(r,0),0));
        VkImageViewCreateInfo v={.sType=VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,.image=img[i],.viewType=VK_IMAGE_VIEW_TYPE_2D,.format=c.format,.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1}};CK(vkCreateImageView(dev,&v,NULL,&view[i]));}
    VkDescriptorSetLayoutBinding b[4];for(uint32_t i=0;i<4;i++)b[i]=(VkDescriptorSetLayoutBinding){i,i?VK_DESCRIPTOR_TYPE_STORAGE_BUFFER:VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,1,VK_SHADER_STAGE_FRAGMENT_BIT,NULL};
    VkDescriptorSetLayoutCreateInfo lc={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,.bindingCount=4,.pBindings=b};VkDescriptorSetLayout sl;CK(vkCreateDescriptorSetLayout(dev,&lc,NULL,&sl));
    VkDescriptorPoolSize ps[2]={{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,1},{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,3}};VkDescriptorPoolCreateInfo po={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,.maxSets=1,.poolSizeCount=2,.pPoolSizes=ps};VkDescriptorPool dp;CK(vkCreateDescriptorPool(dev,&po,NULL,&dp));
    VkDescriptorSetAllocateInfo da={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,.descriptorPool=dp,.descriptorSetCount=1,.pSetLayouts=&sl};CK(vkAllocateDescriptorSets(dev,&da,&set));
    for(uint32_t i=0;i<4;i++){VkDescriptorBufferInfo bi={buf[i],0,VK_WHOLE_SIZE};VkWriteDescriptorSet w={.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,.dstSet=set,.dstBinding=i,.descriptorCount=1,.descriptorType=b[i].descriptorType,.pBufferInfo=&bi};vkUpdateDescriptorSets(dev,1,&w,0,NULL);}
    VkPipelineLayoutCreateInfo pl={.sType=VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,.setLayoutCount=1,.pSetLayouts=&sl};CK(vkCreatePipelineLayout(dev,&pl,NULL,&lay));
}
static VkPipeline pipeline(VkShaderModule vs,VkShaderModule fs){
    VkPipelineShaderStageCreateInfo st[2]={{.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,.stage=VK_SHADER_STAGE_VERTEX_BIT,.module=vs,.pName="main"},{.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,.stage=VK_SHADER_STAGE_FRAGMENT_BIT,.module=fs,.pName="main"}};
    VkPipelineVertexInputStateCreateInfo vi={.sType=VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};VkPipelineInputAssemblyStateCreateInfo ia={.sType=VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,.topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST};
    VkViewport vp={0,0,N,N,0,1};VkRect2D sc={{0,0},{N,N}};VkPipelineViewportStateCreateInfo vs_={.sType=VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,.viewportCount=1,.pViewports=&vp,.scissorCount=1,.pScissors=&sc};
    VkPipelineRasterizationStateCreateInfo rs={.sType=VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,.lineWidth=1};VkPipelineMultisampleStateCreateInfo ms={.sType=VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,.rasterizationSamples=1};
    VkPipelineColorBlendAttachmentState ba[OUTS]={{.colorWriteMask=15},{.colorWriteMask=15}};VkPipelineColorBlendStateCreateInfo cb={.sType=VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,.attachmentCount=OUTS,.pAttachments=ba};
    const VkFormat fm[OUTS]={VK_FORMAT_R32G32B32A32_SFLOAT,VK_FORMAT_R32G32B32A32_SFLOAT};VkPipelineRenderingCreateInfo rc={.sType=VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO,.colorAttachmentCount=OUTS,.pColorAttachmentFormats=fm};
    VkGraphicsPipelineCreateInfo gc={.sType=VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,.pNext=&rc,.stageCount=2,.pStages=st,.pVertexInputState=&vi,.pInputAssemblyState=&ia,.pViewportState=&vs_,.pRasterizationState=&rs,.pMultisampleState=&ms,.pColorBlendState=&cb,.layout=lay};
    VkPipeline p;CK(vkCreateGraphicsPipelines(dev,VK_NULL_HANDLE,1,&gc,NULL,&p));return p;
}
static uint32_t seed;static uint32_t rnd(void){seed=seed*1664525u+1013904223u;return seed>>8;}
static void draw(VkPipeline p,uint32_t turn,uint32_t rest,uint8_t *out){        /* fresh buffers, the picture, and what the shader left in V */
    seed=turn*7919u+3u;
    for(int i=0;i<4;i++)for(uint32_t k=0;k<(i?SB:CB)/4u;k++){const float f=(float)(rnd()&0xffff)/32768.f-.7f;memcpy((uint32_t *)map[i]+k,&f,4);}
    T_FILL((float *)map[0],turn);
    ((uint32_t *)map[0])[5*4]=0x7a5c0000u+rest;((uint32_t *)map[0])[6*4]=0x115000c0u+rest;
    VkCommandBufferAllocateInfo a={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,.commandPool=pool,.commandBufferCount=1};VkCommandBuffer c;CK(vkAllocateCommandBuffers(dev,&a,&c));
    VkCommandBufferBeginInfo b={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};CK(vkBeginCommandBuffer(c,&b));VkRenderingAttachmentInfo at[OUTS];
    for(int i=0;i<OUTS;i++){at[i]=(VkRenderingAttachmentInfo){.sType=VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,.imageView=view[i],.imageLayout=VK_IMAGE_LAYOUT_GENERAL,.loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR};
        VkImageMemoryBarrier m={.sType=VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,.dstAccessMask=VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,.newLayout=VK_IMAGE_LAYOUT_GENERAL,.image=img[i],.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1}};
        vkCmdPipelineBarrier(c,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,0,0,NULL,0,NULL,1,&m);}
    VkRenderingInfo ri={.sType=VK_STRUCTURE_TYPE_RENDERING_INFO,.renderArea={{0,0},{N,N}},.layerCount=1,.colorAttachmentCount=OUTS,.pColorAttachments=at};
    vkCmdBeginRendering(c,&ri);vkCmdBindPipeline(c,VK_PIPELINE_BIND_POINT_GRAPHICS,p);vkCmdBindDescriptorSets(c,VK_PIPELINE_BIND_POINT_GRAPHICS,lay,0,1,&set,0,NULL);vkCmdDraw(c,24,1,0,0);vkCmdEndRendering(c);
    VkMemoryBarrier mb={.sType=VK_STRUCTURE_TYPE_MEMORY_BARRIER,.srcAccessMask=VK_ACCESS_MEMORY_WRITE_BIT,.dstAccessMask=VK_ACCESS_MEMORY_READ_BIT};vkCmdPipelineBarrier(c,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,1,&mb,0,NULL,0,NULL);
    for(uint32_t i=0;i<OUTS;i++){VkBufferImageCopy r={.bufferOffset=i*PIX,.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1},.imageExtent={N,N,1}};vkCmdCopyImageToBuffer(c,img[i],VK_IMAGE_LAYOUT_GENERAL,buf[4],1,&r);}
    CK(vkEndCommandBuffer(c));VkSubmitInfo s={.sType=VK_STRUCTURE_TYPE_SUBMIT_INFO,.commandBufferCount=1,.pCommandBuffers=&c};CK(vkQueueSubmit(queue,1,&s,VK_NULL_HANDLE));CK(vkQueueWaitIdle(queue));vkFreeCommandBuffers(dev,pool,1,&c);
    memcpy(out,map[4],PIX*OUTS);memcpy(out+PIX*OUTS,map[2],SB);
}
static void hurt(const uint32_t *w,size_t n){                                       /* cut short or with random words in it: never read outside */
    size_t on;unsigned r,q;
    for(size_t k=0;k<n;k+=k<400?1:7){uint32_t *s=malloc(k?k*4:4);memcpy(s,w,k*4);free(p140_wide_reads(s,k,true,&on,&r,&q));free(s);}
    uint32_t *s=malloc(n*4);srand(1);
    for(int t=0;t<3000;t++){memcpy(s,w,n*4);for(int j=0;j<3;j++)s[3+(size_t)rand()%(n-3)]=t&1?(uint32_t)rand():w[5+(size_t)rand()%(n-5)];free(p140_wide_reads(s,n,true,&on,&r,&q));}
    memcpy(s,w,n*4);for(size_t i=5;i<n;i+=s[i]>>16)if((s[i]&65535u)==S140_ENTRY)s[i+1]=5;
    assert(!p140_wide_reads(s,n,true,&on,&r,&q)&&!r&&!q&&!on);free(s);assert(!p140_wide_reads(NULL,9,true,&on,&r,&q)&&!p140_wide_reads(w,4,true,&on,&r,&q));
}
int main(int c,char **v){
    assert(c>3);setup();size_t n,on,nn;uint32_t *w=load(v[1],&n);const VkShaderModule vs=module(w,n);unsigned r,q,r2,q2;assert(!p140_wide_reads(w,n,true,&on,&r,&q));free(w);
    const size_t all=PIX*OUTS+SB;uint8_t *a=malloc(all),*b=malloc(all);
    for(int i=3;i<c;i++){
        w=load(v[i],&n);uint32_t *was=malloc(n*4);memcpy(was,w,n*4);uint32_t *o=p140_wide_reads(w,n,true,&on,&r,&q);assert(o&&!memcmp(w,was,n*4)&&q&&r>2*q);
        uint32_t *plain=p140_wide_reads(w,n,false,&nn,&r2,&q2);assert(plain&&r2<r&&q2<q);        /* without scalarBlockLayout the records stay */
        size_t x;unsigned r3,q3;uint32_t *again=p140_wide_reads(o,on,true,&x,&r3,&q3);assert(!again&&!r3);
        for(int k=0;k<2;k++){char nm[512];snprintf(nm,sizeof nm,"%s%d-%d.spv",v[2],i-3,k);FILE *f=fopen(nm,"wb");assert(f&&fwrite(k?plain:o,4,k?nn:on,f)==(k?nn:on));fclose(f);}
        const VkPipeline p0=pipeline(vs,module(w,n)),p1=pipeline(vs,module(o,on)),p2=pipeline(vs,module(plain,nn));bool shows=false;
        for(uint32_t t=0;t<6;t++){
            draw(p0,t,t%4*16,a);draw(p1,t,t%4*16,b);assert(!memcmp(a,b,all));draw(p2,t,t%4*16,b);assert(!memcmp(a,b,all));
            draw(p0,t,4,a);draw(p1,t,4,b);shows=shows||memcmp(a,b,all);
        }
        assert(shows);hurt(w,n);printf("P140 %s: %u reads made %u (%u made %u without records), the same pictures\n",v[i],r,q,r2,q2);
        free(o);free(plain);free(w);free(was);
    }
    free(a);free(b);puts("P140 PASS");return 0;
}
