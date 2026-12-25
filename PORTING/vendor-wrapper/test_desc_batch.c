/* SPDX-License-Identifier: GPL-3.0-or-later */
#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdatomic.h>
#include <pthread.h>
#include <stdio.h>
#include <vulkan/vulkan.h>
#define H(T,n) ((T)(uintptr_t)(n))
#define LOGI(...) ((void)printf(__VA_ARGS__))
static bool nx_compat_mode(void){return true;}
static bool r58_push_requested(void){return false;}
static unsigned calls,remaining=32,next_handle=10;
static VKAPI_ATTR VkResult VKAPI_CALL mock_alloc(VkDevice d,const VkDescriptorSetAllocateInfo *a,VkDescriptorSet *out){
    (void)d;calls++;
    if(a->descriptorSetCount>remaining){for(unsigned i=0;i<a->descriptorSetCount;i++)out[i]=VK_NULL_HANDLE;return VK_ERROR_OUT_OF_POOL_MEMORY;}
    remaining-=a->descriptorSetCount;
    for(unsigned i=0;i<a->descriptorSetCount;i++)out[i]=H(VkDescriptorSet,next_handle++);
    return VK_SUCCESS;
}
static VKAPI_ATTR VkResult VKAPI_CALL mock_create(VkDevice d,const VkDescriptorPoolCreateInfo *ci,const VkAllocationCallbacks *a,VkDescriptorPool *out){
    (void)d;(void)ci;(void)a;*out=H(VkDescriptorPool,4);return VK_SUCCESS;
}
static VKAPI_ATTR VkResult VKAPI_CALL mock_reset(VkDevice d,VkDescriptorPool p,VkDescriptorPoolResetFlags f){(void)d;(void)p;(void)f;remaining=32;return VK_SUCCESS;}
static VKAPI_ATTR void VKAPI_CALL mock_destroy(VkDevice d,VkDescriptorPool p,const VkAllocationCallbacks *a){(void)d;(void)p;(void)a;}
static VKAPI_ATTR void VKAPI_CALL mock_layout(VkDevice d,VkDescriptorSetLayout l,const VkAllocationCallbacks *a){(void)d;(void)l;(void)a;}
static PFN_vkVoidFunction r56_cached_proc(VkDevice d,const char *n){
    (void)d;
    if(!strcmp(n,"vkAllocateDescriptorSets"))return (PFN_vkVoidFunction)mock_alloc;
    if(!strcmp(n,"vkCreateDescriptorPool"))return (PFN_vkVoidFunction)mock_create;
    if(!strcmp(n,"vkResetDescriptorPool"))return (PFN_vkVoidFunction)mock_reset;
    if(!strcmp(n,"vkDestroyDescriptorPool"))return (PFN_vkVoidFunction)mock_destroy;
    if(!strcmp(n,"vkDestroyDescriptorSetLayout"))return (PFN_vkVoidFunction)mock_layout;
    return NULL;
}
#include "mc7_p1_host.h"
#include "mc7_desc_batch.h"
int main(int argc,char **argv){
    const char *host=argc>1?argv[1]:"7ee9f0c957e9";
    assert(p1_reviewed_host("21d8242068b9"));
    assert(!setenv("DM_TEMP","/tmp/0100F2C0115B6000",1));
    assert(p5_push_allowed("e446caefbb24","1"));
    assert(!p5_push_allowed("e446caefbb24",NULL));
    assert(!p5_push_allowed("e446caefbb24","0"));
    assert(!p5_push_allowed("unknown","1"));
    assert(p1_reviewed_host("e446caefbb24"));
    assert(p1_reviewed_host("ee7947e016f6"));
    assert(!p1_reviewed_host("unknown"));
    assert(!setenv("DM_TEMP","/tmp/0100C49025D3E000",1));
    assert(p1_reviewed_host("e446caefbb24"));
    assert(!setenv("DM_TEMP","/tmp/0100C49025D3E0000",1));
    assert(!p1_reviewed_host("e446caefbb24"));
    assert(!unsetenv("DM_TEMP"));
    assert(!setenv("DM_BUILD_COMMIT","21d8242068b9",1));
    VkDevice d=H(VkDevice,1);VkDescriptorPool pool;
    const VkDescriptorPoolSize sizes[]={
      {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,8192},{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,2048},
      {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,8192},{VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,1024},
      {VK_DESCRIPTOR_TYPE_SAMPLER,1024},{VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,1024},
      {VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER,256},{VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER,256}};
    VkDescriptorPoolCreateInfo ci={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,.maxSets=1024,.poolSizeCount=8,.pPoolSizes=sizes};
    assert(r60_desc_shape(&ci));
    /* Cache a miss for the handle the mock will next create. A newly
     * tracked pool must invalidate that negative TLS entry. */
    assert(!r60_desc_find(d,H(VkDescriptorPool,4)));
    uint64_t slow=atomic_load(&r71_pool_slow);
    assert(!r60_desc_find(d,H(VkDescriptorPool,4)));
    assert(atomic_load(&r71_pool_slow)==slow);
    assert(!r60_create_desc_pool(d,&ci,NULL,&pool));
    assert(r60_desc_find(d,pool)==r60_desc_pools);
    VkDescriptorSetLayout l=H(VkDescriptorSetLayout,2);
    VkDescriptorSetAllocateInfo ai={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,.descriptorPool=pool,.descriptorSetCount=1,.pSetLayouts=&l};
    VkDescriptorSet seen[5];for(unsigned i=0;i<5;i++)assert(!r60_alloc_desc(d,&ai,&seen[i]));
    for(unsigned i=0;i<5;i++)for(unsigned j=0;j<i;j++)assert(seen[i]!=seen[j]);
    assert(calls==2&&atomic_load(&r60_desc_saved)==3);
    assert(!r60_alloc_desc(d,&ai,&seen[0]));assert(r60_desc_pools->count==3);
    l=H(VkDescriptorSetLayout,3);assert(!r60_alloc_desc(d,&ai,&seen[0]));assert(r60_desc_pools->count==3);
    r60_destroy_desc_layout(d,H(VkDescriptorSetLayout,2),NULL);r71_layout_refresh(r60_desc_pools);assert(r60_desc_pools->count==0&&r60_desc_pools->abandoned);
    assert(!r60_reset_desc_pool(d,pool,0));assert(!r60_desc_pools->last&&!r60_desc_pools->abandoned);
    remaining=2;unsigned c=calls;
    assert(!r60_alloc_desc(d,&ai,&seen[0]));assert(!r60_alloc_desc(d,&ai,&seen[1]));
    assert(calls==c+3&&atomic_load(&r60_desc_fallbacks)==1);
    assert(r60_alloc_desc(d,&ai,&seen[2])==VK_ERROR_OUT_OF_POOL_MEMORY);
    assert(!r60_reset_desc_pool(d,pool,0));remaining=32;
    VkDescriptorSet more[17];unsigned before=calls;
    for(unsigned k=0;k<17;k++)assert(!r60_alloc_desc(d,&ai,&more[k]));
    for(unsigned k=0;k<17;k++)for(unsigned j=0;j<k;j++)assert(more[k]!=more[j]);
    /* 1 + 4 + 4 + 8, all fresh; the 10th request starts the large batch. */
    assert(calls==before+4&&atomic_load(&r61_large_batches)==1);
    remaining=5;
    assert(!r60_alloc_desc(d,&ai,&seen[0]));
    assert(r60_desc_pools->small_only);
    assert(!r60_alloc_desc(d,&ai,&seen[1]));
    assert(r60_desc_pools->count==3);
    assert(!r60_reset_desc_pool(d,pool,0)&&!r60_desc_pools->small_only);
    /* Alternating two layouts: both reserves must remain bounded, fresh,
     * and actually avoid native calls. */
    assert(!r60_reset_desc_pool(d,pool,0));
    VkDescriptorSet alternating[20];before=calls;
    for(unsigned k=0;k<20;k++){
        l=H(VkDescriptorSetLayout,2+k%2);
        assert(!r60_alloc_desc(d,&ai,&alternating[k]));
        assert(r60_desc_pools->count+r60_desc_pools->other_count<=7);
        for(unsigned j=0;j<k;j++)assert(alternating[k]!=alternating[j]);
    }
    assert(calls-before==8);
    assert(atomic_load(&r70_other_hits)>0&&atomic_load(&r70_other_batches)>0);
    assert(!r60_reset_desc_pool(d,pool,0));
    for(unsigned k=0;k<4;k++){l=H(VkDescriptorSetLayout,2+k%2);assert(!r60_alloc_desc(d,&ai,&seen[0]));}
    assert(r60_desc_pools->count==3&&r60_desc_pools->other_count==3);
    r60_destroy_desc_layout(d,H(VkDescriptorSetLayout,3),NULL);
    r71_layout_refresh(r60_desc_pools);
    assert(r60_desc_pools->other_count==0&&r60_desc_pools->abandoned);
    assert(!r60_reset_desc_pool(d,pool,0)&&!r60_desc_pools->other_count);
    /* Four layouts in rotation. Each returned handle must be new, even
     * when the shared seven-set reserve is nearly full. */
    assert(!r60_reset_desc_pool(d,pool,0));
    VkDescriptorSet cyclic[24];before=calls;
    for(unsigned k=0;k<24;k++){
        l=H(VkDescriptorSetLayout,2+k%4);
        assert(!r60_alloc_desc(d,&ai,&cyclic[k]));
        struct r60_desc_pool *p=r60_desc_pools;
        assert(p->count+p->other_count+p->extra[0].count+p->extra[1].count<=7);
        for(unsigned j=0;j<k;j++)assert(cyclic[k]!=cyclic[j]);
    }
    assert(calls-before<24);
    assert(atomic_load(&r72_extra_hits)>0&&atomic_load(&r72_small_batches)>0);
    printf("\nR72 four-layout rotation: %u native allocations for 24 requests\n",calls-before);
    r60_destroy_desc_layout(d,H(VkDescriptorSetLayout,4),NULL);
    r71_layout_refresh(r60_desc_pools);
    assert(!r60_desc_pools->extra[0].count&&!r60_desc_pools->extra[1].count);
    assert(!r60_reset_desc_pool(d,pool,0));
    assert(!r60_desc_pools->previous2&&!r60_desc_pools->previous3);
    r60_destroy_desc_pool(d,pool,NULL);assert(!r60_desc_pools);
    /* The native mock reuses the pool handle: the old TLS pointer must not survive. */
    assert(!r60_create_desc_pool(d,&ci,NULL,&pool));
    assert(!r60_alloc_desc(d,&ai,&seen[0]));
    assert(atomic_load(&r71_pool_fast)>0&&atomic_load(&r71_pool_slow)>=2);
    r60_desc_cleanup(d,VK_NULL_HANDLE,true);assert(!r60_desc_pools);
    assert(!setenv("DM_BUILD_COMMIT",host,1));
    assert(!setenv("DM_TEMP","/tmp/0100C49025D3E000",1));
    assert(!unsetenv("MC7_DESC_BATCH"));
    if(p1_host_0221(host)){
        assert(!r60_desc_enabled());
        assert(!r60_create_desc_pool(d,&ci,NULL,&pool));
        assert(!r60_desc_pools&&!atomic_load(&r60_tracked_pools));
        uint64_t fast0=atomic_load(&r71_pool_fast),slow0=atomic_load(&r71_pool_slow);
        before=calls;l=H(VkDescriptorSetLayout,9);
        for(unsigned k=0;k<17;k++)assert(!r60_alloc_desc(d,&ai,&more[k]));
        assert(calls-before==17&&atomic_load(&r71_pool_fast)==fast0&&atomic_load(&r71_pool_slow)==slow0);
        r60_destroy_desc_pool(d,pool,NULL);
        assert(!setenv("MC7_DESC_BATCH","1",1));
    }
    assert(r60_desc_enabled());
    assert(!setenv("MC7_DESC_BATCH","0",1));assert(!r60_desc_enabled());
    assert(!unsetenv("MC7_DESC_BATCH"));
    if(p1_host_0221(host))assert(!setenv("MC7_DESC_BATCH","1",1));
    assert(!setenv("DM_TEMP","/tmp/0100F7E00C70E000",1));assert(!r60_desc_enabled());
    assert(!setenv("DM_TEMP","/tmp/01003D100E9C6000",1));assert(!r60_desc_enabled());
    assert(!setenv("DM_TEMP","/tmp/0100C49025D3E0000",1));assert(!r60_desc_enabled());
    assert(!setenv("DM_TEMP","/tmp/0100C49025D3E000",1));
    assert(!setenv("DM_BUILD_COMMIT","7ee9f0c957e8",1)&&!setenv("MC7_HOST_NEW","0",1));assert(!r60_desc_enabled());assert(!unsetenv("MC7_HOST_NEW"));assert(r60_desc_enabled());
    assert(!setenv("DM_BUILD_COMMIT","8d8214e74b60",1));assert(!r60_desc_enabled());
    assert(!setenv("DM_BUILD_COMMIT",host,1));
    VkDescriptorPoolCreateInfo wrong=ci;wrong.maxSets=1023;
    assert(!r60_create_desc_pool(d,&wrong,NULL,&pool));assert(!r60_desc_pools);
    r60_destroy_desc_pool(d,pool,NULL);
    assert(!r60_create_desc_pool(d,&ci,NULL,&pool));assert(r60_desc_pools);
    assert(!r60_reset_desc_pool(d,pool,0));
    l=H(VkDescriptorSetLayout,9);before=calls;
    for(unsigned k=0;k<17;k++){assert(!r60_alloc_desc(d,&ai,&more[k]));for(unsigned j=0;j<k;j++)assert(more[k]!=more[j]);}
    assert(calls-before==4);
    printf("\nB13 FC 0.2.2: 17 fresh set requests, %u native allocations; exact pool/title/host gates PASS\n",calls-before);
    assert(!r60_reset_desc_pool(d,pool,0));remaining=3;
    before=calls;
    assert(!r60_alloc_desc(d,&ai,&seen[0]));
    assert(!r60_alloc_desc(d,&ai,&seen[1])); /* batch fails, single succeeds */
    assert(r60_desc_pools->abandoned&&calls==before+3);
    assert(!r60_alloc_desc(d,&ai,&seen[2])); /* no second failed batch */
    assert(calls==before+4);
    assert(r60_alloc_desc(d,&ai,&seen[3])==VK_ERROR_OUT_OF_POOL_MEMORY&&calls==before+5);
    assert(!r60_reset_desc_pool(d,pool,0)&&!r60_desc_pools->abandoned);
    before=calls;
    for(unsigned k=0;k<17;k++)assert(!r60_alloc_desc(d,&ai,&more[k]));
    assert(calls==before+4);
    puts("B16 FC 0.2.2: failed speculation stops until reset; single fallback and new batching PASS");
    r60_destroy_desc_pool(d,pool,NULL);assert(!r60_desc_pools);
    assert(!atomic_load(&r60_tracked_pools));
    puts("\nB18 stock allocation on hotfix, empty registry fast path, explicit reserve opt-in and pool lifecycle PASS");
    puts("\nR61 adaptive descriptor batches, uniqueness, fallback, layout and pool lifecycle tests passed");
    return 0;
}
