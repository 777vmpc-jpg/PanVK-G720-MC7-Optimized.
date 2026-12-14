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

/* Explicit contract for the qualified split BC5 compressor (mode 12)
 * and candidate dual HDR representation. This only describes sampling;
 * allocation, descriptor lifetime and SPIR-V integration are separate. */
enum cv12_plane_kind { CV12_SPLIT_BC5=1, CV12_DUAL_BC6=2 };
struct cv12_plane_view {
    uint8_t logical[4]; /* 0..3 logical RGBA, 4 zero, 5 one */
    enum cv12_plane_kind kind;
};
static inline bool cv12_plane_view_plan(VkFormat f,VkComponentMapping map,
    struct cv12_plane_view *out){
    if(!out||(f!=VK_FORMAT_BC5_SNORM_BLOCK&&f!=VK_FORMAT_BC6H_SFLOAT_BLOCK))return false;
    struct cv12_plane_view plan={{0,0,0,0},
        f==VK_FORMAT_BC5_SNORM_BLOCK?CV12_SPLIT_BC5:CV12_DUAL_BC6};
    const VkComponentSwizzle sw[4]={map.r,map.g,map.b,map.a};
    for(unsigned i=0;i<4;i++){
        switch(sw[i]){
        case VK_COMPONENT_SWIZZLE_IDENTITY:plan.logical[i]=i;break;
        case VK_COMPONENT_SWIZZLE_R:plan.logical[i]=0;break;
        case VK_COMPONENT_SWIZZLE_G:plan.logical[i]=1;break;
        case VK_COMPONENT_SWIZZLE_B:plan.logical[i]=2;break;
        case VK_COMPONENT_SWIZZLE_A:plan.logical[i]=3;break;
        case VK_COMPONENT_SWIZZLE_ZERO:plan.logical[i]=4;break;
        case VK_COMPONENT_SWIZZLE_ONE:plan.logical[i]=5;break;
        default:return false;
        }
    }
    *out=plan;return true;
}
static inline void cv12_plane_view_restore(const struct cv12_plane_view *p,
    const float first[4],const float second[4],float out[4]){
    float logical[6]={0,0,0,1,0,1};
    if(p->kind==CV12_SPLIT_BC5){
        logical[0]=2.0f*first[0]-1.0f;
        logical[1]=2.0f*second[0]-1.0f;
    }else{
        for(unsigned c=0;c<3;c++)logical[c]=first[c]-second[c];
    }
    for(unsigned i=0;i<4;i++)out[i]=logical[p->logical[i]];
}
/* Conservative common subset until per-plane reduction and border
 * color handling are implemented. Both samples must share LOD/filter. */
static inline bool cv12_plane_sampler_ok(VkSamplerReductionMode mode,
    bool compare_enable,bool matched_sampling,bool border_emulated){
    return cv12_dual_hdr_sampler_ok(mode,compare_enable,matched_sampling)&&border_emulated;
}

/* Scalar HDR representation: one R luminance ASTC image per channel,
 * followed by the negative magnitude images for SFLOAT. Contract only:
 * runtime descriptors must point to matching mip levels and coordinates.
 * See Vulkan textures chapter for gather and border replacement rules. */
struct cv12_scalar_view {
    uint8_t logical[4];
    uint8_t planes;
};
static inline bool cv12_scalar_view_plan(VkFormat f,VkComponentMapping map,
    struct cv12_scalar_view *out){
    if(!out||(f!=VK_FORMAT_BC6H_UFLOAT_BLOCK&&f!=VK_FORMAT_BC6H_SFLOAT_BLOCK))return false;
    struct cv12_scalar_view p={{0,0,0,0},f==VK_FORMAT_BC6H_SFLOAT_BLOCK?6:3};
    const VkComponentSwizzle sw[4]={map.r,map.g,map.b,map.a};
    for(unsigned i=0;i<4;i++){
        switch(sw[i]){
        case VK_COMPONENT_SWIZZLE_IDENTITY:p.logical[i]=i;break;
        case VK_COMPONENT_SWIZZLE_R:p.logical[i]=0;break;
        case VK_COMPONENT_SWIZZLE_G:p.logical[i]=1;break;
        case VK_COMPONENT_SWIZZLE_B:p.logical[i]=2;break;
        case VK_COMPONENT_SWIZZLE_A:p.logical[i]=3;break;
        case VK_COMPONENT_SWIZZLE_ZERO:p.logical[i]=4;break;
        case VK_COMPONENT_SWIZZLE_ONE:p.logical[i]=5;break;
        default:return false;
        }
    }
    *out=p;return true;
}
/* Each lane of a gather is an independent sampled texel. Do not
 * reinterpret gather lanes as color components. */
static inline float cv12_scalar_component(const struct cv12_scalar_view *p,
    unsigned component,const float samples[6]){
    unsigned c=p->logical[component];
    if(c>=3)return c==3||c==5?1.0f:0.0f;
    return samples[c]-(p->planes==6?samples[c+3]:0.0f);
}
static inline void cv12_scalar_restore(const struct cv12_scalar_view *p,
    const float samples[6],float out[4]){
    for(unsigned i=0;i<4;i++)out[i]=cv12_scalar_component(p,i,samples);
}
static inline bool cv12_scalar_gather(const struct cv12_scalar_view *p,
    unsigned component,const float samples[6][4],float out[4]){
    if(!p||component>=4)return false;
    for(unsigned k=0;k<4;k++){
        float s[6]={0};
        for(unsigned i=0;i<p->planes;i++)s[i]=samples[i][k];
        out[k]=cv12_scalar_component(p,component,s);
    }
    return true;
}
/* Raw block payload, not actual Vulkan allocation requirements.
 * No mip dropping; no resolution reduction. Reject integer overflow. */
static inline bool cv12_scalar_payload(VkExtent3D size,uint32_t mips,
    uint32_t layers,unsigned planes,uint64_t *bytes){
    if(!bytes||!size.width||!size.height||!size.depth||!mips||mips>32||
       !layers||(planes!=3&&planes!=6))return false;
    uint64_t sum=0;
    for(unsigned m=0;m<mips;m++){
        uint64_t w=size.width>>m,h=size.height>>m,z=size.depth>>m;
        if(!w)w=1;
        if(!h)h=1;
        if(!z)z=1;
        uint64_t factors[]={ (w+3)/4,(h+3)/4,z,layers,16u*planes };
        uint64_t n=1;
        for(unsigned k=0;k<5;k++){
            if(n>UINT64_MAX/factors[k])return false;
            n*=factors[k];
        }
        if(sum>UINT64_MAX-n)return false;
        sum+=n;
    }
    *bytes=sum;return true;
}
