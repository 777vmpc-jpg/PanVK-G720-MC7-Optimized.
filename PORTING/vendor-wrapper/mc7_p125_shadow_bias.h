/* SPDX-License-Identifier: GPL-3.0-or-later */
/* P125 (118.40.200): FC 27's shadow map a little further from what casts it.
 *
 * In goal replays the shirts turned from the sun carry parallel diagonal stripes (video of the 199 run at 235 to 240 s, weaker in those of 190 and 191): the cloth shades
 * itself, because one texel of the 1024 x 1024 map covers more depth on a slanted surface than the game's own bias allows for. The host hands the game's bias on
 * unchanged (vkCmdSetDepthBias: units, clamp, factor). In passes with no colour target, a 16-bit depth target and an area of 1024 x 1024 this adds to it, in the
 * direction the game's bias has or, without one, away from the light as the value the pass is cleared to tells: 2 of slope, 2 units (1/32768 of the range).
 * Every other pass gets the bias the host set. MC7_FC_SHADOW_BIAS=<slope in percent, 25 to 800>, 200 unless set; 0 off. The log has the game's own values once. */
#pragma once
#include <vulkan/vulkan.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#ifndef P125_LOG
#define P125_LOG LOGI
#endif
enum { P125_SLOPE=200,P125_UNITS=2,P125_SIDE=1024,P125_RPS=64 };
static inline uint32_t p125_percent(const char *s){
    if(!s||!*s)return P125_SLOPE;
    char *end;const long v=strtol(s,&end,10);
    return *end||v<0?P125_SLOPE:!v?0u:v<25?25u:v>800?800u:(uint32_t)v;
}
static _Atomic(PFN_vkCreateRenderPass) p125_n_crp;static _Atomic(PFN_vkCmdBeginRenderPass) p125_n_brp;static _Atomic(PFN_vkCmdEndRenderPass) p125_n_erp;
static _Atomic(PFN_vkCmdSetDepthBias) p125_n_db;static _Atomic(PFN_vkCmdSetDepthBiasEnable) p125_n_dbe;
static _Atomic(uint64_t) p125_rps[P125_RPS];static atomic_bool p125_clears[P125_RPS];static atomic_uint p125_nrps,p125_passes;static atomic_uint p125_said;
/* What the host set last on this thread's command buffer. Between two uses of one the values may be old: the host sets its own again before the first draw of each. */
static _Thread_local struct { VkCommandBuffer cb;float units,clamp,slope;VkBool32 on;bool have,have_on,in;float away; } p125;
static uint32_t p125_slope(void){static atomic_int v=-1;int k=atomic_load_explicit(&v,memory_order_relaxed);if(k<0){k=(int)p125_percent(getenv("MC7_FC_SHADOW_BIAS"));atomic_store_explicit(&v,k,memory_order_relaxed);}return (uint32_t)k;}
/* A pass of depth alone, 16 bits of it */
static bool p125_shadow_pass(const VkRenderPassCreateInfo *c){
    if(!c||c->subpassCount!=1||c->attachmentCount!=1||c->pAttachments[0].format!=VK_FORMAT_D16_UNORM)return false;
    const VkSubpassDescription *s=&c->pSubpasses[0];
    if(!s->pDepthStencilAttachment||s->pDepthStencilAttachment->attachment)return false;
    for(uint32_t i=0;i<s->colorAttachmentCount;i++)if(s->pColorAttachments[i].attachment!=VK_ATTACHMENT_UNUSED)return false;
    return true;
}
static void p125_of(VkCommandBuffer cb){if(p125.cb!=cb){memset(&p125,0,sizeof p125);p125.cb=cb;}}
static void p125_give(VkCommandBuffer cb){                                  /* inside a shadow pass: what the host set, and more */
    const bool on=p125.have_on&&p125.on&&p125.have;const float u=on?p125.units:0,s=on?p125.slope:0;
    const float way=s>0?1.0f:s<0?-1.0f:u>0?1.0f:u<0?-1.0f:p125.away;
    atomic_load_explicit(&p125_n_dbe,memory_order_relaxed)(cb,VK_TRUE);
    atomic_load_explicit(&p125_n_db,memory_order_relaxed)(cb,u+way*P125_UNITS,on?p125.clamp:0,s+way*(float)p125_slope()/100.0f);
}
static void p125_enter(VkCommandBuffer cb,const VkRect2D *a,bool clears,float to){
    if(a->extent.width!=P125_SIDE||a->extent.height!=P125_SIDE)return;
    if(!atomic_load_explicit(&p125_n_db,memory_order_relaxed)||!atomic_load_explicit(&p125_n_dbe,memory_order_relaxed))return;
    static _Atomic int last=1;                                             /* (a pass that goes on with what is there: the way of the last cleared one) */
    if(clears)atomic_store_explicit(&last,to<.5f?-1:1,memory_order_relaxed);
    p125_of(cb);p125.in=true;p125.away=(float)atomic_load_explicit(&last,memory_order_relaxed);p125_give(cb);
    atomic_fetch_add_explicit(&p125_passes,1,memory_order_relaxed);
}
static void p125_leave(VkCommandBuffer cb){                                 /* the next pass gets what the host believes is set */
    if(p125.cb!=cb||!p125.in)return;
    p125.in=false;
    if(p125.have_on)atomic_load_explicit(&p125_n_dbe,memory_order_relaxed)(cb,p125.on);
    if(p125.have)atomic_load_explicit(&p125_n_db,memory_order_relaxed)(cb,p125.units,p125.clamp,p125.slope);
}
static VKAPI_ATTR VkResult VKAPI_CALL p125_create_rp(VkDevice d,const VkRenderPassCreateInfo *c,const VkAllocationCallbacks *a,VkRenderPass *out){
    const VkResult r=atomic_load_explicit(&p125_n_crp,memory_order_relaxed)(d,c,a,out);
    if(r==VK_SUCCESS&&p125_shadow_pass(c)){                                  /* (the host keeps its passes to the end) */
        const unsigned k=atomic_fetch_add(&p125_nrps,1);if(k<P125_RPS){atomic_store(&p125_clears[k],c->pAttachments[0].loadOp==VK_ATTACHMENT_LOAD_OP_CLEAR);atomic_store(&p125_rps[k],(uint64_t)(uintptr_t)*out);}
    }
    return r;
}
static int p125_known(VkRenderPass rp){                                    /* 0 not one, 1 goes on with what is there, 2 clears */
    unsigned n=atomic_load_explicit(&p125_nrps,memory_order_relaxed);if(n>P125_RPS)n=P125_RPS;
    for(unsigned i=0;i<n;i++)if(atomic_load_explicit(&p125_rps[i],memory_order_relaxed)==(uint64_t)(uintptr_t)rp)return atomic_load(&p125_clears[i])?2:1;
    return 0;
}
static VKAPI_ATTR void VKAPI_CALL p125_begin_rp(VkCommandBuffer cb,const VkRenderPassBeginInfo *b,VkSubpassContents s){
    atomic_load_explicit(&p125_n_brp,memory_order_relaxed)(cb,b,s);
    const int k=s==VK_SUBPASS_CONTENTS_INLINE?p125_known(b->renderPass):0;
    if(k)p125_enter(cb,&b->renderArea,k==2&&b->clearValueCount,b->clearValueCount?b->pClearValues[0].depthStencil.depth:1);
}
static VKAPI_ATTR void VKAPI_CALL p125_end_rp(VkCommandBuffer cb){atomic_load_explicit(&p125_n_erp,memory_order_relaxed)(cb);p125_leave(cb);}
static VKAPI_ATTR void VKAPI_CALL p125_set(VkCommandBuffer cb,float units,float clamp,float slope){
    p125_of(cb);p125.units=units;p125.clamp=clamp;p125.slope=slope;p125.have=true;
    if(!p125.in){atomic_load_explicit(&p125_n_db,memory_order_relaxed)(cb,units,clamp,slope);return;}
    if(atomic_load_explicit(&p125_said,memory_order_relaxed)<6&&atomic_fetch_add(&p125_said,1)<6)
        P125_LOG("P125 shadow map: the game's bias is %s, units %g, clamp %g, slope %g; cleared to %s; %.2f more slope",p125.have_on&&p125.on?"on":"off",units,clamp,slope,p125.away<0?"0":"1",p125_slope()/100.0);
    p125_give(cb);
}
static VKAPI_ATTR void VKAPI_CALL p125_set_on(VkCommandBuffer cb,VkBool32 on){
    p125_of(cb);p125.on=on;p125.have_on=true;
    if(p125.in)p125_give(cb);else atomic_load_explicit(&p125_n_dbe,memory_order_relaxed)(cb,on);
}
/* fc: only for that title. A second device keeps its own entry points, as P77. */
static PFN_vkVoidFunction p125_route(const char *name,PFN_vkVoidFunction next,bool fc){
    if(!name||!next||!fc||!p125_slope())return next;
#define P125_R(n,slot,mine) if(!strcmp(name,#n)){PFN_##n f=NULL,t=(PFN_##n)next;return atomic_compare_exchange_strong(&slot,&f,t)||f==t?(PFN_vkVoidFunction)mine:next;}
    P125_R(vkCreateRenderPass,p125_n_crp,p125_create_rp) P125_R(vkCmdBeginRenderPass,p125_n_brp,p125_begin_rp) P125_R(vkCmdEndRenderPass,p125_n_erp,p125_end_rp)
    P125_R(vkCmdSetDepthBias,p125_n_db,p125_set) P125_R(vkCmdSetDepthBiasEnable,p125_n_dbe,p125_set_on)
#undef P125_R
    return next;
}
