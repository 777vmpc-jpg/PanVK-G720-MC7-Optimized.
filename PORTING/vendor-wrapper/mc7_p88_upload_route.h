/* SPDX-License-Identifier: GPL-3.0-or-later
 * P88 (118.40.142): an upload into an image the driver knows is not 16384 texels wide goes on without the crowd mirror.
 *
 * The 114 crowd mirror (mc7_tbuf_mirror.h, unchanged byte for byte) follows only images made 16384 texels wide, but its upload hook takes its
 * lock before it looks the image up, and a search for a crowd table's storage runs inside that lock for 20-150 ms. In the FC 27 log of 140
 * (18:16) every slow upload came in pairs: the crowd search on one recording thread and, the same milliseconds, an upload of a 512x512,
 * 256x256, 128x128, 64x64 or 8x8 texture on the other one waiting for the lock (13 pairs, 22-147 ms each, 0.76 s in all at the start of
 * the match). Here the width the driver recorded when the image was made (the BC layer's image list, every image on hosts 0.2.2.x) decides:
 * another width goes straight to the next call, exactly what the mirror's hook does for an image it does not follow, without the lock; a
 * 16384-wide image, or one the list does not know, goes through the mirror as before. MC7_P88=0: every upload through the mirror. */
#pragma once
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <vulkan/vulkan.h>

static atomic_uint_fast64_t p88_direct,p88_through;
static bool p88_on(void){
    static atomic_int st=-1;
    int v=atomic_load_explicit(&st,memory_order_relaxed);
    if(v<0){
        const char *e=getenv("MC7_P88");
        v=!(e&&!strcmp(e,"0"));
        int was=-1;
        if(atomic_compare_exchange_strong(&st,&was,v))
            LOGI("P88 uploads into images that are not 16384 texels wide skip the crowd mirror's lock: %s (MC7_P88=0 off; the mirror itself unchanged)",v?"on":"off");
    }
    return v!=0;
}
/* The width recorded when the image was made, 0 when the driver's list does not have it. */
static uint32_t p88_image_width(VkImage img){
    uint32_t w=0;
    if(!img)return 0;
    pthread_mutex_lock(&r47_image_mu);
    for(const struct bc_image *i=bc_images[bc_image_bucket(img)];i;i=i->next)
        if(i->image==img){w=i->extent.width;break;}
    pthread_mutex_unlock(&r47_image_mu);
    return w;
}
static VKAPI_ATTR void VKAPI_CALL p88_up(VkCommandBuffer cb,VkBuffer buf,VkImage img,VkImageLayout l,uint32_t n,const VkBufferImageCopy *r){
    const uint32_t w=p88_image_width(img);
    if(w&&w!=MC7_TM_ROW&&mc7_tm_n_up){
        unsigned long long k=atomic_fetch_add_explicit(&p88_direct,1,memory_order_relaxed)+1;
        if(k==1||!(k&65535u))LOGI("P88 upload %llu straight on (image %u texels wide; %llu through the mirror)",k,w,
                                  (unsigned long long)atomic_load_explicit(&p88_through,memory_order_relaxed));
        mc7_tm_n_up(cb,buf,img,l,n,r);
        return;
    }
    atomic_fetch_add_explicit(&p88_through,1,memory_order_relaxed);
    mc7_tm_up(cb,buf,img,l,n,r);
}
/* Put in front of the mirror's hook only where the mirror has put it (its own wrap returned mc7_tm_up). */
static PFN_vkVoidFunction p88_wrap(const char *name,PFN_vkVoidFunction f){
    if(f&&f==(PFN_vkVoidFunction)mc7_tm_up&&name&&!strcmp(name,"vkCmdCopyBufferToImage")&&p88_on())return (PFN_vkVoidFunction)p88_up;
    return f;
}
