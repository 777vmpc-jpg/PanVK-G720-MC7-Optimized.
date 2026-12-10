/* SPDX-License-Identifier: GPL-3.0-or-later
 * P64 (118.40.115): the shader loop guard (mc7_loop_guard.h) on
 * test_loop_guard.comp, as glslang writes it and after spirv-opt -O.
 *   test-loop-guard guard in.spv out.spv
 *     every loop but the one marked unroll gets a guard (spirv-val in CI)
 *   test-loop-guard apply in.spv out.spv
 *     any module: the guard applied, its counts printed
 *   test-loop-guard run in.spv guarded.spv   (lavapipe in CI)
 *     loops 2-4 stopping at reachable values: the guarded module computes
 *     what the input does; stopping at values reached only after 2^32
 *     passes: the guarded module still ends, its loops cut at the cap, and
 *     the other loops (the nested pair runs more passes in all than the cap)
 *     keep their exact results.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vulkan/vulkan_core.h>
#include "mc7_loop_guard.h"
#define CAP 100000u
#define CK(x) do{VkResult r_=(x);if(r_){printf("FAIL %s = %d (line %d)\n",#x,r_,__LINE__);exit(1);}}while(0)
static uint32_t *load(const char *p,size_t *n){
    FILE *f=fopen(p,"rb");if(!f){printf("cannot read %s\n",p);exit(2);}
    fseek(f,0,SEEK_END);long b=ftell(f);fseek(f,0,SEEK_SET);
    uint32_t *w=malloc(b>0?(size_t)b:1u);if(!w||fread(w,1,(size_t)b,f)!=(size_t)b)exit(2);fclose(f);*n=(size_t)b/4;return w;
}
static int guard(const char *in,const char *out,int strict){
    size_t n=0,on=0;uint32_t *w=load(in,&n);
    struct mc7_lg_stats st;
    uint32_t *g=mc7_lg_apply(w,n,CAP,&on,&st);
    printf("%s: loops %u, guarded %u (back edge %u, header %u, break %u), unroll %u, skipped %u\n",
           in,st.loops,st.guarded,st.by_back_edge,st.by_header,st.by_break,st.unroll,st.skipped);
    if(!g){printf("FAIL: nothing guarded\n");return 1;}
    FILE *f=fopen(out,"wb");if(!f||fwrite(g,4,on,f)!=on){printf("cannot write %s\n",out);return 2;}
    fclose(f);
    /* again on its own output: the guards are loops' exits, still found */
    size_t n2=0;struct mc7_lg_stats st2;uint32_t *g2=mc7_lg_apply(g,on,CAP,&n2,&st2);
    int bad=!g2||st2.guarded!=st.guarded||(strict&&(st.guarded+st.unroll!=st.loops||st.skipped!=st.unroll));
    free(g2);free(g);free(w);
    if(bad)printf("FAIL: %s\n",g2&&st2.guarded==st.guarded?"a loop without a guard":"the guarded module read again differs");
    return bad;
}
static VkDevice dev;static VkQueue q;static uint32_t qf;static VkPhysicalDevice pd;
static int dispatch(const uint32_t *spv,size_t n,uint32_t *data,size_t count){
    VkBufferCreateInfo bi={.sType=VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,.size=count*4,.usage=VK_BUFFER_USAGE_STORAGE_BUFFER_BIT};
    VkBuffer buf;CK(vkCreateBuffer(dev,&bi,NULL,&buf));
    VkMemoryRequirements mr;vkGetBufferMemoryRequirements(dev,buf,&mr);
    VkPhysicalDeviceMemoryProperties mp;vkGetPhysicalDeviceMemoryProperties(pd,&mp);
    const VkMemoryPropertyFlags want=VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    uint32_t type=UINT32_MAX;
    for(uint32_t i=0;i<mp.memoryTypeCount;i++)if((mr.memoryTypeBits&(1u<<i))&&(mp.memoryTypes[i].propertyFlags&want)==want){type=i;break;}
    if(type==UINT32_MAX){printf("no memory type\n");exit(1);}
    VkMemoryAllocateInfo ai={.sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,.allocationSize=mr.size,.memoryTypeIndex=type};
    VkDeviceMemory mem;CK(vkAllocateMemory(dev,&ai,NULL,&mem));CK(vkBindBufferMemory(dev,buf,mem,0));
    uint32_t *map;CK(vkMapMemory(dev,mem,0,VK_WHOLE_SIZE,0,(void **)&map));
    memcpy(map,data,count*4);
    VkDescriptorSetLayoutBinding b={.binding=0,.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,.descriptorCount=1,.stageFlags=VK_SHADER_STAGE_COMPUTE_BIT};
    VkDescriptorSetLayoutCreateInfo li={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,.bindingCount=1,.pBindings=&b};
    VkDescriptorSetLayout dsl;CK(vkCreateDescriptorSetLayout(dev,&li,NULL,&dsl));
    VkPipelineLayoutCreateInfo pli={.sType=VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,.setLayoutCount=1,.pSetLayouts=&dsl};
    VkPipelineLayout pl;CK(vkCreatePipelineLayout(dev,&pli,NULL,&pl));
    VkShaderModuleCreateInfo mi={.sType=VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,.codeSize=n*4,.pCode=spv};
    VkShaderModule sm;CK(vkCreateShaderModule(dev,&mi,NULL,&sm));
    VkComputePipelineCreateInfo ci={.sType=VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO,
        .stage={.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,.stage=VK_SHADER_STAGE_COMPUTE_BIT,.module=sm,.pName="main"},.layout=pl};
    VkPipeline pipe;CK(vkCreateComputePipelines(dev,VK_NULL_HANDLE,1,&ci,NULL,&pipe));
    VkDescriptorPoolSize ps={.type=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,.descriptorCount=1};
    VkDescriptorPoolCreateInfo dpi={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,.maxSets=1,.poolSizeCount=1,.pPoolSizes=&ps};
    VkDescriptorPool pool;CK(vkCreateDescriptorPool(dev,&dpi,NULL,&pool));
    VkDescriptorSetAllocateInfo dai={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,.descriptorPool=pool,.descriptorSetCount=1,.pSetLayouts=&dsl};
    VkDescriptorSet ds;CK(vkAllocateDescriptorSets(dev,&dai,&ds));
    VkDescriptorBufferInfo dbi={.buffer=buf,.offset=0,.range=VK_WHOLE_SIZE};
    VkWriteDescriptorSet wd={.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,.dstSet=ds,.dstBinding=0,.descriptorCount=1,.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,.pBufferInfo=&dbi};
    vkUpdateDescriptorSets(dev,1,&wd,0,NULL);
    VkCommandPoolCreateInfo cpi={.sType=VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,.queueFamilyIndex=qf};
    VkCommandPool cp;CK(vkCreateCommandPool(dev,&cpi,NULL,&cp));
    VkCommandBufferAllocateInfo ca={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,.commandPool=cp,.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY,.commandBufferCount=1};
    VkCommandBuffer cb;CK(vkAllocateCommandBuffers(dev,&ca,&cb));
    VkCommandBufferBeginInfo cbb={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
    CK(vkBeginCommandBuffer(cb,&cbb));
    vkCmdBindPipeline(cb,VK_PIPELINE_BIND_POINT_COMPUTE,pipe);
    vkCmdBindDescriptorSets(cb,VK_PIPELINE_BIND_POINT_COMPUTE,pl,0,1,&ds,0,NULL);
    vkCmdDispatch(cb,1,1,1);
    VkMemoryBarrier after={.sType=VK_STRUCTURE_TYPE_MEMORY_BARRIER,.srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT,.dstAccessMask=VK_ACCESS_HOST_READ_BIT};
    vkCmdPipelineBarrier(cb,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,1,&after,0,NULL,0,NULL);
    CK(vkEndCommandBuffer(cb));
    VkFenceCreateInfo fci={.sType=VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};VkFence fence;CK(vkCreateFence(dev,&fci,NULL,&fence));
    VkSubmitInfo si={.sType=VK_STRUCTURE_TYPE_SUBMIT_INFO,.commandBufferCount=1,.pCommandBuffers=&cb};
    CK(vkQueueSubmit(q,1,&si,fence));
    VkResult wr=vkWaitForFences(dev,1,&fence,VK_TRUE,60ull*1000000000ull);
    if(wr!=VK_SUCCESS){printf("FAIL: the shader did not end within 60 s (%d)\n",wr);fflush(stdout);_Exit(1);}
    memcpy(data,map,count*4);
    vkDestroyFence(dev,fence,NULL);vkDestroyCommandPool(dev,cp,NULL);vkDestroyPipeline(dev,pipe,NULL);
    vkDestroyShaderModule(dev,sm,NULL);vkDestroyDescriptorPool(dev,pool,NULL);vkDestroyPipelineLayout(dev,pl,NULL);
    vkDestroyDescriptorSetLayout(dev,dsl,NULL);vkUnmapMemory(dev,mem);vkDestroyBuffer(dev,buf,NULL);vkFreeMemory(dev,mem,NULL);
    return 0;
}
/* the k-th value of x -> a x + c from x0; k may be "minus one" (2^32 - 1) */
static uint32_t lcg(uint32_t x,uint32_t a,uint32_t c,uint64_t k){
    uint32_t am=a,cm=c;                     /* x -> am x + cm is the 2^i-th power */
    for(;k;k>>=1){if(k&1)x=am*x+cm;cm=am*cm+cm;am*=am;}
    return x;
}
static int run(const char *in,const char *guarded){
    VkApplicationInfo app={.sType=VK_STRUCTURE_TYPE_APPLICATION_INFO,.apiVersion=VK_API_VERSION_1_1};
    VkInstanceCreateInfo ii={.sType=VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,.pApplicationInfo=&app};
    VkInstance inst;CK(vkCreateInstance(&ii,NULL,&inst));
    uint32_t np=1;VkResult er=vkEnumeratePhysicalDevices(inst,&np,&pd);
    if((er!=VK_SUCCESS&&er!=VK_INCOMPLETE)||!np){printf("no Vulkan device\n");return 1;}
    uint32_t nq=0;vkGetPhysicalDeviceQueueFamilyProperties(pd,&nq,NULL);
    VkQueueFamilyProperties qp[16];if(nq>16)nq=16;vkGetPhysicalDeviceQueueFamilyProperties(pd,&nq,qp);
    qf=0;while(qf<nq&&!(qp[qf].queueFlags&VK_QUEUE_COMPUTE_BIT))qf++;
    if(qf==nq){printf("no compute queue\n");return 1;}
    float prio=1;VkDeviceQueueCreateInfo qi={.sType=VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,.queueFamilyIndex=qf,.queueCount=1,.pQueuePriorities=&prio};
    VkDeviceCreateInfo di={.sType=VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,.queueCreateInfoCount=1,.pQueueCreateInfos=&qi};
    CK(vkCreateDevice(pd,&di,NULL,&dev));vkGetDeviceQueue(dev,qf,0,&q);
    size_t n0,n1;uint32_t *w0=load(in,&n0),*w1=load(guarded,&n1);
    const uint64_t never=0xffffffffull;       /* full-period generators: 2^32 - 1 passes */
    uint32_t a[64]={0},b[64]={0},c[64]={0};
    a[0]=1000;a[4]=300;a[5]=400;a[6]=5;
    a[1]=lcg(1,1664525u,1013904223u,10);a[2]=lcg(7,22695477u,1,12);a[3]=lcg(3,69069u,1,15);
    memcpy(b,a,sizeof(a));
    dispatch(w0,n0,a,64);dispatch(w1,n1,b,64);
    int bad=0;
    const uint32_t want[7]={499500,10,12,14,60000,375000,30};
    for(int k=0;k<7;k++)if(a[16+k]!=want[k]||b[16+k]!=want[k]){
        printf("FAIL: loop %d: input module %u, guarded %u, expected %u\n",k+1,a[16+k],b[16+k],want[k]);bad=1;}
    memset(c,0,sizeof(c));
    c[0]=1000;c[4]=300;c[5]=400;c[6]=5;
    c[1]=lcg(1,1664525u,1013904223u,never);c[2]=lcg(7,22695477u,1,never+1);c[3]=lcg(3,69069u,1,never+1);
    dispatch(w1,n1,c,64);   /* the input module would run 2^32 passes here */
    printf("cap %u: loops 2-4 stopped after %u, %u and %u passes\n",CAP,c[17],c[18],c[19]);
    for(int k=1;k<4;k++)if(c[16+k]<CAP-1||c[16+k]>CAP){printf("FAIL: loop %d stopped after %u passes\n",k+1,c[16+k]);bad=1;}
    const int keep[4]={0,4,5,6};
    for(int k=0;k<4;k++)if(c[16+keep[k]]!=want[keep[k]]){printf("FAIL: loop %d gave %u\n",keep[k]+1,c[16+keep[k]]);bad=1;}
    vkDestroyDevice(dev,NULL);vkDestroyInstance(inst,NULL);free(w0);free(w1);
    if(!bad)printf("%s: guarded module ends and keeps every result\n",guarded);
    return bad;
}
int main(int argc,char **argv){
    if(argc==4&&!strcmp(argv[1],"guard"))return guard(argv[2],argv[3],1);
    if(argc==4&&!strcmp(argv[1],"apply"))return guard(argv[2],argv[3],0);
    if(argc==4&&!strcmp(argv[1],"run"))return run(argv[2],argv[3]);
    printf("usage: %s guard|apply in.spv out.spv | run in.spv guarded.spv\n",argv[0]);
    return 2;
}
