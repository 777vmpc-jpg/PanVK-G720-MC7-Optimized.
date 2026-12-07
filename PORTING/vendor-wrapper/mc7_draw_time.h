/* SPDX-License-Identifier: GPL-3.0-or-later
 * P42 (118.40.78): what makes a draw slow on the Arm driver.
 *
 * FC 27's host logs (2026-12-05) put about 2 ms in each vkCmdDraw on this
 * driver (425 draws, 827 ms a frame, the encoder thread blocked some 3.6
 * times a draw; PanVK 0.01-0.2 ms a draw), Hogwarts 5.6 us. Each draw is
 * timed here, and filed under the state the host changed since the draw
 * before (pipeline, descriptor sets, emulated push descriptors, vertex
 * input, vertex buffers, push constants, index buffer). Every 10 s one line
 * gives the draws, their cost, the cost after each kind of change and of
 * the state calls themselves, so one run says which change the driver pays
 * for. Two clock reads a draw. MC7_DRAW_TIME=0 off.
 *
 * FC 27 also gets the host without dynamic vertex input by default
 * (MC7_DYN_VIN=1 gives it back): the host then puts the vertex layout in
 * its pipelines (made once, kept in its pipeline cache) instead of setting
 * it before 86 % of FC's draws. */
#pragma once
#define MC7_DRAW_TIME_H 1
#include <time.h>
enum { MC7_DT_PIPE=1, MC7_DT_SETS=2, MC7_DT_PUSH=4, MC7_DT_VIN=8, MC7_DT_VB=16, MC7_DT_PC=32, MC7_DT_IB=64, MC7_DT_KINDS=128 };
static _Thread_local unsigned mc7_dt_flags;
static atomic_uint_fast64_t mc7_dt_n[MC7_DT_KINDS],mc7_dt_ns[MC7_DT_KINDS];
static atomic_uint_fast64_t mc7_dt_slow,mc7_dt_max;
/* state calls themselves: 0 vertex input, 1 pipeline bind, 2 descriptor sets, 3 vertex buffers */
static atomic_uint_fast64_t mc7_dt_cn[4],mc7_dt_cns[4];
static _Atomic int64_t mc7_dt_next_ms;
/* 118.40.83: FC 27's crowd (its vertex shader e38404aa6d2bcaa9; mc7_uw.h marks
 * the pipelines): its draws and instances every 10 s, to see whether the
 * flicker is missing draws or missing instances. */
static _Thread_local bool mc7_dt_crowd;
static atomic_uint_fast64_t mc7_dt_crowd_n,mc7_dt_crowd_inst,mc7_dt_crowd_ind;
static atomic_bool mc7_dt_crowd_seen;
static int mc7_dt_on(void){
    static atomic_int on=-1;int v=atomic_load(&on);
    if(v>=0)return v;
    if(!nx_compat_mode())return 0;
    const char *e=getenv("MC7_DRAW_TIME");
    if(!e&&!getenv("DM_TEMP")&&!getenv("DM_BUILD_COMMIT"))return 0;
    v=!(e&&!strcmp(e,"0"));
    atomic_store(&on,v);
    LOGI("P42 draw timing by state change: %s (MC7_DRAW_TIME=0/1)",v?"on":"off");
    return v;
}
static inline uint64_t mc7_dt_now(void){
    struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);
    return (uint64_t)t.tv_sec*1000000000ull+(uint64_t)t.tv_nsec;
}
static void mc7_dt_report(void){
    uint64_t n[MC7_DT_KINDS],ns[MC7_DT_KINDS],tn=0,tns=0;
    for(int i=0;i<MC7_DT_KINDS;i++){n[i]=atomic_exchange(&mc7_dt_n[i],0);ns[i]=atomic_exchange(&mc7_dt_ns[i],0);tn+=n[i];tns+=ns[i];}
    uint64_t slow=atomic_exchange(&mc7_dt_slow,0),mx=atomic_exchange(&mc7_dt_max,0);
    if(!tn)return;
    static const char *nm[7]={"pipeline","sets","push","vertex input","vertex buffers","push constants","index buffer"};
    char b[900];int L=snprintf(b,sizeof(b),"P42 draws in 10 s: %llu, %.1f ms (%.1f us each), over 1 ms %llu, longest %.2f ms; after a change of:",
        (unsigned long long)tn,tns/1e6,tns/1e3/(double)tn,(unsigned long long)slow,mx/1e6);
    for(int k=0;k<7&&L>0&&L<(int)sizeof(b)-80;k++){
        uint64_t wn=0,wns=0;
        for(int i=0;i<MC7_DT_KINDS;i++)if(i&(1<<k)){wn+=n[i];wns+=ns[i];}
        if(wn)L+=snprintf(b+L,sizeof(b)-L," %s %llu x %.1f us;",nm[k],(unsigned long long)wn,wns/1e3/(double)wn);
    }
    if(L>0&&L<(int)sizeof(b)-60&&n[0])L+=snprintf(b+L,sizeof(b)-L," nothing %llu x %.1f us",(unsigned long long)n[0],ns[0]/1e3/(double)n[0]);
    LOGI("%s",b);
    if(atomic_load_explicit(&mc7_dt_crowd_seen,memory_order_relaxed)){
        uint64_t cn_=atomic_exchange(&mc7_dt_crowd_n,0),ci_=atomic_exchange(&mc7_dt_crowd_inst,0),cd_=atomic_exchange(&mc7_dt_crowd_ind,0);
        LOGI("P42 crowd in 10 s: %llu draws (%llu indirect), %llu instances in the direct ones",(unsigned long long)cn_,(unsigned long long)cd_,(unsigned long long)ci_);
    }
    static const char *cn[4]={"vkCmdSetVertexInputEXT","vkCmdBindPipeline","vkCmdBindDescriptorSets","vkCmdBindVertexBuffers"};
    L=snprintf(b,sizeof(b),"P42 state calls in 10 s:");
    for(int k=0;k<4;k++){uint64_t c=atomic_exchange(&mc7_dt_cn[k],0),s=atomic_exchange(&mc7_dt_cns[k],0);
        if(c&&L>0&&L<(int)sizeof(b)-80)L+=snprintf(b+L,sizeof(b)-L," %s %llu x %.1f us;",cn[k],(unsigned long long)c,s/1e3/(double)c);}
    LOGI("%s",b);
}
static inline void mc7_dt_done(uint64_t t0){
    uint64_t t1=mc7_dt_now(),d=t1-t0;unsigned f=mc7_dt_flags&(MC7_DT_KINDS-1);mc7_dt_flags=0;
    atomic_fetch_add_explicit(&mc7_dt_n[f],1,memory_order_relaxed);
    atomic_fetch_add_explicit(&mc7_dt_ns[f],d,memory_order_relaxed);
    if(d>1000000u)atomic_fetch_add_explicit(&mc7_dt_slow,1,memory_order_relaxed);
    uint64_t m=atomic_load_explicit(&mc7_dt_max,memory_order_relaxed);
    while(d>m&&!atomic_compare_exchange_weak_explicit(&mc7_dt_max,&m,d,memory_order_relaxed,memory_order_relaxed)){}
    int64_t ms=(int64_t)(t1/1000000u),due=atomic_load_explicit(&mc7_dt_next_ms,memory_order_relaxed);
    if(!due){atomic_compare_exchange_strong(&mc7_dt_next_ms,&due,ms+10000);return;}
    if(ms>=due&&atomic_compare_exchange_strong(&mc7_dt_next_ms,&due,ms+10000))mc7_dt_report();
}
static inline void mc7_dt_call(int k,uint64_t t0){
    atomic_fetch_add_explicit(&mc7_dt_cn[k],1,memory_order_relaxed);
    atomic_fetch_add_explicit(&mc7_dt_cns[k],mc7_dt_now()-t0,memory_order_relaxed);
}
static PFN_vkCmdDraw mc7_dt_draw_next;
static PFN_vkCmdDrawIndexed mc7_dt_drawi_next;
static PFN_vkCmdDrawIndirect mc7_dt_drawn_next;
static PFN_vkCmdDrawIndexedIndirect mc7_dt_drawin_next;
static PFN_vkCmdDrawIndirectCount mc7_dt_drawc_next;
static PFN_vkCmdDrawIndexedIndirectCount mc7_dt_drawic_next;
static PFN_vkCmdSetVertexInputEXT mc7_dt_vin_next;
static PFN_vkCmdBindVertexBuffers mc7_dt_vb_next;
static PFN_vkCmdBindVertexBuffers2 mc7_dt_vb2_next;
static PFN_vkCmdBindIndexBuffer mc7_dt_ib_next;
static inline void mc7_dt_crowd_note(uint32_t inst,bool indirect){
    if(!mc7_dt_crowd)return;
    atomic_fetch_add_explicit(&mc7_dt_crowd_n,1,memory_order_relaxed);
    if(indirect)atomic_fetch_add_explicit(&mc7_dt_crowd_ind,1,memory_order_relaxed);
    else atomic_fetch_add_explicit(&mc7_dt_crowd_inst,inst,memory_order_relaxed);
}
static VKAPI_ATTR void VKAPI_CALL mc7_dt_draw(VkCommandBuffer cb,uint32_t vc,uint32_t ic,uint32_t fv,uint32_t fi){
    uint64_t t=mc7_dt_now();mc7_dt_draw_next(cb,vc,ic,fv,fi);mc7_dt_crowd_note(ic,false);mc7_dt_done(t);}
static VKAPI_ATTR void VKAPI_CALL mc7_dt_drawi(VkCommandBuffer cb,uint32_t xc,uint32_t ic,uint32_t fx,int32_t vo,uint32_t fi){
    uint64_t t=mc7_dt_now();mc7_dt_drawi_next(cb,xc,ic,fx,vo,fi);mc7_dt_crowd_note(ic,false);mc7_dt_done(t);}
static VKAPI_ATTR void VKAPI_CALL mc7_dt_drawn(VkCommandBuffer cb,VkBuffer b,VkDeviceSize o,uint32_t n,uint32_t s){
    uint64_t t=mc7_dt_now();mc7_dt_drawn_next(cb,b,o,n,s);mc7_dt_crowd_note(0,true);mc7_dt_done(t);}
static VKAPI_ATTR void VKAPI_CALL mc7_dt_drawin(VkCommandBuffer cb,VkBuffer b,VkDeviceSize o,uint32_t n,uint32_t s){
    uint64_t t=mc7_dt_now();mc7_dt_drawin_next(cb,b,o,n,s);mc7_dt_crowd_note(0,true);mc7_dt_done(t);}
static VKAPI_ATTR void VKAPI_CALL mc7_dt_drawc(VkCommandBuffer cb,VkBuffer b,VkDeviceSize o,VkBuffer cbuf,VkDeviceSize co,uint32_t mx,uint32_t s){
    uint64_t t=mc7_dt_now();mc7_dt_drawc_next(cb,b,o,cbuf,co,mx,s);mc7_dt_done(t);}
static VKAPI_ATTR void VKAPI_CALL mc7_dt_drawic(VkCommandBuffer cb,VkBuffer b,VkDeviceSize o,VkBuffer cbuf,VkDeviceSize co,uint32_t mx,uint32_t s){
    uint64_t t=mc7_dt_now();mc7_dt_drawic_next(cb,b,o,cbuf,co,mx,s);mc7_dt_done(t);}
static VKAPI_ATTR void VKAPI_CALL mc7_dt_vin(VkCommandBuffer cb,uint32_t nb,const VkVertexInputBindingDescription2EXT *b,uint32_t na,const VkVertexInputAttributeDescription2EXT *a){
    uint64_t t=mc7_dt_now();mc7_dt_vin_next(cb,nb,b,na,a);mc7_dt_call(0,t);mc7_dt_flags|=MC7_DT_VIN;}
static VKAPI_ATTR void VKAPI_CALL mc7_dt_vb(VkCommandBuffer cb,uint32_t first,uint32_t n,const VkBuffer *b,const VkDeviceSize *o){
    uint64_t t=mc7_dt_now();mc7_dt_vb_next(cb,first,n,b,o);mc7_dt_call(3,t);mc7_dt_flags|=MC7_DT_VB;}
static VKAPI_ATTR void VKAPI_CALL mc7_dt_vb2(VkCommandBuffer cb,uint32_t first,uint32_t n,const VkBuffer *b,const VkDeviceSize *o,const VkDeviceSize *sz,const VkDeviceSize *st){
    uint64_t t=mc7_dt_now();mc7_dt_vb2_next(cb,first,n,b,o,sz,st);mc7_dt_call(3,t);mc7_dt_flags|=MC7_DT_VB;}
static VKAPI_ATTR void VKAPI_CALL mc7_dt_ib(VkCommandBuffer cb,VkBuffer b,VkDeviceSize o,VkIndexType it){
    mc7_dt_ib_next(cb,b,o,it);mc7_dt_flags|=MC7_DT_IB;}
/* The function to return for name: our timer in front of f, or f itself. */
static PFN_vkVoidFunction mc7_dt_wrap(const char *name,PFN_vkVoidFunction f){
    if(!f||!name||strncmp(name,"vkCmd",5)||mc7_dt_on()<=0)return f;
#define DTW(n,var,type,w) if(!strcmp(name,n)){var=(type)f;return (PFN_vkVoidFunction)w;}
    DTW("vkCmdDraw",mc7_dt_draw_next,PFN_vkCmdDraw,mc7_dt_draw)
    DTW("vkCmdDrawIndexed",mc7_dt_drawi_next,PFN_vkCmdDrawIndexed,mc7_dt_drawi)
    DTW("vkCmdDrawIndirect",mc7_dt_drawn_next,PFN_vkCmdDrawIndirect,mc7_dt_drawn)
    DTW("vkCmdDrawIndexedIndirect",mc7_dt_drawin_next,PFN_vkCmdDrawIndexedIndirect,mc7_dt_drawin)
    DTW("vkCmdDrawIndirectCount",mc7_dt_drawc_next,PFN_vkCmdDrawIndirectCount,mc7_dt_drawc)
    DTW("vkCmdDrawIndirectCountKHR",mc7_dt_drawc_next,PFN_vkCmdDrawIndirectCount,mc7_dt_drawc)
    DTW("vkCmdDrawIndexedIndirectCount",mc7_dt_drawic_next,PFN_vkCmdDrawIndexedIndirectCount,mc7_dt_drawic)
    DTW("vkCmdDrawIndexedIndirectCountKHR",mc7_dt_drawic_next,PFN_vkCmdDrawIndexedIndirectCount,mc7_dt_drawic)
    DTW("vkCmdSetVertexInputEXT",mc7_dt_vin_next,PFN_vkCmdSetVertexInputEXT,mc7_dt_vin)
    DTW("vkCmdBindVertexBuffers",mc7_dt_vb_next,PFN_vkCmdBindVertexBuffers,mc7_dt_vb)
    DTW("vkCmdBindVertexBuffers2",mc7_dt_vb2_next,PFN_vkCmdBindVertexBuffers2,mc7_dt_vb2)
    DTW("vkCmdBindVertexBuffers2EXT",mc7_dt_vb2_next,PFN_vkCmdBindVertexBuffers2,mc7_dt_vb2)
    DTW("vkCmdBindIndexBuffer",mc7_dt_ib_next,PFN_vkCmdBindIndexBuffer,mc7_dt_ib)
#undef DTW
    return f;
}
/* FC 27 without dynamic vertex input (see above). Decided at the host's
 * feature query; the host keeps what it saw for the device's life. */
static bool mc7_fc_static_vin(void){
    static atomic_int on=-1;int v=atomic_load(&on);
    if(v>=0)return v;
    if(!nx_compat_mode())return false;
    const char *e=getenv("MC7_DYN_VIN"),*b=getenv("DM_BUILD_COMMIT");
    if(!e&&!b&&!getenv("DM_TEMP"))return false;
    v=!(e&&!strcmp(e,"1"))&&p40_fc_etc_host(b);
    atomic_store(&on,v);
    if(v)LOGI("P42 FC 27: dynamic vertex input not offered to the host (vertex layouts in its pipelines; MC7_DYN_VIN=1 gives it back)");
    return v;
}
static void mc7_fc_vin_features(VkPhysicalDeviceFeatures2 *f){
    if(!f||!mc7_fc_static_vin())return;
    for(VkBaseOutStructure *p=(VkBaseOutStructure *)f->pNext;p;p=p->pNext)
        if(p->sType==VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VERTEX_INPUT_DYNAMIC_STATE_FEATURES_EXT)
            ((VkPhysicalDeviceVertexInputDynamicStateFeaturesEXT *)p)->vertexInputDynamicState=VK_FALSE;
}
