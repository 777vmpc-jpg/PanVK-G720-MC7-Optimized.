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
/* This alias path processes one z slice at a time, with no 2D-array
 * to 3D conversion. Reject unsupported type/layer combinations up front
 * rather than copying half an image before a later region fails. */
static inline bool cv12_alias_shape(VkImageType type,VkImageSubresourceLayers sub,
    VkOffset3D offset,uint32_t depth){
    if(!sub.layerCount||!depth||offset.z<0)return false;
    if(type==VK_IMAGE_TYPE_3D)
        return sub.baseArrayLayer==0&&sub.layerCount==1;
    return type==VK_IMAGE_TYPE_2D&&offset.z==0&&depth==1;
}
static inline bool cv12_alias_offsets_fit(VkOffset3D offset,VkExtent3D extent,bool raw_blocks){
    if(offset.x<0||offset.y<0||offset.z<0||
       !extent.width||!extent.height||!extent.depth)return false;
    uint64_t scale=raw_blocks?4u:1u;
    return (uint64_t)offset.x+scale*extent.width-1<=INT32_MAX&&
           (uint64_t)offset.y+scale*extent.height-1<=INT32_MAX&&
           (uint64_t)offset.z+extent.depth-1<=INT32_MAX&&
           (!raw_blocks||(extent.width<=UINT32_MAX/4u&&extent.height<=UINT32_MAX/4u));
}
static inline uint64_t cv12_alias_stage(uint64_t row,uint32_t rows,uint64_t limit){
    if(!row||!rows||row>limit)return 0;
    uint64_t maxrows=limit/row;
    return row*(rows<maxrows?rows:maxrows);
}

/* Validate pitches before multiplying: ceil(UINT32_MAX/4)^2*16
 * overflows uint64_t, and the converter push ABI carries 32-bit pitches. */
static inline bool cv12_upload_pitch(uint32_t w,uint32_t height,
    uint32_t row_length,uint32_t image_height,unsigned block,
    uint64_t *row,uint64_t *slice){
    if(!w||!height||!row||!slice||(block!=8&&block!=16))return false;
    uint64_t rp=row_length?row_length:w, ih=image_height?image_height:height;
    if(rp<w||ih<height||(row_length&&row_length%4)||
       (image_height&&image_height%4))return false;
    uint64_t r=((rp+3)/4)*block, rows=(ih+3)/4;
    if(r>UINT32_MAX||rows>UINT32_MAX/r)return false;
    *row=r;*slice=rows*r;return true;
}

/* Compressed uploads may end on a partial block only at the mip edge.
 * Array layers and 3D depth are distinct axes. */
static inline bool cv12_upload_region(VkExtent3D base,uint32_t mips,uint32_t layers,
    VkImageType type,const VkBufferImageCopy *r){
    if(!r||r->imageSubresource.mipLevel>=mips||
       r->imageSubresource.mipLevel>=32u||!r->imageSubresource.layerCount||
       r->imageSubresource.baseArrayLayer>=layers||
       r->imageSubresource.layerCount>layers-r->imageSubresource.baseArrayLayer||
       r->imageSubresource.aspectMask!=VK_IMAGE_ASPECT_COLOR_BIT)return false;
    uint32_t m=r->imageSubresource.mipLevel;
    if(!cv12_alias_axis(base.width,m,r->imageOffset.x,r->imageExtent.width)||
       !cv12_alias_axis(base.height,m,r->imageOffset.y,r->imageExtent.height)||
       !cv12_alias_axis(base.depth,m,r->imageOffset.z,r->imageExtent.depth)||
       r->imageOffset.x%4||r->imageOffset.y%4)return false;
    if((r->imageExtent.width%4&&
        (uint64_t)r->imageOffset.x+r->imageExtent.width!=cv12_mip_dim(base.width,m))||
       (r->imageExtent.height%4&&
        (uint64_t)r->imageOffset.y+r->imageExtent.height!=cv12_mip_dim(base.height,m)))return false;
    if(type==VK_IMAGE_TYPE_3D)
        return r->imageSubresource.baseArrayLayer==0&&r->imageSubresource.layerCount==1;
    return type==VK_IMAGE_TYPE_2D&&r->imageOffset.z==0&&r->imageExtent.depth==1;
}

/* Pack heavily padded uploads into private scratch, never guest memory.
 * Bound the number of regions and require substantial bandwidth savings
 * to avoid trading a small copy for excessive CPU-side work. */
struct cv12_pack_plan { uint64_t row,slice,bytes; uint32_t rows,count; };
static inline bool cv12_pack_upload(uint32_t w,uint32_t h,uint64_t z,unsigned block,
    uint64_t source_row,uint64_t source_slice,struct cv12_pack_plan *out){
    if(!out||!w||!h||!z||(block!=8&&block!=16))return false;
    uint64_t row=(((uint64_t)w+3)/4)*block,rows=((uint64_t)h+3)/4;
    if(rows>256||z>256/rows||source_row<row||
       source_row>UINT32_MAX||source_slice>UINT32_MAX||
       source_slice<source_row*rows)return false;
    uint64_t slice=row*rows,bytes=slice*z;
    uint64_t input=(z-1)*source_slice+(rows-1)*source_row+row;
    if(input<2*bytes||input-bytes<262144u)return false;
    *out=(struct cv12_pack_plan){row,slice,bytes,(uint32_t)rows,(uint32_t)(rows*z)};
    return true;
}

/* Cherry-style compatibility representation for formats whose ASTC
 * sampling cannot yet be implemented transparently. R/RG use the
 * existing word-packed signed decoder, with native signed filtering.
 * BC6 keeps all three half-float channels and alpha. */
static inline VkFormat cv12_compat_format(VkFormat f){
    switch(f){
    case VK_FORMAT_BC4_SNORM_BLOCK:return VK_FORMAT_R8_SNORM;
    case VK_FORMAT_BC5_SNORM_BLOCK:return VK_FORMAT_R8G8_SNORM;
    case VK_FORMAT_BC6H_UFLOAT_BLOCK:
    case VK_FORMAT_BC6H_SFLOAT_BLOCK:return VK_FORMAT_R16G16B16A16_SFLOAT;
    default:return VK_FORMAT_UNDEFINED;
    }
}
/* 118.40.142 (P89): one decode, two views (the CV2 path; Sparking! ZERO is on the 114 decoder since 141, where the list was already mapped). The host stores an NVN sRGB texture as UNORM and lists its sRGB twin (MUTABLE_FORMAT, a two-entry
 * format list), so a decoded BC7 texture is R8G8B8A8 read through a UNORM or an sRGB view of the same bytes (the decoder fills it by a buffer copy,
 * no conversion). With the format value as the mode the twin was "another codec" and every such BC7 texture of Sparking! ZERO was refused:
 * vkCreateImage -11 for VkFormat 145, 1268 times in the 134 host log and 1432 in the 136 one (textures read as unbound). BC6H's unsigned and
 * signed encodings, and the signed BC4/BC5, stay apart. */
/* 155: only the two transfer curves of one encoding share bytes.
 * BC1 RGB and BC1 RGBA have different alpha semantics. */
static inline VkFormat mc7_bc_other_format(VkFormat f){
    switch(f){
#define MC7_BC_PAIR(codec) \
    case VK_FORMAT_##codec##_UNORM_BLOCK:return VK_FORMAT_##codec##_SRGB_BLOCK; \
    case VK_FORMAT_##codec##_SRGB_BLOCK:return VK_FORMAT_##codec##_UNORM_BLOCK
    MC7_BC_PAIR(BC1_RGB);
    MC7_BC_PAIR(BC1_RGBA);
    MC7_BC_PAIR(BC2);
    MC7_BC_PAIR(BC3);
    MC7_BC_PAIR(BC7);
#undef MC7_BC_PAIR
    default:return VK_FORMAT_UNDEFINED;
    }
}
static inline unsigned cv12_compat_mode(VkFormat f){
    VkFormat other=mc7_bc_other_format(f);
    return (unsigned)((other&&other<f)?other:f);
}
/* Decode preserves channel count, signedness and HDR precision. */
static inline VkFormat mc7_bc_fallback_format(VkFormat f){
    if(mc7_bc_other_format(f))
        return cv12_compat_mode(f)==(unsigned)f?VK_FORMAT_R8G8B8A8_UNORM:VK_FORMAT_R8G8B8A8_SRGB;
    if(f==VK_FORMAT_BC4_UNORM_BLOCK)return VK_FORMAT_R8_UNORM;
    if(f==VK_FORMAT_BC5_UNORM_BLOCK)return VK_FORMAT_R8G8_UNORM;
    return cv12_compat_format(f);
}
/* 162: Physical G720 r49p1 test of 161, eight BC7 modes, same 1024^2
 * input: decoded RGBA8 5.775 ms / exact; ASTC 1343.957 ms / lossy.
 * Make the performance policy immutable and independent of title/host.
 * Scope: emulated BC uploads only; native ASTC assets stay native. */
static inline bool mc7_bc_rgba8_only(VkFormat f){
    return f==VK_FORMAT_BC7_UNORM_BLOCK||f==VK_FORMAT_BC7_SRGB_BLOCK;
}
static inline unsigned mc7_bc_compressed_runtime_mask(unsigned mask){
    return mask&~(1u<<8);
}
/* Same scratch budget for expanded BC7 as other formats. Split on
 * complete block rows; the guard includes alignment for both buffers. */
static inline uint64_t mc7_bc_stripe_blocks(uint64_t limit,uint64_t row,uint64_t dst_row,bool inplace){
    if(limit<=256||!row||(!inplace&&dst_row>UINT64_MAX-row))return 0;
    return (limit-256)/(row+(inplace?0:dst_row));
}

/* MC7 166: Mali-G720 r49p1 measured BC7 1024x1024 conversion
 * 4.612 ms decoded vs 599.812 ms ASTC median GPU time. BC4/5
 * native decoded single/two channels avoid normal/roughness error.
 * Preserve signed/HDR compatibility, and never modify native ASTC. */
static inline bool mc7_fc166_exact(VkFormat f){
    return mc7_bc_fallback_format(f)!=VK_FORMAT_UNDEFINED;
}
static inline unsigned mc7_fc166_astc_mask(unsigned mask){
    (void)mask;return 0; /* FC emulated BC formats use verified native decoded representations. */
}
static inline VkFormat mc7_bc_route_profile(VkFormat f,VkFormat astc,bool passed,bool force_decoded,bool fc148){
    if(!mc7_bc_fallback_format(f))return VK_FORMAT_UNDEFINED;
    if(!force_decoded&&!mc7_bc_rgba8_only(f)&&!(fc148&&mc7_fc166_exact(f))&&!cv12_compat_format(f)&&astc&&passed)return astc;
    return mc7_bc_fallback_format(f);
}
static inline VkFormat mc7_bc_route(VkFormat f,VkFormat astc,bool passed,bool force_decoded){
    return mc7_bc_route_profile(f,astc,passed,force_decoded,false);
}
static inline bool mc7_bc_decoded_copy(VkFormat a,VkFormat b,VkFormat enc_a,VkFormat enc_b){
    return !enc_a&&!enc_b&&mc7_bc_fallback_format(a)&&mc7_bc_fallback_format(b)&&
        cv12_compat_mode(a)==cv12_compat_mode(b);
}

/* Decoded-only mapping for validation of the view chain. Both transfer
 * curves of BC7 now use identical RGBA8 bytes in every emulated title. */
static inline VkFormat mc7_bc_decoded_only_format(VkFormat f){
    if(mc7_bc_rgba8_only(f))return mc7_bc_fallback_format(f);
    return cv12_compat_format(f);
}

/* Save the permission by value. Never retain a guest pNext pointer. */
static inline VkFormat mc7_bc_twin_permission(VkFormat base,VkFormat native,
        VkImageCreateFlags flags,const VkImageFormatListCreateInfo *mapped){
    VkFormat other=mc7_bc_other_format(base);
    if(!other||!(flags&VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT)||
       native!=mc7_bc_fallback_format(base))return VK_FORMAT_UNDEFINED;
    VkFormat target=mc7_bc_fallback_format(other);
    if(!mapped||!mapped->viewFormatCount)return target;
    if(mapped->pViewFormats)for(uint32_t i=0;i<mapped->viewFormatCount;i++)
        if(mapped->pViewFormats[i]==target)return target;
    return VK_FORMAT_UNDEFINED;
}
static inline VkResult mc7_bc_twin_view(VkFormat base,VkFormat permission,
        const VkImageViewCreateInfo *guest,VkImageViewCreateInfo *native){
    if(!permission||!guest||!native||!mc7_bc_other_format(base)||
       guest->format!=mc7_bc_other_format(base)||
       mc7_bc_fallback_format(guest->format)!=permission)
        return VK_ERROR_FORMAT_NOT_SUPPORTED;
    *native=*guest;
    native->format=permission;
    return VK_SUCCESS;
}
