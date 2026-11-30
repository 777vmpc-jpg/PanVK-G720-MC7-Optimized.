/* SPDX-License-Identifier: GPL-3.0-or-later
 * Small reserve of fresh, unwritten descriptor sets for the exact NXNative
 * conventional per-submission pools. Never reuse a set already returned.
 * Native pool reset/destroy governs all Vulkan objects. */
#pragma once
#define R60_DESC_BATCH 4u
#define R61_DESC_MAX 8u
struct r60_desc_pool {
    VkDevice dev; VkDescriptorPool pool; VkDescriptorSetLayout layout,last;
    VkDescriptorSet pending[R61_DESC_MAX-1]; unsigned count,streak; bool abandoned,small_only;
    VkDescriptorSetLayout other_layout,previous;
    VkDescriptorSet other[R61_DESC_MAX-1];unsigned other_count;
    struct r60_desc_pool *next;
};
static pthread_mutex_t r60_desc_mu=PTHREAD_MUTEX_INITIALIZER;
static struct r60_desc_pool *r60_desc_pools;
static atomic_uint_fast64_t r60_desc_saved,r60_desc_batches,r60_desc_fallbacks,r61_large_batches,r70_other_hits,r70_other_batches;
/* All pointer accesses are under r60_desc_mu. Invalidate positive memo
 * before freeing a tracked pool; reset and layout destroy keep it live. */
static uint64_t r61_pool_epoch=1;
static _Thread_local struct {VkDevice dev;VkDescriptorPool pool;struct r60_desc_pool *p;uint64_t epoch;} r61_pool_memo;
static bool r60_desc_enabled(void){
    const char *host=getenv("DM_BUILD_COMMIT"),*opt=getenv("MC7_DESC_BATCH");
    return nx_compat_mode()&&host&&!strcmp(host,"21d8242068b9")&&!r58_push_requested()&&(!opt||strcmp(opt,"0"));
}
static bool r60_desc_shape(const VkDescriptorPoolCreateInfo *ci){
    if(!ci||ci->pNext||ci->flags||ci->maxSets!=1024||ci->poolSizeCount!=8||!ci->pPoolSizes)return false;
    static const VkDescriptorPoolSize shape[]={
        {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,8192},{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,2048},
        {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,8192},{VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,1024},
        {VK_DESCRIPTOR_TYPE_SAMPLER,1024},{VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,1024},
        {VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER,256},{VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER,256}};
    for(unsigned i=0;i<8;i++)if(ci->pPoolSizes[i].type!=shape[i].type||ci->pPoolSizes[i].descriptorCount!=shape[i].descriptorCount)return false;
    return true;
}
static struct r60_desc_pool *r60_desc_find(VkDevice dev,VkDescriptorPool pool){
    if(r61_pool_memo.epoch==r61_pool_epoch&&r61_pool_memo.dev==dev&&r61_pool_memo.pool==pool&&r61_pool_memo.p)return r61_pool_memo.p;
    for(struct r60_desc_pool *p=r60_desc_pools;p;p=p->next)
        if(p->dev==dev&&p->pool==pool){r61_pool_memo.dev=dev;r61_pool_memo.pool=pool;r61_pool_memo.p=p;r61_pool_memo.epoch=r61_pool_epoch;return p;}
    return NULL;
}
static void r60_desc_cleanup(VkDevice dev,VkDescriptorPool pool,bool all){
    pthread_mutex_lock(&r60_desc_mu);
    struct r60_desc_pool **p=&r60_desc_pools;
    while(*p){
        if((*p)->dev==dev&&(all||(*p)->pool==pool)){
            struct r60_desc_pool *x=*p;*p=x->next;++r61_pool_epoch;free(x);
        }else p=&(*p)->next;
    }
    pthread_mutex_unlock(&r60_desc_mu);
}
static VKAPI_ATTR VkResult VKAPI_CALL r60_create_desc_pool(VkDevice dev,const VkDescriptorPoolCreateInfo *ci,
    const VkAllocationCallbacks *a,VkDescriptorPool *out){
    PFN_vkCreateDescriptorPool fn=(PFN_vkCreateDescriptorPool)r56_cached_proc(dev,"vkCreateDescriptorPool");
    if(!fn)return VK_ERROR_INITIALIZATION_FAILED;
    VkResult r=fn(dev,ci,a,out);
    if(!r&&!a&&r60_desc_enabled()&&r60_desc_shape(ci)){
        struct r60_desc_pool *p=calloc(1,sizeof(*p));
        if(p){p->dev=dev;p->pool=*out;pthread_mutex_lock(&r60_desc_mu);
            p->next=r60_desc_pools;r60_desc_pools=p;pthread_mutex_unlock(&r60_desc_mu);}
    }
    return r;
}
static VKAPI_ATTR VkResult VKAPI_CALL r60_alloc_desc(VkDevice dev,const VkDescriptorSetAllocateInfo *ai,VkDescriptorSet *out){
    if(!ai||ai->pNext||ai->descriptorSetCount!=1||!ai->pSetLayouts||!out){
        PFN_vkAllocateDescriptorSets fn=(PFN_vkAllocateDescriptorSets)r56_cached_proc(dev,"vkAllocateDescriptorSets");
        return fn?fn(dev,ai,out):VK_ERROR_INITIALIZATION_FAILED;
    }
    VkDescriptorSetLayout l=ai->pSetLayouts[0];
    pthread_mutex_lock(&r60_desc_mu);
    struct r60_desc_pool *p=r60_desc_find(dev,ai->descriptorPool);
    if(!p){pthread_mutex_unlock(&r60_desc_mu);
        PFN_vkAllocateDescriptorSets fn=(PFN_vkAllocateDescriptorSets)r56_cached_proc(dev,"vkAllocateDescriptorSets");
        return fn?fn(dev,ai,out):VK_ERROR_INITIALIZATION_FAILED;}
    bool repeated=p->last==l||p->previous==l;
    if(p->last==l){if(p->streak<8)p->streak++;}else p->streak=1;
    p->previous=p->last;p->last=l;
    bool first=p->count&&p->layout==l,second=p->other_count&&p->other_layout==l;
    if(first||second){
        if(first)*out=p->pending[--p->count];
        else {*out=p->other[--p->other_count];atomic_fetch_add_explicit(&r70_other_hits,1,memory_order_relaxed);}
        pthread_mutex_unlock(&r60_desc_mu);
        uint64_t k=atomic_fetch_add_explicit(&r60_desc_saved,1,memory_order_relaxed)+1;
        if(k<=4||!(k&65535u))LOGI("R61 fresh descriptor reserve hits=%llu batches=%llu fallbacks=%llu large_batches=%llu dual_hits=%llu dual_batches=%llu",
            (unsigned long long)k,(unsigned long long)atomic_load(&r60_desc_batches),(unsigned long long)atomic_load(&r60_desc_fallbacks),(unsigned long long)atomic_load(&r61_large_batches),(unsigned long long)atomic_load(&r70_other_hits),(unsigned long long)atomic_load(&r70_other_batches));
        return VK_SUCCESS;
    }
    unsigned reserved=p->count+p->other_count;
    bool use_other=p->count!=0;
    unsigned batch_size=(!p->small_only&&p->streak>=8)?R61_DESC_MAX:R60_DESC_BATCH;
    /* At most seven never-returned sets across both layouts. Preserve
     * the old 4/8 policy for a single layout and permit a second only
     * when there is room for a full 4-set allocation. */
    if(batch_size-1>R61_DESC_MAX-1-reserved)batch_size=R60_DESC_BATCH;
    bool batch=!p->abandoned&&repeated&&(!p->count||!p->other_count)&&
        batch_size-1<=R61_DESC_MAX-1-reserved;
    pthread_mutex_unlock(&r60_desc_mu);
    /* Vulkan requires external synchronization of this pool. Layout is
     * live during allocation. No lock held over vendor allocation. */
    PFN_vkAllocateDescriptorSets fn=(PFN_vkAllocateDescriptorSets)r56_cached_proc(dev,"vkAllocateDescriptorSets");
    if(!fn)return VK_ERROR_INITIALIZATION_FAILED;
    if(batch){
        VkDescriptorSetLayout layouts[R61_DESC_MAX];for(unsigned i=0;i<batch_size;i++)layouts[i]=l;
        VkDescriptorSet fresh[R61_DESC_MAX]={0};
        VkDescriptorSetAllocateInfo multi=*ai;multi.descriptorSetCount=batch_size;multi.pSetLayouts=layouts;
        VkResult r=fn(dev,&multi,fresh);
        if(r==VK_SUCCESS){
            *out=fresh[0];pthread_mutex_lock(&r60_desc_mu);
            if(use_other){p->other_layout=l;p->other_count=batch_size-1;memcpy(p->other,fresh+1,p->other_count*sizeof(*p->other));
                atomic_fetch_add_explicit(&r70_other_batches,1,memory_order_relaxed);}
            else{p->layout=l;p->count=batch_size-1;memcpy(p->pending,fresh+1,p->count*sizeof(*p->pending));}
            if(batch_size==R61_DESC_MAX)atomic_fetch_add_explicit(&r61_large_batches,1,memory_order_relaxed);
            pthread_mutex_unlock(&r60_desc_mu);
            atomic_fetch_add_explicit(&r60_desc_batches,1,memory_order_relaxed);return r;
        }
        /* Failed multi allocation allocates no sets (Vulkan contract).
         * The original one-set request still gets its chance. */
        atomic_fetch_add_explicit(&r60_desc_fallbacks,1,memory_order_relaxed);
        if(batch_size==R61_DESC_MAX){pthread_mutex_lock(&r60_desc_mu);p->small_only=true;pthread_mutex_unlock(&r60_desc_mu);}
        if(r!=VK_ERROR_OUT_OF_POOL_MEMORY&&r!=VK_ERROR_FRAGMENTED_POOL&&r!=VK_ERROR_OUT_OF_HOST_MEMORY&&r!=VK_ERROR_OUT_OF_DEVICE_MEMORY)return r;
    }
    return fn(dev,ai,out);
}
static VKAPI_ATTR VkResult VKAPI_CALL r60_reset_desc_pool(VkDevice dev,VkDescriptorPool pool,VkDescriptorPoolResetFlags flags){
    PFN_vkResetDescriptorPool fn=(PFN_vkResetDescriptorPool)r56_cached_proc(dev,"vkResetDescriptorPool");
    if(!fn)return VK_ERROR_INITIALIZATION_FAILED;
    VkResult r=fn(dev,pool,flags);
    if(!r){pthread_mutex_lock(&r60_desc_mu);struct r60_desc_pool *p=r60_desc_find(dev,pool);
        if(p){p->count=p->other_count=0;p->streak=0;p->small_only=false;p->abandoned=false;p->layout=p->other_layout=p->last=p->previous=VK_NULL_HANDLE;}pthread_mutex_unlock(&r60_desc_mu);}
    return r;
}
static VKAPI_ATTR void VKAPI_CALL r60_destroy_desc_pool(VkDevice dev,VkDescriptorPool pool,const VkAllocationCallbacks *a){
    r60_desc_cleanup(dev,pool,false);
    PFN_vkDestroyDescriptorPool fn=(PFN_vkDestroyDescriptorPool)r56_cached_proc(dev,"vkDestroyDescriptorPool");if(fn)fn(dev,pool,a);
}
static VKAPI_ATTR void VKAPI_CALL r60_destroy_desc_layout(VkDevice dev,VkDescriptorSetLayout l,const VkAllocationCallbacks *a){
    pthread_mutex_lock(&r60_desc_mu);
    for(struct r60_desc_pool *p=r60_desc_pools;p;p=p->next)if(p->dev==dev){
        if(p->layout==l){if(p->count)p->abandoned=true;p->count=0;p->layout=VK_NULL_HANDLE;}
        if(p->other_layout==l){if(p->other_count)p->abandoned=true;p->other_count=0;p->other_layout=VK_NULL_HANDLE;}
        if(p->last==l){p->last=VK_NULL_HANDLE;p->streak=0;}
        if(p->previous==l)p->previous=VK_NULL_HANDLE;
    }
    pthread_mutex_unlock(&r60_desc_mu);
    PFN_vkDestroyDescriptorSetLayout fn=(PFN_vkDestroyDescriptorSetLayout)r56_cached_proc(dev,"vkDestroyDescriptorSetLayout");if(fn)fn(dev,l,a);
}
