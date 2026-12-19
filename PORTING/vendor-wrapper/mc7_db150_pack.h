/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>
#include <stdbool.h>
/* Expanded BC only. Input is the existing validated layout with interleaved
 * [compressed, decoded] regions, each rounded to 64 bytes. Move all inputs
 * ahead of all outputs in private scratch, preserving every padded size.
 * No writes until all bounds are checked. On rejection keep the old layout. */
static bool db150_pack(VkBufferCopy *copy,VkBufferImageCopy *dst,
                       const bool *repeat,uint32_t count,uint64_t total){
    if(count<2||count>256||repeat[0]||total>UINT32_MAX||(total&63))return false;
    uint64_t inputs=0;
    for(uint32_t i=0;i<count;i++){
        if(repeat[i]){
            if(dst[i].bufferOffset!=dst[i-1].bufferOffset)return false;
            continue;
        }
        const uint64_t from=copy[i].dstOffset,to=dst[i].bufferOffset;
        if((from&63)||(to&63)||to>=total||from>=to||!copy[i].size||
           copy[i].size>to-from||to-from-copy[i].size>=64||
           (i?from<=dst[i-1].bufferOffset:from!=0))return false;
        inputs+=to-from;
    }
    uint64_t next=0;
    for(uint32_t i=0;i<count;i++){
        if(repeat[i]){dst[i].bufferOffset=dst[i-1].bufferOffset;continue;}
        const uint64_t bytes=dst[i].bufferOffset-copy[i].dstOffset;
        copy[i].dstOffset=next;
        next+=bytes;
        dst[i].bufferOffset+=inputs-next;
    }
    return true;
}
