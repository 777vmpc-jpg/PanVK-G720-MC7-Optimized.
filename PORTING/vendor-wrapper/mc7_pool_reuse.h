/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
/* Private descriptor sets for one externally synchronized command buffer.
 * The caller only retires sets after successful native reset/begin or free.
 * Grow metadata on demand, so commands without emulation pay no pool array. */
#define MC7_PUSH_POOLS 64u
#define MC7_PUSH_SETS 256u
struct mc7_push_slot {
    VkDescriptorPool pool;
    VkDescriptorSetLayout preferred, refused;
    uint32_t used;
};
struct mc7_push_arena {
    struct mc7_push_slot *slots;
    uint32_t count, capacity, current;
};
static bool p40_dsl_sizes(VkDescriptorSetLayout,VkDescriptorPoolSize *,uint32_t *);

static VkResult mc7_push_retire(struct mc7_push_arena *a,VkDevice dev,bool keep,unsigned pressure){
    if(!a->slots)return VK_SUCCESS;
    PFN_vkDestroyDescriptorPool destroy=(PFN_vkDestroyDescriptorPool)r56_cached_proc(dev,"vkDestroyDescriptorPool");
    PFN_vkResetDescriptorPool reset=keep?(PFN_vkResetDescriptorPool)r56_cached_proc(dev,"vkResetDescriptorPool"):NULL;
    uint32_t remaining=0;
    VkResult result=VK_SUCCESS;
    /* A second reset (e.g. begin after pool reset) is a no-op. Don't evict
     * active pools just because the app uses both reset entry points. */
    bool trim=false;
    if(keep&&pressure>=2u)
        for(uint32_t i=0;i<a->count;i++)if(a->slots[i].used){trim=true;break;}
    for(uint32_t i=0;i<a->count;i++){
        struct mc7_push_slot s=a->slots[i];
        bool drop=!keep||(trim&&!s.used);
        if(!drop&&s.used){
            VkResult r=reset?reset(dev,s.pool,0):VK_ERROR_INITIALIZATION_FAILED;
            /* An unsuccessful reset never makes a pool available again.
             * A replacement can be allocated lazily unless the device died. */
            drop=r!=VK_SUCCESS;
            if(r==VK_ERROR_DEVICE_LOST)result=r;
        }
        if(drop){if(destroy)destroy(dev,s.pool,NULL);continue;}
        s.used=0;s.refused=VK_NULL_HANDLE;
        a->slots[remaining++]=s;
    }
    a->count=remaining;a->current=0;
    if(!keep){free(a->slots);*a=(struct mc7_push_arena){0};}
    return result;
}
static VkResult mc7_push_allocate(struct mc7_push_arena *a,VkDevice dev,VkDescriptorSetLayout layout,VkDescriptorSet *out){
    *out=VK_NULL_HANDLE;
    PFN_vkAllocateDescriptorSets alloc=(PFN_vkAllocateDescriptorSets)r56_cached_proc(dev,"vkAllocateDescriptorSets");
    if(!alloc||!layout)return VK_ERROR_INITIALIZATION_FAILED;
    VkDescriptorSetAllocateInfo ai={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
        .descriptorSetCount=1,.pSetLayouts=&layout};
    /* Prefer the creating layout. Different layouts can share remaining
     * capacity when the native implementation permits it. No retry loop
     * on a real allocation error or repeated rejection of the same layout. */
    for(unsigned pass=0;pass<2;pass++){
        for(uint32_t k=0;k<a->count;k++){
            uint32_t i=a->current+k;
            if(i>=a->count)i-=a->count;
            struct mc7_push_slot *s=a->slots+i;
            if(s->used>=MC7_PUSH_SETS||s->refused==layout||
               ((s->preferred!=layout)!=(pass!=0)))continue;
            ai.descriptorPool=s->pool;
            VkDescriptorSet set=VK_NULL_HANDLE;
            VkResult r=alloc(dev,&ai,&set);
            if(r==VK_SUCCESS){
                s->used++;a->current=i;*out=set;return r;
            }
            if(r!=VK_ERROR_OUT_OF_POOL_MEMORY&&r!=VK_ERROR_FRAGMENTED_POOL)return r;
            s->refused=layout;
        }
    }
    if(a->count>=MC7_PUSH_POOLS)return VK_ERROR_OUT_OF_POOL_MEMORY;
    VkDescriptorPoolSize sizes[16];uint32_t n=0;
    if(!p40_dsl_sizes(layout,sizes,&n)||!n||n>16)return VK_ERROR_INITIALIZATION_FAILED;
    for(uint32_t i=0;i<n;i++){
        if(sizes[i].descriptorCount>UINT32_MAX/MC7_PUSH_SETS)return VK_ERROR_OUT_OF_POOL_MEMORY;
        sizes[i].descriptorCount*=MC7_PUSH_SETS;
    }
    PFN_vkCreateDescriptorPool create=(PFN_vkCreateDescriptorPool)r56_cached_proc(dev,"vkCreateDescriptorPool");
    PFN_vkDestroyDescriptorPool destroy=(PFN_vkDestroyDescriptorPool)r56_cached_proc(dev,"vkDestroyDescriptorPool");
    if(!create||!destroy)return VK_ERROR_INITIALIZATION_FAILED;
    if(a->count==a->capacity){
        uint32_t cap=a->capacity?a->capacity*2u:4u;
        struct mc7_push_slot *slots=realloc(a->slots,cap*sizeof(*slots));
        if(!slots)return VK_ERROR_OUT_OF_HOST_MEMORY;
        a->slots=slots;a->capacity=cap;
    }
    VkDescriptorPoolCreateInfo ci={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
        .maxSets=MC7_PUSH_SETS,.poolSizeCount=n,.pPoolSizes=sizes};
    VkResult r=create(dev,&ci,NULL,&ai.descriptorPool);
    if(r!=VK_SUCCESS)return r;
    VkDescriptorSet set=VK_NULL_HANDLE;
    r=alloc(dev,&ai,&set);
    if(r!=VK_SUCCESS){destroy(dev,ai.descriptorPool,NULL);return r;}
    a->current=a->count;
    a->slots[a->count++]=(struct mc7_push_slot){.pool=ai.descriptorPool,.preferred=layout,.used=1};
    *out=set;
    return VK_SUCCESS;
}
