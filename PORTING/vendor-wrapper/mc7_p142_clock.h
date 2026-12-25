/* SPDX-License-Identifier: GPL-3.0-or-later
 * P142 (118.40.209): how fast the phone lets its GPU run, and asking for more.
 *
 * Every full-screen pass of FC 27 takes three to five times what its arithmetic needs on a Mali-G720 MC7 at the 1300 MHz it is sold with (counted with ARM's offline
 * compiler), a plain copy of a picture included. Either the clock is far lower or the memory is, and nothing an app may read says which.
 *
 * So a known amount of arithmetic is timed: two dispatches of the same 512 multiply-adds, one three times the size of the other, between full barriers, behind one of the
 * game's own submissions; the difference has no start-up in it. Three times a copy of 8 MB as well, for the memory. About half a millisecond every 12 s on a thread of
 * its own, which waits for the result; no frame does.
 *
 * And the request Android 16 has for a game whose GPU has more to do (APerformanceHint_notifyWorkloadIncrease, for the GPU alone): the host reports its frames' times
 * but does not make it. Whether the phone answers is measured in the same windows, off, on, on, off, three times over: if the clock with it is not at least 4 % higher,
 * it is not made again; nor once the clock is no longer higher for it. MC7_FC_CLOCK=0: nothing of this; MC7_FC_BOOST=0: measured without the request. */
#ifndef MC7_P142_CLOCK_H
#define MC7_P142_CLOCK_H
#include <dlfcn.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <vulkan/vulkan.h>
#include "mc7_p142_spv.h"
#ifndef P142_LOG
#define P142_LOG(...) LOGI(__VA_ARGS__)
#endif
#ifndef P142_SECOND
#define P142_SECOND 1000000u                                           /* us */
#endif
#ifndef P142_SYM
#define P142_SYM(lib,name) dlsym(lib,name)
#define P142_LIB() dlopen("libandroid.so",RTLD_NOW|RTLD_LOCAL)
#endif
#ifndef P142_TEST
enum { P142_A=1024,P142_B=3072,P142_BYTES=8<<20,P142_TURN=12,P142_AFTER_S=60 };
#else
enum { P142_A=16,P142_B=256,P142_BYTES=1<<20,P142_TURN=2,P142_AFTER_S=2 };
#endif
enum { P142_THREADS=256,P142_CORES=7,P142_WINDOWS=12,P142_AFTER=10 };
#define P142_CYCLES 4.24                                                /* a thread: malioc 8.6.0, Mali-G720 */
static struct {
    pthread_mutex_t mu;VkDevice dev;uint32_t family;double tick;VkQueue q;atomic_bool gone;bool started;
    PFN_vkVoidFunction (*get)(VkDevice,const char *);VkPhysicalDeviceMemoryProperties mp;
    VkCommandPool pool;VkCommandBuffer cb[2];VkFence fence;VkQueryPool qp;VkBuffer small,big;VkDeviceMemory msmall,mbig;VkDescriptorSetLayout dsl;VkDescriptorPool dp;VkPipelineLayout pl;VkPipeline pipe;
} p142={.mu=PTHREAD_MUTEX_INITIALIZER};
static _Atomic(PFN_vkQueueSubmit) p142_n_submit;
static atomic_uint p142_armed;                                         /* 1 + which command buffer the next submission takes along */
static atomic_int p142_result;
#define P142_F(n) const PFN_##n n##_=(PFN_##n)p142.get(p142.dev,#n)

/* ---------- The request ---------- */
static struct { void *session;int (*more)(void *,bool,bool,const char *);int (*report)(void *,void *);void (*start)(void *,int64_t),(*total)(void *,int64_t),(*cpu)(void *,int64_t),(*gpu)(void *,int64_t);void (*close)(void *);void *work;int last; } p142_h;
static const char *p142_ask_open(void){
    void *l=P142_LIB();if(!l)return "libandroid.so cannot be opened";
    void *(*manager)(void)=(void *(*)(void))P142_SYM(l,"APerformanceHint_getManager");
    void *(*create)(void *,const int32_t *,size_t,int64_t)=(void *(*)(void *,const int32_t *,size_t,int64_t))P142_SYM(l,"APerformanceHint_createSession");
    void *(*work)(void)=(void *(*)(void))P142_SYM(l,"AWorkDuration_create");
#define P142_S(f,n) p142_h.f=(__typeof__(p142_h.f))P142_SYM(l,n)
    P142_S(more,"APerformanceHint_notifyWorkloadIncrease");P142_S(report,"APerformanceHint_reportActualWorkDuration2");P142_S(close,"APerformanceHint_closeSession");
    P142_S(start,"AWorkDuration_setWorkPeriodStartTimestampNanos");P142_S(total,"AWorkDuration_setActualTotalDurationNanos");P142_S(cpu,"AWorkDuration_setActualCpuDurationNanos");P142_S(gpu,"AWorkDuration_setActualGpuDurationNanos");
#undef P142_S
    if(!manager||!create||!p142_h.more)return "this Android does not have it";
    void *m=manager();if(!m)return "no manager";
    const int32_t me=(int32_t)syscall(SYS_gettid);
    if(!(p142_h.session=create(m,&me,1,16666667)))return "no session";
    if(p142_h.report&&p142_h.start&&p142_h.total&&p142_h.cpu&&p142_h.gpu&&work)p142_h.work=work();
    return NULL;
}
static void p142_ask(void){                                            /* once a second while it is on: more to do for the GPU, and a frame as a match has them */
    p142_h.last=p142_h.more(p142_h.session,false,true,"fc27");
    if(p142_h.work){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);const int64_t now=(int64_t)t.tv_sec*1000000000+t.tv_nsec;
        p142_h.start(p142_h.work,now-20000000);p142_h.total(p142_h.work,20000000);p142_h.cpu(p142_h.work,4000000);p142_h.gpu(p142_h.work,18000000);(void)p142_h.report(p142_h.session,p142_h.work);}
}
static int p142_cmp(const void *a,const void *b){const double x=*(const double *)a,y=*(const double *)b;return (x>y)-(x<y);}
static double p142_middle(const double *v,uint32_t n){double s[P142_WINDOWS];if(!n)return 0;memcpy(s,v,n*sizeof *s);qsort(s,n,sizeof *s,p142_cmp);return n&1?s[n/2]:(s[n/2-1]+s[n/2])/2;}
static bool p142_better(const double *off,uint32_t noff,const double *on,uint32_t non){return noff>=3&&non>=3&&p142_middle(on,non)>=1.04*p142_middle(off,noff);}
static bool p142_turn(uint32_t w){return ((w&3)==1)||((w&3)==2);}       /* off, on, on, off */

/* ---------- The measure ---------- p142.mu held */
static bool p142_buffer(VkDeviceSize size,VkBufferUsageFlags use,VkBuffer *b,VkDeviceMemory *m){
    P142_F(vkCreateBuffer);P142_F(vkGetBufferMemoryRequirements);P142_F(vkAllocateMemory);P142_F(vkBindBufferMemory);
    const VkBufferCreateInfo c={.sType=VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,.size=size,.usage=use};
    if(vkCreateBuffer_(p142.dev,&c,NULL,b))return false;
    VkMemoryRequirements r;vkGetBufferMemoryRequirements_(p142.dev,*b,&r);uint32_t t=0;
    while(t<p142.mp.memoryTypeCount&&!(r.memoryTypeBits>>t&1&&p142.mp.memoryTypes[t].propertyFlags&VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT))t++;
    if(t==p142.mp.memoryTypeCount)return false;
    const VkMemoryAllocateInfo a={.sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,.allocationSize=r.size,.memoryTypeIndex=t};
    return !vkAllocateMemory_(p142.dev,&a,NULL,m)&&!vkBindBufferMemory_(p142.dev,*b,*m,0);
}
static bool p142_setup(void){
    P142_F(vkCreateCommandPool);P142_F(vkAllocateCommandBuffers);P142_F(vkCreateFence);P142_F(vkCreateQueryPool);P142_F(vkCreateDescriptorSetLayout);P142_F(vkCreateDescriptorPool);P142_F(vkAllocateDescriptorSets);P142_F(vkUpdateDescriptorSets);
    P142_F(vkCreatePipelineLayout);P142_F(vkCreateShaderModule);P142_F(vkDestroyShaderModule);P142_F(vkCreateComputePipelines);P142_F(vkBeginCommandBuffer);P142_F(vkEndCommandBuffer);P142_F(vkCmdResetQueryPool);P142_F(vkCmdWriteTimestamp);
    P142_F(vkCmdPipelineBarrier);P142_F(vkCmdBindPipeline);P142_F(vkCmdBindDescriptorSets);P142_F(vkCmdPushConstants);P142_F(vkCmdDispatch);P142_F(vkCmdCopyBuffer);
    const VkDevice d=p142.dev;P142_F(vkGetDeviceQueue);vkGetDeviceQueue_(d,p142.family,0,&p142.q);
    if(!p142_buffer(4096,VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,&p142.small,&p142.msmall)||!p142_buffer(2*P142_BYTES,VK_BUFFER_USAGE_TRANSFER_SRC_BIT|VK_BUFFER_USAGE_TRANSFER_DST_BIT,&p142.big,&p142.mbig))return false;
    const VkCommandPoolCreateInfo cp={.sType=VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,.queueFamilyIndex=p142.family};if(vkCreateCommandPool_(d,&cp,NULL,&p142.pool))return false;
    const VkCommandBufferAllocateInfo ca={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,.commandPool=p142.pool,.commandBufferCount=2};if(vkAllocateCommandBuffers_(d,&ca,p142.cb))return false;
    const VkFenceCreateInfo fc={.sType=VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};if(vkCreateFence_(d,&fc,NULL,&p142.fence))return false;
    const VkQueryPoolCreateInfo qc={.sType=VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO,.queryType=VK_QUERY_TYPE_TIMESTAMP,.queryCount=4};if(vkCreateQueryPool_(d,&qc,NULL,&p142.qp))return false;
    const VkDescriptorSetLayoutBinding b={0,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1,VK_SHADER_STAGE_COMPUTE_BIT,NULL};
    const VkDescriptorSetLayoutCreateInfo lc={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,.bindingCount=1,.pBindings=&b};if(vkCreateDescriptorSetLayout_(d,&lc,NULL,&p142.dsl))return false;
    const VkDescriptorPoolSize ps={VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1};const VkDescriptorPoolCreateInfo dc={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,.maxSets=1,.poolSizeCount=1,.pPoolSizes=&ps};if(vkCreateDescriptorPool_(d,&dc,NULL,&p142.dp))return false;
    VkDescriptorSet set;const VkDescriptorSetAllocateInfo sa={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,.descriptorPool=p142.dp,.descriptorSetCount=1,.pSetLayouts=&p142.dsl};if(vkAllocateDescriptorSets_(d,&sa,&set))return false;
    const VkDescriptorBufferInfo bi={p142.small,0,VK_WHOLE_SIZE};const VkWriteDescriptorSet w={.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,.dstSet=set,.descriptorCount=1,.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,.pBufferInfo=&bi};vkUpdateDescriptorSets_(d,1,&w,0,NULL);
    const VkPushConstantRange pr={VK_SHADER_STAGE_COMPUTE_BIT,0,16};const VkPipelineLayoutCreateInfo pc={.sType=VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,.setLayoutCount=1,.pSetLayouts=&p142.dsl,.pushConstantRangeCount=1,.pPushConstantRanges=&pr};
    if(vkCreatePipelineLayout_(d,&pc,NULL,&p142.pl))return false;
    VkShaderModule m;const VkShaderModuleCreateInfo mc={.sType=VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,.codeSize=sizeof p142_spv,.pCode=p142_spv};if(vkCreateShaderModule_(d,&mc,NULL,&m))return false;
    const VkComputePipelineCreateInfo cc={.sType=VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO,.stage={.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,.stage=VK_SHADER_STAGE_COMPUTE_BIT,.module=m,.pName="main"},.layout=p142.pl};
    const VkResult r=vkCreateComputePipelines_(d,VK_NULL_HANDLE,1,&cc,NULL,&p142.pipe);vkDestroyShaderModule_(d,m,NULL);if(r)return false;
    static const VkMemoryBarrier all={.sType=VK_STRUCTURE_TYPE_MEMORY_BARRIER,.srcAccessMask=VK_ACCESS_MEMORY_WRITE_BIT,.dstAccessMask=VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT};static const float k[4]={0.5f,0.25f,0.125f,0.375f};
#define P142_AT(i) do{vkCmdPipelineBarrier_(c,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,1,&all,0,NULL,0,NULL);vkCmdWriteTimestamp_(c,VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,p142.qp,i);}while(0)
    for(int i=0;i<2;i++){                                              /* the second with the copy */
        const VkCommandBuffer c=p142.cb[i];const VkCommandBufferBeginInfo bg={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        if(vkBeginCommandBuffer_(c,&bg))return false;
        vkCmdResetQueryPool_(c,p142.qp,0,4);P142_AT(0);
        vkCmdBindPipeline_(c,VK_PIPELINE_BIND_POINT_COMPUTE,p142.pipe);vkCmdBindDescriptorSets_(c,VK_PIPELINE_BIND_POINT_COMPUTE,p142.pl,0,1,&set,0,NULL);vkCmdPushConstants_(c,p142.pl,VK_SHADER_STAGE_COMPUTE_BIT,0,16,k);
        vkCmdDispatch_(c,P142_A,1,1);P142_AT(1);vkCmdDispatch_(c,P142_B,1,1);P142_AT(2);
        if(i){const VkBufferCopy x={0,P142_BYTES,P142_BYTES};vkCmdCopyBuffer_(c,p142.big,p142.big,1,&x);P142_AT(3);}
        if(vkEndCommandBuffer_(c))return false;
    }
#undef P142_AT
    return true;
}
static void p142_free_big(void){
    P142_F(vkDestroyBuffer);P142_F(vkFreeMemory);vkDestroyBuffer_(p142.dev,p142.big,NULL);vkFreeMemory_(p142.dev,p142.mbig,NULL);p142.big=VK_NULL_HANDLE;p142.mbig=VK_NULL_HANDLE;
}
static void p142_free(void){                                           /* nothing of it is on the GPU */
    const VkDevice d=p142.dev;P142_F(vkDestroyCommandPool);P142_F(vkDestroyFence);P142_F(vkDestroyQueryPool);P142_F(vkDestroyBuffer);P142_F(vkFreeMemory);P142_F(vkDestroyDescriptorSetLayout);P142_F(vkDestroyDescriptorPool);P142_F(vkDestroyPipelineLayout);P142_F(vkDestroyPipeline);
    p142_free_big();vkDestroyPipeline_(d,p142.pipe,NULL);vkDestroyPipelineLayout_(d,p142.pl,NULL);vkDestroyDescriptorPool_(d,p142.dp,NULL);vkDestroyDescriptorSetLayout_(d,p142.dsl,NULL);vkDestroyQueryPool_(d,p142.qp,NULL);
    vkDestroyFence_(d,p142.fence,NULL);vkDestroyCommandPool_(d,p142.pool,NULL);vkDestroyBuffer_(d,p142.small,NULL);vkFreeMemory_(d,p142.msmall,NULL);
    p142.pipe=VK_NULL_HANDLE;p142.pl=VK_NULL_HANDLE;p142.dp=VK_NULL_HANDLE;p142.dsl=VK_NULL_HANDLE;p142.qp=VK_NULL_HANDLE;p142.fence=VK_NULL_HANDLE;p142.pool=VK_NULL_HANDLE;p142.small=VK_NULL_HANDLE;p142.msmall=VK_NULL_HANDLE;
}
/* MHz on seven cores that would have taken as long. ticks: the first three times. */
static double p142_mhz(const uint64_t t[4],double tick){
    const double a=(double)(t[1]-t[0])*tick,b=(double)(t[2]-t[1])*tick;           /* ns */
    return b>a&&t[1]>t[0]?(double)(P142_B-P142_A)*P142_THREADS*P142_CYCLES/P142_CORES/(b-a)*1e3:0;
}
/* 1 measured, 0 the game submitted nothing, -1 not to be tried again. Without p142.mu. */
static int p142_take(int which,double *mhz,double *gbs){
    pthread_mutex_lock(&p142.mu);const bool gone=p142.gone;if(!gone){atomic_store(&p142_result,0);atomic_store(&p142_armed,1u+(uint32_t)which);}pthread_mutex_unlock(&p142.mu);
    if(gone)return -1;
    for(int i=0;i<250;i++){
        usleep(P142_SECOND/50);
        if(atomic_load(&p142_armed)){if(i<150)continue;if(atomic_exchange(&p142_armed,0))return 0;}   /* (3 s without a submission: paused) */
        const int r=atomic_load(&p142_result);if(!r)continue;if(r<0)return -1;
        pthread_mutex_lock(&p142.mu);
        if(p142.gone){pthread_mutex_unlock(&p142.mu);return -1;}
        P142_F(vkGetFenceStatus);P142_F(vkResetFences);P142_F(vkGetQueryPoolResults);uint64_t t[4]={0};
        const VkResult f=vkGetFenceStatus_(p142.dev,p142.fence);
        if(f==VK_NOT_READY){pthread_mutex_unlock(&p142.mu);continue;}
        const bool ok=!f&&!vkGetQueryPoolResults_(p142.dev,p142.qp,0,which?4:3,sizeof t,t,8,VK_QUERY_RESULT_64_BIT)&&!vkResetFences_(p142.dev,1,&p142.fence);
        pthread_mutex_unlock(&p142.mu);if(!ok)return -1;
        *mhz=p142_mhz(t,p142.tick);*gbs=which&&t[3]>t[2]?2.0*P142_BYTES/((double)(t[3]-t[2])*p142.tick):0;return 1;
    }
    return -1;                                                         /* still on the GPU: left where it is */
}
static void *p142_main(void *arg){
    (void)arg;(void)pthread_setname_np(pthread_self(),"mc7-clock");(void)setpriority(PRIO_PROCESS,(id_t)syscall(SYS_gettid),10);
    usleep(8*P142_SECOND);
    pthread_mutex_lock(&p142.mu);const bool ok=!p142.gone&&p142_setup();if(!ok&&!p142.gone)P142_LOG("P142 GPU clock: could not be set up");
    pthread_mutex_unlock(&p142.mu);if(!ok)return NULL;
    const char *e=getenv("MC7_FC_BOOST");const char *no=e&&!strcmp(e,"0")?"MC7_FC_BOOST=0":p142_ask_open();
    P142_LOG("P142 GPU clock: measured every %d s (MC7_FC_CLOCK=0 off); asking the phone for more GPU speed: %s",(int)P142_TURN,no?no:"tried in turns");
    double v[2][P142_WINDOWS]={{0}},gb[3]={0};uint32_t n[2]={0},ng=0,low=0;bool keep=false,idle=false;
    for(uint32_t w=0;w<P142_WINDOWS+P142_AFTER;w++){
        const bool after=w>=P142_WINDOWS,on=!no&&(after?keep:p142_turn(w));
        for(int s=0;s<(after?P142_AFTER_S:P142_TURN);s++){if(on)p142_ask();usleep(P142_SECOND);if(p142.gone)return NULL;}
        double mhz=0,g=0;const bool copy=!after&&w%4==0;const int r=p142_take(copy,&mhz,&g);
        if(r<0){pthread_mutex_lock(&p142.mu);if(!p142.gone)P142_LOG("P142 GPU clock: a measurement did not come back, no more of them");pthread_mutex_unlock(&p142.mu);idle=true;break;}
        if(r&&mhz>0){
            char m[48]="";if(g>0){snprintf(m,sizeof m,"; memory %.1f GB/s",g);if(ng<3)gb[ng++]=g;}
            P142_LOG("P142 GPU clock %.0f MHz%s%s",mhz,on?" (asked for more)":"",m);
            if(!after)v[on][n[on]++]=mhz;
            else if(on&&(low=mhz<p142_middle(v[0],n[0])?low+1:0)>=2){      /* (two in a row: hot, most likely. Asking would only add to it) */
                keep=false;P142_LOG("P142 GPU clock: no longer higher for asking: asks no more");
                if(p142_h.close)p142_h.close(p142_h.session);
                p142_h.session=NULL;
            }
        }
        if(w==P142_WINDOWS-1){
            keep=!no&&p142_better(v[0],n[0],v[1],n[1]);
            if(no)P142_LOG("P142 GPU clock: %.0f MHz in the middle of %u, memory %.1f GB/s",p142_middle(v[0],n[0]),n[0],p142_middle(gb,ng));
            else P142_LOG("P142 GPU clock: %.0f MHz without asking (%u), %.0f with (%u; last answer %d): %s; memory %.1f GB/s",p142_middle(v[0],n[0]),n[0],p142_middle(v[1],n[1]),n[1],p142_h.last,keep?"goes on asking":"asks no more",p142_middle(gb,ng));
            if(!keep&&p142_h.session){if(p142_h.close)p142_h.close(p142_h.session);p142_h.session=NULL;no="no";}
            pthread_mutex_lock(&p142.mu);if(!p142.gone)p142_free_big();pthread_mutex_unlock(&p142.mu);
        }
    }
    if(!idle){pthread_mutex_lock(&p142.mu);if(!p142.gone)p142_free();p142.gone=true;pthread_mutex_unlock(&p142.mu);}
    while(keep&&!idle){p142_ask();usleep(P142_SECOND);}
    return NULL;
}
static void p142_start(VkDevice dev,uint32_t family,double tick,const VkPhysicalDeviceMemoryProperties *mp,PFN_vkVoidFunction (*get)(VkDevice,const char *)){
    pthread_mutex_lock(&p142.mu);
    if(!p142.started&&dev&&tick>0&&mp){
        p142.started=true;p142.dev=dev;p142.family=family;p142.tick=tick;p142.mp=*mp;p142.get=get;pthread_attr_t at;pthread_t t;
        if(!pthread_attr_init(&at)){pthread_attr_setdetachstate(&at,PTHREAD_CREATE_DETACHED);(void)pthread_create(&t,&at,p142_main,NULL);pthread_attr_destroy(&at);}
    }
    pthread_mutex_unlock(&p142.mu);
}
static void p142_stop(VkDevice dev){                                   /* the device goes: it is idle */
    pthread_mutex_lock(&p142.mu);
    if(p142.dev==dev&&dev&&!p142.gone){atomic_store(&p142_armed,0);p142.gone=true;if(p142.get)p142_free();}
    pthread_mutex_unlock(&p142.mu);
}
/* The host holds its queue's lock in here. */
static VKAPI_ATTR VkResult VKAPI_CALL p142_submit(VkQueue q,uint32_t n,const VkSubmitInfo *s,VkFence f){
    const VkResult r=atomic_load_explicit(&p142_n_submit,memory_order_relaxed)(q,n,s,f);
    if(!r&&atomic_load_explicit(&p142_armed,memory_order_acquire)&&q==p142.q){
        const uint32_t k=atomic_exchange(&p142_armed,0);
        if(k){const PFN_vkQueueSubmit go=(PFN_vkQueueSubmit)p142.get(p142.dev,"vkQueueSubmit");const VkSubmitInfo i={.sType=VK_STRUCTURE_TYPE_SUBMIT_INFO,.commandBufferCount=1,.pCommandBuffers=&p142.cb[k-1]};
            atomic_store(&p142_result,go(q,1,&i,p142.fence)?-1:1);}
    }
    return r;
}
static PFN_vkVoidFunction p142_route(const char *name,PFN_vkVoidFunction next){
    if(!name||!next||strcmp(name,"vkQueueSubmit"))return next;
    const char *e=getenv("MC7_FC_CLOCK");if(e&&!strcmp(e,"0"))return next;
    PFN_vkQueueSubmit was=NULL,f=(PFN_vkQueueSubmit)next;
    return atomic_compare_exchange_strong(&p142_n_submit,&was,f)||was==f?(PFN_vkVoidFunction)p142_submit:next;
}
#endif
