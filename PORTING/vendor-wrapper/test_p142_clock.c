/* SPDX-License-Identifier: GPL-3.0-or-later
 * Test of mc7_p142_clock.h (118.40.209) on a real Vulkan implementation (lavapipe in CI): its thread measures behind another thread's submissions and lets go of
 * everything; the request is made in its turns only, goes on when the clock was higher with it and not when it was not; a device that goes away in the middle takes it
 * along; without submissions, without the request, or with a report the phone does not have nothing waits. argv: way 0..4. */
#define _GNU_SOURCE
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <vulkan/vulkan.h>
#define CK(x) do{VkResult r_=(x);if(r_){printf("FAIL %s = %d (line %d)\n",#x,r_,__LINE__);exit(1);}}while(0)
#define CHECK(x) do{if(!(x)){printf("FAIL %s (line %d)\n",#x,__LINE__);exit(1);}}while(0)
static int stopped;static unsigned lines,clocks,with_more,memories;static char last_line[400],middle[400];
static void LOGI(const char *f,...){va_list a;va_start(a,f);vsnprintf(last_line,sizeof last_line,f,a);va_end(a);lines++;if(getenv("T_LOG"))puts(last_line);
    if(!strncmp(last_line,"P142 GPU clock ",15)&&strstr(last_line," MHz")){clocks++;with_more+=strstr(last_line,"asked for more")!=NULL;memories+=strstr(last_line,"memory")!=NULL;}
    stopped+=strstr(last_line,"no longer higher")!=NULL;
    if(strstr(last_line,"without asking")||strstr(last_line,"in the middle of"))strcpy(middle,last_line);}
static int way,asked,reported,closed;static bool have;
static void *t_manager(void){return &asked;}static void *t_create(void *m,const int32_t *t,size_t n,int64_t ns){CHECK(m==&asked&&n==1&&*t>0&&ns==16666667);return &closed;}
static int t_more(void *s,bool cpu,bool gpu,const char *n){CHECK(s==&closed&&!closed&&!cpu&&gpu&&n);asked++;return 0;}
static int t_report(void *s,void *w){CHECK(s==&closed&&w==&reported);reported++;return 0;}static void t_set(void *w,int64_t v){CHECK(w==&reported&&v>0);}static void *t_work(void){return &reported;}static void t_close(void *s){CHECK(s==&closed);closed++;}
static void *t_sym(void *l,const char *n){(void)l;
    if(way==2)return NULL;
    if(!strcmp(n,"APerformanceHint_getManager"))return (void *)t_manager;if(!strcmp(n,"APerformanceHint_createSession"))return (void *)t_create;if(!strcmp(n,"APerformanceHint_notifyWorkloadIncrease"))return (void *)t_more;
    if(!strcmp(n,"APerformanceHint_closeSession"))return (void *)t_close;if(way==3)return NULL;
    if(!strcmp(n,"APerformanceHint_reportActualWorkDuration2"))return (void *)t_report;if(!strcmp(n,"AWorkDuration_create"))return (void *)t_work;return strncmp(n,"AWorkDuration_set",17)?NULL:(void *)t_set;}
#define P142_SYM(l,n) t_sym(l,n)
#define P142_LIB() ((void *)&have)
#define P142_SECOND 20000u
#define P142_TEST
#include "mc7_p142_clock.h"
int main(int argc,char **argv){
    way=argc>1?atoi(argv[1]):0;
    { const double a[]={600,610,590},b[]={640,650,630},c[]={610,600,620};CHECK(p142_better(a,3,b,3)&&!p142_better(a,3,c,3)&&!p142_better(b,3,a,3)&&!p142_better(a,2,b,3)&&!p142_better(a,3,b,2));
      const double d[]={600,600,1300,610},e[]={1300,1290,1310,600};CHECK(p142_middle(d,4)==605&&p142_better(d,4,e,4)); }
    { uint32_t on=0;for(uint32_t w=0;w<P142_WINDOWS;w++)on+=p142_turn(w);CHECK(on*2==P142_WINDOWS&&!p142_turn(0)&&p142_turn(1)&&p142_turn(2)&&!p142_turn(3)&&!p142_turn(4)); }
    { /* 1300 MHz on seven cores, 100 us of start-up in each */
      const double per=P142_THREADS*P142_CYCLES/P142_CORES/1300e6*1e9;const uint64_t t[4]={5000,5000+(uint64_t)(100000+per*P142_A+.5),0,0};uint64_t u[4]={t[0],t[1],t[1]+(uint64_t)(100000+per*P142_B+.5),0};
      const double m=p142_mhz(u,1);CHECK(m>1290&&m<1310);u[2]=u[1];CHECK(p142_mhz(u,1)==0); }
    if(way==4)setenv("MC7_FC_BOOST","0",1);
    VkInstance in;const VkApplicationInfo ai={.sType=VK_STRUCTURE_TYPE_APPLICATION_INFO,.apiVersion=VK_API_VERSION_1_1};const VkInstanceCreateInfo ic={.sType=VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,.pApplicationInfo=&ai};CK(vkCreateInstance(&ic,NULL,&in));
    uint32_t n=1;VkPhysicalDevice pd;{VkResult r=vkEnumeratePhysicalDevices(in,&n,&pd);CHECK((!r||r==VK_INCOMPLETE)&&n);}
    VkPhysicalDeviceProperties pp;vkGetPhysicalDeviceProperties(pd,&pp);VkPhysicalDeviceMemoryProperties mp;vkGetPhysicalDeviceMemoryProperties(pd,&mp);
    const float one=1;const VkDeviceQueueCreateInfo qi={.sType=VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,.queueCount=1,.pQueuePriorities=&one};const VkDeviceCreateInfo di={.sType=VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,.queueCreateInfoCount=1,.pQueueCreateInfos=&qi};
    VkDevice dev;CK(vkCreateDevice(pd,&di,NULL,&dev));VkQueue q;vkGetDeviceQueue(dev,0,0,&q);
    CHECK(p142_route("vkQueueSubmit",NULL)==NULL&&p142_route("vkCmdDraw",(PFN_vkVoidFunction)vkCmdDraw)==(PFN_vkVoidFunction)vkCmdDraw);
    PFN_vkQueueSubmit submit=(PFN_vkQueueSubmit)p142_route("vkQueueSubmit",vkGetDeviceProcAddr(dev,"vkQueueSubmit"));CHECK(submit==p142_submit);
    p142_start(dev,0,pp.limits.timestampPeriod,&mp,vkGetDeviceProcAddr);p142_start(dev,0,1,&mp,vkGetDeviceProcAddr);
    VkFence f;const VkFenceCreateInfo fc={.sType=VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};CK(vkCreateFence(dev,&fc,NULL,&f));
    unsigned subs=0;const time_t t0=time(NULL);
    while(!p142.gone&&time(NULL)-t0<60){
        if(way==1&&lines>=5)break;                                     /* the device goes in the middle */
        CK(submit(q,0,NULL,f));CK(vkWaitForFences(dev,1,&f,1,~0ull));CK(vkResetFences(dev,1,&f));subs++;usleep(500);
    }
    CK(vkDeviceWaitIdle(dev));p142_stop(dev);CHECK(p142.gone&&!p142.pipe&&!p142.pool&&!p142.big&&!p142.small);vkDestroyFence(dev,f,NULL);vkDestroyDevice(dev,NULL);
    usleep(300000);
    if(way==1)CHECK(clocks>=3);
    else{
        CHECK(clocks>=18&&clocks<=22&&memories>=2&&memories<=3&&*middle);
        if(way==2||way==4)CHECK(!asked&&!with_more&&strstr(middle,"in the middle of"));
        else{CHECK(asked>=12&&with_more>=5&&strstr(middle,"last answer 0"));const bool kept=strstr(middle,"goes on asking")!=NULL;CHECK((kept||closed)&&closed<=1&&kept==(asked>12)&&(way==3)==!reported);if(kept)CHECK(closed==stopped);}
    }
    vkDestroyInstance(in,NULL);
    printf("P142 PASS way %d: %u submissions, %u lines, %u clocks (%u asked for more, %u with memory), %d requests; %s\n",way,subs,lines,clocks,with_more,memories,asked,middle);return 0;
}
