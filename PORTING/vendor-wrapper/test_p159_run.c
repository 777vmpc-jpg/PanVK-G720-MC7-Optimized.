/* SPDX-License-Identifier: GPL-3.0-or-later
 * P159 (mc7_p159_steady.h) on a real Vulkan implementation (lavapipe in CI): the module that adds the tiles up, fed with tiles as the game's tile module leaves them, 16 by 12 of
 * them, next to the one it stands for. argv: [write-dir [tiles.bin want.bin]]: tiles of a video (pictures of 192 floats) and what the rule gives for them (a float a picture). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <vulkan/vulkan.h>
#include "mc7_p97_exposure.h"
#include "mc7_p159_steady.h"
#define CK(x) do{VkResult r_=(x);if(r_){printf("FAIL %s = %d (line %d)\n",#x,r_,__LINE__);exit(1);}}while(0)
#define CHECK(x) do{if(!(x)){printf("FAIL %s (line %d)\n",#x,__LINE__);exit(1);}}while(0)
enum{TX=16,TY=12,N=TX*TY};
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
static VkShaderModule module(const uint32_t *w,size_t n){VkShaderModuleCreateInfo c={.sType=VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,.codeSize=n*4,.pCode=w};VkShaderModule m;CK(vkCreateShaderModule(dev,&c,NULL,&m));return m;}
static VkPipeline compute(VkShaderModule m,VkPipelineLayout l){VkComputePipelineCreateInfo c={.sType=VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO,.stage={.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,.stage=VK_SHADER_STAGE_COMPUTE_BIT,.module=m,.pName="main"},.layout=l};
    VkPipeline p;CK(vkCreateComputePipelines(dev,VK_NULL_HANDLE,1,&c,NULL,&p));return p;}
static void full(void){VkMemoryBarrier m={.sType=VK_STRUCTURE_TYPE_MEMORY_BARRIER,.srcAccessMask=VK_ACCESS_MEMORY_WRITE_BIT,.dstAccessMask=VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT};
    vkCmdPipelineBarrier(cb,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT|VK_PIPELINE_STAGE_HOST_BIT,0,1,&m,0,NULL,0,NULL);}
static float *tiles,*back;static volatile float *eye;static VkImage im;static VkBuffer rb;static VkPipeline pp[2];static VkPipelineLayout pl;static VkDescriptorSet ds;
static float out[2][4];
/* one picture: both modules on the same tiles */
static void picture(const float *w){
    for(int i=0;i<N;i++){const float e=expf(w[i]-6.f);tiles[i*4]=.9f*e;tiles[i*4+1]=1.05f*e;tiles[i*4+2]=.8f*e;tiles[i*4+3]=w[i];}
    for(int k=0;k<2;k++){
        VkCommandBufferBeginInfo bi={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};CK(vkBeginCommandBuffer(cb,&bi));
        VkImageMemoryBarrier b={VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,NULL,0,VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_GENERAL,VK_QUEUE_FAMILY_IGNORED,VK_QUEUE_FAMILY_IGNORED,im,{1,0,1,0,1}};
        vkCmdPipelineBarrier(cb,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,0,NULL,0,NULL,1,&b);
        vkCmdBindPipeline(cb,VK_PIPELINE_BIND_POINT_COMPUTE,pp[k]);vkCmdBindDescriptorSets(cb,VK_PIPELINE_BIND_POINT_COMPUTE,pl,0,1,&ds,0,NULL);vkCmdDispatch(cb,1,1,1);full();
        const VkBufferImageCopy o={0,0,0,{1,0,0,1},{0,0,0},{1,1,1}};vkCmdCopyImageToBuffer(cb,im,VK_IMAGE_LAYOUT_GENERAL,rb,1,&o);full();CK(vkEndCommandBuffer(cb));
        VkSubmitInfo si={.sType=VK_STRUCTURE_TYPE_SUBMIT_INFO,.commandBufferCount=1,.pCommandBuffers=&cb};CK(vkQueueSubmit(queue,1,&si,VK_NULL_HANDLE));CK(vkQueueWaitIdle(queue));memcpy(out[k],back,16);
    }
}
static void same(void){for(int i=0;i<4;i++)CHECK(fabsf(out[1][i]-out[0][i])<=1e-5f*fmaxf(1.f,fabsf(out[0][i])));}   /* as measured */
/* the colour moves with the log */
static void whole(void){const float by=out[1][3]-out[0][3];for(int i=0;i<3;i++)CHECK(fabsf(out[1][i]/out[0][i]-expf(by))<1e-3f*expf(by));}
/* a view: grass below, a stand above, shifted by x tiles (a camera that turns); its grain is fixed to the place */
static float grain[64*TY];
static void view(float *w,float x,float grass,float stand){for(int y=0;y<TY;y++)for(int c=0;c<TX;c++){const float p=(float)c+x;const int i=(int)p;const float f=p-(float)i;w[y*TX+c]=(y>=7?grass:stand)+grain[y*64+(i&63)]*(1-f)+grain[y*64+((i+1)&63)]*f;}}
static void board(float *w,float v){for(int y=3;y<8;y++)for(int c=1;c<15;c++)if(!(c>=6&&c<=8))w[y*TX+c]=v;}   /* a third of the picture, the keeper in front of it */
int main(int argc,char **argv){
    VkApplicationInfo ai={.sType=VK_STRUCTURE_TYPE_APPLICATION_INFO,.apiVersion=VK_API_VERSION_1_3};VkInstanceCreateInfo ic={.sType=VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,.pApplicationInfo=&ai};VkInstance in;CK(vkCreateInstance(&ic,NULL,&in));
    uint32_t n=1;VkPhysicalDevice pd;vkEnumeratePhysicalDevices(in,&n,&pd);CHECK(n);vkGetPhysicalDeviceMemoryProperties(pd,&mp);
    float one=1;VkDeviceQueueCreateInfo qi={.sType=VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,.queueCount=1,.pQueuePriorities=&one};VkPhysicalDeviceFeatures fe={.shaderStorageImageWriteWithoutFormat=VK_TRUE};
    VkPhysicalDeviceVulkan12Features f2={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES,.bufferDeviceAddress=VK_TRUE};
    VkDeviceCreateInfo dc={.sType=VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,.pNext=&f2,.queueCreateInfoCount=1,.pQueueCreateInfos=&qi,.pEnabledFeatures=&fe};CK(vkCreateDevice(pd,&dc,NULL,&dev));vkGetDeviceQueue(dev,0,0,&queue);
    const VkBufferUsageFlags sbo=VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,ubo=VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;float *c0,*c3;
    VkBuffer tb=buffer(16384,sbo,&tiles),b0=buffer(65536,ubo,&c0),b3=buffer(65536,ubo,&c3),eb=buffer(4096,sbo|VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,&eye);rb=buffer(16,VK_BUFFER_USAGE_TRANSFER_DST_BIT,&back);
    VkBufferDeviceAddressInfo da={.sType=VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO,.buffer=eb};const uint64_t at=vkGetBufferDeviceAddress(dev,&da)+1024;CHECK(!(at&15));
    for(int i=0;i<1024;i++)eye[i]=(i<256||i>=256+P156_BYTES/4)?12345.f:0.f;
    eye+=256;   /* what lies around it must stay */
    /* only for exactly that module, and with an address */
    size_t mn=0,x=0;uint32_t *m=p159_steady(p97_mean_spv,sizeof p97_mean_spv/4,at,&mn);CHECK(m&&mn==sizeof p97_mean_steady_spv/4);
    CHECK(!p159_steady(p97_tile_spv,sizeof p97_tile_spv/4,at,&x)&&!p159_steady(p97_grass_spv,sizeof p97_grass_spv/4,at,&x)&&!p159_steady(p97_mean_eye_spv,sizeof p97_mean_eye_spv/4,at,&x)&&!p159_steady(m,mn,at,&x));
    CHECK(!p159_steady(p97_mean_spv,sizeof p97_mean_spv/4,0,&x)&&!p159_steady(p97_mean_spv,sizeof p97_mean_spv/4,at+4,&x)&&!p159_steady(p97_mean_spv,sizeof p97_mean_spv/4-1,at,&x)&&!p159_steady(NULL,0,at,&x));
    if(argc>1){char p[600];snprintf(p,sizeof p,"%s/p159-mean.spv",argv[1]);FILE *f=fopen(p,"wb");CHECK(f&&fwrite(m,4,mn,f)==mn);fclose(f);}
    VkImageView v;im=image((VkExtent3D){1,1,1},VK_IMAGE_USAGE_STORAGE_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT,&v);
    const VkDescriptorType U=VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,B=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,I=VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    const struct{uint32_t b;VkDescriptorType t;VkBuffer u;}bd[4]={{1,B,tb},{2,I,0},{3,U,b3},{4,U,b0}};VkDescriptorSetLayoutBinding lb[4];for(int i=0;i<4;i++)lb[i]=(VkDescriptorSetLayoutBinding){bd[i].b,bd[i].t,1,VK_SHADER_STAGE_COMPUTE_BIT,NULL};
    VkDescriptorSetLayoutCreateInfo lc={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,.bindingCount=4,.pBindings=lb};VkDescriptorSetLayout sl;CK(vkCreateDescriptorSetLayout(dev,&lc,NULL,&sl));
    VkPipelineLayoutCreateInfo pc={.sType=VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,.setLayoutCount=1,.pSetLayouts=&sl};CK(vkCreatePipelineLayout(dev,&pc,NULL,&pl));
    VkDescriptorPoolSize ps[3]={{U,2},{B,1},{I,1}};VkDescriptorPoolCreateInfo dp={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,.maxSets=1,.poolSizeCount=3,.pPoolSizes=ps};VkDescriptorPool pool;CK(vkCreateDescriptorPool(dev,&dp,NULL,&pool));
    VkDescriptorSetAllocateInfo sa={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,.descriptorPool=pool,.descriptorSetCount=1,.pSetLayouts=&sl};CK(vkAllocateDescriptorSets(dev,&sa,&ds));
    for(int i=0;i<4;i++){VkDescriptorBufferInfo b={bd[i].u,0,VK_WHOLE_SIZE};VkDescriptorImageInfo g={0,v,VK_IMAGE_LAYOUT_GENERAL};VkWriteDescriptorSet w={VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,NULL,ds,bd[i].b,0,1,bd[i].t,bd[i].u?NULL:&g,bd[i].u?&b:NULL,NULL};vkUpdateDescriptorSets(dev,1,&w,0,NULL);}
    pp[0]=compute(module(p97_mean_spv,sizeof p97_mean_spv/4),pl);pp[1]=compute(module(m,mn),pl);
    VkCommandPoolCreateInfo cpi={.sType=VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,.flags=VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT};VkCommandPool cp;CK(vkCreateCommandPool(dev,&cpi,NULL,&cp));
    VkCommandBufferAllocateInfo ca={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,.commandPool=cp,.commandBufferCount=1};CK(vkAllocateCommandBuffers(dev,&ca,&cb));
    const uint32_t tn=N;memcpy(&c3[3],&tn,4);for(int i=0;i<64*TY;i++)grain[i]=(rf()-.5f)*1.6f;
    float w[N];
    /* the first picture, and a shot that stands still */
    view(w,0,6,5);picture(w);same();for(int t=0;t<60;t++){picture(w);same();}
    /* a board turns from white to black and back with no cut: the game's measure jumps, what it is told hardly moves */
    view(w,0,6,5);board(w,8.5f);w[0]+=9;for(int y=0;y<TY;y++)for(int c=0;c<TX;c++)w[y*TX+c]+=y>=8?.0f:.0f;w[0]-=9;
    view(w,20,6,4.2f);board(w,8.f);for(int t=0;t<120;t++)picture(w);
    const float g0=out[0][3],o0=out[1][3];CHECK(fabsf(g0-o0)<.35f);
    view(w,20,6,4.2f);board(w,4.f);float most=0,prev=o0;for(int t=0;t<30;t++){picture(w);whole();most=fmaxf(most,fabsf(out[1][3]-prev));prev=out[1][3];}
    const float g1=out[0][3],o1=out[1][3];CHECK(fabsf(g1-g0)>1.f&&fabsf(o1-o0)<.30f&&most<.06f);
    for(int t=0;t<600;t++)picture(w);
    CHECK(fabsf(out[1][3]-out[0][3])<.10f);   /* and in ten seconds it is where the game has it */
    printf("P159: a board that turns black, no cut: measured %+.2f, told %+.2f after 30 pictures, %.3f a picture at the most\n",g1-g0,o1-o0,most);
    /* cuts: at once */
    view(w,40,8,8.4f);picture(w);same();CHECK(eye[P159_AGE]==0);for(int t=0;t<40;t++)picture(w);same();
    view(w,3,5,3.8f);picture(w);same();CHECK(eye[P159_AGE]==0);
    /* a camera that turns from the pitch in the shade to a stand in the sun, in two seconds: followed */
    float away=0;for(int t=0;t<120;t++){const float a=(float)t/119;view(w,3+a*12,5+2*a,3.8f+3*a);picture(w);whole();if(t>20)away=fmaxf(away,fabsf(out[1][3]-out[0][3]));CHECK(t<2||eye[P159_AGE]>0);}
    CHECK(away<.30f);printf("P159: a camera that turns: told within %.2f of what is measured, over %.1f\n",away,2.6);
    /* menus: as measured, whatever moves */
    eye[P156_KIND]=2;for(int t=0;t<40;t++){view(w,3+(float)t*.3f,5,4);board(w,t&8?8.f:3.f);picture(w);same();}eye[P156_KIND]=0;
    /* two views in turns: as measured, after a while */
    for(int t=0;t<80;t++){if(t&1)view(w,3,6,4);else view(w,33,3,8);picture(w);if(t>30)same();}
    for(int t=0;t<300;t++){view(w,3,6,4);picture(w);}same();
    /* what is not a number, and out of it again */
    view(w,3,6,4);w[17]=NAN;picture(w);CHECK(!(out[1][3]==out[1][3])&&eye[P159_VALID]==0);view(w,3,6,4);picture(w);same();for(int t=0;t<20;t++){picture(w);same();}
    w[5]=INFINITY;picture(w);view(w,3,6,4);picture(w);same();CHECK(out[1][3]==out[1][3]);
    /* anything at all: a finite answer for a finite question, never far from it for long */
    for(int t=0;t<400;t++){if(!(t%7))for(int i=0;i<N;i++)w[i]=(rf()-.3f)*20;else for(int i=0;i<N;i++)w[i]+=(rf()-.5f)*.3f;picture(w);CHECK(out[1][3]==out[1][3]&&fabsf(out[1][3]-out[0][3])<4);}
    for(int i=-256;i<768;i++)if(i<0||i>=P156_BYTES/4)CHECK(eye[i]==12345.f);
    if(argc>3){   /* a video's tiles against the rule in other words */
        FILE *f=fopen(argv[2],"rb"),*g=fopen(argv[3],"rb");CHECK(f&&g);for(int i=0;i<P156_BYTES/4;i++)eye[i]=0;float want,off=0;int k=0;
        while(fread(w,4,N,f)==N&&fread(&want,4,1,g)==1){picture(w);off=fmaxf(off,fabsf(out[1][3]-want));k++;}
        printf("P159: %d pictures of a video: within %.5f of the rule\n",k,off);CHECK(k>100&&off<2e-3f);fclose(f);fclose(g);}
    puts("P159 PASS");return 0;
}
