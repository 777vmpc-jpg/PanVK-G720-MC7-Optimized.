/* SPDX-License-Identifier: GPL-3.0-or-later
 * P81 (118.40.134): slow calls on the command path, FC 27 and Sparking! ZERO (MC7_SLOW_CMDS=0 off).
 *
 * The 118.40.133 log has 583 long frames in 58 s; the host says "replay recording 427 ms (its CPU 421)" at the start of the match loading with
 * no pipeline, upload, image or page fault to blame, and 300-430 ms of "GPU fences" with the GPU busy 11-21 ms. P57 times the image / memory path;
 * nothing times the calls the replay thread makes to record and submit a frame, and the crowd's mirror (P47, build 114's code, not to be touched)
 * runs inside some of them. This wraps those entry points from the outside, under every other hook, and logs a call of 20 ms or more with its thread
 * and its arguments, and every 30 s the calls and the time per entry point. Behaviour is unchanged. Two clock reads and four atomic adds a call;
 * the entry points are the ones called a few thousand times a second at most (not draws, not descriptor writes). */
#pragma once
#include <stdarg.h>

enum { P81_SUBMIT, P81_SUBMIT2, P81_END_CB, P81_COPY_B, P81_COPY_B2I, P81_BEGIN_RP, P81_BEGIN_RENDERING, P81_PRESENT, P81_N };
static const char *const p81_names[P81_N]={"vkQueueSubmit","vkQueueSubmit2","vkEndCommandBuffer","vkCmdCopyBuffer","vkCmdCopyBufferToImage",
    "vkCmdBeginRenderPass","vkCmdBeginRendering","vkQueuePresentKHR"};
static atomic_uint_fast64_t p81_calls[P81_N],p81_us[P81_N],p81_slow[P81_N],p81_max[P81_N];
static atomic_uint_fast64_t p81_last_summary,p81_logged;
static _Atomic(PFN_vkQueueSubmit) p81_n_submit;
static _Atomic(PFN_vkQueueSubmit2) p81_n_submit2;
static _Atomic(PFN_vkEndCommandBuffer) p81_n_end_cb;
static _Atomic(PFN_vkCmdCopyBuffer) p81_n_copy_b;
static _Atomic(PFN_vkCmdCopyBufferToImage) p81_n_copy_b2i;
static _Atomic(PFN_vkCmdBeginRenderPass) p81_n_begin_rp;
static _Atomic(PFN_vkCmdBeginRendering) p81_n_begin_rendering;
static _Atomic(PFN_vkQueuePresentKHR) p81_n_present;

static bool p81_on(void){
    static atomic_int on=-1;
    int o=atomic_load_explicit(&on,memory_order_relaxed);
    if(o<0){
        if(!getenv("DM_TEMP"))return false;                      /* asked again once the title is known */
        const char *e=getenv("MC7_SLOW_CMDS"),*build=getenv("DM_BUILD_COMMIT");
        const bool db=mc7_db114();
        if(db&&!e&&(!build||!*build))return false; /* readiness is not gameplay */
        const bool quiet=db&&p1_host_0221(build);
        o=nx_compat_mode()&&(p1_title("/0100C49025D3E000")||db)&&
            (e?strcmp(e,"0")!=0:!quiet);
        atomic_store_explicit(&on,o,memory_order_relaxed);
        LOGI("P81 slow command-path call log: %s (calls of 20 ms or more, a summary every 30 s; MC7_SLOW_CMDS=0 off)",o?"on":"off");
    }
    return o!=0;
}
static uint64_t p81_start(void){return r101_now_us();}
static void p81_summary(uint64_t now){
    uint64_t last=atomic_load_explicit(&p81_last_summary,memory_order_relaxed);
    if(!last){atomic_compare_exchange_strong(&p81_last_summary,&last,now);return;}
    if(now-last<30000000u||!atomic_compare_exchange_strong(&p81_last_summary,&last,now))return;
    char line[700];size_t n=0;
    for(int i=0;i<P81_N&&n<sizeof(line);i++){
        uint64_t c=atomic_load_explicit(&p81_calls[i],memory_order_relaxed);
        if(!c)continue;
        int w=snprintf(line+n,sizeof(line)-n,"%s%s %llu calls %.1f ms (max %.1f, %llu slow)",n?"; ":"",p81_names[i],
            (unsigned long long)c,atomic_load_explicit(&p81_us[i],memory_order_relaxed)/1000.0,
            atomic_load_explicit(&p81_max[i],memory_order_relaxed)/1000.0,
            (unsigned long long)atomic_load_explicit(&p81_slow[i],memory_order_relaxed));
        if(w<0||(size_t)w>=sizeof(line)-n)break;
        n+=(size_t)w;
    }
    if(n)LOGI("P81 command-path call time since start: %s",line);
}
static void p81_end(int which,uint64_t t0,const char *fmt,...){
    uint64_t now=r101_now_us();
    if(now<t0)return;
    uint64_t dt=now-t0;
    atomic_fetch_add_explicit(&p81_calls[which],1,memory_order_relaxed);
    atomic_fetch_add_explicit(&p81_us[which],dt,memory_order_relaxed);
    uint64_t m=atomic_load_explicit(&p81_max[which],memory_order_relaxed);
    while(dt>m&&!atomic_compare_exchange_weak_explicit(&p81_max[which],&m,dt,memory_order_relaxed,memory_order_relaxed)){}
    if(dt>=20000){
        atomic_fetch_add_explicit(&p81_slow[which],1,memory_order_relaxed);
        if(atomic_fetch_add_explicit(&p81_logged,1,memory_order_relaxed)<300){
            char detail[200]="";
            va_list ap;va_start(ap,fmt);vsnprintf(detail,sizeof(detail),fmt,ap);va_end(ap);
            LOGI("P81 slow call: %s %.1f ms on tid %ld (%s)",p81_names[which],dt/1000.0,(long)gettid(),detail);
        }
    }
    p81_summary(now);
}
static VKAPI_ATTR VkResult VKAPI_CALL p81_submit(VkQueue q,uint32_t n,const VkSubmitInfo *si,VkFence f){
    PFN_vkQueueSubmit fn=atomic_load_explicit(&p81_n_submit,memory_order_acquire);
    if(!fn)return VK_ERROR_INITIALIZATION_FAILED;
    uint64_t t0=p81_start();
    VkResult r=fn(q,n,si,f);
    p81_end(P81_SUBMIT,t0,"%u submits, first with %u command buffers, result %d",n,n&&si?si[0].commandBufferCount:0u,(int)r);
    return r;
}
static VKAPI_ATTR VkResult VKAPI_CALL p81_submit2(VkQueue q,uint32_t n,const VkSubmitInfo2 *si,VkFence f){
    PFN_vkQueueSubmit2 fn=atomic_load_explicit(&p81_n_submit2,memory_order_acquire);
    if(!fn)return VK_ERROR_INITIALIZATION_FAILED;
    uint64_t t0=p81_start();
    VkResult r=fn(q,n,si,f);
    p81_end(P81_SUBMIT2,t0,"%u submits, first with %u command buffers, result %d",n,n&&si?si[0].commandBufferInfoCount:0u,(int)r);
    return r;
}
static VKAPI_ATTR VkResult VKAPI_CALL p81_end_cb(VkCommandBuffer cb){
    PFN_vkEndCommandBuffer fn=atomic_load_explicit(&p81_n_end_cb,memory_order_acquire);
    if(!fn)return VK_ERROR_INITIALIZATION_FAILED;
    uint64_t t0=p81_start();
    VkResult r=fn(cb);
    p81_end(P81_END_CB,t0,"result %d",(int)r);
    return r;
}
static VKAPI_ATTR void VKAPI_CALL p81_copy_b(VkCommandBuffer cb,VkBuffer src,VkBuffer dst,uint32_t n,const VkBufferCopy *regions){
    PFN_vkCmdCopyBuffer fn=atomic_load_explicit(&p81_n_copy_b,memory_order_acquire);
    if(!fn)return;
    uint64_t t0=p81_start();
    fn(cb,src,dst,n,regions);
    p81_end(P81_COPY_B,t0,"%u regions, first %llu bytes",n,n&&regions?(unsigned long long)regions[0].size:0ull);
}
static VKAPI_ATTR void VKAPI_CALL p81_copy_b2i(VkCommandBuffer cb,VkBuffer src,VkImage img,VkImageLayout layout,uint32_t n,const VkBufferImageCopy *regions){
    PFN_vkCmdCopyBufferToImage fn=atomic_load_explicit(&p81_n_copy_b2i,memory_order_acquire);
    if(!fn)return;
    uint64_t t0=p81_start();
    fn(cb,src,img,layout,n,regions);
    p81_end(P81_COPY_B2I,t0,"%u regions, first %ux%u",n,n&&regions?regions[0].imageExtent.width:0u,n&&regions?regions[0].imageExtent.height:0u);
}
static VKAPI_ATTR void VKAPI_CALL p81_begin_rp(VkCommandBuffer cb,const VkRenderPassBeginInfo *bi,VkSubpassContents c){
    PFN_vkCmdBeginRenderPass fn=atomic_load_explicit(&p81_n_begin_rp,memory_order_acquire);
    if(!fn)return;
    uint64_t t0=p81_start();
    fn(cb,bi,c);
    p81_end(P81_BEGIN_RP,t0,"%ux%u",bi?bi->renderArea.extent.width:0u,bi?bi->renderArea.extent.height:0u);
}
static VKAPI_ATTR void VKAPI_CALL p81_begin_rendering(VkCommandBuffer cb,const VkRenderingInfo *ri){
    PFN_vkCmdBeginRendering fn=atomic_load_explicit(&p81_n_begin_rendering,memory_order_acquire);
    if(!fn)return;
    uint64_t t0=p81_start();
    fn(cb,ri);
    p81_end(P81_BEGIN_RENDERING,t0,"%ux%u, %u colour attachments",ri?ri->renderArea.extent.width:0u,ri?ri->renderArea.extent.height:0u,ri?ri->colorAttachmentCount:0u);
}
static VKAPI_ATTR VkResult VKAPI_CALL p81_present(VkQueue q,const VkPresentInfoKHR *pi){
    PFN_vkQueuePresentKHR fn=atomic_load_explicit(&p81_n_present,memory_order_acquire);
    if(!fn)return VK_ERROR_INITIALIZATION_FAILED;
    uint64_t t0=p81_start();
    VkResult r=fn(q,pi);
    p81_end(P81_PRESENT,t0,"result %d",(int)r);
    return r;
}
/* the first native pointer seen for an entry point wins (command buffers routed for the first device keep their ABI, as P77) */
#define P81_ROUTE(slot,type,wrapper) do{ type f_=NULL,t_=(type)next; \
    if(atomic_compare_exchange_strong(&(slot),&f_,t_)||f_==t_)return (PFN_vkVoidFunction)(wrapper); return next; }while(0)
static PFN_vkVoidFunction p81_route(const char *name,PFN_vkVoidFunction next){
    if(!name||!next||!p81_on())return next;
    if(!strcmp(name,"vkQueueSubmit"))P81_ROUTE(p81_n_submit,PFN_vkQueueSubmit,p81_submit);
    if(!strcmp(name,"vkQueueSubmit2")||!strcmp(name,"vkQueueSubmit2KHR"))P81_ROUTE(p81_n_submit2,PFN_vkQueueSubmit2,p81_submit2);
    if(!strcmp(name,"vkEndCommandBuffer"))P81_ROUTE(p81_n_end_cb,PFN_vkEndCommandBuffer,p81_end_cb);
    if(!strcmp(name,"vkCmdCopyBuffer"))P81_ROUTE(p81_n_copy_b,PFN_vkCmdCopyBuffer,p81_copy_b);
    if(!strcmp(name,"vkCmdCopyBufferToImage"))P81_ROUTE(p81_n_copy_b2i,PFN_vkCmdCopyBufferToImage,p81_copy_b2i);
    if(!strcmp(name,"vkCmdBeginRenderPass"))P81_ROUTE(p81_n_begin_rp,PFN_vkCmdBeginRenderPass,p81_begin_rp);
    if(!strcmp(name,"vkCmdBeginRendering")||!strcmp(name,"vkCmdBeginRenderingKHR"))P81_ROUTE(p81_n_begin_rendering,PFN_vkCmdBeginRendering,p81_begin_rendering);
    if(!strcmp(name,"vkQueuePresentKHR"))P81_ROUTE(p81_n_present,PFN_vkQueuePresentKHR,p81_present);
    return next;
}
