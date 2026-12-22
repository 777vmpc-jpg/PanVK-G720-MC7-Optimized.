/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "mc7_fc157.h"
#include "mc7_fc159.h"

/* FC 655360, on the two launch paths observed with this game. Do not
 * install an aspect plan: it changes the title screen as well. P42's
 * optional, per-pipeline specialization can instead change at pass boundaries.
 * No guest state/address is read. A stadium is a heuristic, not a game API. */
static unsigned long long (*mc7_uw_crowd_count)(void);
static unsigned long long (*fc160_crowd_kib)(void);
static atomic_bool fc160_enabled;
static inline bool fc160_active(void){
    return atomic_load_explicit(&fc160_enabled,memory_order_relaxed);
}
static bool fc160_stretch(void){
    const char *s=getenv("DM_VK_STRETCH"),*aspect=getenv("DM_VK_PICTURE_ASPECT");
    return s&&!strcmp(s,"1")&&(!aspect||!*aspect||!strcmp(aspect,"16:9"))&&
        !mc7_display_plan()&&!mc7_fc_camera_plan_active()&&!mc7_fc_camera_selected();
}
static bool fc160_launch(void){
    const char *rev=getenv("DM_BUILD_COMMIT"),*id=getenv("PN_BUILD_ID"),*path=getenv("DM_TEMP");
    if(!rev||!id||!path||*path!='/'||getenv("MC7_AUTO_20_9")||getenv("MC7_UW")||
       (!p1_host_0221(rev)&&!(mc7_fc157()&&!strcmp(rev,"24ce8a91a101"))))return false;
    size_t n=strlen(path);
    while(n&&path[n-1]=='/')--n;
    return n>=17&&!memcmp(path+n-17,"/0100C49025D3E000",17)&&
        (!strcasecmp(id,MC7_FC_BUILD_655360)||!strcasecmp(id,MC7_FC_BUILD_655360 "00000000000000000000000000000000"))&&
        fc160_stretch();
}
static bool fc160_panel(VkExtent2D e){
    double w=e.width,h=e.height;
    if(h>w){double t=w;w=h;h=t;}
    return h>0&&fabs(w/h-20.0/9.0)<0.01; /* incl. 1220x2712, pre-rotated */
}
static bool fc160_depth(VkFormat f){
    return f==VK_FORMAT_D32_SFLOAT||f==VK_FORMAT_D32_SFLOAT_S8_UINT||
        f==VK_FORMAT_D24_UNORM_S8_UINT||f==VK_FORMAT_X8_D24_UNORM_PACK32;
}
static bool fc160_view(VkViewport v,VkExtent2D e){
    return v.x==0&&v.width==(float)e.width&&fabsf(v.height)==(float)e.height&&
        v.y==(v.height<0?-v.height:0.f);
}
static bool fc160_pipeline(const VkGraphicsPipelineCreateInfo *p){
    if(p->flags||p->subpass||p->basePipelineHandle||!p->pDepthStencilState||
       !p->pViewportState||!p->pDynamicState||p->pViewportState->viewportCount>1||
       !p->pRasterizationState||p->pRasterizationState->rasterizerDiscardEnable)return false;
    bool viewport=false,depth=p->pDepthStencilState->depthTestEnable;
    for(unsigned i=0;i<p->pDynamicState->dynamicStateCount;i++){
        VkDynamicState d=p->pDynamicState->pDynamicStates[i];
        if(d==VK_DYNAMIC_STATE_VIEWPORT||d==VK_DYNAMIC_STATE_VIEWPORT_WITH_COUNT)viewport=true;
        if(d==VK_DYNAMIC_STATE_DEPTH_TEST_ENABLE)depth=true;
    }
    if(!viewport||!depth)return false;
    for(uint32_t i=0;i<p->stageCount;i++)
        if(!p->pStages[i].module||p->pStages[i].pNext)return false;
    const VkBaseInStructure *s=fc159_input_chain(p);
    if(p->renderPass)return !s;
    if(!s||s->pNext||s->sType!=VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO)return false;
    const VkPipelineRenderingCreateInfo *ri=(const VkPipelineRenderingCreateInfo *)s;
    return !ri->viewMask&&fc160_depth(ri->depthAttachmentFormat);
}

/* P47 on 655360 logged an initial 8758 KiB transfer, small 109 KiB
 * transfers and recurring 526 KiB updates. Require several consecutive
 * presents with a full depth pass and a fresh update, and a fresh
 * update again BEFORE the first scene pass of the current frame.
 * No ten-second grace period. No trigger on a shader hash alone. */
enum { FC160_SETTLE=5 };
struct fc160_frame {
    VkSwapchainKHR display;
    unsigned long long count,kib;
    unsigned streak;
    bool sampled,signal,wide,khr,android;
};
static pthread_mutex_t fc160_lock=PTHREAD_MUTEX_INITIALIZER;
static struct fc160_frame fc160;
static atomic_bool fc160_bound;
static void fc160_baseline(void){
    fc160.count=mc7_uw_crowd_count?mc7_uw_crowd_count():0;
    fc160.kib=fc160_crowd_kib?fc160_crowd_kib():0;
    fc160.sampled=fc160.signal=fc160.wide=false;
}
static void fc160_display(VkSwapchainKHR sc,VkExtent2D e){
    pthread_mutex_lock(&fc160_lock);
    fc160=(struct fc160_frame){.khr=true,.display=fc160_panel(e)?sc:VK_NULL_HANDLE};
    fc160_baseline();
    atomic_store(&fc160_bound,false);
    pthread_mutex_unlock(&fc160_lock);
}
static bool fc160_update(unsigned long long count,unsigned long long kib){
    /* Allow a split upload of the same total size. Unknown patterns stay native. */
    return (count==1||count==2)&&kib==526;
}
static bool fc160_scene(void){
    pthread_mutex_lock(&fc160_lock);
    if(!fc160.sampled&&(fc160.display||fc160.android)&&mc7_uw_crowd_count&&fc160_crowd_kib){
        fc160.sampled=true;
        fc160.signal=fc160_update(mc7_uw_crowd_count()-fc160.count,fc160_crowd_kib()-fc160.kib);
        fc160.wide=fc160.signal&&fc160.streak>=FC160_SETTLE&&fc160_stretch();
    }
    const bool wide=fc160.wide;
    pthread_mutex_unlock(&fc160_lock);
    return wide;
}
/* Android's loader implements KHR presentation above a vendor HAL.
 * See source.android.com/docs/core/graphics/implement-vulkan
 * and frameworks/native/vulkan/libvulkan/swapchain.cpp.
 * A wide render target alone never qualifies. Wait for the loader to
 * release that exact image, without reading gralloc metadata or fences. */
typedef VkResult (VKAPI_PTR *fc160_release_fn)(VkQueue,uint32_t,const VkSemaphore *,VkImage,int *);
static _Atomic(fc160_release_fn) fc160_next_release;
static _Atomic(PFN_vkCreateImage) fc160_next_image;
static _Atomic(PFN_vkDestroyImage) fc160_next_destroy;
static _Atomic(PFN_vkQueuePresentKHR) fc160_next_present;
static struct {VkImage image;bool released;} fc160_images[32];
static VKAPI_ATTR VkResult VKAPI_CALL fc160_image(VkDevice dev,const VkImageCreateInfo *ci,
        const VkAllocationCallbacks *a,VkImage *out){
    PFN_vkCreateImage next=atomic_load(&fc160_next_image);
    if(!next)return VK_ERROR_INITIALIZATION_FAILED;
    VkResult r=next(dev,ci,a,out);
    if(r==VK_SUCCESS&&out&&*out&&ci&&ci->imageType==VK_IMAGE_TYPE_2D&&ci->arrayLayers==1&&
       ci->mipLevels==1&&ci->extent.depth==1&&fc160_panel((VkExtent2D){ci->extent.width,ci->extent.height})){
        pthread_mutex_lock(&fc160_lock);
        for(unsigned i=0;i<32;i++)if(!fc160_images[i].image){
            fc160_images[i].image=*out;fc160_images[i].released=false;break;
        }
        pthread_mutex_unlock(&fc160_lock);
    }
    return r;
}
static VKAPI_ATTR void VKAPI_CALL fc160_destroy(VkDevice dev,VkImage img,const VkAllocationCallbacks *a){
    PFN_vkDestroyImage next=atomic_load(&fc160_next_destroy);
    if(img){
        pthread_mutex_lock(&fc160_lock);
        for(unsigned i=0;i<32;i++)if(fc160_images[i].image==img){
            if(fc160_images[i].released&&!fc160.khr){
                fc160.android=false;fc160.streak=0;fc160_baseline();
            }
            fc160_images[i].image=VK_NULL_HANDLE;fc160_images[i].released=false;break;
        }
        pthread_mutex_unlock(&fc160_lock);
    }
    if(next)next(dev,img,a);
}
/* Called once per presented frame. Prefer the public path if exposed.
 * Do not hold our lock across driver calls or touch app synchronization. */
static void fc160_boundary(const VkPresentInfoKHR *pi,VkImage img){
    static unsigned frames,events;
    static bool previous;
    bool stretch=fc160_stretch();
    pthread_mutex_lock(&fc160_lock);
    if(fc160.khr&&!pi){pthread_mutex_unlock(&fc160_lock);return;}
    bool single=fc160.display&&pi&&pi->swapchainCount==1&&pi->pSwapchains&&
        pi->pSwapchains[0]==fc160.display;
    if(!fc160.khr){
        if(img)for(unsigned i=0;i<32;i++)if(fc160_images[i].image==img){
            single=true;
            if(!fc160_images[i].released)fc160.signal=false; /* a new swapchain image */
            fc160_images[i].released=true;
            break;
        }
        fc160.android=single;
    }
    unsigned long long n=mc7_uw_crowd_count?mc7_uw_crowd_count()-fc160.count:0;
    unsigned long long kb=fc160_crowd_kib?fc160_crowd_kib()-fc160.kib:0;
    if(single&&stretch&&fc160.signal&&fc160_update(n,kb)){
        if(fc160.streak<FC160_SETTLE)++fc160.streak;
    }else fc160.streak=0;
    bool bound=atomic_exchange(&fc160_bound,false);
    ++frames;
    if(frames<=3||!(frames%600)||(events<32&&bound!=previous)){
        if(bound!=previous)++events;
        LOGI("MC7 160 FC Stretch frame=%u stretch=%d hal=%d panel=%d depth=%d updates=%llu KiB=%llu stable=%u variant=%d",
             frames,stretch,!fc160.khr,single,fc160.sampled,n,kb,fc160.streak,bound);
    }
    previous=bound;
    fc160_baseline();
    pthread_mutex_unlock(&fc160_lock);
}
static VkResult fc160_result(VkResult r){
    if(r!=VK_SUCCESS){
        pthread_mutex_lock(&fc160_lock);
        fc160.streak=0;fc160.android=false;
        fc160_baseline();
        pthread_mutex_unlock(&fc160_lock);
    }
    return r;
}
static VKAPI_ATTR VkResult VKAPI_CALL fc160_present(VkQueue q,const VkPresentInfoKHR *pi){
    PFN_vkQueuePresentKHR next=atomic_load(&fc160_next_present);
    if(!next)return VK_ERROR_INITIALIZATION_FAILED;
    fc160_boundary(pi,VK_NULL_HANDLE);
    return fc160_result(next(q,pi));
}
static VKAPI_ATTR VkResult VKAPI_CALL fc160_release(VkQueue q,uint32_t count,
        const VkSemaphore *wait,VkImage image,int *fd){
    fc160_release_fn next=atomic_load(&fc160_next_release);
    if(!next)return VK_ERROR_INITIALIZATION_FAILED;
    fc160_boundary(NULL,image);
    return fc160_result(next(q,count,wait,image,fd));
}
