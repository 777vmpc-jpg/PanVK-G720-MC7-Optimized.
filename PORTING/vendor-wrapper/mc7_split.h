// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <sys/resource.h>
#include <time.h>
#include <stdint.h>
#include <stdatomic.h>
#include <string.h>
#if MC7_SPLIT == 1
#define SD_TAG "D1A"
#elif MC7_SPLIT == 2
#define SD_TAG "D1B"
#else
#error Select one diagnostic
#endif
// Cumulative, approximate snapshots across worker threads. No GPU commands,
// fence polling, mapped-data reads, per-call allocation or forced flushes.
typedef struct {
    const char *name;
    atomic_uint_fast64_t n, us, peak, units, slow, errors, timeout;
} sd_counter;
#define SD_R(op,...) static sd_counter sd_##op={.name=#op};
#define SD_V SD_R
#include "mc7_split_ops.inc"
#undef SD_R
#undef SD_V
static sd_counter sd_gap={.name="PresentGap"};
static sd_counter *const sd_list[]={
    &sd_gap,
#define SD_R(op,...) &sd_##op,
#define SD_V SD_R
#include "mc7_split_ops.inc"
#undef SD_R
#undef SD_V
};
static atomic_uint_fast64_t sd_due,sd_last,sd_alert;
static atomic_uint sd_reports;
static const char *sd_title(void){
    if(p1_title("/01003D100E9C6000"))return "W3";
    if(p1_title("/0100C49025D3E000"))return "FC27";
    if(p1_title("/010035F022078000"))return "SZ";
    return NULL;
}
static uint64_t sd_now(void){
    struct timespec t={0}; clock_gettime(CLOCK_MONOTONIC,&t);
    return (uint64_t)t.tv_sec*1000000u+t.tv_nsec/1000;
}
#define SD_READ(v) atomic_load_explicit(&(v),memory_order_relaxed)
#define SD_ADD(v,x) atomic_fetch_add_explicit(&(v),(x),memory_order_relaxed)
static void sd_count(sd_counter *s,uint64_t us,uint64_t units,VkResult r){
    SD_ADD(s->n,1);SD_ADD(s->us,us);SD_ADD(s->units,units);
    if(us>=16667)SD_ADD(s->slow,1);
    if(r<0)SD_ADD(s->errors,1);
    if(r==VK_TIMEOUT)SD_ADD(s->timeout,1);
    uint_fast64_t old=SD_READ(s->peak);
    while(us>old&&!atomic_compare_exchange_weak(&s->peak,&old,us)){}
}
#define SD_U(x) ((unsigned long long)(x))
static void sd_report(uint64_t now){
    uint_fast64_t due=SD_READ(sd_due);
    if(now<due||!atomic_compare_exchange_strong(&sd_due,&due,now+5000000))return;
    unsigned seq=SD_ADD(sd_reports,1);
    if(seq>=240)return;
    struct rusage ru={0};getrusage(RUSAGE_SELF,&ru);
    LOGI(SD_TAG " %s seq=%u mono_us=%llu cpu_us=%llu maxrss_kib=%ld majflt=%ld minflt=%ld voluntary=%ld involuntary=%ld totals=n/us/max_us/units/ge16667us/errors/timeouts",
         sd_title(),seq,SD_U(now),SD_U(((uint64_t)ru.ru_utime.tv_sec+ru.ru_stime.tv_sec)*1000000+ru.ru_utime.tv_usec+ru.ru_stime.tv_usec),
         ru.ru_maxrss,ru.ru_majflt,ru.ru_minflt,ru.ru_nvcsw,ru.ru_nivcsw);
    char buf[640];size_t used=0;
    for(size_t i=0;i<sizeof(sd_list)/sizeof(*sd_list);i++){
        sd_counter *s=sd_list[i];uint64_t n=SD_READ(s->n);if(!n)continue;
        if(used>sizeof(buf)-200){LOGI(SD_TAG " seq=%u%s",seq,buf);used=0;}
        int k=snprintf(buf+used,sizeof(buf)-used," %s=%llu/%llu/%llu/%llu/%llu/%llu/%llu",
          s->name,SD_U(n),SD_U(SD_READ(s->us)),SD_U(SD_READ(s->peak)),SD_U(SD_READ(s->units)),
          SD_U(SD_READ(s->slow)),SD_U(SD_READ(s->errors)),SD_U(SD_READ(s->timeout)));
        if(k>0&&(size_t)k<sizeof(buf)-used)used+=(size_t)k;
    }
    if(used)LOGI(SD_TAG " seq=%u%s",seq,buf);
}
static void sd_end(sd_counter *s,uint64_t start,uint64_t units,VkResult r){
    uint64_t now=sd_now(),dt=now-start;
    sd_count(s,dt,units,r);
    if(s==&sd_QueuePresentKHR){
        uint_fast64_t last=SD_READ(sd_last);
        while(now>last&&!atomic_compare_exchange_weak(&sd_last,&last,now)){}
        if(last&&now>last)sd_count(&sd_gap,now-last,1,VK_SUCCESS);
    }
    if((dt>=50000||r<0)&&SD_READ(sd_reports)<240){
        uint_fast64_t next=SD_READ(sd_alert);
        if(now>=next&&atomic_compare_exchange_strong(&sd_alert,&next,now+1000000))
            LOGI(SD_TAG " stall=%s mono_us=%llu elapsed_us=%llu units=%llu result=%d",s->name,SD_U(now),SD_U(dt),SD_U(units),(int)r);
    }
    sd_report(now);
}
// Hot recording calls: one sample per 128 calls per thread and opcode.
// Other calls are exact. Distinct forwarding slots for instance/device.
#define SD_IMPL(op,mask,units,params,args,ret,finish,slot) \
 static _Atomic(PFN_vk##op) sd_next_##op##slot; \
 static VKAPI_ATTR ret VKAPI_CALL sd_fn_##op##slot params { \
    PFN_vk##op fn=SD_READ(sd_next_##op##slot); \
    static _Thread_local unsigned cursor; \
    if((cursor++ & (mask))!=0){return fn args;} \
    uint64_t start=sd_now();uint64_t amount=(units);finish(op,args) }
#define SD_RESULT(op,args) VkResult result=fn args;sd_end(&sd_##op,start,amount,result);return result;
#define SD_VOID(op,args) fn args;sd_end(&sd_##op,start,amount,VK_SUCCESS);
#define SD_BOTH(op,m,u,p,a,t,f) SD_IMPL(op,m,u,p,a,t,f,D) SD_IMPL(op,m,u,p,a,t,f,I)
#define SD_R(op,m,u,p,a) SD_BOTH(op,m,u,p,a,VkResult,SD_RESULT)
#define SD_V(op,m,u,p,a) SD_BOTH(op,m,u,p,a,void,SD_VOID)
#include "mc7_split_ops.inc"
#undef SD_R
#undef SD_V
static PFN_vkVoidFunction sd_route(const char *name,PFN_vkVoidFunction real,bool device){
    if(!real||!name||!nx_compat_mode()||!sd_title())return real;
#define SD_SLOT(op,slot) do{ \
    PFN_vk##op expected=NULL; \
    if(!atomic_compare_exchange_strong(&sd_next_##op##slot,&expected,(PFN_vk##op)real)&&expected!=(PFN_vk##op)real)return real; \
    return (PFN_vkVoidFunction)sd_fn_##op##slot; }while(0)
#define SD_R(op,...) if(!strcmp(name,"vk" #op)){if(device)SD_SLOT(op,D);SD_SLOT(op,I);}
#define SD_V SD_R
#include "mc7_split_ops.inc"
#undef SD_R
#undef SD_V
    return real;
}
