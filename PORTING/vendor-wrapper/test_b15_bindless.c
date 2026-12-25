/* Exercise the actual P48 update path; not a Vulkan performance test. */
#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <stdatomic.h>
#include <pthread.h>
#include <vulkan/vulkan.h>
#include "mc7_p1_host.h"
#define H(T,n) ((T)(uintptr_t)(n))
#define LOGI(...) ((void)0)
static atomic_uintptr_t p40_bl_set_h=77,p40_bl_zero_view=99,p40_bl_zero_img;
static uint32_t p40_bl_count[3]={128,0,128};
static int p40_bl_on(void){return 1;}
static unsigned allocs,frees,calls;
static const VkWriteDescriptorSet *original;
static uint32_t expected_n,expected_m;
static const VkCopyDescriptorSet *expected_c;
static bool bypass,expect_original;
static void *b15_malloc(size_t n){allocs++;return malloc(n);}
static void b15_free(void *p){if(p)frees++;free(p);}
static void mc7_tw_update_sets(VkDevice d,uint32_t n,const VkWriteDescriptorSet *w,uint32_t m,const VkCopyDescriptorSet *c){
    (void)d;calls++;
    assert(n==expected_n&&m==expected_m&&c==expected_c);
    if(expect_original)assert(w==original);
    for(uint32_t i=0;i<n;i++){
        const VkWriteDescriptorSet *a=&original[i],*b=&w[i];
        assert(a->sType==b->sType&&a->pNext==b->pNext&&a->dstSet==b->dstSet&&a->dstBinding==b->dstBinding&&
            a->dstArrayElement==b->dstArrayElement&&a->descriptorCount==b->descriptorCount&&
            a->descriptorType==b->descriptorType&&a->pBufferInfo==b->pBufferInfo&&a->pTexelBufferView==b->pTexelBufferView);
        bool target=!bypass&&a->dstSet==H(VkDescriptorSet,77)&&a->pImageInfo&&(a->dstBinding==0||a->dstBinding==2);
        if(!target){assert(a->pImageInfo==b->pImageInfo);continue;}
        for(uint32_t k=0;k<a->descriptorCount;k++){
            VkDescriptorImageInfo exp=a->pImageInfo[k],got=b->pImageInfo[k];
            if(!exp.imageView){exp.imageView=H(VkImageView,99);exp.imageLayout=VK_IMAGE_LAYOUT_GENERAL;}
            assert(exp.sampler==got.sampler&&exp.imageView==got.imageView&&exp.imageLayout==got.imageLayout);
        }
    }
}
static PFN_vkVoidFunction r56_cached_proc(VkDevice d,const char *n){(void)d;(void)n;return NULL;}
struct bc_cmd { VkDevice dev; };
static struct bc_cmd *bc_find_cmd(VkCommandBuffer cb){(void)cb;return NULL;}
static VkResult bc_begin(VkCommandBuffer cb,const VkCommandBufferBeginInfo *bi){(void)cb;(void)bi;return VK_SUCCESS;}
#define malloc b15_malloc
#define free b15_free
#include "mc7_bindless_guard.h"
#undef malloc
#undef free
static void run(uint32_t n,const VkWriteDescriptorSet *w,unsigned heap){
    VkCopyDescriptorSet c={.sType=VK_STRUCTURE_TYPE_COPY_DESCRIPTOR_SET};
    expected_n=n;original=w;expected_m=1;expected_c=&c;
    unsigned a=allocs,f=frees,k=calls;
    p48_update_sets(H(VkDevice,1),n,w,1,&c);
    assert(calls==k+1&&allocs==a+heap&&frees==f+heap);
}
int main(int argc,char **argv){
    const char *host=argc>1?argv[1]:"7ee9f0c957e9";
    (void)p48_destroy_view;(void)p48_begin;
    assert(!setenv("DM_BUILD_COMMIT",host,1));
    assert(!setenv("DM_TEMP","/t/0100C49025D3E000",1));
    VkDescriptorImageInfo image[65];
    for(unsigned i=0;i<65;i++)image[i]=(VkDescriptorImageInfo){H(VkSampler,55),i%2?H(VkImageView,100+i):VK_NULL_HANDLE,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkDescriptorBufferInfo buf={H(VkBuffer,12),16,32};
    VkWriteDescriptorSet w[17]={0};
    for(unsigned i=0;i<17;i++)w[i]=(VkWriteDescriptorSet){.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,.dstSet=H(VkDescriptorSet,33),.dstBinding=1,.descriptorCount=1,.descriptorType=VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,.pBufferInfo=&buf};
    w[0]=(VkWriteDescriptorSet){.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,.dstSet=H(VkDescriptorSet,77),.dstBinding=0,.descriptorCount=2,.descriptorType=VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,.pImageInfo=image};
    w[1]=w[0];w[1].dstBinding=2;w[1].descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;w[1].dstArrayElement=4;
    run(3,w,0);
    assert(!image[0].imageView&&image[0].imageLayout==VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    assert(p48_slot[0][0]==0&&p48_slot[0][1]==101&&p48_slot[2][4]==0&&p48_slot[2][5]==101);
    assert(p48_bloom[p48_h(101)]==2&&atomic_load(&p48_nulls)==2);
    run(17,w,2); /* write count overflow of small storage */
    w[0].descriptorCount=62;run(16,w,0); /* exact 64-image limit */
    w[0].descriptorCount=63;run(16,w,2); /* 65 total images */
    w[0].descriptorCount=2;
    assert(!setenv("DM_TEMP","/t/0100F7E00C70E000",1));run(3,w,2);
    assert(!setenv("DM_TEMP","/t/0100C49025D3E000",1));
    assert(!setenv("DM_BUILD_COMMIT","8d8214e74b60",1));run(3,w,2);
    assert(!setenv("DM_BUILD_COMMIT","7ee9f0c957e8",1)&&!setenv("MC7_HOST_NEW","0",1));run(3,w,2);assert(!unsetenv("MC7_HOST_NEW"));run(3,w,0);
    /* All valid image views, including the explicit zero view, should
     * reach the same downstream call without temporary copies or heap. */
    assert(!setenv("DM_BUILD_COMMIT",host,1));
    for(unsigned i=0;i<65;i++)image[i].imageView=H(VkImageView,200+i);
    image[0].imageView=H(VkImageView,99);
    w[0].descriptorCount=63;
    uint64_t null_count=atomic_load(&p48_nulls);
    expect_original=true;run(17,w,0);expect_original=false;
    assert(p48_slot[0][0]==0&&p48_slot[0][1]==201&&p48_slot[0][62]==262);
    assert(p48_slot[2][4]==0&&p48_slot[2][5]==201);
    assert(p48_bloom[p48_h(201)]==2&&atomic_load(&p48_nulls)==null_count);
    assert(!setenv("DM_TEMP","/t/0100F7E00C70E000",1));run(17,w,2);
    assert(!setenv("DM_TEMP","/t/0100C49025D3E000",1));
    w[0].descriptorCount=2;image[0].imageView=VK_NULL_HANDLE;
    run(3,w,0);assert(atomic_load(&p48_nulls)==null_count+2);
    assert(!setenv("DM_TEMP","/t/010035F022078000",1));
    assert(!setenv("DM_BUILD_COMMIT","b208b0cc8ca4",1));
    run(3,w,0);
    assert(p48_slot[0][0]==0&&p48_slot[0][1]==201&&p48_slot[2][4]==0);
    run(17,w,2);
    image[0].imageView=H(VkImageView,311);
    expect_original=true;run(17,w,0);expect_original=false;
    assert(p48_slot[0][0]==311&&p48_slot[2][4]==311);
    assert(!setenv("DM_BUILD_COMMIT","8d8214e74b60",1));run(3,w,2);
    bypass=true;expect_original=true;run(1,w+2,0); /* non-bindless writes forwarded unchanged */
    free(p48_slot[0]);free(p48_slot[2]);
    puts("B16 P48 exact FC 0.2.2: original valid writes forwarded; null, small/large, other-title, registry and copy equivalence PASS");
    return 0;
}
