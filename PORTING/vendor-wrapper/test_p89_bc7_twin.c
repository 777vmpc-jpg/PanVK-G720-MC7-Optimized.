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
    /* an sRGB texture with its UNORM twin */
    const VkFormat rev[2]={VK_FORMAT_BC7_SRGB_BLOCK,VK_FORMAT_BC7_UNORM_BLOCK};
    list.pViewFormats=rev;
    assert(cv8_astc_chain_map(&list,VK_FORMAT_BC7_SRGB_BLOCK,sparking,cv12_compat_mode,&c,&out));
    assert(c.formats[0]==VK_FORMAT_R8G8B8A8_SRGB&&c.formats[1]==VK_FORMAT_R8G8B8A8_UNORM);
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
