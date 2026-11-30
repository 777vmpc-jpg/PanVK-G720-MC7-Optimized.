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
    VkDescriptorSetLayout previous2,previous3;
    struct {VkDescriptorSetLayout layout;VkDescriptorSet pending[R61_DESC_MAX-1];unsigned count;} extra[2];
    uint64_t layout_epoch;
    struct r60_desc_pool *next;
};
static pthread_mutex_t r60_desc_mu=PTHREAD_MUTEX_INITIALIZER;
static struct r60_desc_pool *r60_desc_pools;
static atomic_uint_fast64_t r60_desc_saved,r60_desc_batches,r60_desc_fallbacks,r61_large_batches,r70_other_hits,r70_other_batches;
/* Vulkan externally synchronizes allocation/reset/destroy of each pool.
 * Registry mutations use the mutex. A positive TLS hit needs no registry
 * lock; only its owning pool's externally synchronized state is accessed.
 * Layout destruction publishes an epoch, never writes another pool's state. */
static atomic_uint_fast64_t r61_pool_epoch=1,r71_layout_epoch=1;
static atomic_uint_fast64_t r71_pool_fast,r71_pool_slow,r72_extra_hits,r72_extra_batches,r72_small_batches;
static _Thread_local struct {VkDevice dev;VkDescriptorPool pool;struct r60_desc_pool *p;uint64_t epoch;} r61_pool_memo[64];
/* R78: these counters are diagnostics only, not lifetime or allocation
 * state. Amortize shared atomic RMW on each hot-path allocation. Flush on
 * each 128 events, pool reset/destroy and device cleanup. A thread exiting
 * without those calls may leave up to 127 events per counter unreported. */
static _Thread_local unsigned r78_fast_pending,r78_saved_pending,r78_other_pending,r78_extra_pending;
static inline uint64_t r78_desc_flush_count(atomic_uint_fast64_t *total,unsigned *pending){
    unsigned n=*pending;
    if(!n)return 0;
    *pending=0;
    return atomic_fetch_add_explicit(total,n,memory_order_relaxed)+n;
}
static inline uint64_t r78_desc_count(atomic_uint_fast64_t *total,unsigned *pending){
    return ++*pending>=128?r78_desc_flush_count(total,pending):0;
}
static atomic_uint_fast64_t r78_report_epoch;
static inline void r78_desc_report(uint64_t k){
    if(!k)return;
    uint_fast64_t epoch=1+(k>>16),old=atomic_load_explicit(&r78_report_epoch,memory_order_relaxed);
    if(epoch<=old||!atomic_compare_exchange_strong_explicit(&r78_report_epoch,&old,epoch,memory_order_relaxed,memory_order_relaxed))return;
    LOGI("R78 fresh descriptor reserve hits=%llu batches=%llu fallbacks=%llu large_batches=%llu dual_hits=%llu dual_batches=%llu pool_fast=%llu pool_slow=%llu extra_hits=%llu extra_batches=%llu small_batches=%llu",
            (unsigned long long)k,(unsigned long long)atomic_load(&r60_desc_batches),(unsigned long long)atomic_load(&r60_desc_fallbacks),(unsigned long long)atomic_load(&r61_large_batches),(unsigned long long)atomic_load(&r70_other_hits),(unsigned long long)atomic_load(&r70_other_batches),(unsigned long long)atomic_load(&r71_pool_fast),(unsigned long long)atomic_load(&r71_pool_slow),(unsigned long long)atomic_load(&r72_extra_hits),(unsigned long long)atomic_load(&r72_extra_batches),(unsigned long long)atomic_load(&r72_small_batches));
}
static inline void r78_desc_flush(void){
    r78_desc_flush_count(&r71_pool_fast,&r78_fast_pending);
    r78_desc_flush_count(&r70_other_hits,&r78_other_pending);
    r78_desc_flush_count(&r72_extra_hits,&r78_extra_pending);
    r78_desc_report(r78_desc_flush_count(&r60_desc_saved,&r78_saved_pending));
}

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
    uint64_t key=(uint64_t)(uintptr_t)pool^(uint64_t)(uintptr_t)dev;
    unsigned slot=(unsigned)((key^(key>>11)^(key>>22))&63u);
    uint64_t epoch=atomic_load_explicit(&r61_pool_epoch,memory_order_acquire);
    if(r61_pool_memo[slot].epoch==epoch&&r61_pool_memo[slot].dev==dev&&r61_pool_memo[slot].pool==pool&&r61_pool_memo[slot].p){
        r78_desc_count(&r71_pool_fast,&r78_fast_pending);
        return r61_pool_memo[slot].p;
    }
    atomic_fetch_add_explicit(&r71_pool_slow,1,memory_order_relaxed);
    pthread_mutex_lock(&r60_desc_mu);
    struct r60_desc_pool *p=r60_desc_pools;
    while(p&&(p->dev!=dev||p->pool!=pool))p=p->next;
    if(p){r61_pool_memo[slot].dev=dev;r61_pool_memo[slot].pool=pool;r61_pool_memo[slot].p=p;
        r61_pool_memo[slot].epoch=atomic_load_explicit(&r61_pool_epoch,memory_order_relaxed);}
    pthread_mutex_unlock(&r60_desc_mu);
    return p;
}
static void r71_layout_refresh(struct r60_desc_pool *p){
    uint64_t epoch=atomic_load_explicit(&r71_layout_epoch,memory_order_acquire);
    if(p->layout_epoch==epoch)return;
    /* Conservatively discard every pending set when any layout is destroyed.
     * No handle from a destroyed/recreated layout can match a stale reserve.
     * Do not replenish discarded reserves before reset (pool flags forbid free). */
    if(p->count||p->other_count||p->extra[0].count||p->extra[1].count)p->abandoned=true;
    memset(p->extra,0,sizeof(p->extra));p->previous2=p->previous3=VK_NULL_HANDLE;
    p->count=p->other_count=p->streak=0;
    p->layout=p->other_layout=p->last=p->previous=VK_NULL_HANDLE;
    p->layout_epoch=epoch;
}
static void r60_desc_cleanup(VkDevice dev,VkDescriptorPool pool,bool all){
    r78_desc_flush();
    pthread_mutex_lock(&r60_desc_mu);
    struct r60_desc_pool **p=&r60_desc_pools;
    while(*p){
        if((*p)->dev==dev&&(all||(*p)->pool==pool)){
            struct r60_desc_pool *x=*p;*p=x->next;atomic_fetch_add_explicit(&r61_pool_epoch,1,memory_order_release);free(x);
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
        if(p){p->dev=dev;p->pool=*out;p->layout_epoch=atomic_load_explicit(&r71_layout_epoch,memory_order_acquire);pthread_mutex_lock(&r60_desc_mu);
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
    struct r60_desc_pool *p=r60_desc_find(dev,ai->descriptorPool);
    if(!p){
        PFN_vkAllocateDescriptorSets fn=(PFN_vkAllocateDescriptorSets)r56_cached_proc(dev,"vkAllocateDescriptorSets");
        return fn?fn(dev,ai,out):VK_ERROR_INITIALIZATION_FAILED;}
    r71_layout_refresh(p);
    bool repeated=p->last==l||p->previous==l||p->previous2==l||p->previous3==l;
    if(p->last==l){if(p->streak<8)p->streak++;}else p->streak=1;
    p->previous3=p->previous2;p->previous2=p->previous;p->previous=p->last;p->last=l;
    bool first=p->count&&p->layout==l,second=p->other_count&&p->other_layout==l;
    int extra_hit=-1;
    for(unsigned i=0;i<2;i++)if(p->extra[i].count&&p->extra[i].layout==l){extra_hit=(int)i;break;}
    if(first||second||extra_hit>=0){
        if(first)*out=p->pending[--p->count];
        else if(second){*out=p->other[--p->other_count];r78_desc_count(&r70_other_hits,&r78_other_pending);}
        else {*out=p->extra[extra_hit].pending[--p->extra[extra_hit].count];r78_desc_count(&r72_extra_hits,&r78_extra_pending);}
        uint64_t k=r78_desc_count(&r60_desc_saved,&r78_saved_pending);
        r78_desc_report(k);
        return VK_SUCCESS;
    }
    unsigned reserved=p->count+p->other_count+p->extra[0].count+p->extra[1].count;
    int slot=!p->count?0:!p->other_count?1:!p->extra[0].count?2:!p->extra[1].count?3:-1;
    unsigned budget=R61_DESC_MAX-1-reserved;
    unsigned batch_size=(!p->small_only&&p->streak>=8)?R61_DESC_MAX:R60_DESC_BATCH;
    /* Never increase aggregate reserve. A third/fourth alternating layout
     * can use a two-set batch when only one spare slot remains. */
    if(batch_size-1>budget)batch_size=R60_DESC_BATCH;
    if(batch_size-1>budget)batch_size=2;
    bool batch=!p->abandoned&&repeated&&slot>=0&&batch_size-1<=budget;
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
            *out=fresh[0];
            if(p->layout_epoch!=atomic_load_explicit(&r71_layout_epoch,memory_order_acquire)){
                r71_layout_refresh(p);p->abandoned=true;
                atomic_fetch_add_explicit(&r60_desc_batches,1,memory_order_relaxed);return r;
            }
            if(slot==0){p->layout=l;p->count=batch_size-1;memcpy(p->pending,fresh+1,p->count*sizeof(*p->pending));}
            else if(slot==1){p->other_layout=l;p->other_count=batch_size-1;memcpy(p->other,fresh+1,p->other_count*sizeof(*p->other));
                atomic_fetch_add_explicit(&r70_other_batches,1,memory_order_relaxed);}
            else {unsigned e=(unsigned)slot-2;p->extra[e].layout=l;p->extra[e].count=batch_size-1;memcpy(p->extra[e].pending,fresh+1,p->extra[e].count*sizeof(*p->extra[e].pending));
                atomic_fetch_add_explicit(&r72_extra_batches,1,memory_order_relaxed);}
            if(batch_size==2)atomic_fetch_add_explicit(&r72_small_batches,1,memory_order_relaxed);
            if(batch_size==R61_DESC_MAX)atomic_fetch_add_explicit(&r61_large_batches,1,memory_order_relaxed);
            atomic_fetch_add_explicit(&r60_desc_batches,1,memory_order_relaxed);return r;
        }
        /* Failed multi allocation allocates no sets (Vulkan contract).
         * The original one-set request still gets its chance. */
        atomic_fetch_add_explicit(&r60_desc_fallbacks,1,memory_order_relaxed);
        if(batch_size==R61_DESC_MAX)p->small_only=true;
        if(r!=VK_ERROR_OUT_OF_POOL_MEMORY&&r!=VK_ERROR_FRAGMENTED_POOL&&r!=VK_ERROR_OUT_OF_HOST_MEMORY&&r!=VK_ERROR_OUT_OF_DEVICE_MEMORY)return r;
    }
    return fn(dev,ai,out);
}
static VKAPI_ATTR VkResult VKAPI_CALL r60_reset_desc_pool(VkDevice dev,VkDescriptorPool pool,VkDescriptorPoolResetFlags flags){
    PFN_vkResetDescriptorPool fn=(PFN_vkResetDescriptorPool)r56_cached_proc(dev,"vkResetDescriptorPool");
    if(!fn)return VK_ERROR_INITIALIZATION_FAILED;
    VkResult r=fn(dev,pool,flags);
    r78_desc_flush();
    if(!r){struct r60_desc_pool *p=r60_desc_find(dev,pool);
        if(p){memset(p->extra,0,sizeof(p->extra));p->previous2=p->previous3=VK_NULL_HANDLE;p->count=p->other_count=0;p->streak=0;p->small_only=false;p->abandoned=false;p->layout=p->other_layout=p->last=p->previous=VK_NULL_HANDLE;p->layout_epoch=atomic_load_explicit(&r71_layout_epoch,memory_order_acquire);}}
    return r;
}
static VKAPI_ATTR void VKAPI_CALL r60_destroy_desc_pool(VkDevice dev,VkDescriptorPool pool,const VkAllocationCallbacks *a){
    r60_desc_cleanup(dev,pool,false);
    PFN_vkDestroyDescriptorPool fn=(PFN_vkDestroyDescriptorPool)r56_cached_proc(dev,"vkDestroyDescriptorPool");if(fn)fn(dev,pool,a);
}
static VKAPI_ATTR void VKAPI_CALL r60_destroy_desc_layout(VkDevice dev,VkDescriptorSetLayout l,const VkAllocationCallbacks *a){
    atomic_fetch_add_explicit(&r71_layout_epoch,1,memory_order_release);
    PFN_vkDestroyDescriptorSetLayout fn=(PFN_vkDestroyDescriptorSetLayout)r56_cached_proc(dev,"vkDestroyDescriptorSetLayout");if(fn)fn(dev,l,a);
}
