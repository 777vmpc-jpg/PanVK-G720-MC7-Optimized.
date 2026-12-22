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
struct p40_dsl_entry { VkDescriptorSetLayout l; uint32_t nt; VkDescriptorPoolSize sizes[16]; struct p40_dsl_entry *next; };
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
    if(!ci||!(ci->flags&VK_DESCRIPTOR_SET_LAYOUT_CREATE_PUSH_DESCRIPTOR_BIT_KHR)){
        VkResult r0=fn(dev,ci,a,out);
        if(r0==VK_SUCCESS&&ci&&out)p40_bl_note(ci,*out);
        return r0;
    }
    VkDescriptorSetLayoutCreateInfo m=*ci;
    m.flags&=~(VkDescriptorSetLayoutCreateFlags)VK_DESCRIPTOR_SET_LAYOUT_CREATE_PUSH_DESCRIPTOR_BIT_KHR;
    VkResult r=fn(dev,&m,a,out);
    if(r!=VK_SUCCESS)return r;
    struct p40_dsl_entry *e=calloc(1,sizeof(*e));
    if(e){
        e->l=*out;
        /* The pool is sized for this layout: the vendor driver refused a
         * generic eight-type pool with VK_ERROR_OUT_OF_POOL_MEMORY. */
        for(uint32_t i=0;i<ci->bindingCount;i++){
            const VkDescriptorSetLayoutBinding *b=&ci->pBindings[i];
            if(!b->descriptorCount)continue;
            uint32_t k=0;while(k<e->nt&&e->sizes[k].type!=b->descriptorType)k++;
            if(k==e->nt){if(e->nt==16)continue;e->sizes[e->nt++]=(VkDescriptorPoolSize){.type=b->descriptorType,.descriptorCount=0};}
            e->sizes[k].descriptorCount+=b->descriptorCount;
        }
        pthread_mutex_lock(&p40_push_mu);
        unsigned k=p40_hash((uint64_t)(uintptr_t)*out);e->next=p40_dsl_map[k];p40_dsl_map[k]=e;
        pthread_mutex_unlock(&p40_push_mu);
    }
    static atomic_uint reported;
    if(atomic_fetch_add(&reported,1)<4)LOGI("P40 push emulation: set layout with %u bindings made without the push flag",ci->bindingCount);
    return r;
}
/* The host destroys a push set layout once its pipeline layout exists,
 * which push descriptors allow; the emulation still allocates sets of it
 * (118.40.30-31: every allocation from a destroyed layout failed). Push
 * layouts are kept alive for the device's lifetime: a few per process. */
static VKAPI_ATTR void VKAPI_CALL p40e_destroy_dsl(VkDevice dev,VkDescriptorSetLayout l,const VkAllocationCallbacks *a){
    if(p40_dsl_is_push(l)){
        static atomic_uint kept;
        if(atomic_fetch_add(&kept,1)<4)LOGI("P40 push emulation: push set layout kept alive for its sets");
        return;
    }
    r60_destroy_desc_layout(dev,l,a);
}
static bool p40_dsl_sizes(VkDescriptorSetLayout l,VkDescriptorPoolSize *out,uint32_t *n){
    bool r=false;
    pthread_mutex_lock(&p40_push_mu);
    for(struct p40_dsl_entry *e=p40_dsl_map[p40_hash((uint64_t)(uintptr_t)l)];e;e=e->next)
        if(e->l==l){memcpy(out,e->sizes,e->nt*sizeof(*out));*n=e->nt;r=true;break;}
    pthread_mutex_unlock(&p40_push_mu);
    return r;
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
static VKAPI_ATTR void VKAPI_CALL p40_push_set(VkCommandBuffer cb,VkPipelineBindPoint bp,VkPipelineLayout pl,
    uint32_t set,uint32_t n,const VkWriteDescriptorSet *w){
    uint64_t calls=atomic_fetch_add_explicit(&p40_push_calls,1,memory_order_relaxed)+1;
    struct bc_cmd *c=bc_find_cmd(cb);
    VkDescriptorSetLayout l=p40_pl_set(pl,set);
    VkDescriptorSet s=VK_NULL_HANDLE;
    if(c&&c->error!=VK_SUCCESS)return;
    VkResult result=c&&l&&n<=64?mc7_push_allocate(&c->push_arena,c->dev,l,&s):VK_ERROR_INITIALIZATION_FAILED;
    PFN_vkUpdateDescriptorSets up=c?(PFN_vkUpdateDescriptorSets)r56_cached_proc(c->dev,"vkUpdateDescriptorSets"):NULL;
    if(result!=VK_SUCCESS||!s||!up){
        /* Report failed recording at vkEndCommandBuffer instead of
         * silently submitting draws with a previous descriptor set. */
        if(c){
            if(result==VK_ERROR_OUT_OF_POOL_MEMORY||result==VK_ERROR_FRAGMENTED_POOL)
                c->error=VK_ERROR_OUT_OF_DEVICE_MEMORY;
            else if(result==VK_ERROR_INITIALIZATION_FAILED||result==VK_SUCCESS)
                c->error=VK_ERROR_UNKNOWN;
            else c->error=result;
        }
        uint64_t f=atomic_fetch_add_explicit(&p40_push_failed,1,memory_order_relaxed)+1;
        if(f<=8||!(f&1023u))LOGE("MC7 158 push recording failed (result=%d tracked=%d layout=%d set=%d writes=%u)",result,c!=NULL,l!=VK_NULL_HANDLE,s!=VK_NULL_HANDLE,n);
        return;
    }
    VkWriteDescriptorSet copy[64],tw[64];VkBufferView twv[128];
    for(uint32_t i=0;i<n;i++){copy[i]=w[i];copy[i].dstSet=s;}
    const VkWriteDescriptorSet *use=mc7_tw_writes(n,copy,tw,64,twv,128);   /* (mc7_tbuf_twin.h) */
    up(c->dev,n,use?use:copy,0,NULL);
    bc_sets(cb,bp,pl,set,1,&s,0,NULL);
    mc7_dt_flags|=MC7_DT_PUSH;   /* P42 (mc7_draw_time.h) */
    if(calls<=4||!(calls&4095u))LOGI("P40 push emulation: pushes=%llu dropped=%llu",
        (unsigned long long)calls,(unsigned long long)atomic_load_explicit(&p40_push_failed,memory_order_relaxed));
}
