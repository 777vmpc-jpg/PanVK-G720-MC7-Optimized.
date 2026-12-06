/* Regression: twin descriptor writes must not revert to integer views
 * when a batch exceeds the old 128-write or 256-view scratch limits. */
#include <assert.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <pthread.h>
#include <stdatomic.h>
#include <vulkan/vulkan.h>
#define LOGI(...) ((void)printf(__VA_ARGS__), (void)puts(""))
#define LOGE(...) LOGI(__VA_ARGS__)
static PFN_vkVoidFunction r56_cached_proc(VkDevice d,const char *n){(void)d;(void)n;return NULL;}
static bool nx_compat_mode(void){return true;}
static bool p40_hogwarts_host(const char *b){(void)b;return true;}
#include "mc7_tbuf_twin.h"
static VkBufferView orig, twin, other;
static unsigned seen;
static const VkCopyDescriptorSet *expected_copy;
static VKAPI_ATTR void VKAPI_CALL verify(VkDevice d,uint32_t n,const VkWriteDescriptorSet *w,uint32_t m,const VkCopyDescriptorSet *c){
    (void)d;assert(n==130&&m==1&&c==expected_copy);
    for(uint32_t i=0;i<n;i++){
        assert(w[i].dstBinding==i);
        if(i==0){
            assert(w[i].descriptorCount==300);
            for(uint32_t j=0;j<300;j++)assert(w[i].pTexelBufferView[j]==(j&1?other:twin));
        }else if(i==129){assert(w[i].descriptorCount==1&&w[i].pTexelBufferView[0]==twin);}
        else assert(w[i].descriptorType==VK_DESCRIPTOR_TYPE_STORAGE_BUFFER);
    }
    seen++;
}
int main(void){
    orig=(VkBufferView)(uintptr_t)1;twin=(VkBufferView)(uintptr_t)2;other=(VkBufferView)(uintptr_t)3;
    assert(mc7_tw_put(orig,twin));
    VkBufferView views[300];for(unsigned j=0;j<300;j++)views[j]=j&1?other:orig;
    VkWriteDescriptorSet w[130]={0};
    for(unsigned i=0;i<130;i++){w[i].sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;w[i].dstBinding=i;w[i].descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;}
    w[0].descriptorType=w[129].descriptorType=VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER;
    w[0].descriptorCount=300;w[0].pTexelBufferView=views;
    w[129].descriptorCount=1;w[129].pTexelBufferView=&orig;
    VkCopyDescriptorSet c={.sType=VK_STRUCTURE_TYPE_COPY_DESCRIPTOR_SET};expected_copy=&c;
    mc7_tw_apply_updates(VK_NULL_HANDLE,verify,130,w,1,&c);
    assert(seen==1&&views[0]==orig&&w[129].pTexelBufferView[0]==orig);
    assert(atomic_load(&mc7_tw_swaps)==151);
    assert(mc7_tw_take(orig)==twin);
    (void)mc7_tw_created;(void)mc7_tw_destroy_view;(void)mc7_tw_update_sets;
    puts("P44 large descriptor batch: PASS");
    return 0;
}
