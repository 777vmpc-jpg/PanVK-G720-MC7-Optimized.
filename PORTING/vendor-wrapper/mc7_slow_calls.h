#pragma once
/* P57 (118.40.108): slow driver calls. In the 107 logs Sparking! ZERO's
 * replay thread spent 2.4 s of CPU making three new images (two 4488x4488
 * virtual-texture pages, 82 MiB each) and FC 27's up to 470 ms making one.
 * The host's "new images ... with their first content" covers its own work
 * and the driver's together. Each wrapper here times one bridge entry point
 * on the image / memory / upload path and logs any call of 20 ms or more,
 * with its thread and what it was asked for; every 30 s a summary gives the
 * calls and the time per entry point. Behaviour is unchanged.
 * MC7_SLOW_LOG=0 turns the timing off. */
#include <stdarg.h>

enum { P57_CREATE_IMAGE, P57_DESTROY_IMAGE, P57_IMG_REQ, P57_CREATE_VIEW, P57_ALLOC, P57_FREE, P57_MAP2,
       P57_COPY_B2I, P57_COPY_I2I, P57_UPDATE_SETS, P57_BIND_IMAGE, P57_N };
static const char *const p57_names[P57_N]={"vkCreateImage","vkDestroyImage","vkGetImageMemoryRequirements",
    "vkCreateImageView","vkAllocateMemory","vkFreeMemory","vkMapMemory2","vkCmdCopyBufferToImage","vkCmdCopyImage",
    "vkUpdateDescriptorSets","vkBindImageMemory"};
static atomic_uint_fast64_t p57_calls[P57_N],p57_us[P57_N],p57_slow[P57_N],p57_max[P57_N];
static atomic_uint_fast64_t p57_last_summary,p57_logged;

static bool p57_on(void){
    static atomic_int on=-1;
    int o=atomic_load_explicit(&on,memory_order_relaxed);
    if(o<0){
        const char *e=getenv("MC7_SLOW_LOG");
        // D1A/B completed. Avoid two clock reads and shared counter
        // updates on each descriptor write/copy during ordinary play.
        if(!e&&!getenv("DM_TEMP"))return false;
        /* 118.40.134: FC 27 times the new-image path again (its 400-2200 ms replay stalls in the 118.40.133 log have no named cause: the host's "new images ...
         * with their first content" covers its work and the driver's together); the descriptor writes, thousands a frame, stay untimed for it (p57_ups_timed) */
        /* 118.40.136: Sparking! ZERO too (its 13.5 s first frame, 4.2 s and 2.9 s stalls in the 118.40.134 log are new-image work: 2366, 190 and 461 images) */
        const char *build=getenv("DM_BUILD_COMMIT");
        const bool db=mc7_db114();
        if(db&&!e&&(!build||!*build))return false; /* do not cache before host identification */
        bool quiet=p1_title("/01003D100E9C6000")||(db&&p1_host_0221(build));
        o=nx_compat_mode()&&(e?strcmp(e,"0")!=0:!quiet);
        atomic_store(&on,o);
        LOGI("P57 slow driver call log: %s (calls of 20 ms or more; MC7_SLOW_LOG=0 off)",o?"on":"off");
    }
    return o!=0;
}
static uint64_t p57_start(void){return p57_on()?r101_now_us():0;}
/* 164: 163 improved the match. Only time resource construction on the
 * exact DB official host for its first 120 seconds; no per-draw/copy
 * diagnostics or policy changes. Explicit MC7_SLOW_LOG remains authoritative.
 * The host measured 2372 first images in one 12.9s frame; separate the
 * bridge resource work from the host before changing its scheduling. */
static uint64_t p57_resource_start(void){
    if(p57_on())return r101_now_us();
    static atomic_int db=-1;
    int enabled=atomic_load_explicit(&db,memory_order_relaxed);
    if(enabled<0){
        const char *build=getenv("DM_BUILD_COMMIT"),*path=getenv("DM_TEMP"),*opt=getenv("MC7_SLOW_LOG");
        if(!build||!path)return 0;
        enabled=nx_compat_mode()&&p1_host_0221(build)&&mc7_db114()&&!opt;
        atomic_store_explicit(&db,enabled,memory_order_relaxed);
        if(enabled)LOGI("MC7 164 DB startup resource timing: create/requirements/view/allocate/bind, bounded to 120s");
    }
    if(!enabled)return 0;
    static atomic_uint_fast64_t first;
    uint64_t t=r101_now_us(),start=atomic_load_explicit(&first,memory_order_relaxed);
    if(!start){atomic_compare_exchange_strong_explicit(&first,&start,t,memory_order_relaxed,memory_order_relaxed);start=atomic_load_explicit(&first,memory_order_relaxed);}
    if(t<start)return 0;
    if(t-start>=120000000u){atomic_store_explicit(&db,0,memory_order_relaxed);return 0;}
    return t;
}


static void p57_summary(uint64_t now){
    uint64_t last=atomic_load_explicit(&p57_last_summary,memory_order_relaxed);
    if(!last){atomic_compare_exchange_strong(&p57_last_summary,&last,now);return;}
    if(now-last<30000000u||!atomic_compare_exchange_strong(&p57_last_summary,&last,now))return;
    char line[900];size_t n=0;
    for(int i=0;i<P57_N&&n<sizeof(line);i++){
        uint64_t c=atomic_load_explicit(&p57_calls[i],memory_order_relaxed);
        if(!c)continue;
        int w=snprintf(line+n,sizeof(line)-n,"%s%s %llu calls %.1f ms (max %.1f, %llu slow)",n?"; ":"",p57_names[i],
            (unsigned long long)c,atomic_load_explicit(&p57_us[i],memory_order_relaxed)/1000.0,
            atomic_load_explicit(&p57_max[i],memory_order_relaxed)/1000.0,
            (unsigned long long)atomic_load_explicit(&p57_slow[i],memory_order_relaxed));
        if(w<0)break;
        n+=(size_t)w;
    }
    if(n)LOGI("P57 driver call time since start: %s",line);
}

static void p57_end(int which,uint64_t t0,const char *fmt,...){
    if(!t0)return;
    uint64_t now=r101_now_us();
    if(now<t0)return;
    uint64_t dt=now-t0;
    atomic_fetch_add_explicit(&p57_calls[which],1,memory_order_relaxed);
    atomic_fetch_add_explicit(&p57_us[which],dt,memory_order_relaxed);
    uint64_t m=atomic_load_explicit(&p57_max[which],memory_order_relaxed);
    while(dt>m&&!atomic_compare_exchange_weak_explicit(&p57_max[which],&m,dt,memory_order_relaxed,memory_order_relaxed)){}
    if(dt>=20000){
        atomic_fetch_add_explicit(&p57_slow[which],1,memory_order_relaxed);
        if(atomic_fetch_add_explicit(&p57_logged,1,memory_order_relaxed)<400){
            char detail[256]="";
            va_list ap;va_start(ap,fmt);vsnprintf(detail,sizeof(detail),fmt,ap);va_end(ap);
            LOGI("P57 slow driver call: %s %.1f ms on tid %ld (%s)",p57_names[which],dt/1000.0,(long)gettid(),detail);
        }
    }
    p57_summary(now);
}

static VKAPI_ATTR VkResult VKAPI_CALL p57_create_image(VkDevice dev,const VkImageCreateInfo *ci,const VkAllocationCallbacks *a,VkImage *out){
    uint64_t t0=p57_resource_start();
    VkResult r=bc_create_image(dev,ci,a,out);
    if(t0)p57_end(P57_CREATE_IMAGE,t0,"VkFormat %d %ux%ux%u levels %u layers %u usage 0x%x flags 0x%x result %d",
        ci?(int)ci->format:-1,ci?ci->extent.width:0,ci?ci->extent.height:0,ci?ci->extent.depth:0,
        ci?ci->mipLevels:0,ci?ci->arrayLayers:0,ci?ci->usage:0,ci?ci->flags:0,(int)r);
    return r;
}
static VKAPI_ATTR void VKAPI_CALL p57_destroy_image(VkDevice dev,VkImage img,const VkAllocationCallbacks *a){
    uint64_t t0=p57_start();
    bc_destroy_image(dev,img,a);
    if(t0)p57_end(P57_DESTROY_IMAGE,t0,"image");
}
static VKAPI_ATTR void VKAPI_CALL p57_img_req(VkDevice dev,VkImage img,VkMemoryRequirements *r){
    uint64_t t0=p57_resource_start();
    mc7_img_req(dev,img,r);
    if(t0)p57_end(P57_IMG_REQ,t0,"%llu bytes",r?(unsigned long long)r->size:0ull);
}
static VKAPI_ATTR void VKAPI_CALL p57_img_req2(VkDevice dev,const VkImageMemoryRequirementsInfo2 *i,VkMemoryRequirements2 *r){
    uint64_t t0=p57_resource_start();
    mc7_img_req2(dev,i,r);
    if(t0)p57_end(P57_IMG_REQ,t0,"%llu bytes (2)",r?(unsigned long long)r->memoryRequirements.size:0ull);
}
static VKAPI_ATTR VkResult VKAPI_CALL p57_create_view(VkDevice dev,const VkImageViewCreateInfo *ci,const VkAllocationCallbacks *a,VkImageView *out){
    uint64_t t0=p57_resource_start();
    VkResult r=bc_create_view(dev,ci,a,out);
    if(t0)p57_end(P57_CREATE_VIEW,t0,"VkFormat %d type %d result %d",ci?(int)ci->format:-1,ci?(int)ci->viewType:-1,(int)r);
    return r;
}
static VKAPI_ATTR VkResult VKAPI_CALL p57_allocate(VkDevice dev,const VkMemoryAllocateInfo *info,const VkAllocationCallbacks *a,VkDeviceMemory *out){
    uint64_t t0=p57_resource_start();
    VkResult r=bridge_allocate(dev,info,a,out);
    if(t0)p57_end(P57_ALLOC,t0,"%llu bytes type %u result %d",info?(unsigned long long)info->allocationSize:0ull,info?info->memoryTypeIndex:0u,(int)r);
    return r;
}
static VKAPI_ATTR void VKAPI_CALL p57_free(VkDevice dev,VkDeviceMemory mem,const VkAllocationCallbacks *a){
    uint64_t t0=p57_start();
    bridge_free(dev,mem,a);
    if(t0)p57_end(P57_FREE,t0,"memory");
}
static VKAPI_ATTR VkResult VKAPI_CALL p57_map2(VkDevice dev,const VkMemoryMapInfoKHR *info,void **out){
    uint64_t t0=p57_start();
    VkResult r=bridge_map2(dev,info,out);
    if(t0)p57_end(P57_MAP2,t0,"%llu bytes at %llu flags 0x%x result %d",info?(unsigned long long)info->size:0ull,
        info?(unsigned long long)info->offset:0ull,info?info->flags:0u,(int)r);
    return r;
}
static VKAPI_ATTR void VKAPI_CALL p57_copy_b2i(VkCommandBuffer cb,VkBuffer src,VkImage img,VkImageLayout layout,uint32_t n,const VkBufferImageCopy *regions){
    uint64_t t0=p57_start();
    bc_copy(cb,src,img,layout,n,regions);
    if(t0)p57_end(P57_COPY_B2I,t0,"%u regions, first %ux%u",n,n&&regions?regions[0].imageExtent.width:0,n&&regions?regions[0].imageExtent.height:0);
}
static VKAPI_ATTR void VKAPI_CALL p57_copy_i2i(VkCommandBuffer cb,VkImage src,VkImageLayout sl,VkImage dst,VkImageLayout dl,uint32_t n,const VkImageCopy *regions){
    uint64_t t0=p57_start();
    r32_copy_image(cb,src,sl,dst,dl,n,regions);
    if(t0)p57_end(P57_COPY_I2I,t0,"%u regions, first %ux%u",n,n&&regions?regions[0].extent.width:0,n&&regions?regions[0].extent.height:0);
}
static bool p57_ups_timed(void){
    static atomic_int st=-1;
    int v=atomic_load_explicit(&st,memory_order_relaxed);
    if(v<0){v=!(p1_title("/0100C49025D3E000")||p1_title("/010035F022078000"));atomic_store_explicit(&st,v,memory_order_relaxed);}
    return v!=0;
}
static VKAPI_ATTR void VKAPI_CALL p57_update_sets(VkDevice dev,uint32_t n,const VkWriteDescriptorSet *w,uint32_t m,const VkCopyDescriptorSet *c){
    uint64_t t0=p57_ups_timed()?p57_start():0;
    p48_update_sets(dev,n,w,m,c);
    if(t0)p57_end(P57_UPDATE_SETS,t0,"%u writes, %u copies",n,m);
}
/* 118.40.109: image binds (the vendor's own entry points until now), the
 * last driver call on the host's new-image path that P57 did not time. */
static _Atomic(PFN_vkBindImageMemory) p57_native_bind_image;
static _Atomic(PFN_vkBindImageMemory2) p57_native_bind_image2;
static VKAPI_ATTR VkResult VKAPI_CALL p57_bind_image(VkDevice dev,VkImage img,VkDeviceMemory mem,VkDeviceSize off){
    PFN_vkBindImageMemory fn=atomic_load_explicit(&p57_native_bind_image,memory_order_acquire);
    if(!fn)return VK_ERROR_INITIALIZATION_FAILED;
    uint64_t t0=p57_resource_start();
    VkResult r=fn(dev,img,mem,off);
    if(t0)p57_end(P57_BIND_IMAGE,t0,"offset %llu result %d",(unsigned long long)off,(int)r);
    return r;
}
static VKAPI_ATTR VkResult VKAPI_CALL p57_bind_image2(VkDevice dev,uint32_t n,const VkBindImageMemoryInfo *bi){
    PFN_vkBindImageMemory2 fn=atomic_load_explicit(&p57_native_bind_image2,memory_order_acquire);
    if(!fn)return VK_ERROR_INITIALIZATION_FAILED;
    uint64_t t0=p57_resource_start();
    VkResult r=fn(dev,n,bi);
    if(t0)p57_end(P57_BIND_IMAGE,t0,"%u binds (2) result %d",n,(int)r);
    return r;
}
