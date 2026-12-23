/* SPDX-License-Identifier: GPL-3.0-or-later
 * P100 (118.40.178): FC 27's menu backgrounds over the whole 20:9 frame.
 *
 * mc7_p100_mark.h tells which vertex shaders draw them. In a pipeline with a D32S8
 * depth buffer (the front end; the match has D32):
 *  - the photo (a quad, slightly tilted: sides at 0.795 w at the frame's top, 0.81 w
 *    at its bottom) gets its corners stretched by 1.29 across (mc7_p100_quad), a
 *    quad that already covers the frame is left alone;
 *  - the green room (a 108 vertex mesh, and the same mesh in the depth prepass) gets
 *    a twin pipeline with every x stretched by 1.29, bound only for draws of at most
 *    P100_MESH_MAX vertices: players and props share the shaders but have thousands.
 * Players, text and panels keep their shape and place. MC7_FC_MENU_FILL3=0 off. */
#pragma once
#include <pthread.h>
#include <stdatomic.h>
#include "mc7_fc_bg_fill.h"
#include "mc7_p100_mark.h"
static const struct mc7_bg_band mc7_p100_quad={.xlo=0.74f,.xhi=0.88f,.ylo=0.97f,.yhi=3.0f,.scale=1.29f,.world=true};
static const struct mc7_bg_band mc7_p100_mesh={.xlo=0.0f,.xhi=1e15f,.ylo=0.0f,.yhi=1e15f,.scale=1.29f,.world=true,.any_w=true};
enum { P100_MESH_MAX=600, P100_MODS=64, P100_TWINS=256 };
static int p100_on(void){
    static atomic_int on=-1;int v=atomic_load(&on);
    if(v>=0)return v;
    if(mc7_bg69_on()<=0)return 0;                 /* not decided yet, or no fill at all */
    const char *e=getenv("MC7_FC_MENU_FILL3");v=!(e&&!strcmp(e,"0"));
    int u=-1;
    if(atomic_compare_exchange_strong(&on,&u,v))LOGI("P100 FC 27 menu backgrounds of the HDR frame over the whole screen: %s (MC7_FC_MENU_FILL3=0 off)",v?"on":"off");
    return atomic_load(&on);
}
/* The marked modules and their stretched words. */
static struct { VkShaderModule m; int kind; uint32_t *w; size_t n; } p100_mod[P100_MODS];
static pthread_mutex_t p100_mu=PTHREAD_MUTEX_INITIALIZER;
static atomic_uint p100_nmod;
static void p100_mod_put(VkShaderModule m,int kind,uint32_t *w,size_t n){
    pthread_mutex_lock(&p100_mu);
    unsigned i=0;while(i<P100_MODS&&p100_mod[i].m)i++;
    if(i<P100_MODS){p100_mod[i].m=m;p100_mod[i].kind=kind;p100_mod[i].w=w;p100_mod[i].n=n;atomic_fetch_add(&p100_nmod,1);w=NULL;}
    pthread_mutex_unlock(&p100_mu);
    free(w);
}
static void p100_mod_forget(VkShaderModule m){
    if(!m||!atomic_load(&p100_nmod))return;
    pthread_mutex_lock(&p100_mu);
    for(unsigned i=0;i<P100_MODS;i++)if(p100_mod[i].m==m){free(p100_mod[i].w);p100_mod[i].m=VK_NULL_HANDLE;p100_mod[i].w=NULL;atomic_fetch_sub(&p100_nmod,1);}
    pthread_mutex_unlock(&p100_mu);
}
/* the kind of module m (0: not marked) and, with n, a copy of its stretched words */
static int p100_mod_get(VkShaderModule m,uint32_t **w,size_t *n){
    if(!m||!atomic_load(&p100_nmod))return 0;
    int k=0;
    pthread_mutex_lock(&p100_mu);
    for(unsigned i=0;i<P100_MODS;i++)if(p100_mod[i].m==m){
        k=p100_mod[i].kind;
        if(w){*w=malloc(p100_mod[i].n*4);if(*w){memcpy(*w,p100_mod[i].w,p100_mod[i].n*4);*n=p100_mod[i].n;}else k=0;}
        break;
    }
    pthread_mutex_unlock(&p100_mu);
    return k;
}
/* The room's pipelines and their stretched twins. */
static struct { VkPipeline orig,twin; int kind; } p100_twin[P100_TWINS];
static atomic_uint p100_ntwin;
static _Atomic uint64_t p100_seen;                /* one bit for each pipeline with a twin: most binds stop here */
static uint64_t p100_bit(VkPipeline p){uint64_t v=(uint64_t)(uintptr_t)p;v=(v^(v>>17))*UINT64_C(0x9e3779b97f4a7c15);return UINT64_C(1)<<(v>>58);}
static bool p100_twin_put(VkPipeline o,VkPipeline t,int kind){
    bool ok=false;
    pthread_mutex_lock(&p100_mu);
    for(unsigned i=0;i<P100_TWINS&&!ok;i++)if(!p100_twin[i].orig){
        p100_twin[i].orig=o;p100_twin[i].twin=t;p100_twin[i].kind=kind;ok=true;
        atomic_fetch_or(&p100_seen,p100_bit(o));atomic_fetch_add(&p100_ntwin,1);
    }
    pthread_mutex_unlock(&p100_mu);
    return ok;
}
static VkPipeline p100_twin_find(VkPipeline o,bool take,int *kind){
    if(!o||!(atomic_load_explicit(&p100_seen,memory_order_relaxed)&p100_bit(o)))return VK_NULL_HANDLE;
    VkPipeline t=VK_NULL_HANDLE;
    pthread_mutex_lock(&p100_mu);
    for(unsigned i=0;i<P100_TWINS;i++)if(p100_twin[i].orig==o){
        t=p100_twin[i].twin;if(kind)*kind=p100_twin[i].kind;
        if(take){p100_twin[i].orig=VK_NULL_HANDLE;atomic_fetch_sub(&p100_ntwin,1);}
        break;
    }
    pthread_mutex_unlock(&p100_mu);
    return t;
}
/* What is bound, for the thread that records: a command buffer has one recorder at a time. */
static _Thread_local struct { VkCommandBuffer cb; VkPipeline orig,twin; int kind; } p100_bound;
static atomic_uint p100_armed;                    /* threads with such a pipeline bound: 0 in the match, where draws only read this */
static _Atomic(PFN_vkCmdBindPipeline) p100_n_bind;
static _Atomic(PFN_vkDestroyPipeline) p100_n_dp;
static _Atomic(PFN_vkCmdDraw) p100_n_draw;
static _Atomic(PFN_vkCmdDrawIndexed) p100_n_drawi;
static void p100_note(int kind,uint32_t count,bool wide){
    static pthread_mutex_t mu=PTHREAD_MUTEX_INITIALIZER;static struct{int k;uint32_t c;}s[48];static unsigned n;
    pthread_mutex_lock(&mu);
    unsigned i=0;while(i<n&&(s[i].k!=kind||s[i].c!=count))i++;
    const bool fresh=i==n&&n<sizeof s/sizeof *s;
    if(fresh){s[n].k=kind;s[n++].c=count;}
    pthread_mutex_unlock(&mu);
    if(fresh)LOGI("P100 menu %s: draw of %u vertices %s",kind==P100_MESH?"room":"room depth",count,wide?"stretched over the frame":"as the game draws it");
}
static VKAPI_ATTR void VKAPI_CALL p100_bind(VkCommandBuffer cb,VkPipelineBindPoint point,VkPipeline p){
    PFN_vkCmdBindPipeline f=atomic_load(&p100_n_bind);
    if(f)f(cb,point,p);
    if(point!=VK_PIPELINE_BIND_POINT_GRAPHICS||!atomic_load_explicit(&p100_ntwin,memory_order_relaxed))return;
    int kind=0;VkPipeline t=p100_twin_find(p,false,&kind);
    if(!t&&!atomic_load_explicit(&p100_armed,memory_order_relaxed))return;
    if(!t&&!p100_bound.twin)return;
    if(t&&!p100_bound.twin)atomic_fetch_add(&p100_armed,1);
    if(!t)atomic_fetch_sub(&p100_armed,1);
    p100_bound.cb=cb;p100_bound.orig=p;p100_bound.twin=t;p100_bound.kind=kind;
}
/* true: the twin is bound for this draw, and p100_after puts the pipeline back */
static bool p100_before(VkCommandBuffer cb,uint32_t count){
    if(!atomic_load_explicit(&p100_armed,memory_order_relaxed)||!p100_bound.twin||p100_bound.cb!=cb)return false;
    const bool wide=count<=P100_MESH_MAX;
    p100_note(p100_bound.kind,count,wide);
    PFN_vkCmdBindPipeline f=atomic_load(&p100_n_bind);
    if(!wide||!f)return false;
    f(cb,VK_PIPELINE_BIND_POINT_GRAPHICS,p100_bound.twin);return true;
}
static void p100_after(VkCommandBuffer cb){
    PFN_vkCmdBindPipeline f=atomic_load(&p100_n_bind);
    f(cb,VK_PIPELINE_BIND_POINT_GRAPHICS,p100_bound.orig);
}
static VKAPI_ATTR void VKAPI_CALL p100_draw(VkCommandBuffer cb,uint32_t vc,uint32_t ic,uint32_t fv,uint32_t fi){
    const bool t=p100_before(cb,vc);PFN_vkCmdDraw f=atomic_load_explicit(&p100_n_draw,memory_order_relaxed);
    if(f)f(cb,vc,ic,fv,fi);
    if(t)p100_after(cb);
}
static VKAPI_ATTR void VKAPI_CALL p100_drawi(VkCommandBuffer cb,uint32_t xc,uint32_t ic,uint32_t fx,int32_t vo,uint32_t fi){
    const bool t=p100_before(cb,xc);PFN_vkCmdDrawIndexed f=atomic_load_explicit(&p100_n_drawi,memory_order_relaxed);
    if(f)f(cb,xc,ic,fx,vo,fi);
    if(t)p100_after(cb);
}
static VKAPI_ATTR void VKAPI_CALL p100_destroy(VkDevice d,VkPipeline p,const VkAllocationCallbacks *a){
    VkPipeline t=p100_twin_find(p,true,NULL);PFN_vkDestroyPipeline f=atomic_load(&p100_n_dp);
    if(!f)return;
    if(t)f(d,t,a);
    f(d,p,a);
}
/* the title is known by the caller; the switch is read when the first module comes */
static PFN_vkVoidFunction p100_wrap(const char *name,PFN_vkVoidFunction real){
    if(!real||!name)return real;
    if(!strcmp(name,"vkCmdBindPipeline")){atomic_store(&p100_n_bind,(PFN_vkCmdBindPipeline)real);return (PFN_vkVoidFunction)p100_bind;}
    if(!strcmp(name,"vkDestroyPipeline")){atomic_store(&p100_n_dp,(PFN_vkDestroyPipeline)real);return (PFN_vkVoidFunction)p100_destroy;}
    if(!strcmp(name,"vkCmdDraw")){atomic_store(&p100_n_draw,(PFN_vkCmdDraw)real);return (PFN_vkVoidFunction)p100_draw;}
    if(!strcmp(name,"vkCmdDrawIndexed")){atomic_store(&p100_n_drawi,(PFN_vkCmdDrawIndexed)real);return (PFN_vkVoidFunction)p100_drawi;}
    return real;
}
