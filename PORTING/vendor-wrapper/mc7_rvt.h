/* SPDX-License-Identifier: GPL-3.0-or-later
 * Producer already validated image types, mip and layer bounds, formats,
 * access and layout. Restrict the direct path to tight, disjoint 2D tiles.
 * The legacy stripe loop handles all larger and partial edge tiles. */
#pragma once
struct mc7_rvt_read {
    PFN_vkCmdCopyImageToBuffer read;
    VkImage src;
    VkImageLayout layout;
    VkBufferImageCopy in[32];
};
static bool mc7_rvt_tiles(const VkImageCopy *r,uint32_t n,VkExtent3D extent,uint64_t cap,
                          VkBufferImageCopy *in,VkBufferImageCopy *out){
    if(!r||!n||n>32||!in||!out||extent.depth!=1)return false;
    uint64_t used=0;
    for(unsigned i=0;i<n;i++){
        const VkImageCopy *g=r+i;
        uint32_t m=g->dstSubresource.mipLevel,w=g->extent.width,h=g->extent.height;
        if(m>=32||!w||!h||w>4096||h>4096||g->extent.depth!=1||
           g->srcSubresource.layerCount!=1||g->dstSubresource.layerCount!=1||
           g->srcOffset.z||g->dstOffset.z||g->dstOffset.x<0||g->dstOffset.y<0||
           g->dstOffset.x%4||g->dstOffset.y%4)return false;
        uint32_t x=(uint32_t)g->dstOffset.x,y=(uint32_t)g->dstOffset.y;
        if(x+4*w>(extent.width>>m)||y+4*h>(extent.height>>m))return false;
        for(unsigned j=0;j<i;j++){
            const VkImageCopy *p=r+j;
            if(m==p->dstSubresource.mipLevel&&g->dstSubresource.baseArrayLayer==p->dstSubresource.baseArrayLayer&&
               x<(uint32_t)p->dstOffset.x+4*p->extent.width&&(uint32_t)p->dstOffset.x<x+4*w&&
               y<(uint32_t)p->dstOffset.y+4*p->extent.height&&(uint32_t)p->dstOffset.y<y+4*h)return false;
        }
        uint64_t bytes=((uint64_t)w*h*16+255u)&~UINT64_C(255);
        if(used+2*bytes+128>cap)return false;
        in[i]=(VkBufferImageCopy){.imageSubresource=g->srcSubresource,.imageOffset=g->srcOffset,
            .imageExtent=g->extent};
        out[i]=(VkBufferImageCopy){.bufferOffset=used,.imageSubresource=g->dstSubresource,
            .imageOffset=g->dstOffset,.imageExtent={4*w,4*h,1}};
        used+=2*bytes;
    }
    return true;
}
