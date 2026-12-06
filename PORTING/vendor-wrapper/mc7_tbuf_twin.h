/* SPDX-License-Identifier: GPL-3.0-or-later
 * P41 (118.40.70): integer texel buffers read through float bindings.
 * The texel probe (mc7_texel_probe.h, 118.40.69) measured this GPU:
 *   float read of an R32F view          bits kept (a signalling NaN quieted)
 *   uint read of an R32F view           bits kept (the same)
 *   float read of an R32UI view         converted: 1 -> 1.0f, 15 -> 15.0f ...
 *   uint read of an R32UI view          bits kept
 * The host binds integer buffer textures (Hogwarts' light grid R32_UINT,
 * light records RGBA32_UINT) to bindings its translator types float where
 * it does not retype them, and on the Switch the fetch moves the bits; here
 * they arrive converted. faux123's PanVK 1.1.8 fixed the same ("integer
 * texel buffers read as float now return the stored bits"). Each 32-bit
 * integer view gets a float twin of the same buffer range, and uniform
 * texel buffer descriptors take the twin: a float read and an integer read
 * of a float view both get the stored bits. Storage texel buffers keep the
 * integer view (atomics and r32ui stores need it). Default for Hogwarts;
 * MC7_TBUF_TWIN=1 elsewhere, 0 off. */
#pragma once
#define MC7_TW_FN(type,var,name,dev) type var=(type)r56_cached_proc(dev,name)
enum { MC7_TW_N=8192 };
static struct { VkBufferView k,v; } mc7_tw[MC7_TW_N];
static pthread_mutex_t mc7_tw_mu=PTHREAD_MUTEX_INITIALIZER;
static atomic_uint mc7_tw_live;
static atomic_uint_fast64_t mc7_tw_made,mc7_tw_swaps;
static int mc7_tw_on(void){
    static atomic_int on=-1;int v=atomic_load(&on);
    if(v>=0)return v;
    if(!nx_compat_mode())return 0;
    const char *e=getenv("MC7_TBUF_TWIN"),*b=getenv("DM_BUILD_COMMIT");
    if(!e&&!b&&!getenv("DM_TEMP"))return 0;   /* the title is not known yet */
    v=e?strcmp(e,"0")!=0:p40_hogwarts_host(b);
    atomic_store(&on,v);
    LOGI("P41 integer texel buffers read through float twins: %s (MC7_TBUF_TWIN=0/1)",v?"on":"off");
    return v;
}
static VkFormat mc7_tw_format(VkFormat f){
    switch(f){
    case VK_FORMAT_R32_UINT:case VK_FORMAT_R32_SINT:return VK_FORMAT_R32_SFLOAT;
    case VK_FORMAT_R32G32_UINT:case VK_FORMAT_R32G32_SINT:return VK_FORMAT_R32G32_SFLOAT;
    case VK_FORMAT_R32G32B32A32_UINT:case VK_FORMAT_R32G32B32A32_SINT:return VK_FORMAT_R32G32B32A32_SFLOAT;
    default:return VK_FORMAT_UNDEFINED;
    }
}
static unsigned mc7_tw_slot(VkBufferView k){
    uint64_t h=(uint64_t)(uintptr_t)k;h^=h>>29;h*=0x9e3779b97f4a7c15ull;
    return (unsigned)(h>>40)&(MC7_TW_N-1);
}
/* (callers hold mc7_tw_mu) */
static int mc7_tw_find(VkBufferView k){
    unsigned s=mc7_tw_slot(k);
    for(unsigned i=0;i<MC7_TW_N;i++,s=(s+1)&(MC7_TW_N-1)){
        if(!mc7_tw[s].k)return -1;
        if(mc7_tw[s].k==k)return (int)s;
    }
    return -1;
}
static bool mc7_tw_put(VkBufferView k,VkBufferView v){
    pthread_mutex_lock(&mc7_tw_mu);
    bool ok=false;
    if(atomic_load(&mc7_tw_live)<MC7_TW_N*3/4){
        int f=mc7_tw_find(k);
        if(f>=0){mc7_tw[f].v=v;ok=true;}
        else{unsigned s=mc7_tw_slot(k);while(mc7_tw[s].k)s=(s+1)&(MC7_TW_N-1);
            mc7_tw[s].k=k;mc7_tw[s].v=v;atomic_fetch_add(&mc7_tw_live,1);ok=true;}
    }
    pthread_mutex_unlock(&mc7_tw_mu);
    return ok;
}
/* Removes k (backward-shift deletion); returns its twin or VK_NULL_HANDLE. */
static VkBufferView mc7_tw_take(VkBufferView k){
    pthread_mutex_lock(&mc7_tw_mu);
    VkBufferView v=VK_NULL_HANDLE;int f=mc7_tw_find(k);
    if(f>=0){
        v=mc7_tw[f].v;unsigned hole=(unsigned)f,j=hole;
        for(;;){
            j=(j+1)&(MC7_TW_N-1);
            if(!mc7_tw[j].k)break;
            unsigned home=mc7_tw_slot(mc7_tw[j].k);
            /* move j into the hole when its home is not in (hole, j] */
            bool between=hole<j?(home>hole&&home<=j):(home>hole||home<=j);
            if(!between){mc7_tw[hole]=mc7_tw[j];hole=j;}
        }
        mc7_tw[hole].k=VK_NULL_HANDLE;mc7_tw[hole].v=VK_NULL_HANDLE;
        atomic_fetch_sub(&mc7_tw_live,1);
    }
    pthread_mutex_unlock(&mc7_tw_mu);
    return v;
}
/* After the native vkCreateBufferView succeeded. */
static void mc7_tw_created(VkDevice dev,const VkBufferViewCreateInfo *ci,VkBufferView view){
    VkFormat f=ci?mc7_tw_format(ci->format):VK_FORMAT_UNDEFINED;
    if(f==VK_FORMAT_UNDEFINED||!view||!mc7_tw_on())return;
    MC7_TW_FN(PFN_vkCreateBufferView,fn,"vkCreateBufferView",dev);if(!fn)return;
    VkBufferViewCreateInfo t=*ci;t.format=f;VkBufferView tv=VK_NULL_HANDLE;
    VkResult r=fn(dev,&t,NULL,&tv);
    if(r!=VK_SUCCESS||!tv){static atomic_uint nf;if(atomic_fetch_add(&nf,1)<4)LOGI("P41 float twin of VkFormat %d not made (%d)",(int)ci->format,r);return;}
    if(!mc7_tw_put(view,tv)){MC7_TW_FN(PFN_vkDestroyBufferView,d,"vkDestroyBufferView",dev);if(d)d(dev,tv,NULL);return;}
    uint64_t k=atomic_fetch_add(&mc7_tw_made,1)+1;
    if(k<=4||!(k&4095u))LOGI("P41 float twins made: %llu (VkFormat %d -> %d, %llu bytes; %llu descriptors swapped so far)",
        (unsigned long long)k,(int)ci->format,(int)f,(unsigned long long)ci->range,(unsigned long long)atomic_load(&mc7_tw_swaps));
}
static VKAPI_ATTR void VKAPI_CALL mc7_tw_destroy_view(VkDevice dev,VkBufferView view,const VkAllocationCallbacks *a){
    MC7_TW_FN(PFN_vkDestroyBufferView,fn,"vkDestroyBufferView",dev);if(!fn)return;
    VkBufferView tv=view&&atomic_load(&mc7_tw_live)?mc7_tw_take(view):VK_NULL_HANDLE;
    if(tv)fn(dev,tv,NULL);
    fn(dev,view,a);
}
/* Writes with uniform texel buffer views swapped for their twins: NULL when
 * nothing changes, else w copied into out (n entries) with views from vs. */
static const VkWriteDescriptorSet *mc7_tw_writes(uint32_t n,const VkWriteDescriptorSet *w,
    VkWriteDescriptorSet *out,uint32_t out_cap,VkBufferView *vs,uint32_t vs_cap){
    if(!n||!w||!atomic_load(&mc7_tw_live))return NULL;
    bool any=false;
    for(uint32_t i=0;i<n&&!any;i++)if(w[i].descriptorType==VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER&&w[i].pTexelBufferView)any=true;
    if(!any||n>out_cap)return NULL;
    uint32_t used=0;bool changed=false;
    pthread_mutex_lock(&mc7_tw_mu);
    for(uint32_t i=0;i<n;i++){
        out[i]=w[i];
        if(w[i].descriptorType!=VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER||!w[i].pTexelBufferView)continue;
        if(w[i].descriptorCount>vs_cap-used){changed=false;break;}
        VkBufferView *dst=vs+used;
        for(uint32_t j=0;j<w[i].descriptorCount;j++){
            VkBufferView v=w[i].pTexelBufferView[j];int f=v?mc7_tw_find(v):-1;
            dst[j]=f>=0&&mc7_tw[f].v?mc7_tw[f].v:v;
            if(dst[j]!=v){changed=true;atomic_fetch_add_explicit(&mc7_tw_swaps,1,memory_order_relaxed);}
        }
        out[i].pTexelBufferView=dst;used+=w[i].descriptorCount;
    }
    pthread_mutex_unlock(&mc7_tw_mu);
    return changed?out:NULL;
}
/* P44: large descriptor updates used to silently bypass the twin mapping
 * whenever the fixed scratch arrays overflowed. Size scratch for the whole
 * original update, preserving order and VkCopyDescriptorSet semantics. */
static void mc7_tw_apply_updates(VkDevice dev,PFN_vkUpdateDescriptorSets fn,
    uint32_t n,const VkWriteDescriptorSet *w,uint32_t m,const VkCopyDescriptorSet *c){
    if(!n||!w||!atomic_load(&mc7_tw_live)){fn(dev,n,w,m,c);return;}
    uint64_t count=0;
    for(uint32_t i=0;i<n;i++)
        if(w[i].descriptorType==VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER&&w[i].pTexelBufferView)
            count+=w[i].descriptorCount;
    if(!count){fn(dev,n,w,m,c);return;}
    VkWriteDescriptorSet local[128],*copy=local;
    VkBufferView small[256],*views=small;
    if(count>UINT32_MAX||count>SIZE_MAX/sizeof(*views)||(uint64_t)n*sizeof(*copy)>SIZE_MAX)goto fail;
    if(n>128){copy=malloc((size_t)n*sizeof(*copy));if(!copy)goto fail;}
    if(count>256){views=malloc((size_t)count*sizeof(*views));if(!views)goto fail;}
    {
        const VkWriteDescriptorSet *use=mc7_tw_writes(n,w,copy,n,views,(uint32_t)count);
        fn(dev,n,use?use:w,m,c);
        if(copy!=local||views!=small){
            static atomic_uint logged;
            if(atomic_fetch_add(&logged,1)<4)LOGI("P44 twin descriptor large batch: writes=%u views=%llu",n,(unsigned long long)count);
        }
    }
    if(copy!=local)free(copy);
    if(views!=small)free(views);
    return;
fail:
    if(copy!=local)free(copy);
    if(views!=small)free(views);
    {static atomic_uint failures;if(atomic_fetch_add(&failures,1)<8)LOGE("P44 twin scratch unavailable: native descriptor batch retained");}
    fn(dev,n,w,m,c);
}
static VKAPI_ATTR void VKAPI_CALL mc7_tw_update_sets(VkDevice dev,uint32_t n,const VkWriteDescriptorSet *w,
    uint32_t m,const VkCopyDescriptorSet *c){
    MC7_TW_FN(PFN_vkUpdateDescriptorSets,fn,"vkUpdateDescriptorSets",dev);if(!fn)return;
    mc7_tw_apply_updates(dev,fn,n,w,m,c);
}
