/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "mc7_cv12_copy.h"
#include <assert.h>
int main(void){
    VkFormat u=VK_FORMAT_ASTC_4x4_UNORM_BLOCK,s=VK_FORMAT_ASTC_4x4_SRGB_BLOCK;
    assert(cv12_copy_compatible(u,s,1,1));
    assert(cv12_copy_compatible(s,u,8,8));
    assert(!cv12_copy_compatible(u,s,1,3));
    assert(!cv12_copy_compatible(u,s,9,9));
    assert(!cv12_copy_compatible(u,VK_FORMAT_ASTC_6x6_UNORM_BLOCK,1,1));
    assert(!cv12_copy_compatible(u,VK_FORMAT_R8G8B8A8_UNORM,1,1));
    assert(!cv12_copy_compatible(u,VK_FORMAT_UNDEFINED,1,1));
    assert(cv12_copy_compatible(VK_FORMAT_ETC2_R8G8B8_UNORM_BLOCK,VK_FORMAT_ETC2_R8G8B8_SRGB_BLOCK,9,9));
    assert(cv12_copy_compatible(VK_FORMAT_ASTC_4x4_SFLOAT_BLOCK,VK_FORMAT_ASTC_4x4_SFLOAT_BLOCK,9,9));
    assert(!cv12_copy_compatible(VK_FORMAT_ASTC_4x4_SFLOAT_BLOCK,VK_FORMAT_ASTC_4x4_SFLOAT_BLOCK,9,32));
    assert(!cv12_copy_compatible(u,VK_FORMAT_ASTC_4x4_SFLOAT_BLOCK,9,9));
    assert(cv12_mip_dim(512,9)==1);
    assert(cv12_mip_dim(512,3)==64);
    assert(cv12_mip_dim(1,32)==1);
    assert(cv12_alias_block_bytes(VK_FORMAT_R32G32_UINT)==8);
    assert(cv12_alias_block_bytes(VK_FORMAT_R32G32B32A32_UINT)==16);
    assert(cv12_alias_block_bytes(VK_FORMAT_R8G8B8A8_UNORM)==0);
    assert(cv12_alias_block_bytes(VK_FORMAT_D32_SFLOAT)==0);
    assert(cv12_alias_axis(128,1,32,32));
    assert(!cv12_alias_axis(128,1,32,33));
    assert(!cv12_alias_axis(128,1,-1,4));
    assert(cv12_alias_dst_axis(17,0,12,2));
    assert(!cv12_alias_dst_axis(17,0,12,3));
    assert(!cv12_alias_dst_axis(17,0,13,1));
    assert(cv12_alias_stage(64,2,8388608)==128);
    assert(cv12_alias_stage(64,200000,8388608)==8388608);
    assert(cv12_alias_stage(129,2,128)==0);
    uint64_t row=0,slice=0;
    assert(cv12_upload_pitch(17,9,0,0,16,&row,&slice)&&row==80&&slice==240);
    assert(cv12_upload_pitch(17,9,20,12,8,&row,&slice)&&row==40&&slice==120);
    assert(!cv12_upload_pitch(17,9,16,12,8,&row,&slice));
    assert(!cv12_upload_pitch(17,9,20,8,8,&row,&slice));
    assert(!cv12_upload_pitch(17,9,19,12,16,&row,&slice));
    assert(!cv12_upload_pitch(17,9,20,11,16,&row,&slice));
    assert(!cv12_upload_pitch(1,1,0xfffffffcu,0xfffffffcu,16,&row,&slice));
    assert(!cv12_upload_pitch(1,1,65536,65536,16,&row,&slice));
    assert(!cv12_upload_pitch(1,1,0,0,0,&row,&slice));
    VkExtent3D base={17,9,1};
    VkBufferImageCopy r={.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,1,1},
        .imageOffset={12,4,0},.imageExtent={5,5,1}};
    assert(cv12_upload_region(base,3,2,VK_IMAGE_TYPE_2D,&r));
    r.imageExtent.width=4;
    assert(cv12_upload_region(base,3,2,VK_IMAGE_TYPE_2D,&r));
    r.imageExtent.width=3;
    assert(!cv12_upload_region(base,3,2,VK_IMAGE_TYPE_2D,&r));
    r.imageExtent.width=6;
    assert(!cv12_upload_region(base,3,2,VK_IMAGE_TYPE_2D,&r));
    r.imageExtent.width=5;
    r.imageSubresource.baseArrayLayer=2;
    assert(!cv12_upload_region(base,3,2,VK_IMAGE_TYPE_2D,&r));
    r.imageSubresource.baseArrayLayer=0;
    r.imageSubresource.mipLevel=1;
    assert(!cv12_upload_region(base,3,2,VK_IMAGE_TYPE_2D,&r));
    r.imageSubresource.mipLevel=0;
    r.imageOffset.z=1;r.imageExtent.depth=2;base.depth=4;
    assert(cv12_upload_region(base,3,1,VK_IMAGE_TYPE_3D,&r));
    assert(!cv12_upload_region(base,3,1,VK_IMAGE_TYPE_2D,&r));
    return 0;
}
