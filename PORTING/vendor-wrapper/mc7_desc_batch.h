/* SPDX-License-Identifier: GPL-3.0-or-later
 * Small reserve of fresh, unwritten descriptor sets for the exact NXNative
 * conventional per-submission pools. Never reuse a set already returned.
 * Native pool reset/destroy governs all Vulkan objects. */
#pragma once
#define R60_DESC_BATCH 4u
struct r60_desc_pool {
    VkDevice dev; VkDescriptorPool pool; VkDescriptorSetLayout layout,last;
    VkDescriptorSet pending[R60_DESC_BATCH-1]; unsigned count; bool abandoned;
    struct r60_desc_pool *next;
};
static pthread_mutex_t r60_desc_mu=PTHREAD_MUTEX_INITIALIZER;
static struct r60_desc_pool *r60_desc_pools;
static atomic_uint_fast64_t r60_desc_saved,r60_desc_batches,r60_desc_fallbacks;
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
    for(struct r60_desc_pool *p=r60_desc_pools;p;p=p->next)
        if(p->dev==dev&&p->pool==pool)return p;
    return NULL;
}
static void r60_desc_cleanup(VkDevice dev,VkDescriptorPool pool,bool all){
    pthread_mutex_lock(&r60_desc_mu);
    struct r60_desc_pool **p=&r60_desc_pools;
    while(*p){
        if((*p)->dev==dev&&(all||(*p)->pool==pool)){
            struct r60_desc_pool *x=*p;*p=x->next;free(x);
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
    PFN_vkAllocateDescriptorSets fn=(PFN_vkAllocateDescriptorSets)r56_cached_proc(dev,"vkAllocateDescriptorSets");
    if(!fn)return VK_ERROR_INITIALIZATION_FAILED;
    if(!ai||ai->pNext||ai->descriptorSetCount!=1||!ai->pSetLayouts||!out)return fn(dev,ai,out);
    VkDescriptorSetLayout l=ai->pSetLayouts[0];
    pthread_mutex_lock(&r60_desc_mu);
    struct r60_desc_pool *p=r60_desc_find(dev,ai->descriptorPool);
    if(!p){pthread_mutex_unlock(&r60_desc_mu);return fn(dev,ai,out);}
    if(p->count&&p->layout==l){
        *out=p->pending[--p->count];p->last=l;pthread_mutex_unlock(&r60_desc_mu);
        uint64_t k=atomic_fetch_add_explicit(&r60_desc_saved,1,memory_order_relaxed)+1;
        if(k<=4||!(k&65535u))LOGI("R60 fresh descriptor reserve hits=%llu batches=%llu fallbacks=%llu",
            (unsigned long long)k,(unsigned long long)atomic_load(&r60_desc_batches),(unsigned long long)atomic_load(&r60_desc_fallbacks));
        return VK_SUCCESS;
    }
    bool batch=!p->abandoned&&!p->count&&p->last==l;p->last=l;
    pthread_mutex_unlock(&r60_desc_mu);
    /* Vulkan requires external synchronization of this pool. Layout is
     * live during allocation. No lock held over vendor allocation. */
    if(batch){
        VkDescriptorSetLayout layouts[R60_DESC_BATCH]={l,l,l,l};
        VkDescriptorSet fresh[R60_DESC_BATCH]={0};
        VkDescriptorSetAllocateInfo multi=*ai;multi.descriptorSetCount=R60_DESC_BATCH;multi.pSetLayouts=layouts;
        VkResult r=fn(dev,&multi,fresh);
        if(r==VK_SUCCESS){
            *out=fresh[0];pthread_mutex_lock(&r60_desc_mu);
            p->layout=l;p->count=R60_DESC_BATCH-1;memcpy(p->pending,fresh+1,sizeof(p->pending));
            pthread_mutex_unlock(&r60_desc_mu);
            atomic_fetch_add_explicit(&r60_desc_batches,1,memory_order_relaxed);return r;
        }
        /* Failed multi allocation allocates no sets (Vulkan contract).
         * The original one-set request still gets its chance. */
        atomic_fetch_add_explicit(&r60_desc_fallbacks,1,memory_order_relaxed);
        if(r!=VK_ERROR_OUT_OF_POOL_MEMORY&&r!=VK_ERROR_FRAGMENTED_POOL&&r!=VK_ERROR_OUT_OF_HOST_MEMORY&&r!=VK_ERROR_OUT_OF_DEVICE_MEMORY)return r;
    }
    return fn(dev,ai,out);
}
static VKAPI_ATTR VkResult VKAPI_CALL r60_reset_desc_pool(VkDevice dev,VkDescriptorPool pool,VkDescriptorPoolResetFlags flags){
    PFN_vkResetDescriptorPool fn=(PFN_vkResetDescriptorPool)r56_cached_proc(dev,"vkResetDescriptorPool");
    if(!fn)return VK_ERROR_INITIALIZATION_FAILED;
    VkResult r=fn(dev,pool,flags);
    if(!r){pthread_mutex_lock(&r60_desc_mu);struct r60_desc_pool *p=r60_desc_find(dev,pool);
        if(p){p->count=0;p->abandoned=false;p->layout=p->last=VK_NULL_HANDLE;}pthread_mutex_unlock(&r60_desc_mu);}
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
        if(p->last==l)p->last=VK_NULL_HANDLE;
    }
    pthread_mutex_unlock(&r60_desc_mu);
    PFN_vkDestroyDescriptorSetLayout fn=(PFN_vkDestroyDescriptorSetLayout)r56_cached_proc(dev,"vkDestroyDescriptorSetLayout");if(fn)fn(dev,l,a);
}
