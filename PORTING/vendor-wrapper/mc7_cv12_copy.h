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

/* MC7 b6: match Cherry 349 / MaliPeanutGPT Preview 2's decoded
 * data texture representation, including real signed channels and
 * opaque alpha. BC6 retains native half-float HDR. */
static inline VkFormat cv12_compat_format(VkFormat f){
    switch(f){
    case VK_FORMAT_BC4_UNORM_BLOCK:
    case VK_FORMAT_BC5_UNORM_BLOCK:return VK_FORMAT_R8G8B8A8_UNORM;
    case VK_FORMAT_BC4_SNORM_BLOCK:
    case VK_FORMAT_BC5_SNORM_BLOCK:return VK_FORMAT_R8G8B8A8_SNORM;
    case VK_FORMAT_BC6H_UFLOAT_BLOCK:
    case VK_FORMAT_BC6H_SFLOAT_BLOCK:return VK_FORMAT_R16G16B16A16_SFLOAT;
    default:return VK_FORMAT_UNDEFINED;
    }
}
static inline unsigned cv12_compat_mode(VkFormat f){
    switch(f){
    case VK_FORMAT_BC1_RGB_SRGB_BLOCK:return VK_FORMAT_BC1_RGB_UNORM_BLOCK;
    case VK_FORMAT_BC1_RGBA_SRGB_BLOCK:return VK_FORMAT_BC1_RGBA_UNORM_BLOCK;
    case VK_FORMAT_BC2_SRGB_BLOCK:return VK_FORMAT_BC2_UNORM_BLOCK;
    case VK_FORMAT_BC3_SRGB_BLOCK:return VK_FORMAT_BC3_UNORM_BLOCK;
    case VK_FORMAT_BC7_SRGB_BLOCK:return VK_FORMAT_BC7_UNORM_BLOCK;
    default:return (unsigned)f;
    }
}
/* The host sees NVN sparse/alias ownership, the bridge only Vulkan
 * creation properties. Never treat a storage, linear, sparse or
 * non-2D image as a color ASTC candidate. */
static inline bool mc7_b7_astc_shape(VkImageType type,VkImageTiling tiling,
    VkImageUsageFlags usage,VkImageCreateFlags flags,VkSampleCountFlagBits samples){
    return type==VK_IMAGE_TYPE_2D&&tiling==VK_IMAGE_TILING_OPTIMAL&&
        samples==VK_SAMPLE_COUNT_1_BIT&&
        (usage&(VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT))==
        (VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT)&&
        !(usage&~(VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT))&&
        !(flags&~(VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT|VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT));
}

/* Both reference engines default MALI_TEX_OUTPUT to decoded, with
 * optional ASTC for eligible color images. This driver retains the
 * qualified color ASTC path as an explicit option. */
static inline VkFormat mc7_cherry_texture_format(VkFormat f,bool astc_color,bool decoded_bc7){
    VkFormat data=cv12_compat_format(f);
    if(data)return data;
    if(!astc_color||(decoded_bc7&&(f==VK_FORMAT_BC7_UNORM_BLOCK||f==VK_FORMAT_BC7_SRGB_BLOCK))){
        switch(f){
        case VK_FORMAT_BC1_RGB_UNORM_BLOCK:case VK_FORMAT_BC1_RGBA_UNORM_BLOCK:
        case VK_FORMAT_BC2_UNORM_BLOCK:case VK_FORMAT_BC3_UNORM_BLOCK:
        case VK_FORMAT_BC7_UNORM_BLOCK:return VK_FORMAT_R8G8B8A8_UNORM;
        case VK_FORMAT_BC1_RGB_SRGB_BLOCK:case VK_FORMAT_BC1_RGBA_SRGB_BLOCK:
        case VK_FORMAT_BC2_SRGB_BLOCK:case VK_FORMAT_BC3_SRGB_BLOCK:
        case VK_FORMAT_BC7_SRGB_BLOCK:return VK_FORMAT_R8G8B8A8_SRGB;
        default:break;
        }
    }
    return VK_FORMAT_UNDEFINED;
}
static inline VkFormat cv12_title_compat_format(VkFormat f,bool decoded_bc7){
    return mc7_cherry_texture_format(f,true,decoded_bc7);
}

/* CV2P19: merge dispatch Z only for identical block grids, options
 * and exact contiguous source/destination slices. Both scratch spans
 * must be tightly contiguous; reject padding, alias mismatch and
 * nonzero high words. The final Vulkan image copy regions stay intact. */
static inline bool cv19_dispatch_join(const uint32_t a[14],uint32_t az,
    const uint32_t b[14],uint32_t bz){
    if(!az||!bz||az>2048u||bz>2048u-az||a[1]||a[3]||b[1]||b[3]||
       !a[5]||!a[7]||!a[10]||!a[11])return false;
    for(unsigned i=4;i<14;i++)if(a[i]!=b[i])return false;
    if(a[8]||a[9])return false;
    /* For each source/dest pair, the individual dispatch must have
     * the same in-place/out-of-place relation, and neither output
     * may overlap a different dispatch's source. */
    uint64_t as=a[0],ad=a[2],bs=b[0],bd=b[2];
    uint64_t se=as+(uint64_t)az*a[5],de=ad+(uint64_t)az*a[7];
    if(se!=bs||de!=bd)return false;
    uint64_t end_s=bs+(uint64_t)bz*b[5],end_d=bd+(uint64_t)bz*b[7];
    if(end_s>UINT32_MAX||end_d>UINT32_MAX)return false;
    if(as==ad&&bs==bd&&a[5]==a[7])return true;
    return end_s<=ad||end_d<=as;
}
