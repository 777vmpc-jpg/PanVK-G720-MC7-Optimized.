/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <vulkan/vulkan.h>
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct pool { unsigned used; VkDescriptorType type; };
static unsigned creates,destroys,resets,calls,rejects;
static VkResult fail_next,fail_reset,fail_create;
#define LAYOUT(n) ((VkDescriptorSetLayout)(uintptr_t)(n))
static bool p40_dsl_sizes(VkDescriptorSetLayout l,VkDescriptorPoolSize *sizes,uint32_t *n){
    *n=1;sizes[0]=(VkDescriptorPoolSize){
        l==LAYOUT(2)?VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE:VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
        l==LAYOUT(9)?UINT32_MAX:1u};
    return true;
}
static VkResult VKAPI_CALL create(VkDevice d,const VkDescriptorPoolCreateInfo *ci,
        const VkAllocationCallbacks *a,VkDescriptorPool *pool){
    (void)d;(void)a;
    if(fail_create)return fail_create;
    assert(ci->poolSizeCount==1&&ci->maxSets==256&&ci->pPoolSizes->descriptorCount==256);
    struct pool *p=calloc(1,sizeof(*p));assert(p);
    p->type=ci->pPoolSizes->type;
    *pool=(VkDescriptorPool)p;creates++;
    return VK_SUCCESS;
}
static void VKAPI_CALL destroy(VkDevice d,VkDescriptorPool pool,const VkAllocationCallbacks *a){
    (void)d;(void)a;assert(pool);destroys++;free((struct pool *)pool);
}
static VkResult VKAPI_CALL reset(VkDevice d,VkDescriptorPool pool,VkDescriptorPoolResetFlags flags){
    (void)d;assert(!flags);resets++;
    if(fail_reset){VkResult r=fail_reset;fail_reset=VK_SUCCESS;return r;}
    ((struct pool *)pool)->used=0;return VK_SUCCESS;
}
static VkResult VKAPI_CALL alloc(VkDevice d,const VkDescriptorSetAllocateInfo *ai,VkDescriptorSet *out){
    (void)d;calls++;
    if(fail_next){VkResult r=fail_next;fail_next=VK_SUCCESS;return r;}
    assert(ai->descriptorSetCount==1);
    struct pool *p=(struct pool *)ai->descriptorPool;
    VkDescriptorPoolSize size;uint32_t n;
    p40_dsl_sizes(*ai->pSetLayouts,&size,&n);
    if(p->used>=256||p->type!=size.type){rejects++;return VK_ERROR_OUT_OF_POOL_MEMORY;}
    *out=(VkDescriptorSet)(uintptr_t)++p->used;
    return VK_SUCCESS;
}
static PFN_vkVoidFunction r56_cached_proc(VkDevice d,const char *name){
    (void)d;
    if(!strcmp(name,"vkCreateDescriptorPool"))return (PFN_vkVoidFunction)create;
    if(!strcmp(name,"vkDestroyDescriptorPool"))return (PFN_vkVoidFunction)destroy;
    if(!strcmp(name,"vkAllocateDescriptorSets"))return (PFN_vkVoidFunction)alloc;
    if(!strcmp(name,"vkResetDescriptorPool"))return (PFN_vkVoidFunction)reset;
    abort();
}
#include "mc7_pool_reuse.h"

int main(void){
    struct mc7_push_arena a={0};
    VkDevice d=VK_NULL_HANDLE;
    VkDescriptorSet set;
    for(unsigned recording=0;recording<120;recording++){
        for(unsigned j=0;j<768;j++)assert(!mc7_push_allocate(&a,d,LAYOUT(1),&set)&&set);
        assert(a.count==3);
        assert(!mc7_push_retire(&a,d,true,0));
        assert(!mc7_push_retire(&a,d,true,2));
        assert(a.count==3);
    }
    assert(calls==92160&&rejects==0&&creates==3&&resets==360);
    printf("120 recordings x 768 pushes: pools=%u allocations=%u resets=%u rejects=%u\n",creates,calls,resets,rejects);
    for(unsigned i=0;i<256;i++){
        assert(!mc7_push_allocate(&a,d,LAYOUT(2),&set));
        assert(!mc7_push_allocate(&a,d,LAYOUT(1),&set));
    }
    assert(a.count==4&&rejects==3);
    assert(!mc7_push_retire(&a,d,true,2)&&a.count==2&&destroys==2);
    assert(!mc7_push_allocate(&a,d,LAYOUT(3),&set)&&a.count==2);
    unsigned before=calls;
    fail_next=VK_ERROR_OUT_OF_DEVICE_MEMORY;
    assert(mc7_push_allocate(&a,d,LAYOUT(1),&set)==VK_ERROR_OUT_OF_DEVICE_MEMORY&&!set);
    assert(calls==before+1&&a.count==2);
    fail_reset=VK_ERROR_OUT_OF_HOST_MEMORY;
    assert(!mc7_push_retire(&a,d,true,0)&&a.count==1&&destroys==3);
    assert(!mc7_push_allocate(&a,d,LAYOUT(2),&set));
    fail_reset=VK_ERROR_DEVICE_LOST;
    assert(mc7_push_retire(&a,d,true,0)==VK_ERROR_DEVICE_LOST&&!a.count);
    assert(mc7_push_allocate(&a,d,LAYOUT(9),&set)==VK_ERROR_OUT_OF_POOL_MEMORY&&!set);
    fail_create=VK_ERROR_OUT_OF_HOST_MEMORY;
    assert(mc7_push_allocate(&a,d,LAYOUT(1),&set)==fail_create&&!set);
    fail_create=VK_SUCCESS;
    fail_next=VK_ERROR_DEVICE_LOST;
    assert(mc7_push_allocate(&a,d,LAYOUT(1),&set)==VK_ERROR_DEVICE_LOST&&!set);
    assert(!a.count&&creates==destroys);
    assert(!mc7_push_allocate(&a,d,LAYOUT(1),&set));
    fail_next=VK_ERROR_FRAGMENTED_POOL;
    assert(!mc7_push_allocate(&a,d,LAYOUT(1),&set)&&a.count==2);
    assert(!mc7_push_retire(&a,d,true,0));
    for(unsigned j=0;j<64*256;j++)assert(!mc7_push_allocate(&a,d,LAYOUT(1),&set));
    assert(mc7_push_allocate(&a,d,LAYOUT(1),&set)==VK_ERROR_OUT_OF_POOL_MEMORY&&!set);
    before=resets;
    assert(!mc7_push_retire(&a,d,false,0)&&!a.slots&&!a.count&&!a.capacity);
    assert(resets==before&&creates==destroys);
    puts("PASS MC7 158 descriptor reuse, mixed layouts, pressure, reset failure, capacity and release");
}
