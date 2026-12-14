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
    return 0;
}
