/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include "mc7_bc_batch.h"

static VkBufferImageCopy region(uint64_t pos,uint32_t layer,uint32_t count,uint32_t w,uint32_t h)
{
    return (VkBufferImageCopy){.bufferOffset=pos,
        .imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,layer,count},
        .imageExtent={w,h,1}};
}
static uint64_t layer_bytes(VkBufferImageCopy r,uint32_t block)
{
    return ((r.imageExtent.width+3ull)/4)*((r.imageExtent.height+3ull)/4)*block;
}
static void check_mapping(const VkBufferImageCopy *a,uint32_t n,const VkBufferImageCopy *b,uint32_t m,uint32_t block)
{
    uint32_t j=0,lj=0;
    for(uint32_t i=0;i<n;i++)for(uint32_t l=0;l<a[i].imageSubresource.layerCount;l++){
        assert(j<m);
        assert(a[i].imageSubresource.baseArrayLayer+l==b[j].imageSubresource.baseArrayLayer+lj);
        assert(a[i].imageSubresource.mipLevel==b[j].imageSubresource.mipLevel);
        assert(a[i].imageExtent.width==b[j].imageExtent.width&&a[i].imageExtent.height==b[j].imageExtent.height);
        assert(a[i].imageOffset.x==b[j].imageOffset.x&&a[i].imageOffset.y==b[j].imageOffset.y);
        assert(a[i].bufferOffset+l*layer_bytes(a[i],block)==b[j].bufferOffset+lj*layer_bytes(b[j],block));
        if(++lj==b[j].imageSubresource.layerCount){j++;lj=0;}
    }
    assert(j==m&&lj==0);
}
int main(void)
{
    VkBufferImageCopy in[32],out[32];
    in[0]=region(0,2,1,13,7);
    in[1]=region(128,3,2,13,7);
    in[2]=region(384,5,1,13,7);
    assert(mc7_bc_batch_layers(out,in,3,16)==1);
    assert(out[0].imageSubresource.layerCount==4);
    check_mapping(in,3,out,1,16);

    VkBufferImageCopy a=region(0,0,1,4,4),b=region(16,1,1,4,4),x;
#define NO_JOIN(field,value) do{x=a;VkBufferImageCopy q=b;q.field=(value);assert(!mc7_bc_join_layers(&x,&q,16));assert(x.imageSubresource.layerCount==1);}while(0)
    NO_JOIN(bufferOffset,32);
    NO_JOIN(bufferRowLength,8);
    NO_JOIN(bufferImageHeight,8);
    NO_JOIN(imageExtent.width,8);
    NO_JOIN(imageExtent.height,8);
    NO_JOIN(imageExtent.depth,2);
    NO_JOIN(imageOffset.x,4);
    NO_JOIN(imageOffset.y,4);
    NO_JOIN(imageOffset.z,1);
    NO_JOIN(imageSubresource.aspectMask,VK_IMAGE_ASPECT_DEPTH_BIT);
    NO_JOIN(imageSubresource.mipLevel,1);
    NO_JOIN(imageSubresource.baseArrayLayer,2);
    NO_JOIN(imageSubresource.layerCount,2048);
    NO_JOIN(imageSubresource.layerCount,VK_REMAINING_ARRAY_LAYERS);
#undef NO_JOIN
    x=a;x.bufferOffset=UINT64_MAX-15;assert(!mc7_bc_join_layers(&x,&b,16));
    x=a;x.imageSubresource.baseArrayLayer=UINT32_MAX-1;b.imageSubresource.baseArrayLayer=UINT32_MAX;
    assert(!mc7_bc_join_layers(&x,&b,16));

    b=a;b.imageSubresource.baseArrayLayer=6;b.imageSubresource.mipLevel=1;b.imageOffset.x=8;
    assert(mc7_bc_same_source(&a,&b));
#define NO_SHARE(field,value) do{x=b;x.field=(value);assert(!mc7_bc_same_source(&a,&x));}while(0)
    NO_SHARE(bufferOffset,16);
    NO_SHARE(bufferImageHeight,8);
    NO_SHARE(bufferRowLength,8);
    NO_SHARE(imageExtent.width,8);
    NO_SHARE(imageExtent.height,8);
    NO_SHARE(imageExtent.depth,2);
    NO_SHARE(imageSubresource.layerCount,2);
    NO_SHARE(imageSubresource.aspectMask,VK_IMAGE_ASPECT_DEPTH_BIT);
#undef NO_SHARE
    /* Randomized byte/layer mapping with breaks, padded-size edge extents,
     * both block sizes and many chained merges. */
    uint32_t seed=72007;
    for(uint32_t trial=0;trial<4096;trial++){
        uint32_t block=(trial&1)?8:16,w=trial%127+1,h=trial%63+1;
        uint64_t off=0;uint32_t layer=0;
        for(uint32_t i=0;i<32;i++){
            seed=1664525u*seed+1013904223u;
            uint32_t count=(seed>>16)%4+1;
            if(seed&128){off+=block;layer++;}
            in[i]=region(off,layer,count,w,h);
            off+=count*layer_bytes(in[i],block);layer+=count;
        }
        uint32_t n=mc7_bc_batch_layers(out,in,32,block);
        check_mapping(in,32,out,n,block);
    }
    puts("PASS P75: 4096 BC layer mapping cases, exact-source reuse and rejection guards");
}
