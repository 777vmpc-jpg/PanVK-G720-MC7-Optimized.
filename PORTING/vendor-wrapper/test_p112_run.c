/* SPDX-License-Identifier: GPL-3.0-or-later
 * Test of mc7_p112_picture.h on a real Vulkan implementation (lavapipe in CI): a picture shader and the same with P112's branch draw the same random inputs into a float
 * target. With contrast or the colour filter on, or an alpha test, the two are the same to the bit; with neither, within 1/2048 (an 8-bit target keeps 1/255).
 * P127 (mc7_p127_sky.h) the same way, against its rule in C: with skies among the inputs, and both patches one after the other as the driver has them.
 * argv: vert.spv frag.spv [c1 layout 0/1 [binding of c3, 260 [the game's own: it encodes the table's colour before the interface]]] */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <vulkan/vulkan.h>
#include "mc7_p112_picture.h"
#include "mc7_p127_sky.h"
#define CK(x) do{VkResult r_=(x);if(r_){printf("FAIL %s = %d (line %d)\n",#x,r_,__LINE__);exit(1);}}while(0)
#define CHECK(x) do{if(!(x)){printf("FAIL %s (line %d)\n",#x,__LINE__);exit(1);}}while(0)
enum { W=128 };
static VkDevice dev;static VkPhysicalDeviceMemoryProperties mp;static VkQueue queue;static VkCommandBuffer cb;
static uint64_t rng=88172645463325252ull;static float rf(void){rng^=rng<<13;rng^=rng>>7;rng^=rng<<17;return (float)(rng>>40)/16777216.f;}
static VkDeviceMemory mem_for(VkMemoryRequirements q,VkMemoryPropertyFlags want){for(uint32_t i=0;i<mp.memoryTypeCount;i++)if((q.memoryTypeBits>>i&1)&&(mp.memoryTypes[i].propertyFlags&want)==want){
    VkMemoryAllocateInfo a={.sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,.allocationSize=q.size,.memoryTypeIndex=i};VkDeviceMemory m;CK(vkAllocateMemory(dev,&a,NULL,&m));return m;}CHECK(!"memory");return 0;}
static VkBuffer buffer(VkDeviceSize n,void **p){VkBufferCreateInfo i={.sType=VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,.size=n,.usage=VK_BUFFER_USAGE_TRANSFER_SRC_BIT|VK_BUFFER_USAGE_TRANSFER_DST_BIT|VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT};
    VkBuffer b;CK(vkCreateBuffer(dev,&i,NULL,&b));VkMemoryRequirements q;vkGetBufferMemoryRequirements(dev,b,&q);VkDeviceMemory m=mem_for(q,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    CK(vkBindBufferMemory(dev,b,m,0));CK(vkMapMemory(dev,m,0,VK_WHOLE_SIZE,0,p));memset(*p,0,n);return b;}
static VkImage image(VkExtent3D e,VkImageUsageFlags u,VkImageView *v){
    const int d3=e.depth>1;VkImageCreateInfo i={.sType=VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,.imageType=d3?VK_IMAGE_TYPE_3D:VK_IMAGE_TYPE_2D,.format=VK_FORMAT_R32G32B32A32_SFLOAT,.extent=e,.mipLevels=1,.arrayLayers=1,.samples=1,.usage=u};
    VkImage m;CK(vkCreateImage(dev,&i,NULL,&m));VkMemoryRequirements q;vkGetImageMemoryRequirements(dev,m,&q);CK(vkBindImageMemory(dev,m,mem_for(q,0),0));
    VkImageViewCreateInfo c={.sType=VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,.image=m,.viewType=d3?VK_IMAGE_VIEW_TYPE_3D:VK_IMAGE_VIEW_TYPE_2D,.format=i.format,.subresourceRange={1,0,1,0,1}};CK(vkCreateImageView(dev,&c,NULL,v));return m;}
static uint32_t *load(const char *p,size_t *n){FILE *f=fopen(p,"rb");CHECK(f);fseek(f,0,SEEK_END);*n=(size_t)ftell(f)/4;rewind(f);uint32_t *w=malloc(*n*4);CHECK(fread(w,4,*n,f)==*n);fclose(f);return w;}
static VkShaderModule module(const uint32_t *w,size_t n){VkShaderModuleCreateInfo c={.sType=VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,.codeSize=n*4,.pCode=w};VkShaderModule m;CK(vkCreateShaderModule(dev,&c,NULL,&m));return m;}
static VkPipeline pipeline(VkShaderModule vs,VkShaderModule fs,VkPipelineLayout l,uint32_t alpha){
    VkSpecializationMapEntry e={1,0,4};VkSpecializationInfo si={1,&e,4,&alpha};
    VkPipelineShaderStageCreateInfo st[2]={{.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,.stage=VK_SHADER_STAGE_VERTEX_BIT,.module=vs,.pName="main"},{.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,.stage=VK_SHADER_STAGE_FRAGMENT_BIT,.module=fs,.pName="main",.pSpecializationInfo=&si}};
    VkPipelineVertexInputStateCreateInfo vi={.sType=VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};VkPipelineInputAssemblyStateCreateInfo ia={.sType=VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,.topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST};
    VkViewport vp={0,0,W,W,0,1};VkRect2D sc={{0,0},{W,W}};VkPipelineViewportStateCreateInfo vw={.sType=VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,.viewportCount=1,.pViewports=&vp,.scissorCount=1,.pScissors=&sc};
    VkPipelineRasterizationStateCreateInfo rs={.sType=VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,.lineWidth=1};VkPipelineMultisampleStateCreateInfo ms={.sType=VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,.rasterizationSamples=1};
    VkPipelineColorBlendAttachmentState ba={.colorWriteMask=15};VkPipelineColorBlendStateCreateInfo bs={.sType=VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,.attachmentCount=1,.pAttachments=&ba};
    const VkFormat f=VK_FORMAT_R32G32B32A32_SFLOAT;VkPipelineRenderingCreateInfo ri={.sType=VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO,.colorAttachmentCount=1,.pColorAttachmentFormats=&f};
    VkGraphicsPipelineCreateInfo c={.sType=VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,.pNext=&ri,.stageCount=2,.pStages=st,.pVertexInputState=&vi,.pInputAssemblyState=&ia,.pViewportState=&vw,.pRasterizationState=&rs,.pMultisampleState=&ms,.pColorBlendState=&bs,.layout=l};
    VkPipeline p;CK(vkCreateGraphicsPipelines(dev,VK_NULL_HANDLE,1,&c,NULL,&p));return p;}
static void full(void){VkMemoryBarrier m={.sType=VK_STRUCTURE_TYPE_MEMORY_BARRIER,.srcAccessMask=VK_ACCESS_MEMORY_WRITE_BIT,.dstAccessMask=VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT};
    vkCmdPipelineBarrier(cb,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT|VK_PIPELINE_STAGE_HOST_BIT,0,1,&m,0,NULL,0,NULL);}
static double st(double a,double b,double x){double t=(x-a)/(b-a);t=t<0?0:t>1?1:t;return t*t*(3-2*t);}
static double enc(double c){return c<=.0031308?c*12.92:1.055*pow(c,1/2.4)-.055;}
static double lin(double c){return c<=.04045?c/12.92:pow((c+.055)/1.055,2.4);}
static float halfbits(float x){union{float f;uint32_t u;}v={x};const uint32_t e=v.u>>23;return e<113?0:(float)((e-112)<<10|(v.u>>13&1023))/31744.f;}   /* the light as its half float's bits, in an image of 0 to 1 */
static float unhalf(float x){const uint32_t b=(uint32_t)(x*31744.f);return b<1024?0:ldexpf(1.f+(float)(b&1023)/1024.f,(int)(b>>10)-15);}
static double sky(const float *in,const float *o,double *r){   /* P127 in C; how much of it */
    const double b=fmax(in[2],1e-6),p[3]={fmin(in[0]/b,1),fmin(in[1]/b,1),1},m=fmax(fmax(o[0],o[1]),fmax(o[2],1e-6)),l=fmin(o[0],fmin(o[1],o[2])),
        w=.6*st(.2,.5,1-p[0])*st(0,.1,p[1]-p[0])*st(.45,.75,l/m)*st(.6,.9,m);
    for(int k=0;k<3;k++)r[k]=o[k]+(m*p[k]-o[k])*w;
    return w;}
int main(int argc,char **argv){
    CHECK(argc>=3);const int lay=argc>3?atoi(argv[3]):0;const uint32_t b3_=argc>4?(uint32_t)atoi(argv[4]):260;const bool own=argc>5,bits=own&&lay;(void)p112_on;(void)p127_on;(void)p112_known;
    size_t vn,fn,cn=0;const char *why;uint32_t *vw=load(argv[1],&vn),*fw=load(argv[2],&fn),*cw=p112_cut(fw,fn,b3_,&cn,&why);if(!cw){printf("FAIL not cut: %s\n",why);return 1;}
    size_t kn=0,bn=0;uint32_t *kw=p127_sky(fw,fn,b3_,&kn,&why);if(!kw){printf("FAIL no sky: %s\n",why);return 1;}
    uint32_t *bw=p112_cut(kw,kn,b3_,&bn,&why);if(!bw){printf("FAIL not cut after the sky: %s\n",why);return 1;}
    if(getenv("T_OUT")){FILE *f=fopen(getenv("T_OUT"),"wb");CHECK(f&&fwrite(bw,4,bn,f)==bn);fclose(f);}
    /* cut short anywhere, or a module that is not this one: refused, never a crash */
    for(size_t k=0;k<fn;k+=k<64?1:7){size_t x;const char *y;uint32_t *q=malloc(k*4+4);memcpy(q,fw,k*4);uint32_t *r=p112_cut(q,k,b3_,&x,&y);CHECK(!r);r=p127_sky(q,k,b3_,&x,&y);free(r);free(q);}
    {size_t x;const char *y;CHECK(!p112_cut(vw,vn,b3_,&x,&y)&&!p127_sky(vw,vn,b3_,&x,&y)&&!p127_sky(fw,fn,250,&x,&y));uint32_t *twice=p112_cut(cw,cn,b3_,&x,&y);free(twice);}
    VkApplicationInfo ai={.sType=VK_STRUCTURE_TYPE_APPLICATION_INFO,.apiVersion=VK_API_VERSION_1_3};VkInstanceCreateInfo ic={.sType=VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,.pApplicationInfo=&ai};VkInstance in;CK(vkCreateInstance(&ic,NULL,&in));
    uint32_t n=1;VkPhysicalDevice pd;vkEnumeratePhysicalDevices(in,&n,&pd);CHECK(n);vkGetPhysicalDeviceMemoryProperties(pd,&mp);
    float one=1;VkDeviceQueueCreateInfo qi={.sType=VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,.queueCount=1,.pQueuePriorities=&one};VkPhysicalDeviceFeatures sup,fe={0};vkGetPhysicalDeviceFeatures(pd,&sup);fe.shaderImageGatherExtended=sup.shaderImageGatherExtended;
    VkPhysicalDeviceVulkan13Features f3={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES,.dynamicRendering=VK_TRUE};
    VkDeviceCreateInfo dc={.sType=VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,.pNext=&f3,.queueCreateInfoCount=1,.pQueueCreateInfos=&qi,.pEnabledFeatures=&fe};CK(vkCreateDevice(pd,&dc,NULL,&dev));vkGetDeviceQueue(dev,0,0,&queue);
    VkImageView v[4];const VkImageUsageFlags u=VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    VkImage im[4]={image((VkExtent3D){W,W,1},u,&v[0]),image((VkExtent3D){32,32,32},u,&v[1]),image((VkExtent3D){W,W,1},u,&v[2]),image((VkExtent3D){W,W,1},VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT,&v[3])};
    float *up,*c1,*c3,*c2,*out;uint32_t *s0;VkBuffer ub=buffer((2*W*W+32*32*32)*16,(void **)&up),bs=buffer(4096,(void **)&s0),b1=buffer(65536,(void **)&c1),b2=buffer(65536,(void **)&c2),b3=buffer(65536,(void **)&c3),rb=buffer(W*W*16,(void **)&out);
    VkDescriptorSetLayoutBinding lb[7];for(uint32_t i=0;i<7;i++)lb[i]=(VkDescriptorSetLayoutBinding){256+i,i>=1&&i<=(b3_==259?2u:3u)?VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER:VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,1,VK_SHADER_STAGE_FRAGMENT_BIT,NULL};
    VkDescriptorSetLayoutCreateInfo lc={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,.bindingCount=7,.pBindings=lb};VkDescriptorSetLayout sl;CK(vkCreateDescriptorSetLayout(dev,&lc,NULL,&sl));
    VkPipelineLayoutCreateInfo pc={.sType=VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,.setLayoutCount=1,.pSetLayouts=&sl};VkPipelineLayout pl;CK(vkCreatePipelineLayout(dev,&pc,NULL,&pl));
    VkDescriptorPoolSize ps[2]={{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,3},{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,4}};VkDescriptorPoolCreateInfo dp={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,.maxSets=1,.poolSizeCount=2,.pPoolSizes=ps};VkDescriptorPool pool;CK(vkCreateDescriptorPool(dev,&dp,NULL,&pool));
    VkDescriptorSetAllocateInfo sa={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,.descriptorPool=pool,.descriptorSetCount=1,.pSetLayouts=&sl};VkDescriptorSet ds;CK(vkAllocateDescriptorSets(dev,&sa,&ds));
    VkSamplerCreateInfo sc={.sType=VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,.magFilter=VK_FILTER_LINEAR,.minFilter=VK_FILTER_LINEAR,.addressModeU=2,.addressModeV=2,.addressModeW=2};VkSampler sm;CK(vkCreateSampler(dev,&sc,NULL,&sm));
    const VkBuffer bb[7]={bs,0,0,b3,b3_==259?b1:b3,b2,b1};
    for(uint32_t i=0;i<7;i++){VkDescriptorBufferInfo b={bb[i],0,i?65536:4096};VkDescriptorImageInfo m={sm,v[(i-1)&3],VK_IMAGE_LAYOUT_GENERAL};const int img=lb[i].descriptorType==VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        VkWriteDescriptorSet w={VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,NULL,ds,256+i,0,1,lb[i].descriptorType,img?&m:NULL,img?NULL:&b,NULL};vkUpdateDescriptorSets(dev,1,&w,0,NULL);}
    const VkShaderModule vm=module(vw,vn),fm[4]={module(fw,fn),module(cw,cn),module(kw,kn),module(bw,bn)};VkPipeline p[4][2];for(int k=0;k<4;k++)for(int a=0;a<2;a++)p[k][a]=pipeline(vm,fm[k],pl,a?7:0);
    VkCommandPoolCreateInfo cpi={.sType=VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,.flags=VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT};VkCommandPool cp;CK(vkCreateCommandPool(dev,&cpi,NULL,&cp));
    VkCommandBufferAllocateInfo ca={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,.commandPool=cp,.commandBufferCount=1};CK(vkAllocateCommandBuffers(dev,&ca,&cb));
    static float got[4][W*W*4];double worst=0,off=0;unsigned kinds=0,lit=0,blue=0,same=0;
    for(int t=0;t<24;t++){
        /* colours from black to past white, an interface over part of them, a table that bends them a little */
        for(int i=0;i<W*W;i++){float *a=up+i*4,*b=up+(W*W+i)*4;const float top=t%3?1.2f:8.f;for(int k=0;k<3;k++)a[k]=rf()*rf()*top;a[3]=1;b[3]=rf()<.5f?0:rf();for(int k=0;k<3;k++)b[k]=b[3]*rf();
            if(i%3==0){const float s=1+5*rf(),h=rf();a[0]=s*(.15f+.6f*h);a[1]=s*(.45f+.5f*h);a[2]=s;}
            if(b3_==259)b[0]=b[1]=b[2]=b[3]=0;if(bits)for(int k=0;k<3;k++)a[k]=halfbits(a[k]);}
        for(int z=0;z<32;z++)for(int y=0;y<32;y++)for(int x=0;x<32;x++){float *a=up+(2*W*W+z*1024+y*32+x)*4;const float e=t%2?1.f:.3f;a[0]=powf((float)x/31,2.f*e);a[1]=powf((float)y/31,1.8f*e)*.95f+.01f;a[2]=powf((float)z/31,2.2f*e);a[3]=1;}
        memset(c3,0,65536);const float bank0[8]={1/8192.f,.0031308f,1.055f,.04045f,.02f,.03f,.04f,.05f},bank1[8]={65504,1/8192.f,.0031308f,1.055f,.04045f,.03f,.04f,.05f};
        for(int i=0;i<16384;i++)c1[i]=.3f;
        memcpy(c1,lay?bank1:bank0,32);
        c3[16]=1+rf();c3[17]=1;c3[18]=1;c3[48]=t%4==3?rf()-.5f:0;c3[60]=c3[62]=1;
        const int contrast=t%4==1,filter=t%4==2,alpha=t%6==5;if(contrast)c3[49]=rf()-.4f;if(filter)c3[47]=.2f+rf()*.8f;if(t&1)c3[46]=1;s0[0]=0x3f000000;
        for(int k=0;k<4;k++){
            VkCommandBufferBeginInfo bi={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};CK(vkBeginCommandBuffer(cb,&bi));
            VkImageMemoryBarrier b[4];for(int i=0;i<4;i++)b[i]=(VkImageMemoryBarrier){VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,NULL,0,VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_GENERAL,VK_QUEUE_FAMILY_IGNORED,VK_QUEUE_FAMILY_IGNORED,im[i],{1,0,1,0,1}};
            vkCmdPipelineBarrier(cb,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,0,NULL,0,NULL,4,b);
            const VkBufferImageCopy r[3]={{0,0,0,{1,0,0,1},{0,0,0},{W,W,1}},{2*W*W*16,0,0,{1,0,0,1},{0,0,0},{32,32,32}},{W*W*16,0,0,{1,0,0,1},{0,0,0},{W,W,1}}};for(int i=0;i<3;i++)vkCmdCopyBufferToImage(cb,ub,im[i],VK_IMAGE_LAYOUT_GENERAL,1,&r[i]);
            full();
            VkRenderingAttachmentInfo at={.sType=VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,.imageView=v[3],.imageLayout=VK_IMAGE_LAYOUT_GENERAL,.loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR,.storeOp=VK_ATTACHMENT_STORE_OP_STORE};
            VkRenderingInfo ri={.sType=VK_STRUCTURE_TYPE_RENDERING_INFO,.renderArea={{0,0},{W,W}},.layerCount=1,.colorAttachmentCount=1,.pColorAttachments=&at};vkCmdBeginRendering(cb,&ri);
            vkCmdBindPipeline(cb,VK_PIPELINE_BIND_POINT_GRAPHICS,p[k][alpha]);vkCmdBindDescriptorSets(cb,VK_PIPELINE_BIND_POINT_GRAPHICS,pl,0,1,&ds,0,NULL);vkCmdDraw(cb,3,1,0,0);vkCmdEndRendering(cb);full();
            const VkBufferImageCopy o={0,0,0,{1,0,0,1},{0,0,0},{W,W,1}};vkCmdCopyImageToBuffer(cb,im[3],VK_IMAGE_LAYOUT_GENERAL,rb,1,&o);full();CK(vkEndCommandBuffer(cb));
            VkSubmitInfo si={.sType=VK_STRUCTURE_TYPE_SUBMIT_INFO,.commandBufferCount=1,.pCommandBuffers=&cb};CK(vkQueueSubmit(queue,1,&si,VK_NULL_HANDLE));CK(vkQueueWaitIdle(queue));memcpy(got[k],out,sizeof got[k]);
        }
        double d=0;for(int i=0;i<W*W*4;i++){const double e=fabs((double)got[0][i]-got[1][i]);if(e>d)d=e;lit+=(i&3)!=3&&got[0][i]>.05f&&got[0][i]<.95f;}
        if(getenv("T_LOG"))printf("%d: contrast %d filter %d alpha %d: difference %g\n",t,contrast,filter,alpha,d);
        if(contrast||filter||alpha){CHECK(!memcmp(got[0],got[1],sizeof got[0]));kinds|=contrast|filter<<1|alpha<<2;}else{if(d>worst)worst=d;kinds|=8;}
        /* the sky: the scene alone, everything else as it is; then both, and an interface or a setting on top changes nothing about which points get it */
        for(int i=0;i<W*W;i++){const float *a=up+i*4,*b=up+(W*W+i)*4,*o=got[0]+i*4,*g=got[2]+i*4,*h=got[3]+i*4;float in[3],l[3];double r[3];for(int k=0;k<3;k++){in[k]=(bits?unhalf(a[k]):a[k])*c3[16];l[k]=own?(float)lin(o[k]):o[k];}
            for(int k=0;k<4;k++)CHECK(g[k]==g[k]&&g[k]>=0&&g[k]<=1&&h[k]==h[k]);
            if(!(contrast||filter||alpha)&&!b[3]&&c3[48]==0){if(sky(in,l,r)>.3)blue++;if(own)for(int k=0;k<3;k++)r[k]=enc(r[k]);for(int k=0;k<3;k++)off=fmax(off,fmax(fabs(g[k]-r[k]),fabs(h[k]-r[k])));}
            if(in[2]<=1.2f*in[0]){for(int k=0;k<4;k++)if(fabsf(g[k]-o[k])>1e-6f)off=1;same++;}}
    }
    CHECK(kinds==15&&lit>24u*W*W/4);printf("P112: %zu -> %zu words; the settings at 0: largest difference %.7f; any other: the same bits\n",fn,cn,worst);CHECK(worst<1./2048);
    printf("P127: %zu words with the sky, %zu with both; %u points of sky, largest difference from the rule %.6f; %u without a lead of blue: as they were\n",kn,bn,blue,off,same);CHECK(blue>200&&same>1000&&off<1./1024);
    return 0;
}
