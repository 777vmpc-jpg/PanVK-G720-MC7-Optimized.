/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include "mc7_push_journal.h"
#define H(T,n) ((T)(uintptr_t)(n))
static unsigned step;
static VKAPI_ATTR void VKAPI_CALL bind_mock(VkCommandBuffer cb,VkPipelineBindPoint bp,
    VkPipelineLayout l,uint32_t first,uint32_t n,const VkDescriptorSet *sets,uint32_t ndyn,const uint32_t *offsets){
    assert(cb==H(VkCommandBuffer,9)&&bp==VK_PIPELINE_BIND_POINT_COMPUTE);
    assert(l==H(VkPipelineLayout,3)&&first==1&&n==1&&sets[0]==H(VkDescriptorSet,7));
    assert(ndyn==1&&offsets[0]==128);
    assert(step==1||step==3);step++;
}
static VKAPI_ATTR void VKAPI_CALL push_mock(VkCommandBuffer cb,VkPipelineBindPoint bp,
    VkPipelineLayout l,uint32_t set,uint32_t n,const VkWriteDescriptorSet *w){
    assert(cb==H(VkCommandBuffer,9)&&bp==VK_PIPELINE_BIND_POINT_COMPUTE&&l==H(VkPipelineLayout,3)&&set==0);
    if(step==0){
        assert(n==3&&w[0].pBufferInfo->offset==64&&w[0].pBufferInfo->buffer==H(VkBuffer,5));
        assert(w[1].pImageInfo->imageView==H(VkImageView,6));
        assert(*w[2].pTexelBufferView==H(VkBufferView,8));
    }else {assert(step==2&&n==1&&w[0].pBufferInfo->offset==256);}
    step++;
}
int main(void){
    struct r58_journal j={0};
    VkPipelineLayout l=H(VkPipelineLayout,3);
    VkDescriptorBufferInfo b={.buffer=H(VkBuffer,5),.offset=64,.range=512};
    VkDescriptorImageInfo i={.imageView=H(VkImageView,6),.imageLayout=VK_IMAGE_LAYOUT_GENERAL};
    VkBufferView v=H(VkBufferView,8);
    VkWriteDescriptorSet w[3]={
        {.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,.descriptorCount=1,.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,.pBufferInfo=&b},
        {.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,.dstBinding=1,.descriptorCount=1,.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,.pImageInfo=&i},
        {.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,.dstBinding=2,.descriptorCount=1,.descriptorType=VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER,.pTexelBufferView=&v}
    };
    VkWriteDescriptorSet normalized;union r58_value value;
    w[1].dstSet=H(VkDescriptorSet,17);
    w[1].pBufferInfo=&b;w[1].pTexelBufferView=&v;
    i.sampler=H(VkSampler,42);
    assert(r59_clean_write(&w[1],&normalized,&value));
    assert(!normalized.dstSet&&!normalized.pBufferInfo&&!normalized.pTexelBufferView);
    assert(normalized.pImageInfo->imageView==H(VkImageView,6)&&!normalized.pImageInfo->sampler);
    assert(r59_clean_write(&w[0],&normalized,&value));
    assert(normalized.pBufferInfo->buffer==H(VkBuffer,5)&&!normalized.pImageInfo);
    VkWriteDescriptorSet bad=w[0];bad.descriptorCount=2;
    assert(!r59_clean_write(&bad,&normalized,&value));
    bad=w[0];bad.pBufferInfo=NULL;assert(!r59_clean_write(&bad,&normalized,&value));
    VkDescriptorSet s=H(VkDescriptorSet,7);uint32_t off=128;
    assert(r58_journal_push(&j,l,0,3,w));
    assert(r58_journal_bind(&j,l,1,1,&s,1,&off));
    assert(r58_journal_bind(&j,l,1,1,&s,1,&off)&&j.count==2);
    b.offset=256;assert(r58_journal_push(&j,l,0,1,w));
    assert(r58_journal_bind(&j,l,1,1,&s,1,&off)&&j.count==4);
    b.offset=0;i.imageView=VK_NULL_HANDLE;v=VK_NULL_HANDLE;s=VK_NULL_HANDLE;off=0;
    memset(w,0,sizeof(w));
    assert(!r58_journal_push(&j,l,1,1,w)&&j.count==4);
    assert(!r58_journal_push(&j,l,0,1,w)&&j.count==4);
    assert(!r58_journal_replay(&j,H(VkCommandBuffer,9),bind_mock,NULL)&&step==0);
    assert(r58_journal_replay(&j,H(VkCommandBuffer,9),bind_mock,push_mock)&&step==4);
    r58_journal_clear(&j);assert(!j.head&&!j.tail&&!j.count&&!j.bytes);
    j.bytes=R58_JOURNAL_LIMIT;assert(!r58_journal_bind(&j,l,1,1,&s,0,NULL));j.bytes=0;
    assert(r58_journal_replay(&j,H(VkCommandBuffer,9),bind_mock,NULL));
    puts("R58 ordered descriptor replay, deep copy, rejection and lifetime tests passed");
    return 0;
}
