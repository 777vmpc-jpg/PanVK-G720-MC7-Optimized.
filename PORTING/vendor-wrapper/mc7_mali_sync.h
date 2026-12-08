/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <vulkan/vulkan.h>
#define MC7_SYNC_MAX_RANGES 64u
/* Only merge adjacent entries in the same call. Never extend coverage,
 * merge different allocations, change pNext semantics, or cross calls.
 * VK_WHOLE_SIZE is intentionally left untouched. */
static inline bool mc7_sync_interval(const VkMappedMemoryRange *r,VkDeviceSize *end){
    if(r->sType!=VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE||r->pNext||!r->memory||
       !r->size||r->size==VK_WHOLE_SIZE||r->offset>UINT64_MAX-r->size)return false;
    *end=r->offset+r->size;
    return true;
}
static inline uint32_t mc7_sync_merge(uint32_t n,const VkMappedMemoryRange *in,
                                     VkMappedMemoryRange *out){
    uint32_t used=0;
    for(uint32_t i=0;i<n;i++){
        VkDeviceSize ae,be;
        VkMappedMemoryRange *a=used?&out[used-1]:NULL;
        const VkMappedMemoryRange *b=&in[i];
        if(a&&a->memory==b->memory&&mc7_sync_interval(a,&ae)&&mc7_sync_interval(b,&be)&&
           a->offset<=be&&b->offset<=ae){
            VkDeviceSize lo=a->offset<b->offset?a->offset:b->offset;
            VkDeviceSize hi=ae>be?ae:be;
            if(hi-lo!=VK_WHOLE_SIZE){a->offset=lo;a->size=hi-lo;continue;}
        }
        out[used++]=*b;
    }
    return used;
}
/* NC22 size classes: use 1.5x intermediate sizes above 64 KiB.
 * Keep allocation budget and GPU lifetime rules unchanged. */
static inline uint64_t mc7_compact_scratch(uint64_t size,uint64_t cap,bool compact){
    if(size>cap||cap<4096)return 0;
    uint64_t c=4096;
    while(c<size){
        if(c>cap/2){c=cap;break;}
        uint64_t half=c+c/2;
        if(compact&&c>=65536&&size<=half)return half;
        c*=2;
    }
    return c>=size?c:0;
}

/* M8B-inspired: union identical global dependencies within ONE legacy
 * barrier call. Never remove a call, a buffer/image barrier, or a pNext
 * dependency; do not narrow app-provided stage or access masks. */
static inline uint32_t mc7_unique_memory_barriers(uint32_t n,const VkMemoryBarrier *in,VkMemoryBarrier *out){
    uint32_t used=0;
    for(uint32_t i=0;i<n;i++){
        bool duplicate=false;
        if(in[i].sType==VK_STRUCTURE_TYPE_MEMORY_BARRIER&&!in[i].pNext){
            for(uint32_t j=0;j<used;j++){
                if(out[j].sType==in[i].sType&&!out[j].pNext&&
                   out[j].srcAccessMask==in[i].srcAccessMask&&out[j].dstAccessMask==in[i].dstAccessMask){
                    duplicate=true;break;
                }
            }
        }
        if(!duplicate)out[used++]=in[i];
    }
    return used;
}
/* Retain bounded descriptor pools after an externally synchronized reset.
 * High pressure selects one warm pool; medium pressure selects two. */
static inline unsigned mc7_warm_pool_count(unsigned n,unsigned pressure){
    unsigned cap=pressure>=2?1u:pressure==1?2u:4u;
    return n<cap?n:cap;
}
static inline bool mc7_pool_slot_matches(uint64_t layout,uint64_t want,unsigned used){
    return layout==want&&used<256u;
}
