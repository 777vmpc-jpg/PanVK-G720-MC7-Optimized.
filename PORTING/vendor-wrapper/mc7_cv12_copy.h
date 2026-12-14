/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <vulkan/vulkan.h>
/* Both ASTC LDR twins encode the same 128-bit, 4x4 blocks. Copy raw
 * bytes only between identical guest codec modes; sampling interprets
 * the nonlinear transfer function through the destination view. */
static inline VkFormat cv12_copy_codec(VkFormat f){
    switch(f){
    case VK_FORMAT_ASTC_4x4_SRGB_BLOCK:return VK_FORMAT_ASTC_4x4_UNORM_BLOCK;
    case VK_FORMAT_ETC2_R8G8B8_SRGB_BLOCK:return VK_FORMAT_ETC2_R8G8B8_UNORM_BLOCK;
    case VK_FORMAT_ETC2_R8G8B8A1_SRGB_BLOCK:return VK_FORMAT_ETC2_R8G8B8A1_UNORM_BLOCK;
    case VK_FORMAT_ETC2_R8G8B8A8_SRGB_BLOCK:return VK_FORMAT_ETC2_R8G8B8A8_UNORM_BLOCK;
    default:return f;
    }
}
static inline bool cv12_copy_compatible(VkFormat a,VkFormat b,unsigned am,unsigned bm){
    if(cv12_copy_codec(a)!=cv12_copy_codec(b))return false;
    if(cv12_copy_codec(a)==VK_FORMAT_ASTC_4x4_UNORM_BLOCK)
        return am<9u&&am==bm;
    if(a==VK_FORMAT_ASTC_4x4_SFLOAT_BLOCK)return am==9u&&bm==9u;
    return true;
}
static inline uint32_t cv12_mip_dim(uint32_t dim,uint32_t mip){
    if(mip>=32u)return 1u;
    uint32_t d=dim>>mip;
    return d?d:1u;
}

/* Raw block producer images must carry exactly one BC block per texel.
 * Do not reinterpret arbitrary color/depth images as compressed blocks. */
static inline unsigned cv12_alias_block_bytes(VkFormat f){
    switch(f){
    case VK_FORMAT_R32G32_UINT:case VK_FORMAT_R32G32_SINT:
    case VK_FORMAT_R16G16B16A16_UINT:case VK_FORMAT_R16G16B16A16_SINT:
        return 8;
    case VK_FORMAT_R32G32B32A32_UINT:case VK_FORMAT_R32G32B32A32_SINT:
        return 16;
    default:return 0;
    }
}
static inline bool cv12_alias_axis(uint32_t dim,uint32_t mip,int32_t offset,uint32_t count){
    if(!dim||mip>=32||offset<0||!count)return false;
    return (uint64_t)(uint32_t)offset+count<=cv12_mip_dim(dim,mip);
}
static inline bool cv12_alias_dst_axis(uint32_t dim,uint32_t mip,int32_t offset,uint32_t blocks){
    if(!dim||mip>=32||offset<0||offset%4||!blocks)return false;
    uint64_t end=cv12_mip_dim(dim,mip),start=(uint32_t)offset;
    return start<end&&(uint64_t)blocks<=(end-start+3)/4;
}
static inline uint64_t cv12_alias_stage(uint64_t row,uint32_t rows,uint64_t limit){
    if(!row||!rows||row>limit)return 0;
    uint64_t maxrows=limit/row;
    return row*(rows<maxrows?rows:maxrows);
}
