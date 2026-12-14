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
