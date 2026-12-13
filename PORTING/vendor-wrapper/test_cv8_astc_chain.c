/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "mc7_cv8_astc_chain.h"
#include <assert.h>
#include <stdio.h>
static VkFormat map(VkFormat f){
    switch(f){
    case VK_FORMAT_BC3_UNORM_BLOCK:case VK_FORMAT_BC5_UNORM_BLOCK:return VK_FORMAT_ASTC_4x4_UNORM_BLOCK;
    case VK_FORMAT_BC3_SRGB_BLOCK:return VK_FORMAT_ASTC_4x4_SRGB_BLOCK;
    default:return VK_FORMAT_UNDEFINED;
    }
}
static unsigned mode(VkFormat f){
    return f==VK_FORMAT_BC5_UNORM_BLOCK?6:3;
}
int main(void){
    VkFormat views[]={VK_FORMAT_BC3_UNORM_BLOCK,VK_FORMAT_BC3_SRGB_BLOCK};
    VkImageCompressionControlEXT comp={.sType=VK_STRUCTURE_TYPE_IMAGE_COMPRESSION_CONTROL_EXT,
      .flags=VK_IMAGE_COMPRESSION_DISABLED_EXT};
    VkImageFormatListCreateInfo list={.sType=VK_STRUCTURE_TYPE_IMAGE_FORMAT_LIST_CREATE_INFO,
      .pNext=&comp,.viewFormatCount=2,.pViewFormats=views};
    struct cv8_astc_chain c={0};const void *out=NULL;
    assert(cv8_astc_chain_map(&list,views[0],map,mode,&c,&out));
    assert(out==&c.compression&&c.compression.pNext==&c.list&&!c.list.pNext);
    assert(c.formats[0]==VK_FORMAT_ASTC_4x4_UNORM_BLOCK&&c.formats[1]==VK_FORMAT_ASTC_4x4_SRGB_BLOCK);
    assert(list.pNext==&comp&&views[0]==VK_FORMAT_BC3_UNORM_BLOCK);
    assert(cv8_astc_chain_map(NULL,views[0],map,mode,&c,&out)&&!out);
    views[1]=VK_FORMAT_BC5_UNORM_BLOCK;
    assert(!cv8_astc_chain_map(&list,views[0],map,mode,&c,&out));
    views[1]=VK_FORMAT_R8G8B8A8_UNORM;
    assert(!cv8_astc_chain_map(&list,views[0],map,mode,&c,&out));
    views[1]=VK_FORMAT_BC3_SRGB_BLOCK;
    comp.flags=VK_IMAGE_COMPRESSION_FIXED_RATE_EXPLICIT_EXT;
    assert(!cv8_astc_chain_map(&list,views[0],map,mode,&c,&out));
    comp.flags=VK_IMAGE_COMPRESSION_DEFAULT_EXT;
    list.pNext=NULL;comp.pNext=&list;
    assert(cv8_astc_chain_map(&comp,views[0],map,mode,&c,&out)&&out==&c.list);
    list.pNext=&comp;
    assert(!cv8_astc_chain_map(&comp,views[0],map,mode,&c,&out)); /* duplicate/cycle */
    puts("CV2P8 ASTC chain mapping, SRGB preservation and cross-codec rejection PASS");
}
