/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
/* VkBufferCopy ranges supplied here are individually validated and their
 * destinations disjoint. Preserve byte-for-byte mapping; no gap/alias merge. */
static uint32_t mc7_coalesce_copies(VkBufferCopy *r,uint32_t n){
    uint32_t k=0;
    for(uint32_t i=0;i<n;i++){
        VkBufferCopy v=r[i];
        if(k&&r[k-1].srcOffset<=UINT64_MAX-r[k-1].size&&
              r[k-1].dstOffset<=UINT64_MAX-r[k-1].size&&
              r[k-1].size<=UINT64_MAX-v.size&&
              r[k-1].srcOffset+r[k-1].size==v.srcOffset&&
              r[k-1].dstOffset+r[k-1].size==v.dstOffset)
            r[k-1].size+=v.size;
        else r[k++]=v;
    }
    return k;
}
