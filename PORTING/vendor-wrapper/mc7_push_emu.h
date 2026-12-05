/* SPDX-License-Identifier: GPL-3.0-or-later
 * P40: VK_KHR_push_descriptor emulated in the bridge (118.40.29).
 *
 * The vendor driver's own vkCmdPushDescriptorSetKHR crashes in
 * libGLES_mali.so (R58, R60, and 118.40.22 on FC 27). Without push
 * descriptors the host does not mirror buffer-to-texture copies into the
 * guest's block-linear storage ("not mirrored into its storage: no push
 * descriptors"): Hogwarts' 1x1 cube textures (format 0x9a, six faces) and
 * FC 27's 1x1 textures stay unmirrored, while PanVK, which has push
 * descriptors, mirrors them and draws Hogwarts' lighting right.
 *
 * Emulation: a set layout created with the push flag is created without
 * it; a pipeline layout remembers its set layouts; a push allocates a set
 * from the command buffer's own descriptor pool, writes it with
 * vkUpdateDescriptorSets and binds it through bc_sets, so the BC decoder's
 * compute-state restoration sees it as any other bind. The pools are reset
 * when the command buffer begins or resets again and destroyed with it.
 * The vendor push entry point is never called.
 */
#pragma once

struct p40_pl_entry {
    VkPipelineLayout pl;
    uint32_t n;
    VkDescriptorSetLayout sets[32];
    struct p40_pl_entry *next;
};
struct p40_dsl_entry { VkDescriptorSetLayout l; struct p40_dsl_entry *next; };
static struct p40_pl_entry *p40_pl_map[256];
static struct p40_dsl_entry *p40_dsl_map[256];
static pthread_mutex_t p40_push_mu=PTHREAD_MUTEX_INITIALIZER;
static atomic_uint_fast64_t p40_push_calls,p40_push_failed;
static unsigned p40_hash(uint64_t h){return (unsigned)((h^(h>>9)^(h>>21))&255u);}

static bool p40_dsl_is_push(VkDescriptorSetLayout l){
    bool r=false;
    pthread_mutex_lock(&p40_push_mu);
    for(struct p40_dsl_entry *e=p40_dsl_map[p40_hash((uint64_t)(uintptr_t)l)];e;e=e->next)if(e->l==l){r=true;break;}
    pthread_mutex_unlock(&p40_push_mu);
    return r;
}
static VKAPI_ATTR VkResult VKAPI_CALL p40e_create_dsl(VkDevice dev,const VkDescriptorSetLayoutCreateInfo *ci,
    const VkAllocationCallbacks *a,VkDescriptorSetLayout *out){
    PFN_vkCreateDescriptorSetLayout fn=(PFN_vkCreateDescriptorSetLayout)r56_cached_proc(dev,"vkCreateDescriptorSetLayout");
    if(!fn)return VK_ERROR_INITIALIZATION_FAILED;
    if(!ci||!(ci->flags&VK_DESCRIPTOR_SET_LAYOUT_CREATE_PUSH_DESCRIPTOR_BIT_KHR))return fn(dev,ci,a,out);
    VkDescriptorSetLayoutCreateInfo m=*ci;
    m.flags&=~(VkDescriptorSetLayoutCreateFlags)VK_DESCRIPTOR_SET_LAYOUT_CREATE_PUSH_DESCRIPTOR_BIT_KHR;
    VkResult r=fn(dev,&m,a,out);
    if(r!=VK_SUCCESS)return r;
    struct p40_dsl_entry *e=calloc(1,sizeof(*e));
    if(e){
        e->l=*out;
        pthread_mutex_lock(&p40_push_mu);
        unsigned k=p40_hash((uint64_t)(uintptr_t)*out);e->next=p40_dsl_map[k];p40_dsl_map[k]=e;
        pthread_mutex_unlock(&p40_push_mu);
    }
    static atomic_uint reported;
    if(atomic_fetch_add(&reported,1)<4)LOGI("P40 push emulation: set layout with %u bindings made without the push flag",ci->bindingCount);
    return r;
}
static VKAPI_ATTR void VKAPI_CALL p40e_destroy_dsl(VkDevice dev,VkDescriptorSetLayout l,const VkAllocationCallbacks *a){
    pthread_mutex_lock(&p40_push_mu);
    struct p40_dsl_entry **p=&p40_dsl_map[p40_hash((uint64_t)(uintptr_t)l)];
    while(*p&&(*p)->l!=l)p=&(*p)->next;
    if(*p){struct p40_dsl_entry *e=*p;*p=e->next;free(e);}
    pthread_mutex_unlock(&p40_push_mu);
    r60_destroy_desc_layout(dev,l,a);
}
static VKAPI_ATTR VkResult VKAPI_CALL p40e_create_pl(VkDevice dev,const VkPipelineLayoutCreateInfo *ci,
    const VkAllocationCallbacks *a,VkPipelineLayout *out){
    PFN_vkCreatePipelineLayout fn=(PFN_vkCreatePipelineLayout)r56_cached_proc(dev,"vkCreatePipelineLayout");
    if(!fn)return VK_ERROR_INITIALIZATION_FAILED;
    VkResult r=fn(dev,ci,a,out);
    if(r!=VK_SUCCESS||!ci||!ci->setLayoutCount||ci->setLayoutCount>32)return r;
    bool any=false;
    for(uint32_t i=0;i<ci->setLayoutCount&&!any;i++)any=ci->pSetLayouts[i]&&p40_dsl_is_push(ci->pSetLayouts[i]);
    if(!any)return r;
    struct p40_pl_entry *e=calloc(1,sizeof(*e));
    if(!e)return r;
    e->pl=*out;e->n=ci->setLayoutCount;
    memcpy(e->sets,ci->pSetLayouts,ci->setLayoutCount*sizeof(VkDescriptorSetLayout));
    pthread_mutex_lock(&p40_push_mu);
    unsigned k=p40_hash((uint64_t)(uintptr_t)*out);e->next=p40_pl_map[k];p40_pl_map[k]=e;
    pthread_mutex_unlock(&p40_push_mu);
    return r;
}
static VKAPI_ATTR void VKAPI_CALL p40e_destroy_pl(VkDevice dev,VkPipelineLayout pl,const VkAllocationCallbacks *a){
    pthread_mutex_lock(&p40_push_mu);
    struct p40_pl_entry **p=&p40_pl_map[p40_hash((uint64_t)(uintptr_t)pl)];
    while(*p&&(*p)->pl!=pl)p=&(*p)->next;
    if(*p){struct p40_pl_entry *e=*p;*p=e->next;free(e);}
    pthread_mutex_unlock(&p40_push_mu);
    PFN_vkDestroyPipelineLayout fn=(PFN_vkDestroyPipelineLayout)r56_cached_proc(dev,"vkDestroyPipelineLayout");
    if(fn)fn(dev,pl,a);
}
static VkDescriptorSetLayout p40_pl_set(VkPipelineLayout pl,uint32_t set){
    VkDescriptorSetLayout r=VK_NULL_HANDLE;
    pthread_mutex_lock(&p40_push_mu);
    for(struct p40_pl_entry *e=p40_pl_map[p40_hash((uint64_t)(uintptr_t)pl)];e;e=e->next)
        if(e->pl==pl){if(set<e->n)r=e->sets[set];break;}
    pthread_mutex_unlock(&p40_push_mu);
    return r;
}
/* Pools of one command buffer: reset when it is recorded again. */
static void p40_push_pools_reset(struct bc_cmd *c){
    if(!c||!c->p40_npools)return;
    PFN_vkResetDescriptorPool rs=(PFN_vkResetDescriptorPool)r56_cached_proc(c->dev,"vkResetDescriptorPool");
    for(uint32_t i=0;i<c->p40_npools;i++)if(rs)rs(c->dev,c->p40_pools[i],0);
    c->p40_cur=0;
}
static void p40_push_pools_free(struct bc_cmd *c){
    if(!c||!c->p40_npools)return;
    PFN_vkDestroyDescriptorPool dp=(PFN_vkDestroyDescriptorPool)r56_cached_proc(c->dev,"vkDestroyDescriptorPool");
    for(uint32_t i=0;i<c->p40_npools;i++)if(dp)dp(c->dev,c->p40_pools[i],NULL);
    c->p40_npools=c->p40_cur=0;
}
static atomic_int p40_push_pool_flags=-1;   /* the first pool flags that allocated a set */
static VkDescriptorPool p40_push_pool_try(VkDevice dev,VkDescriptorPoolCreateFlags flags);
static VkDescriptorPool p40_push_pool_new(VkDevice dev){
    int f=atomic_load(&p40_push_pool_flags);
    return p40_push_pool_try(dev,f<0?0:(VkDescriptorPoolCreateFlags)f);
}
static VkDescriptorPool p40_push_pool_try(VkDevice dev,VkDescriptorPoolCreateFlags flags){
    PFN_vkCreateDescriptorPool cp=(PFN_vkCreateDescriptorPool)r56_cached_proc(dev,"vkCreateDescriptorPool");
    if(!cp)return VK_NULL_HANDLE;
    const VkDescriptorType types[]={VK_DESCRIPTOR_TYPE_SAMPLER,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER,
        VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER,VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER};
    VkDescriptorPoolSize sz[8];
    for(unsigned i=0;i<8;i++)sz[i]=(VkDescriptorPoolSize){.type=types[i],.descriptorCount=256};
    VkDescriptorPoolCreateInfo ci={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,.flags=flags,.maxSets=64,.poolSizeCount=8,.pPoolSizes=sz};
    VkDescriptorPool p=VK_NULL_HANDLE;
    VkResult r=cp(dev,&ci,NULL,&p);
    static atomic_uint logged;
    if(r!=VK_SUCCESS&&atomic_fetch_add(&logged,1)<4)LOGE("P40 push emulation: descriptor pool flags=0x%x result=%d",flags,r);
    return r==VK_SUCCESS?p:VK_NULL_HANDLE;
}
static VkDescriptorSet p40_push_alloc(struct bc_cmd *c,VkDescriptorSetLayout l){
    PFN_vkAllocateDescriptorSets al=(PFN_vkAllocateDescriptorSets)r56_cached_proc(c->dev,"vkAllocateDescriptorSets");
    if(!al)return VK_NULL_HANDLE;
    VkDescriptorSetAllocateInfo ai={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,.descriptorSetCount=1,.pSetLayouts=&l};
    while(c->p40_cur<16){
        if(c->p40_cur==c->p40_npools){
            VkDescriptorPool p=p40_push_pool_new(c->dev);
            if(!p)return VK_NULL_HANDLE;
            c->p40_pools[c->p40_npools++]=p;
        }
        ai.descriptorPool=c->p40_pools[c->p40_cur];
        VkDescriptorSet s=VK_NULL_HANDLE;
        VkResult r=al(c->dev,&ai,&s);
        if(r==VK_SUCCESS){
            if(atomic_load(&p40_push_pool_flags)<0)atomic_store(&p40_push_pool_flags,0);
            return s;
        }
        static atomic_uint logged;
        if(atomic_fetch_add(&logged,1)<6)LOGE("P40 push emulation: allocate result=%d pool=%u/%u",r,c->p40_cur,c->p40_npools);
        if(atomic_load(&p40_push_pool_flags)<0&&c->p40_cur==c->p40_npools-1){
            /* Try once with update-after-bind and free-set pools before giving up. */
            const VkDescriptorPoolCreateFlags alt[2]={VK_DESCRIPTOR_POOL_CREATE_UPDATE_AFTER_BIND_BIT,
                VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT|VK_DESCRIPTOR_POOL_CREATE_UPDATE_AFTER_BIND_BIT};
            for(unsigned k=0;k<2;k++){
                VkDescriptorPool p=p40_push_pool_try(c->dev,alt[k]);
                if(!p)continue;
                ai.descriptorPool=p;s=VK_NULL_HANDLE;r=al(c->dev,&ai,&s);
                if(r==VK_SUCCESS){
                    atomic_store(&p40_push_pool_flags,(int)alt[k]);
                    LOGI("P40 push emulation: sets allocate from pools with flags 0x%x",alt[k]);
                    if(c->p40_npools<16){c->p40_pools[c->p40_npools]=p;c->p40_cur=c->p40_npools++;}
                    return s;
                }
                PFN_vkDestroyDescriptorPool dp=(PFN_vkDestroyDescriptorPool)r56_cached_proc(c->dev,"vkDestroyDescriptorPool");
                if(dp)dp(c->dev,p,NULL);
                LOGE("P40 push emulation: allocate with pool flags 0x%x result=%d",alt[k],r);
            }
            return VK_NULL_HANDLE;
        }
        if(r!=VK_ERROR_OUT_OF_POOL_MEMORY&&r!=VK_ERROR_FRAGMENTED_POOL)return VK_NULL_HANDLE;
        c->p40_cur++;
    }
    return VK_NULL_HANDLE;
}
static VKAPI_ATTR void VKAPI_CALL p40_push_set(VkCommandBuffer cb,VkPipelineBindPoint bp,VkPipelineLayout pl,
    uint32_t set,uint32_t n,const VkWriteDescriptorSet *w){
    uint64_t calls=atomic_fetch_add_explicit(&p40_push_calls,1,memory_order_relaxed)+1;
    struct bc_cmd *c=bc_find_cmd(cb);
    VkDescriptorSetLayout l=p40_pl_set(pl,set);
    VkDescriptorSet s=c&&l?p40_push_alloc(c,l):VK_NULL_HANDLE;
    PFN_vkUpdateDescriptorSets up=c?(PFN_vkUpdateDescriptorSets)r56_cached_proc(c->dev,"vkUpdateDescriptorSets"):NULL;
    if(!s||!up||n>64){
        uint64_t f=atomic_fetch_add_explicit(&p40_push_failed,1,memory_order_relaxed)+1;
        if(f<=8)LOGE("P40 push emulation: push dropped (tracked=%d layout=%d set=%d writes=%u)",c!=NULL,l!=VK_NULL_HANDLE,s!=VK_NULL_HANDLE,n);
        return;
    }
    VkWriteDescriptorSet copy[64];
    for(uint32_t i=0;i<n;i++){copy[i]=w[i];copy[i].dstSet=s;}
    up(c->dev,n,copy,0,NULL);
    bc_sets(cb,bp,pl,set,1,&s,0,NULL);
    if(calls<=4||!(calls&4095u))LOGI("P40 push emulation: pushes=%llu dropped=%llu",
        (unsigned long long)calls,(unsigned long long)atomic_load_explicit(&p40_push_failed,memory_order_relaxed));
}
