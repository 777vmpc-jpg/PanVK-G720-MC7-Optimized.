/* SPDX-License-Identifier: GPL-3.0-or-later */
/* 118.40.142 P89: a decoded BC7 texture of Sparking! ZERO made with its sRGB twin in the format list (the host's MUTABLE_FORMAT textures,
 * own format first) is accepted and becomes R8G8B8A8 UNORM + sRGB; other codecs and signed/HDR pairs stay apart (mc7_cv12_copy.h,
 * mc7_cv8_astc_chain.h). Before 141 the twin made vkCreateImage return -11 for every such texture. */
#include "mc7_cv12_copy.h"
#include "mc7_cv8_astc_chain.h"
#include <assert.h>
#include <stdio.h>
static VkFormat sparking(VkFormat f){return cv12_title_compat_format(f,true);}
static VkFormat other_title(VkFormat f){return cv12_title_compat_format(f,false);}
int main(void){
    assert(cv12_compat_mode(VK_FORMAT_BC7_SRGB_BLOCK)==cv12_compat_mode(VK_FORMAT_BC7_UNORM_BLOCK));
    assert(cv12_compat_mode(VK_FORMAT_BC6H_SFLOAT_BLOCK)!=cv12_compat_mode(VK_FORMAT_BC6H_UFLOAT_BLOCK));
    assert(cv12_compat_mode(VK_FORMAT_BC4_SNORM_BLOCK)!=cv12_compat_mode(VK_FORMAT_BC4_UNORM_BLOCK));
    assert(cv12_compat_mode(VK_FORMAT_BC5_SNORM_BLOCK)!=cv12_compat_mode(VK_FORMAT_BC5_UNORM_BLOCK));
    assert(cv12_compat_mode(VK_FORMAT_BC7_UNORM_BLOCK)!=cv12_compat_mode(VK_FORMAT_BC6H_UFLOAT_BLOCK));
    /* the host's list for a BC7 texture (vka_tex.c): its own format, then the sRGB twin */
    const VkFormat twin[2]={VK_FORMAT_BC7_UNORM_BLOCK,VK_FORMAT_BC7_SRGB_BLOCK};
    VkImageFormatListCreateInfo list={VK_STRUCTURE_TYPE_IMAGE_FORMAT_LIST_CREATE_INFO,NULL,2,twin};
    struct cv8_astc_chain c={0};const void *out=NULL;
    assert(cv8_astc_chain_map(&list,VK_FORMAT_BC7_UNORM_BLOCK,sparking,cv12_compat_mode,&c,&out));
    assert(out==&c.list&&c.list.viewFormatCount==2&&c.list.pViewFormats==c.formats&&!c.list.pNext);
    assert(c.formats[0]==VK_FORMAT_R8G8B8A8_UNORM&&c.formats[1]==VK_FORMAT_R8G8B8A8_SRGB);
    /* The 153 image path accepted this list, but view creation
     * still refused VkFormat 146 when the base was 145. */
    const VkImageCreateFlags mut=VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT;
    VkFormat perm=mc7_bc7_twin_permission(twin[0],c.formats[0],mut,&c.list);
    assert(perm==VK_FORMAT_R8G8B8A8_SRGB);
    VkImageViewCreateInfo v={.sType=VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
        .viewType=VK_IMAGE_VIEW_TYPE_2D,.format=twin[1],
        .components={VK_COMPONENT_SWIZZLE_B,VK_COMPONENT_SWIZZLE_G,VK_COMPONENT_SWIZZLE_R,VK_COMPONENT_SWIZZLE_A},
        .subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1}},mapped;
    assert(mc7_bc7_twin_view(twin[0],perm,&v,&mapped)==VK_SUCCESS);
    assert(mapped.format==perm&&mapped.components.r==VK_COMPONENT_SWIZZLE_B&&v.format==twin[1]);
    assert(!mc7_bc7_twin_permission(twin[0],c.formats[0],0,&c.list));
    assert(!mc7_bc7_twin_permission(twin[0],VK_FORMAT_ASTC_4x4_UNORM_BLOCK,mut,&c.list));
    assert(mc7_bc7_twin_permission(twin[0],c.formats[0],mut,NULL)==perm);
    c.list.viewFormatCount=1;
    assert(!mc7_bc7_twin_permission(twin[0],c.formats[0],mut,&c.list));
    assert(mc7_bc7_twin_view(twin[0],VK_FORMAT_UNDEFINED,&v,&mapped)==VK_ERROR_FORMAT_NOT_SUPPORTED);
    v.format=VK_FORMAT_BC3_SRGB_BLOCK;
    assert(mc7_bc7_twin_view(twin[0],perm,&v,&mapped)==VK_ERROR_FORMAT_NOT_SUPPORTED);
    assert(!mc7_bc7_twin_permission(VK_FORMAT_BC6H_SFLOAT_BLOCK,VK_FORMAT_R16G16B16A16_SFLOAT,mut,NULL));
    /* an sRGB texture with its UNORM twin */
    const VkFormat rev[2]={VK_FORMAT_BC7_SRGB_BLOCK,VK_FORMAT_BC7_UNORM_BLOCK};
    list.pViewFormats=rev;
    assert(cv8_astc_chain_map(&list,VK_FORMAT_BC7_SRGB_BLOCK,sparking,cv12_compat_mode,&c,&out));
    assert(c.formats[0]==VK_FORMAT_R8G8B8A8_SRGB&&c.formats[1]==VK_FORMAT_R8G8B8A8_UNORM);
    v.format=rev[1];
    perm=mc7_bc7_twin_permission(rev[0],c.formats[0],mut,&c.list);
    assert(perm==VK_FORMAT_R8G8B8A8_UNORM);
    assert(mc7_bc7_twin_view(rev[0],perm,&v,&mapped)==VK_SUCCESS&&mapped.format==perm);
    /* still refused: another codec in the list, BC6H's signed encoding, a raw UNORM view of a signed BC4, a title without the BC7 decode */
    const VkFormat mixed[2]={VK_FORMAT_BC7_UNORM_BLOCK,VK_FORMAT_BC6H_UFLOAT_BLOCK};
    list.pViewFormats=mixed;
    assert(!cv8_astc_chain_map(&list,VK_FORMAT_BC7_UNORM_BLOCK,sparking,cv12_compat_mode,&c,&out));
    const VkFormat hdr[2]={VK_FORMAT_BC6H_UFLOAT_BLOCK,VK_FORMAT_BC6H_SFLOAT_BLOCK};
    list.pViewFormats=hdr;
    assert(!cv8_astc_chain_map(&list,VK_FORMAT_BC6H_UFLOAT_BLOCK,sparking,cv12_compat_mode,&c,&out));
    const VkFormat sn[2]={VK_FORMAT_BC4_SNORM_BLOCK,VK_FORMAT_BC4_UNORM_BLOCK};
    list.pViewFormats=sn;
    assert(!cv8_astc_chain_map(&list,VK_FORMAT_BC4_SNORM_BLOCK,sparking,cv12_compat_mode,&c,&out));
    list.pViewFormats=twin;
    assert(!cv8_astc_chain_map(&list,VK_FORMAT_BC7_UNORM_BLOCK,other_title,cv12_compat_mode,&c,&out));
    /* one-format lists and no list, as before */
    list.viewFormatCount=1;
    assert(cv8_astc_chain_map(&list,VK_FORMAT_BC7_UNORM_BLOCK,sparking,cv12_compat_mode,&c,&out)&&c.formats[0]==VK_FORMAT_R8G8B8A8_UNORM);
    assert(cv8_astc_chain_map(NULL,VK_FORMAT_BC7_UNORM_BLOCK,sparking,cv12_compat_mode,&c,&out)&&!out);
    puts("118.40.142 P89 decoded BC7 texture with its sRGB twin: PASS");
    return 0;
}
