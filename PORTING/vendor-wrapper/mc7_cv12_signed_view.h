/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <vulkan/vulkan.h>

/* Contract for a host that explicitly knows the logical signed image view.
 * The physical view must expose unswizzled ASTC RGBA; apply the original
 * guest swizzle after reconstruction. This is not a descriptor hook. */
struct cv12_signed_view {
    uint8_t source[4]; /* 0..3 = physical component, 4 = zero, 5 = one */
    uint8_t affine_mask;
};
static inline bool cv12_signed_view_plan(VkFormat f,VkComponentMapping map,
    struct cv12_signed_view *out){
    if(!out||(f!=VK_FORMAT_BC4_SNORM_BLOCK&&f!=VK_FORMAT_BC5_SNORM_BLOCK))return false;
    const bool two=f==VK_FORMAT_BC5_SNORM_BLOCK;
    const VkComponentSwizzle sw[4]={map.r,map.g,map.b,map.a};
    struct cv12_signed_view plan={{0,0,0,0},0};
    for(unsigned i=0;i<4;i++){
        unsigned logical;
        switch(sw[i]){
        case VK_COMPONENT_SWIZZLE_IDENTITY:logical=i;break;
        case VK_COMPONENT_SWIZZLE_R:logical=0;break;
        case VK_COMPONENT_SWIZZLE_G:logical=1;break;
        case VK_COMPONENT_SWIZZLE_B:logical=2;break;
        case VK_COMPONENT_SWIZZLE_A:logical=3;break;
        case VK_COMPONENT_SWIZZLE_ZERO:plan.source[i]=4;continue;
        case VK_COMPONENT_SWIZZLE_ONE:plan.source[i]=5;continue;
        default:return false;
        }
        if(logical==0||(logical==1&&two)){
            plan.source[i]=logical==0?0:3;
            plan.affine_mask|=(uint8_t)(1u<<i);
        }else plan.source[i]=logical==3?5:4;
    }
    *out=plan;return true;
}
static inline void cv12_signed_view_restore(const struct cv12_signed_view *p,
    const float physical[4],float logical[4]){
    for(unsigned i=0;i<4;i++){
        unsigned c=p->source[i];
        float v=c==4?0.0f:c==5?1.0f:physical[c];
        logical[i]=(p->affine_mask&(1u<<i))?2.0f*v-1.0f:v;
    }
}
/* Positive and negative HDR planes may only be combined after matching
 * weighted samples. MIN/MAX reduction cannot be reconstructed that way. */
static inline bool cv12_dual_hdr_sampler_ok(VkSamplerReductionMode mode,
    bool compare_enable,bool same_coordinates_and_lod){
    return mode==VK_SAMPLER_REDUCTION_MODE_WEIGHTED_AVERAGE&&
        !compare_enable&&same_coordinates_and_lod;
}
