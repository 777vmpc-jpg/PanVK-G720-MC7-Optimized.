/* SPDX-License-Identifier: GPL-3.0-or-later
 * P48 (118.40.93): the host's bindless tables never name a dead or empty view.
 *
 * mc7_bindless_fill.h gives every slot of the host's pool tables the zero
 * texture once, when the set is allocated. After that the host writes a slot
 * when it makes a texture, but on a device without null descriptors it skips
 * the write when the texture has no image (vka_tex.c: a null view is never
 * written), so when the image cache evicts a texture its slot keeps the view
 * the host has just destroyed, and a shader that reads the texture through
 * the pool reads freed memory until the image is made again. Here:
 *   - a host write of a null view into the tables is written as the zero view;
 *   - the view each slot holds is remembered; when the host destroys a view
 *     that a slot still names (after MC7_DEFER_DESTROY's hold, right before the
 *     driver's destroy) the slot is written with the zero view first;
 *   - the zero image is cleared and put in GENERAL in the first command
 *     buffers the host records (it was only zeroed memory in an undefined
 *     layout before).
 * MC7_BINDLESS_GUARD=0: off (the fill alone, as 118.40.92).
 */
#pragma once

static pthread_mutex_t p48_mu=PTHREAD_MUTEX_INITIALIZER;
static uint64_t *p48_slot[3];            /* per binding (0 sampled, 2 storage): the view each slot holds (0: the zero view or unknown) */
static uint32_t p48_nslot[3];
static uint32_t p48_bloom[65536];        /* counting filter of the views slots hold */
static atomic_uint_fast64_t p48_nulls,p48_dead,p48_scans,p48_primes;

static int p48_on(void){
    static atomic_int on=-1;
    int o=atomic_load(&on);
    if(o>=0)return o;
    const char *e=getenv("MC7_BINDLESS_GUARD");
    o=p40_bl_on()&&!(e&&!strcmp(e,"0"));
    atomic_store(&on,o);
    LOGI("P48 bindless guard: %s (null and destroyed views in the pool tables become the zero texture; MC7_BINDLESS_GUARD=0 off)",o?"on":"off");
    return o;
}
static unsigned p48_h(uint64_t v){v^=v>>29;v*=UINT64_C(0xbf58476d1ce4e5b9);v^=v>>32;return (unsigned)(v&65535u);}
/* Caller holds p48_mu: slot k of binding b now holds v (0: the zero view). */
static void p48_put(uint32_t b,uint32_t k,uint64_t v){
    if(b>2||!p48_slot[b]||k>=p48_nslot[b])return;
    uint64_t old=p48_slot[b][k];
    if(old==v)return;
    if(old&&p48_bloom[p48_h(old)])p48_bloom[p48_h(old)]--;
    if(v)p48_bloom[p48_h(v)]++;
    p48_slot[b][k]=v;
}
static bool p48_alloc_locked(void){
    for(uint32_t b=0;b<3;b+=2){
        if(p48_slot[b]||!p40_bl_count[b])continue;
        p48_slot[b]=calloc(p40_bl_count[b],sizeof(uint64_t));
        if(!p48_slot[b])return false;
        p48_nslot[b]=p40_bl_count[b];
    }
    return true;
}
/* vkUpdateDescriptorSets: writes into the tables are noted; null image views become the zero view. */
static VKAPI_ATTR void VKAPI_CALL p48_update_sets(VkDevice dev,uint32_t n,const VkWriteDescriptorSet *w,
    uint32_t m,const VkCopyDescriptorSet *c){
    const uintptr_t set=atomic_load(&p40_bl_set_h),zv=atomic_load(&p40_bl_zero_view);
    bool hit=false;
    if(set&&zv&&w&&p48_on())for(uint32_t i=0;i<n&&!hit;i++)hit=(uintptr_t)w[i].dstSet==set&&w[i].pImageInfo&&(w[i].dstBinding==0||w[i].dstBinding==2);
    if(!hit){mc7_tw_update_sets(dev,n,w,m,c);return;}
    const char *host=getenv("DM_BUILD_COMMIT");
    /* Exact b208 layout, same writes and same bindless bookkeeping on
     * every title. Older 0.2.2 retains its FC-only fast path. */
    const bool direct=p1_host_0221(host)||(p1_host_022(host)&&p1_title("/0100C49025D3E000"));
    size_t ni=0;
    bool needs_zero=false;
    for(uint32_t i=0;i<n;i++)if((uintptr_t)w[i].dstSet==set&&w[i].pImageInfo&&(w[i].dstBinding==0||w[i].dstBinding==2)){
        ni+=w[i].descriptorCount;
        if(direct&&!needs_zero)for(uint32_t k=0;k<w[i].descriptorCount;k++)
            if(!w[i].pImageInfo[k].imageView){needs_zero=true;break;}
    }
    /* B16: if no guarded image view is null, the original write array
     * is already the exact array the old P48 path would submit.
     * Keep registry and bloom updates in original order, with the same
     * lock and zero-view bookkeeping. Forward every write and copy,
     * including pNext, to the same downstream texel twin wrapper. */
    if(direct&&!needs_zero){
        pthread_mutex_lock(&p48_mu);
        if(p48_alloc_locked())for(uint32_t i=0;i<n;i++){
            if((uintptr_t)w[i].dstSet!=set||!w[i].pImageInfo||(w[i].dstBinding!=0&&w[i].dstBinding!=2))continue;
            for(uint32_t k=0;k<w[i].descriptorCount;k++){
                uintptr_t v=(uintptr_t)w[i].pImageInfo[k].imageView;
                p48_put(w[i].dstBinding,w[i].dstArrayElement+k,v==zv?0:(uint64_t)v);
            }
        }
        pthread_mutex_unlock(&p48_mu);
        mc7_tw_update_sets(dev,n,w,m,c);return;
    }
    /* B15 and MC7 151: only the supported host paths. Small bindless writes
     * do not need two heap allocations. Automatic storage remains
     * valid until the synchronous update returns. No descriptor
     * reuse, dropped writes, layout changes or new lifetime rules.
     * Keep the old heap path for large writes and other titles. */
    VkWriteDescriptorSet cw_small[16];
    VkDescriptorImageInfo ci_small[64];
    const bool small=n<=16u&&ni<=64u&&direct;
    VkWriteDescriptorSet *cw=small?cw_small:malloc((size_t)n*sizeof(*cw));
    VkDescriptorImageInfo *ci=small?ci_small:malloc((ni?ni:1)*sizeof(*ci));
    if(!cw||!ci){if(!small){free(cw);free(ci);}mc7_tw_update_sets(dev,n,w,m,c);return;}
    size_t at=0;uint64_t nulls=0;
    pthread_mutex_lock(&p48_mu);
    bool rec=p48_alloc_locked();
    for(uint32_t i=0;i<n;i++){
        cw[i]=w[i];
        if((uintptr_t)w[i].dstSet!=set||!w[i].pImageInfo||(w[i].dstBinding!=0&&w[i].dstBinding!=2))continue;
        VkDescriptorImageInfo *dst=ci+at;
        for(uint32_t k=0;k<w[i].descriptorCount;k++){
            dst[k]=w[i].pImageInfo[k];
            if(!dst[k].imageView){dst[k].imageView=(VkImageView)zv;dst[k].imageLayout=VK_IMAGE_LAYOUT_GENERAL;nulls++;}
            if(rec)p48_put(w[i].dstBinding,w[i].dstArrayElement+k,(uintptr_t)dst[k].imageView==zv?0:(uint64_t)(uintptr_t)dst[k].imageView);
        }
        cw[i].pImageInfo=dst;at+=w[i].descriptorCount;
    }
    pthread_mutex_unlock(&p48_mu);
    mc7_tw_update_sets(dev,n,cw,m,c);
    if(!small){free(cw);free(ci);}
    if(nulls){
        uint64_t t=atomic_fetch_add(&p48_nulls,nulls)+nulls;
        if(t==nulls||(!(t&(t-1))&&t>=1024))LOGI("P48 bindless guard: %llu null views written as the zero texture",(unsigned long long)t);
    }
}
/* vkDestroyImageView (reached after MC7_DEFER_DESTROY's hold): slots that still name the view get the zero view first. */
static VKAPI_ATTR void VKAPI_CALL p48_destroy_view(VkDevice dev,VkImageView v,const VkAllocationCallbacks *a){
    const uintptr_t set=atomic_load(&p40_bl_set_h),zv=atomic_load(&p40_bl_zero_view);
    static atomic_int dz=-1;int z=atomic_load(&dz);
    if(z<0){const char *e=getenv("MC7_BINDLESS_DEAD_ZERO");z=e&&!strcmp(e,"1");atomic_store(&dz,z);}
    /* 118.40.94: off by default (the zero texture turned the crowd's cards black); the evictions behind it are now avoided (P49) */
    if(z&&v&&set&&zv&&p48_on()){
        uint64_t key=(uint64_t)(uintptr_t)v;
        pthread_mutex_lock(&p48_mu);
        if(p48_bloom[p48_h(key)]){
            PFN_vkUpdateDescriptorSets up=(PFN_vkUpdateDescriptorSets)r56_cached_proc(dev,"vkUpdateDescriptorSets");
            uint64_t found=0;
            atomic_fetch_add(&p48_scans,1);
            for(uint32_t b=0;b<3&&up;b+=2){
                const VkDescriptorType ty=b?VK_DESCRIPTOR_TYPE_STORAGE_IMAGE:VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
                for(uint32_t k=0;k<p48_nslot[b];k++){
                    if(p48_slot[b][k]!=key)continue;
                    VkDescriptorImageInfo ii={VK_NULL_HANDLE,(VkImageView)zv,VK_IMAGE_LAYOUT_GENERAL};
                    VkWriteDescriptorSet w={.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,.dstSet=(VkDescriptorSet)set,.dstBinding=b,
                        .dstArrayElement=k,.descriptorCount=1,.descriptorType=ty,.pImageInfo=&ii};
                    up(dev,1,&w,0,NULL);
                    p48_put(b,k,0);found++;
                }
            }
            if(found){
                uint64_t t=atomic_fetch_add(&p48_dead,found)+found;
                if(t==found||(!(t&(t-1))&&t>=64))LOGI("P48 bindless guard: %llu slots that named a destroyed view now hold the zero texture",(unsigned long long)t);
            }
        }
        pthread_mutex_unlock(&p48_mu);
    }
    PFN_vkDestroyImageView fn=(PFN_vkDestroyImageView)r56_cached_proc(dev,"vkDestroyImageView");
    if(fn)fn(dev,v,a);
}
/* vkBeginCommandBuffer: the zero image cleared and put in GENERAL in the first primary command buffers. */
static VKAPI_ATTR VkResult VKAPI_CALL p48_begin(VkCommandBuffer cb,const VkCommandBufferBeginInfo *bi){
    VkResult r=bc_begin(cb,bi);
    const uintptr_t img=atomic_load(&p40_bl_zero_img);
    if(r!=VK_SUCCESS||!img||(bi&&bi->pInheritanceInfo)||!p48_on())return r;
    uint64_t k=atomic_load(&p48_primes);
    if(k>=8)return r;
    struct bc_cmd *c=bc_find_cmd(cb);
    if(!c||!c->dev)return r;
    PFN_vkCmdPipelineBarrier bar=(PFN_vkCmdPipelineBarrier)r56_cached_proc(c->dev,"vkCmdPipelineBarrier");
    PFN_vkCmdClearColorImage clr=(PFN_vkCmdClearColorImage)r56_cached_proc(c->dev,"vkCmdClearColorImage");
    if(!bar||!clr)return r;
    k=atomic_fetch_add(&p48_primes,1);
    if(k>=8)return r;
    const VkImageSubresourceRange rg={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
    VkImageMemoryBarrier b0={.sType=VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,.srcAccessMask=0,.dstAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT,
        .oldLayout=k?VK_IMAGE_LAYOUT_GENERAL:VK_IMAGE_LAYOUT_UNDEFINED,.newLayout=VK_IMAGE_LAYOUT_GENERAL,
        .srcQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED,.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED,.image=(VkImage)img,.subresourceRange=rg};
    bar(cb,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,NULL,0,NULL,1,&b0);
    const VkClearColorValue z={{0.f,0.f,0.f,0.f}};
    clr(cb,(VkImage)img,VK_IMAGE_LAYOUT_GENERAL,&z,1,&rg);
    VkImageMemoryBarrier b1=b0;b1.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;b1.dstAccessMask=VK_ACCESS_SHADER_READ_BIT;
    b1.oldLayout=VK_IMAGE_LAYOUT_GENERAL;
    bar(cb,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,0,NULL,0,NULL,1,&b1);
    if(!k)LOGI("P48 bindless guard: zero texture cleared and in GENERAL from the first command buffer");
    return r;
}
