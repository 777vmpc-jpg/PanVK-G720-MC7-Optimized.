/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <vulkan/vulkan.h>
#define R58_JOURNAL_LIMIT (4u*1024u*1024u)
#define R58_JOURNAL_OPS 8192u
union r58_value { VkDescriptorImageInfo image; VkDescriptorBufferInfo buffer; VkBufferView view; };
/* R59: normalize the pinned host's single-descriptor writes. Vulkan
 * ignores dstSet and irrelevant pointer fields for a push. Do not
 * fabricate resource handles or dereference inactive union members. */
static inline bool r59_clean_write(const VkWriteDescriptorSet *w,VkWriteDescriptorSet *out,union r58_value *v){
    if(!w||w->sType!=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET||w->pNext||w->descriptorCount!=1)return false;
    *out=*w;out->dstSet=VK_NULL_HANDLE;
    out->pImageInfo=NULL;out->pBufferInfo=NULL;out->pTexelBufferView=NULL;
    memset(v,0,sizeof(*v));
    switch(w->descriptorType){
    case VK_DESCRIPTOR_TYPE_SAMPLER:
    case VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER:
    case VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE:
    case VK_DESCRIPTOR_TYPE_STORAGE_IMAGE:
    case VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT:
        if(!w->pImageInfo)return false;
        if(w->descriptorType==VK_DESCRIPTOR_TYPE_SAMPLER||w->descriptorType==VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER)
            v->image.sampler=w->pImageInfo->sampler;
        if(w->descriptorType!=VK_DESCRIPTOR_TYPE_SAMPLER){
            v->image.imageView=w->pImageInfo->imageView;v->image.imageLayout=w->pImageInfo->imageLayout;
        }
        out->pImageInfo=&v->image;return true;
    case VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER:case VK_DESCRIPTOR_TYPE_STORAGE_BUFFER:
        if(!w->pBufferInfo)return false;
        v->buffer=*w->pBufferInfo;out->pBufferInfo=&v->buffer;return true;
    case VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER:case VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER:
        if(!w->pTexelBufferView)return false;
        v->view=*w->pTexelBufferView;out->pTexelBufferView=&v->view;return true;
    default:return false;
    }
}
struct r58_op {
    struct r58_op *next; VkPipelineLayout layout;
    uint32_t first,count,ndyn; bool push;
    VkDescriptorSet sets[16]; uint32_t offsets[64];
    VkWriteDescriptorSet writes[];
};
struct r58_journal { struct r58_op *head,*tail; size_t bytes; uint32_t count; };
static inline void r58_journal_clear(struct r58_journal *j){
    while(j->head){struct r58_op *p=j->head;j->head=p->next;free(p);}
    j->tail=NULL;j->bytes=0;j->count=0;
}
static inline struct r58_op *r58_journal_alloc(const struct r58_journal *j,size_t extra){
    if(extra>R58_JOURNAL_LIMIT-sizeof(struct r58_op))return NULL;
    size_t bytes=sizeof(struct r58_op)+extra;
    if(j->count>=R58_JOURNAL_OPS||j->bytes>R58_JOURNAL_LIMIT-bytes)return NULL;
    return calloc(1,bytes);
}
static inline void r58_journal_append(struct r58_journal *j,struct r58_op *p,size_t extra){
    if(j->tail)j->tail->next=p;else j->head=p;
    j->tail=p;j->count++;j->bytes+=sizeof(*p)+extra;
}
static inline bool r58_journal_bind(struct r58_journal *j,VkPipelineLayout l,uint32_t first,
    uint32_t n,const VkDescriptorSet *sets,uint32_t ndyn,const uint32_t *offsets){
    if(!n)return true;
    if(n>16||ndyn>64||!sets||(ndyn&&!offsets))return false;
    const struct r58_op *last=j->tail;
    if(last&&!last->push&&last->layout==l&&last->first==first&&last->count==n&&last->ndyn==ndyn&&
       !memcmp(last->sets,sets,n*sizeof(*sets))&&(!ndyn||!memcmp(last->offsets,offsets,ndyn*sizeof(*offsets))))return true;
    struct r58_op *p=r58_journal_alloc(j,0);if(!p)return false;
    p->layout=l;p->first=first;p->count=n;p->ndyn=ndyn;
    memcpy(p->sets,sets,n*sizeof(*sets));if(ndyn)memcpy(p->offsets,offsets,ndyn*sizeof(*offsets));
    r58_journal_append(j,p,0);return true;
}
static inline bool r58_journal_push(struct r58_journal *j,VkPipelineLayout l,uint32_t set,
    uint32_t n,const VkWriteDescriptorSet *w){
    if(!n)return true;
    /* Pinned host writes one descriptor per write at set zero. */
    if(set!=0||n>4096||!w)return false;
    size_t extra=(size_t)n*(sizeof(VkWriteDescriptorSet)+sizeof(union r58_value));
    struct r58_op *p=r58_journal_alloc(j,extra);if(!p)return false;
    union r58_value *v=(union r58_value *)(p->writes+n);
    p->push=true;p->layout=l;p->first=set;p->count=n;
    for(uint32_t i=0;i<n;i++){
        if(!r59_clean_write(&w[i],&p->writes[i],&v[i]))goto fail;
    }
    r58_journal_append(j,p,extra);return true;
fail:free(p);return false;
}
static inline bool r58_journal_replay(const struct r58_journal *j,VkCommandBuffer cb,
    PFN_vkCmdBindDescriptorSets bind,PFN_vkCmdPushDescriptorSetKHR push){
    if(!bind)return false;
    for(const struct r58_op *p=j->head;p;p=p->next)if(p->push&&!push)return false;
    for(const struct r58_op *p=j->head;p;p=p->next){
        if(p->push)push(cb,VK_PIPELINE_BIND_POINT_COMPUTE,p->layout,p->first,p->count,p->writes);
        else bind(cb,VK_PIPELINE_BIND_POINT_COMPUTE,p->layout,p->first,p->count,p->sets,p->ndyn,p->ndyn?p->offsets:NULL);
    }
    return true;
}
