/* SPDX-License-Identifier: GPL-3.0-or-later
 * P156 (mc7_p156_eye.h) on a real Vulkan implementation (lavapipe in CI), picture by picture as the game does it: a scene with its own light is drawn with the game's exposure,
 * measured by the two compute modules, turned into the picture by a stand-in for the game's pixel shader. The game's exposure follows what was measured three pictures ago, as in the
 * 174 device log. argv: vert.spv pic.spv white.spv [write-dir]; white.spv: the stand-in with P158's rule at 40 (-DWHITE=40.0) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <vulkan/vulkan.h>
#include "mc7_p97_exposure.h"
#include "mc7_p156_eye.h"
#define CK(x) do{VkResult r_=(x);if(r_){printf("FAIL %s = %d (line %d)\n",#x,r_,__LINE__);exit(1);}}while(0)
#define CHECK(x) do{if(!(x)){printf("FAIL %s (line %d)\n",#x,__LINE__);exit(1);}}while(0)
enum{W=512,H=256,TX=8,TY=4,V=32};   /* a measured target of 512x256: 32 tiles */
static VkDevice dev;static VkPhysicalDeviceMemoryProperties mp;static VkQueue queue;static VkCommandBuffer cb;
static uint64_t rng=88172645463325252ull;static float rf(void){rng^=rng<<13;rng^=rng>>7;rng^=rng<<17;return (float)(rng>>40)/16777216.f;}
static VkDeviceMemory mem_for(VkMemoryRequirements q,VkMemoryPropertyFlags want,bool address){for(uint32_t i=0;i<mp.memoryTypeCount;i++)if((q.memoryTypeBits>>i&1)&&(mp.memoryTypes[i].propertyFlags&want)==want){
    VkMemoryAllocateFlagsInfo fl={.sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO,.flags=address?VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT:0};
    VkMemoryAllocateInfo a={.sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,.pNext=&fl,.allocationSize=q.size,.memoryTypeIndex=i};VkDeviceMemory m;CK(vkAllocateMemory(dev,&a,NULL,&m));return m;}CHECK(!"memory");return 0;}
static VkBuffer buffer(VkDeviceSize n,VkBufferUsageFlags u,void *p){const bool ad=u&VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;VkBufferCreateInfo i={.sType=VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,.size=n,.usage=u};
    VkBuffer b;CK(vkCreateBuffer(dev,&i,NULL,&b));VkMemoryRequirements q;vkGetBufferMemoryRequirements(dev,b,&q);VkDeviceMemory m=mem_for(q,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,ad);
    CK(vkBindBufferMemory(dev,b,m,0));CK(vkMapMemory(dev,m,0,VK_WHOLE_SIZE,0,p));memset(*(void **)p,0,n);return b;}
static VkImage image(VkExtent3D e,VkImageUsageFlags u,VkImageView *v){
    const int d3=e.depth>1;VkImageCreateInfo i={.sType=VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,.imageType=d3?VK_IMAGE_TYPE_3D:VK_IMAGE_TYPE_2D,.format=VK_FORMAT_R32G32B32A32_SFLOAT,.extent=e,.mipLevels=1,.arrayLayers=1,.samples=1,.usage=u};
    VkImage m;CK(vkCreateImage(dev,&i,NULL,&m));VkMemoryRequirements q;vkGetImageMemoryRequirements(dev,m,&q);CK(vkBindImageMemory(dev,m,mem_for(q,0,false),0));
    VkImageViewCreateInfo c={.sType=VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,.image=m,.viewType=d3?VK_IMAGE_VIEW_TYPE_3D:VK_IMAGE_VIEW_TYPE_2D,.format=i.format,.subresourceRange={1,0,1,0,1}};CK(vkCreateImageView(dev,&c,NULL,v));return m;}
static uint32_t *load(const char *p,size_t *n){FILE *f=fopen(p,"rb");CHECK(f);fseek(f,0,SEEK_END);*n=(size_t)ftell(f)/4;rewind(f);uint32_t *w=malloc(*n*4);CHECK(fread(w,4,*n,f)==*n);fclose(f);return w;}
static VkShaderModule module(const uint32_t *w,size_t n){VkShaderModuleCreateInfo c={.sType=VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,.codeSize=n*4,.pCode=w};VkShaderModule m;CK(vkCreateShaderModule(dev,&c,NULL,&m));return m;}
static VkPipeline graphics(VkShaderModule vs,VkShaderModule fs,VkPipelineLayout l){
    VkPipelineShaderStageCreateInfo st[2]={{.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,.stage=VK_SHADER_STAGE_VERTEX_BIT,.module=vs,.pName="main"},{.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,.stage=VK_SHADER_STAGE_FRAGMENT_BIT,.module=fs,.pName="main"}};
    VkPipelineVertexInputStateCreateInfo vi={.sType=VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};VkPipelineInputAssemblyStateCreateInfo ia={.sType=VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,.topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST};
    VkViewport vp={0,0,V,V,0,1};VkRect2D sc={{0,0},{V,V}};VkPipelineViewportStateCreateInfo vw={.sType=VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,.viewportCount=1,.pViewports=&vp,.scissorCount=1,.pScissors=&sc};
    VkPipelineRasterizationStateCreateInfo rs={.sType=VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,.lineWidth=1};VkPipelineMultisampleStateCreateInfo ms={.sType=VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,.rasterizationSamples=1};
    VkPipelineColorBlendAttachmentState ba={.colorWriteMask=15};VkPipelineColorBlendStateCreateInfo bs={.sType=VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,.attachmentCount=1,.pAttachments=&ba};
    const VkFormat f=VK_FORMAT_R32G32B32A32_SFLOAT;VkPipelineRenderingCreateInfo ri={.sType=VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO,.colorAttachmentCount=1,.pColorAttachmentFormats=&f};
    VkGraphicsPipelineCreateInfo c={.sType=VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,.pNext=&ri,.stageCount=2,.pStages=st,.pVertexInputState=&vi,.pInputAssemblyState=&ia,.pViewportState=&vw,.pRasterizationState=&rs,.pMultisampleState=&ms,.pColorBlendState=&bs,.layout=l};
    VkPipeline p;CK(vkCreateGraphicsPipelines(dev,VK_NULL_HANDLE,1,&c,NULL,&p));return p;}
static VkPipeline compute(VkShaderModule m,VkPipelineLayout l){VkComputePipelineCreateInfo c={.sType=VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO,.stage={.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,.stage=VK_SHADER_STAGE_COMPUTE_BIT,.module=m,.pName="main"},.layout=l};
    VkPipeline p;CK(vkCreateComputePipelines(dev,VK_NULL_HANDLE,1,&c,NULL,&p));return p;}
static void full(void){VkMemoryBarrier m={.sType=VK_STRUCTURE_TYPE_MEMORY_BARRIER,.srcAccessMask=VK_ACCESS_MEMORY_WRITE_BIT,.dstAccessMask=VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT};
    vkCmdPipelineBarrier(cb,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT|VK_PIPELINE_STAGE_HOST_BIT,0,1,&m,0,NULL,0,NULL);}
/* the shots: the light (natural log) of the picture's left and right part at the start and at the end, how long, what the driver takes it for */
typedef struct{float l0,r0,l1,r1;int n,kind;const char *what;}shot;
static const shot shots[]={
 {8.3f,8.2f,8.3f,8.2f,40,2,"a white screen at the start"},{4.8f,4.4f,4.8f,4.4f,60,2,"menu, a room"},{8.0f,8.0f,8.0f,8.0f,30,2,"a white screen"},{4.7f,4.9f,4.7f,4.9f,40,0,"dressing room"},
 {4.6f,4.2f,4.6f,4.2f,49,1,"loading, with play's passes"},{7.0f,6.4f,7.0f,6.4f,160,3,"line-up in the sun"},
 {6.4f,5.2f,6.4f,5.2f,50,3,"line-up"},{6.2f,6.3f,6.2f,6.3f,120,1,"play"},{6.3f,6.2f,6.0f,5.6f,90,1,"play, into the shade"},{5.0f,4.6f,5.0f,4.6f,45,3,"replay before a dark stand"},
 {5.0f,4.8f,7.4f,7.2f,60,3,"replay from the stand to the sky"},{6.2f,6.3f,6.2f,6.3f,90,1,"play again"},{4.2f,4.4f,4.2f,4.4f,40,3,"the tunnel"},{7.3f,6.9f,7.3f,6.9f,30,3,"a goal in the sun"},{6.2f,6.3f,6.2f,6.3f,60,1,"play again"},
 {4.8f,4.4f,4.8f,4.4f,110,2,"menu"},{4.9f,4.7f,4.9f,4.7f,150,1,"play, another match at night"},{4.0f,3.6f,4.0f,3.6f,40,3,"replay at night"},{4.9f,4.7f,4.9f,4.7f,50,1,"play at night"},
};
static float clampf(float x,float a,float b){return x<a?a:x>b?b:x;}
int main(int argc,char **argv){
    CHECK(argc>=4);size_t hn;uint32_t *hw=load(argv[3],&hn);size_t vn,fn;uint32_t *vw=load(argv[1],&vn),*fw=load(argv[2],&fn);
    VkApplicationInfo ai={.sType=VK_STRUCTURE_TYPE_APPLICATION_INFO,.apiVersion=VK_API_VERSION_1_3};VkInstanceCreateInfo ic={.sType=VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,.pApplicationInfo=&ai};VkInstance in;CK(vkCreateInstance(&ic,NULL,&in));
    uint32_t n=1;VkPhysicalDevice pd;vkEnumeratePhysicalDevices(in,&n,&pd);CHECK(n);vkGetPhysicalDeviceMemoryProperties(pd,&mp);
    float one=1;VkDeviceQueueCreateInfo qi={.sType=VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,.queueCount=1,.pQueuePriorities=&one};VkPhysicalDeviceFeatures fe={.fragmentStoresAndAtomics=VK_TRUE,.shaderStorageImageWriteWithoutFormat=VK_TRUE};
    VkPhysicalDeviceVulkan13Features f3={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES,.dynamicRendering=VK_TRUE};VkPhysicalDeviceVulkan12Features f2={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES,.pNext=&f3,.bufferDeviceAddress=VK_TRUE};
    VkDeviceCreateInfo dc={.sType=VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,.pNext=&f2,.queueCreateInfoCount=1,.pQueueCreateInfos=&qi,.pEnabledFeatures=&fe};CK(vkCreateDevice(pd,&dc,NULL,&dev));vkGetDeviceQueue(dev,0,0,&queue);
    const VkBufferUsageFlags src=VK_BUFFER_USAGE_TRANSFER_SRC_BIT,dst=VK_BUFFER_USAGE_TRANSFER_DST_BIT,ubo=VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,sbo=VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    float *up,*c3m,*c1,*c0,*c3n,*c3p,*c3q,*out,*back,*tiles;volatile float *eye;
    VkBuffer ub=buffer((W*H+32*32*32)*16,src,&up),b3=buffer(65536,ubo,&c3m),b1=buffer(65536,ubo,&c1),b0=buffer(65536,ubo,&c0),b3n=buffer(65536,ubo,&c3n),bp=buffer(65536,ubo,&c3p),bq=buffer(65536,ubo,&c3q),
        ro=buffer(V*V*16,dst,&out),rb=buffer(16,dst,&back),tb=buffer(16384,sbo,&tiles),eb=buffer(4096,sbo|VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,&eye);
    VkBufferDeviceAddressInfo da={.sType=VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO,.buffer=eb};const uint64_t at=vkGetBufferDeviceAddress(dev,&da)+1024;CHECK(!(at&15));eye+=256;   /* not at the start, as in the driver */
    /* the modules, and none that is not one of them */
    int k=0;size_t on=0;uint32_t *tile=p156_eye(p97_tile_spv,sizeof p97_tile_spv/4,at,true,0,&k,&on);CHECK(tile&&k==P156_TILE);const size_t tn=on;
    uint32_t *mean=p156_eye(p97_mean_spv,sizeof p97_mean_spv/4,at,true,0,&k,&on);CHECK(mean&&k==P156_MEAN);const size_t mn=on;
    uint32_t *g=p156_eye(p97_grass_spv,sizeof p97_grass_spv/4,at,true,0,&k,&on);CHECK(g&&k==P156_GRASS&&on==sizeof p97_grass_eye_spv/4);if(argc>4){char p[600];snprintf(p,sizeof p,"%s/p156-grass.spv",argv[4]);FILE *f=fopen(p,"wb");CHECK(f&&fwrite(g,4,on,f)==on);fclose(f);}free(g);
    CHECK(!p156_eye(p97_hist_spv,sizeof p97_hist_spv/4,at,true,0,&k,&on)&&!k&&!p156_eye(vw,vn,at,true,0,&k,&on)&&!k&&!p156_eye(fw,fn,0,true,0,&k,&on)&&k==P156_PICTURE&&!p156_eye(fw,fn,at+4,true,0,&k,&on));
    CHECK(!p156_eye(tile,tn,at,true,0,&k,&on)||k==P156_TILE);
    uint32_t *plain=p156_eye(fw,fn,at,false,0,&k,&on);CHECK(plain&&k==P156_PICTURE);const size_t pn=on;
    uint32_t *pic=p156_eye(fw,fn,at,true,0,&k,&on);CHECK(pic&&k==P156_PICTURE);const size_t fnn=on;
    uint32_t *white=p156_eye(fw,fn,at,true,40,&k,&on);CHECK(white&&on>fnn);const size_t wn=on;
    /* 219: without a state only the whites: no address, no capability, nothing stored; the two that measure are left as they are */
    CHECK(!p156_eye(p97_tile_spv,sizeof p97_tile_spv/4,0,true,40,&k,&on)&&!p156_eye(p97_mean_spv,sizeof p97_mean_spv/4,0,true,40,&k,&on)&&!p156_eye(p97_grass_spv,sizeof p97_grass_spv/4,0,true,40,&k,&on));
    uint32_t *only=p156_eye(fw,fn,0,true,40,&k,&on);CHECK(only&&k==P156_PICTURE&&on<wn);const size_t yn=on;
    for(size_t i=5;i<yn;i+=only[i]>>16){const uint32_t op=only[i]&0xffffu;CHECK(!(op==17&&only[i+1]==5347u)&&!(op==14&&only[i+1])&&op!=124);}
    for(size_t c=0;c<fn;c+=c<64?1:3){uint32_t *q=malloc(c*4+4);memcpy(q,fw,c*4);uint32_t *r=p156_eye(q,c,0,true,40,&k,&on);free(r);free(q);}
    for(int c=0;c<4000;c++){uint32_t *q=malloc(fn*4);memcpy(q,fw,fn*4);q[5+(size_t)(rf()*(float)(fn-5))]=(uint32_t)(rf()*65536.f)*(c&1?1u:65537u);uint32_t *r=p156_eye(q,fn,0,true,40,&k,&on);free(r);free(q);}
    for(size_t c=0;c<fn;c+=c<64?1:3){uint32_t *q=malloc(c*4+4);memcpy(q,fw,c*4);uint32_t *r=p156_eye(q,c,at,true,40,&k,&on);free(r);free(q);}   /* cut short: never a crash */
    for(int c=0;c<4000;c++){uint32_t *q=malloc(fn*4);memcpy(q,fw,fn*4);q[5+(size_t)(rf()*(float)(fn-5))]=(uint32_t)(rf()*65536.f)*(c&1?1u:65537u);uint32_t *r=p156_eye(q,fn,at,true,40,&k,&on);free(r);free(q);}   /* nor with a word that is wrong */
    if(argc>4){const struct{const char *n;const uint32_t *w;size_t c;}o[6]={{"tile",tile,tn},{"mean",mean,mn},{"pic",pic,fnn},{"plain",plain,pn},{"white",white,wn},{"only",only,yn}};for(int i=0;i<6;i++){char p[600];snprintf(p,sizeof p,"%s/p156-%s.spv",argv[4],o[i].n);FILE *f=fopen(p,"wb");CHECK(f&&fwrite(o[i].w,4,o[i].c,f)==o[i].c);fclose(f);}}
    VkImageView v[4];VkImage im[4]={image((VkExtent3D){W,H,1},VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT,&v[0]),image((VkExtent3D){32,32,32},VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT,&v[1]),
        image((VkExtent3D){1,1,1},VK_IMAGE_USAGE_STORAGE_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT,&v[2]),image((VkExtent3D){V,V,1},VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT,&v[3])};
    VkSamplerCreateInfo sc={.sType=VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,.magFilter=VK_FILTER_LINEAR,.minFilter=VK_FILTER_LINEAR,.addressModeU=2,.addressModeV=2,.addressModeW=2};VkSampler sm;CK(vkCreateSampler(dev,&sc,NULL,&sm));
    /* sets: 0 tile, 1 mean, 2 the patched picture, 3 the plain one with the factor multiplied here */
    const VkDescriptorType C=VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,U=VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,B=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,I=VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    const struct{uint32_t b;VkDescriptorType t;VkBuffer u;int i;}bd[4][5]={{{1,B,tb,0},{2,C,0,0},{3,U,b3,0},{4,U,b1,0},{5,U,b0,0}},{{1,B,tb,0},{2,I,0,2},{3,U,b3n,0},{4,U,b0,0},{5,U,b1,0}},
        {{256,U,b1,0},{257,C,0,0},{258,C,0,1},{259,U,bp,0},{260,U,b1,0}},{{256,U,b1,0},{257,C,0,0},{258,C,0,1},{259,U,bq,0},{260,U,b1,0}}};
    VkDescriptorPoolSize ps[4]={{C,8},{U,16},{B,4},{I,2}};VkDescriptorPoolCreateInfo dp={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,.maxSets=4,.poolSizeCount=4,.pPoolSizes=ps};VkDescriptorPool pool;CK(vkCreateDescriptorPool(dev,&dp,NULL,&pool));
    VkPipelineLayout pl[4];VkDescriptorSet ds[4];VkPipeline pp[8];
    for(int s=0;s<4;s++){VkDescriptorSetLayoutBinding lb[5];for(int i=0;i<5;i++)lb[i]=(VkDescriptorSetLayoutBinding){bd[s][i].b,bd[s][i].t,1,VK_SHADER_STAGE_COMPUTE_BIT|VK_SHADER_STAGE_FRAGMENT_BIT,NULL};
        VkDescriptorSetLayoutCreateInfo lc={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,.bindingCount=5,.pBindings=lb};VkDescriptorSetLayout sl;CK(vkCreateDescriptorSetLayout(dev,&lc,NULL,&sl));
        VkPipelineLayoutCreateInfo pc={.sType=VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,.setLayoutCount=1,.pSetLayouts=&sl};CK(vkCreatePipelineLayout(dev,&pc,NULL,&pl[s]));
        VkDescriptorSetAllocateInfo sa={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,.descriptorPool=pool,.descriptorSetCount=1,.pSetLayouts=&sl};CK(vkAllocateDescriptorSets(dev,&sa,&ds[s]));
        for(int i=0;i<5;i++){VkDescriptorBufferInfo b={bd[s][i].u,0,VK_WHOLE_SIZE};VkDescriptorImageInfo m={sm,v[bd[s][i].i],VK_IMAGE_LAYOUT_GENERAL};
            VkWriteDescriptorSet w={VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,NULL,ds[s],bd[s][i].b,0,1,bd[s][i].t,bd[s][i].u?NULL:&m,bd[s][i].u?&b:NULL,NULL};vkUpdateDescriptorSets(dev,1,&w,0,NULL);}}
    pp[0]=compute(module(tile,tn),pl[0]);pp[1]=compute(module(mean,mn),pl[1]);const VkShaderModule vm=module(vw,vn);pp[2]=graphics(vm,module(pic,fnn),pl[2]);pp[3]=graphics(vm,module(fw,fn),pl[3]);pp[4]=graphics(vm,module(plain,pn),pl[2]);pp[5]=graphics(vm,module(white,wn),pl[2]);pp[6]=graphics(vm,module(hw,hn),pl[3]);pp[7]=graphics(vm,module(only,yn),pl[2]);
    VkCommandPoolCreateInfo cpi={.sType=VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,.flags=VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT};VkCommandPool cp;CK(vkCreateCommandPool(dev,&cpi,NULL,&cp));
    VkCommandBufferAllocateInfo ca={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,.commandPool=cp,.commandBufferCount=1};CK(vkAllocateCommandBuffers(dev,&ca,&cb));
    const uint32_t base=0x12340000u,tilesn=TX*TY,width=TX;for(int i=0;i<3;i++)c3m[i]=65504.f;c3m[12]=1.0f/W;c3m[13]=1.0f/H;c3m[14]=.5f/W;c3m[15]=.5f/H;memcpy(&c3m[16],&width,4);memcpy((uint32_t *)c0+196,&base,4);c1[0]=0.69314718f;memcpy(&c3n[3],&tilesn,4);
    for(int z=0;z<32;z++)for(int y=0;y<32;y++)for(int x=0;x<32;x++){float *a=up+(W*H+z*1024+y*32+x)*4;a[0]=(float)x/31;a[1]=powf((float)y/31,1.2f);a[2]=powf((float)z/31,.9f);a[3]=1;}
    static float grain[W*H];for(int i=0;i<W*H;i++)grain[i]=expf((rf()-.5f)*.8f);
    float game=-6.f,seen[4]={6,6,6,6},before=0,wbefore=0,settled=0;unsigned frame=0,jumps=0,ours=0;double worst=0,big=0,late=0,off=0,rest=0;float play=0;
    for(unsigned s=0;s<sizeof shots/sizeof *shots;s++){const shot *q=&shots[s];float first=0,then=0;
        for(int t=0;t<q->n;t++,frame++){
            const float a=(float)t/(float)(q->n>1?q->n-1:1),l=expf(q->l0+(q->l1-q->l0)*a),r=expf(q->r0+(q->r1-q->r0)*a);
            /* the game: from what it measured three pictures ago; 0.45 of the way a picture; its last factor carries a part of the step */
            const float to=clampf((s>12?-1.5f:-1.3f)-seen[frame%3],-7.8f,-3.f);const float pre=game,now=game+(to-game)*.45f;game=now;
            const float post=2.5f*expf((now-pre)*.3f),e=expf(pre);
            for(int y=0;y<H;y++)for(int x=0;x<W;x++){float *p=up+(y*W+x)*4;const float c=(x<W/2?l:r)*grain[y*W+((x+t*3)&(W-1))]*e;p[0]=c*.9f;p[1]=c*1.05f;p[2]=c*.8f;p[3]=1;}
            const float wt[3]={.2126f,.7152f,.0722f};for(int i=0;i<3;i++)c3m[4+i]=wt[i]/e;
            c3p[16]=post;c3p[46]=c3q[46]=(float)(frame&1);((float *)(uintptr_t)eye)[P156_KIND]=q->kind==1?1.f:q->kind==2?2.f:0.f;
            float got[2][V*V*4];const float known=eye[P156_POST];
            for(int pass=0;pass<2;pass++){
                VkCommandBufferBeginInfo bi={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};CK(vkBeginCommandBuffer(cb,&bi));
                if(!pass){
                    VkImageMemoryBarrier b[4];for(int i=0;i<4;i++)b[i]=(VkImageMemoryBarrier){VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,NULL,0,VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_GENERAL,VK_QUEUE_FAMILY_IGNORED,VK_QUEUE_FAMILY_IGNORED,im[i],{1,0,1,0,1}};
                    vkCmdPipelineBarrier(cb,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,0,NULL,0,NULL,4,b);
                    const VkBufferImageCopy c[2]={{0,0,0,{1,0,0,1},{0,0,0},{W,H,1}},{W*H*16,0,0,{1,0,0,1},{0,0,0},{32,32,32}}};for(int i=0;i<2;i++)vkCmdCopyBufferToImage(cb,ub,im[i],VK_IMAGE_LAYOUT_GENERAL,1,&c[i]);full();
                    vkCmdBindPipeline(cb,VK_PIPELINE_BIND_POINT_COMPUTE,pp[0]);vkCmdBindDescriptorSets(cb,VK_PIPELINE_BIND_POINT_COMPUTE,pl[0],0,1,&ds[0],0,NULL);vkCmdDispatch(cb,TX,TY,1);full();
                    vkCmdBindPipeline(cb,VK_PIPELINE_BIND_POINT_COMPUTE,pp[1]);vkCmdBindDescriptorSets(cb,VK_PIPELINE_BIND_POINT_COMPUTE,pl[1],0,1,&ds[1],0,NULL);vkCmdDispatch(cb,1,1,1);full();
                    const VkBufferImageCopy o1={0,0,0,{1,0,0,1},{0,0,0},{1,1,1}};vkCmdCopyImageToBuffer(cb,im[2],VK_IMAGE_LAYOUT_GENERAL,rb,1,&o1);
                }
                VkRenderingAttachmentInfo ra={.sType=VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,.imageView=v[3],.imageLayout=VK_IMAGE_LAYOUT_GENERAL,.loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR,.storeOp=VK_ATTACHMENT_STORE_OP_STORE};
                VkRenderingInfo ri={.sType=VK_STRUCTURE_TYPE_RENDERING_INFO,.renderArea={{0,0},{V,V}},.layerCount=1,.colorAttachmentCount=1,.pColorAttachments=&ra};vkCmdBeginRendering(cb,&ri);
                vkCmdBindPipeline(cb,VK_PIPELINE_BIND_POINT_GRAPHICS,pp[2+pass]);vkCmdBindDescriptorSets(cb,VK_PIPELINE_BIND_POINT_GRAPHICS,pl[2+pass],0,1,&ds[2+pass],0,NULL);vkCmdDraw(cb,3,1,0,0);vkCmdEndRendering(cb);full();
                const VkBufferImageCopy o={0,0,0,{1,0,0,1},{0,0,0},{V,V,1}};vkCmdCopyImageToBuffer(cb,im[3],VK_IMAGE_LAYOUT_GENERAL,ro,1,&o);full();CK(vkEndCommandBuffer(cb));
                VkSubmitInfo si={.sType=VK_STRUCTURE_TYPE_SUBMIT_INFO,.commandBufferCount=1,.pCommandBuffers=&cb};CK(vkQueueSubmit(queue,1,&si,VK_NULL_HANDLE));CK(vkQueueWaitIdle(queue));memcpy(got[pass],out,sizeof got[pass]);
                if(!pass){CHECK(eye[P156_POST]==post&&fabsf(eye[P156_PRE]-pre)<1e-4f);const float gain=eye[P156_VALID]>=3?expf(clampf(eye[P156_WANT]-eye[P156_PRE]-clampf(logf(post)-eye[P156_REF],-1,1),-3,3)):1.f;c3q[16]=post*gain;}
            }
            for(int i=0;i<V*V*4;i++){CHECK(got[0][i]==got[0][i]);worst=fmax(worst,fabs((double)got[0][i]-got[1][i]));}
            const float w=back[3];seen[frame%3]=w;(void)known;
            /* what each picture ends with: the game's, and what is on the screen */
            const float theirs=pre+logf(post/2.5f),mine=logf(c3q[16]/2.5f)+pre;
            if(t){if(fabsf(theirs-before)>.1f)jumps++;big=fmax(big,fabsf(theirs-before));if(frame>6){if(fabsf(mine-wbefore)>.06f){ours++;printf("  %s, picture %d: %.3f -> %.3f (the game %.3f)\n",q->what,t,wbefore,mine,theirs);}}}
            if(!t)first=mine;
            if(t==q->n-1)then=mine;
            if(getenv("T_LOG"))printf("%4u %-34s w %.2f game %.3f shown %.3f play %.2f light %.2f age %.0f\n",frame,q->what,w,theirs,mine,eye[P156_PLAY],eye[P156_LIGHT],eye[P156_AGE]);
            before=theirs;wbefore=mine;
            if(t>=60&&q->kind==1&&q->l0==q->l1){off=fmax(off,fabs(mine-(clampf((s>12?-1.5:-1.3)-w,-7.8f,-3.f))));play=mine;}
        }
        settled=then;if(s>=2&&q->l0==q->l1)late=fmax(late,fabs(first-settled));
        if(q->kind==3&&!strcmp(q->what,"replay before a dark stand"))rest=(then-play)/((-1.3-4.8)-play);
    }
    printf("P156: %u pictures, %zu shots; the game's exposure jumped %u times inside a shot, by up to %.2f; on the screen %u\n",frame,sizeof shots/sizeof *shots,jumps,big,ours);
    printf("P156: the first picture of a shot within %.2f of the light the shot ends with; play within %.3f of the game's own; a dark replay keeps %.0f %% of its difference; the shader within %.6f of the rule\n",late,off,100*rest,worst);
    CHECK(jumps>40&&big>.8&&!ours&&late<.45&&off<.08&&worst<2e-3);CHECK(rest>.6&&rest<.95);
    /* P158: whites held back, from a tenth of the usual light to thirty times it, against the same rule in the stand-in's own words */
    double held=0,most=0;
    for(int alone=0;alone<2;alone++)for(float f=.1f;f<32;f*=1.6f){
        eye[P156_VALID]=alone?100:0;eye[P156_WANT]=eye[P156_PRE]+(alone?2:0);   /* alone: a state that would show, were it read */
        float got[2][V*V*4];c3p[16]=c3q[16]=f;
        for(int pass=0;pass<2;pass++){VkCommandBufferBeginInfo bi={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};CK(vkBeginCommandBuffer(cb,&bi));
            VkRenderingAttachmentInfo ra={.sType=VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,.imageView=v[3],.imageLayout=VK_IMAGE_LAYOUT_GENERAL,.loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR,.storeOp=VK_ATTACHMENT_STORE_OP_STORE};
            VkRenderingInfo ri={.sType=VK_STRUCTURE_TYPE_RENDERING_INFO,.renderArea={{0,0},{V,V}},.layerCount=1,.colorAttachmentCount=1,.pColorAttachments=&ra};vkCmdBeginRendering(cb,&ri);
            vkCmdBindPipeline(cb,VK_PIPELINE_BIND_POINT_GRAPHICS,pp[pass?6:alone?7:5]);vkCmdBindDescriptorSets(cb,VK_PIPELINE_BIND_POINT_GRAPHICS,pl[2+pass],0,1,&ds[2+pass],0,NULL);vkCmdDraw(cb,3,1,0,0);vkCmdEndRendering(cb);full();
            const VkBufferImageCopy o={0,0,0,{1,0,0,1},{0,0,0},{V,V,1}};vkCmdCopyImageToBuffer(cb,im[3],VK_IMAGE_LAYOUT_GENERAL,ro,1,&o);full();CK(vkEndCommandBuffer(cb));
            VkSubmitInfo si={.sType=VK_STRUCTURE_TYPE_SUBMIT_INFO,.commandBufferCount=1,.pCommandBuffers=&cb};CK(vkQueueSubmit(queue,1,&si,VK_NULL_HANDLE));CK(vkQueueWaitIdle(queue));memcpy(got[pass],out,sizeof got[pass]);}
        for(int i=0;i<V*V*4;i++){held=fmax(held,fabs((double)got[0][i]-got[1][i]));most=fmax(most,(i&3)<3?got[0][i]:0);}
    }
    printf("P158: within %.6f of the rule; the lightest %.3f\n",held,most);CHECK(held<2e-3&&most>.1);
    /* what is not a number, or no weights: as the game has it */
    for(int i=4;i<7;i++)c3m[i]=0;VkCommandBufferBeginInfo bi={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};CK(vkBeginCommandBuffer(cb,&bi));
    vkCmdBindPipeline(cb,VK_PIPELINE_BIND_POINT_COMPUTE,pp[0]);vkCmdBindDescriptorSets(cb,VK_PIPELINE_BIND_POINT_COMPUTE,pl[0],0,1,&ds[0],0,NULL);vkCmdDispatch(cb,TX,TY,1);full();
    vkCmdBindPipeline(cb,VK_PIPELINE_BIND_POINT_COMPUTE,pp[1]);vkCmdBindDescriptorSets(cb,VK_PIPELINE_BIND_POINT_COMPUTE,pl[1],0,1,&ds[1],0,NULL);vkCmdDispatch(cb,1,1,1);full();CK(vkEndCommandBuffer(cb));
    VkSubmitInfo si={.sType=VK_STRUCTURE_TYPE_SUBMIT_INFO,.commandBufferCount=1,.pCommandBuffers=&cb};CK(vkQueueSubmit(queue,1,&si,VK_NULL_HANDLE));CK(vkQueueWaitIdle(queue));CHECK(eye[P156_VALID]==0);
    puts("P156 PASS");return 0;
}
