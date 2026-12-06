/* SPDX-License-Identifier: GPL-3.0-or-later
 * P43: center-cover presentation blit. Stretch in the existing APK becomes
 * proportional zoom, not a camera/FOV mod. No offscreen render target changes.
 * Valid only for the exact host's ordinary unrotated swapchain copy. */
#pragma once
#include "mc7_present_balance.h"
static pthread_mutex_t p43_cover_mu=PTHREAD_MUTEX_INITIALIZER;
struct p43_swap {VkDevice dev; VkSwapchainKHR swap;VkExtent2D extent;uint32_t n;VkImage imgs[16];struct p43_swap *next;};
static struct p43_swap *p43_swaps;
static bool p43_cover_enabled(void){
    const char *opt=getenv("MC7_ULTRAWIDE_COVER"),*stretch=getenv("DM_VK_STRETCH");
    return opt&&!strcmp(opt,"1")&&(p40_hogwarts_host(getenv("DM_BUILD_COMMIT"))||p40_fc_etc_host(getenv("DM_BUILD_COMMIT")))&&stretch&&atoi(stretch)!=0;
}
static void p43_cover_cleanup(VkDevice dev,VkSwapchainKHR swap){
    pthread_mutex_lock(&p43_cover_mu);
    struct p43_swap **p=&p43_swaps;
    while(*p){if((*p)->dev==dev&&(!swap||(*p)->swap==swap)){struct p43_swap *e=*p;*p=e->next;free(e);}else p=&(*p)->next;}
    pthread_mutex_unlock(&p43_cover_mu);
}
static VKAPI_ATTR VkResult VKAPI_CALL p43_cover_create(VkDevice dev,const VkSwapchainCreateInfoKHR *ci,const VkAllocationCallbacks *a,VkSwapchainKHR *out){
    PFN_vkCreateSwapchainKHR fn=(PFN_vkCreateSwapchainKHR)r56_cached_proc(dev,"vkCreateSwapchainKHR");
    if(!fn)return VK_ERROR_INITIALIZATION_FAILED;
    VkResult r=fn(dev,ci,a,out);
    if(r==VK_SUCCESS&&ci&&out&&ci->imageArrayLayers==1&&ci->preTransform==VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR){
        struct p43_swap *e=calloc(1,sizeof(*e));
        if(e){e->dev=dev;e->swap=*out;e->extent=ci->imageExtent;pthread_mutex_lock(&p43_cover_mu);e->next=p43_swaps;p43_swaps=e;pthread_mutex_unlock(&p43_cover_mu);}
    }else if(r==VK_SUCCESS&&p43_cover_enabled())LOGI("P43 cover unsupported swapchain preTransform; native present retained");
    return r;
}
static VKAPI_ATTR VkResult VKAPI_CALL p43_cover_images(VkDevice dev,VkSwapchainKHR swap,uint32_t *n,VkImage *out){
    PFN_vkGetSwapchainImagesKHR fn=(PFN_vkGetSwapchainImagesKHR)r56_cached_proc(dev,"vkGetSwapchainImagesKHR");
    if(!fn)return VK_ERROR_INITIALIZATION_FAILED;
    VkResult r=fn(dev,swap,n,out);
    if(r==VK_SUCCESS&&n&&out&&*n<=16){
        pthread_mutex_lock(&p43_cover_mu);
        for(struct p43_swap *e=p43_swaps;e;e=e->next)if(e->dev==dev&&e->swap==swap){e->n=*n;memcpy(e->imgs,out,*n*sizeof(*out));break;}
        pthread_mutex_unlock(&p43_cover_mu);
    }
    return r;
}
static VKAPI_ATTR void VKAPI_CALL p43_cover_destroy(VkDevice dev,VkSwapchainKHR swap,const VkAllocationCallbacks *a){
    p43_cover_cleanup(dev,swap);
    PFN_vkDestroySwapchainKHR fn=(PFN_vkDestroySwapchainKHR)r56_cached_proc(dev,"vkDestroySwapchainKHR");
    if(fn)fn(dev,swap,a);
}
static bool p43_cover_extent(VkCommandBuffer cb,VkImage dst,VkExtent2D *extent){
    struct bc_cmd *c=bc_find_cmd(cb);if(!c)return false;
    bool found=false;
    pthread_mutex_lock(&p43_cover_mu);
    for(struct p43_swap *e=p43_swaps;e&&!found;e=e->next)if(e->dev==c->dev){
        for(uint32_t i=0;i<e->n;i++)if(e->imgs[i]==dst){*extent=e->extent;found=true;break;}
    }
    pthread_mutex_unlock(&p43_cover_mu);return found;
}
static bool p43_cover_region(VkImageBlit *r,VkExtent2D e){
    if(!e.width||!e.height||e.width>INT32_MAX||e.height>INT32_MAX||
       r->srcSubresource.aspectMask!=VK_IMAGE_ASPECT_COLOR_BIT||r->dstSubresource.aspectMask!=VK_IMAGE_ASPECT_COLOR_BIT||
       r->srcSubresource.mipLevel||r->dstSubresource.mipLevel||
       r->srcSubresource.baseArrayLayer||r->dstSubresource.baseArrayLayer||
       r->srcSubresource.layerCount!=1||r->dstSubresource.layerCount!=1||
       r->srcOffsets[0].z||r->srcOffsets[1].z!=1||r->dstOffsets[0].z||r->dstOffsets[1].z!=1||
       r->dstOffsets[0].x||r->dstOffsets[0].y||
       r->dstOffsets[1].x!=(int32_t)e.width||r->dstOffsets[1].y!=(int32_t)e.height)return false;
    int64_t x0=r->srcOffsets[0].x,x1=r->srcOffsets[1].x,y0=r->srcOffsets[0].y,y1=r->srcOffsets[1].y;
    if(x0<0||x1<=x0||y0<0||y1<0||y0==y1)return false;
    int64_t sw=x1-x0,sh=y1>y0?y1-y0:y0-y1;
    int64_t cw=sw,ch=sh;
    double ratio=((double)e.width/e.height)/((double)sw/sh);
    if(ratio>1.0)ch=(int64_t)(sh*mc7_p47_keep(ratio)+0.5);
    else if(ratio<1.0)cw=(int64_t)(sw*mc7_p47_keep(1.0/ratio)+0.5);
    if(cw<1||ch<1||cw>sw||ch>sh||(cw==sw&&ch==sh))return false;
    int64_t left=x0+(sw-cw)/2,low=(y0<y1?y0:y1)+(sh-ch)/2;
    r->srcOffsets[0].x=(int32_t)left;r->srcOffsets[1].x=(int32_t)(left+cw);
    r->srcOffsets[0].y=(int32_t)(y0<y1?low:low+ch);r->srcOffsets[1].y=(int32_t)(y0<y1?low+ch:low);
    return true;
}
static VKAPI_ATTR void VKAPI_CALL p43_cover_blit(VkCommandBuffer cb,VkImage src,VkImageLayout sl,VkImage dst,VkImageLayout dl,uint32_t n,const VkImageBlit *regions,VkFilter filter){
    VkExtent2D e;VkImageBlit copy;
    bool active=p43_cover_enabled();
    bool reviewed=p40_fc_etc_host(getenv("DM_BUILD_COMMIT"))||p40_hogwarts_host(getenv("DM_BUILD_COMMIT"));
    if((active||reviewed)&&src!=dst&&sl==VK_IMAGE_LAYOUT_GENERAL&&dl==VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL&&n==1&&regions&&p43_cover_extent(cb,dst,&e)){
        const VkImageBlit *v=regions;
        static atomic_uint geometry;
        unsigned g=atomic_fetch_add(&geometry,1)+1;
        if(g<=4||!(g&4095u)){
            LOGI("P54 blit geometry: src=%lldx%lld dst=%lldx%lld swap=%ux%u crop=%u",
                 (long long)llabs((int64_t)v->srcOffsets[1].x-v->srcOffsets[0].x),
                 (long long)llabs((int64_t)v->srcOffsets[1].y-v->srcOffsets[0].y),
                 (long long)llabs((int64_t)v->dstOffsets[1].x-v->dstOffsets[0].x),
                 (long long)llabs((int64_t)v->dstOffsets[1].y-v->dstOffsets[0].y),e.width,e.height,(unsigned)active);
        }
        if(!active){r32_blit(cb,src,sl,dst,dl,n,regions,filter);return;}

        copy=*regions;
        if(p43_cover_region(&copy,e)){
            static atomic_uint calls;unsigned k=atomic_fetch_add(&calls,1)+1;
            if(k<=4||!(k&4095u))LOGI("P47 balanced blit: crop %d,%d..%d,%d -> %ux%u (%u)",copy.srcOffsets[0].x,copy.srcOffsets[0].y,copy.srcOffsets[1].x,copy.srcOffsets[1].y,e.width,e.height,k);
            regions=&copy;
        }
    }
    r32_blit(cb,src,sl,dst,dl,n,regions,filter);
}
