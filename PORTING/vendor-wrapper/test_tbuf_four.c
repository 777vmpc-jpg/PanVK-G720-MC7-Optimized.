/* SPDX-License-Identifier: GPL-3.0-or-later
 * Test of mc7_tbuf_mirror.h for the crowd's colours (118.40.227, P167). In the 226 run a 16384x16 image of 4-byte texels was taken for a place in guest memory that only held
 * the same bytes for a while. usage: test-tbuf-four <0|1>: 0: MC7_TM_FOUR=0, as the driver sets it for FC 27: every upload is the host's own; 1: the fault itself, shown. */
#define main tbuf_mirror_main
#include "test_tbuf_mirror.c"
#undef main
int main(int argc,char **argv){
    const int fault=argc>1&&argv[1][0]=='1';
    setenv("MC7_TBUF_MIRROR","1",1);setenv("MC7_TM_FOUR",fault?"1":"0",1);
    CHECK(mc7_tm_on()==1);
    PFN_vkMapMemory map=(PFN_vkMapMemory)wrap("vkMapMemory",f_map);
    PFN_vkMapMemory2KHR map2=(PFN_vkMapMemory2KHR)wrap("vkMapMemory2KHR",f_map2);
    PFN_vkBindBufferMemory bind=(PFN_vkBindBufferMemory)wrap("vkBindBufferMemory",f_bind);
    PFN_vkAllocateMemory alloc=(PFN_vkAllocateMemory)wrap("vkAllocateMemory",f_alloc);
    PFN_vkCreateImage cimg=(PFN_vkCreateImage)wrap("vkCreateImage",f_cimg);
    PFN_vkCmdCopyBuffer cbuf=(PFN_vkCmdCopyBuffer)wrap("vkCmdCopyBuffer",f_cbuf);
    PFN_vkCmdCopyBufferToImage up=(PFN_vkCmdCopyBufferToImage)wrap("vkCmdCopyBufferToImage",f_up);
    PFN_vkCmdBeginRenderPass rp=(PFN_vkCmdBeginRenderPass)wrap("vkCmdBeginRenderPass",f_rp);
    wrap("vkCmdPipelineBarrier",f_bar);
    VkDevice dev=(VkDevice)(uintptr_t)0x77;VkCommandBuffer cb=(VkCommandBuffer)(uintptr_t)0x88;
    enum{POOL_SZ=0x800000,SCR_SZ=0x300000,ROWS=16};
    const uint64_t OWN=0x20000,COPY=0x200000,TWIN=0x380000,SRC=0x600000,SZ=(uint64_t)MC7_TM_ROW*4*ROWS;   /* the colours' own place, a copy of them, the table of 8-byte texels */
    uint8_t *pool=aligned_alloc(4096,POOL_SZ),*scr=aligned_alloc(4096,SCR_SZ);
    CHECK(pool&&scr);memset(pool,0,POOL_SZ);memset(scr,0,SCR_SZ);
    VkMemoryAllocateInfo ai={VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,NULL,POOL_SZ,0};VkDeviceMemory pm,sm;
    CHECK(alloc(dev,&ai,NULL,&pm)==VK_SUCCESS);ai.allocationSize=SCR_SZ;CHECK(alloc(dev,&ai,NULL,&sm)==VK_SUCCESS);
    VkMemoryMapInfoKHR mi={VK_STRUCTURE_TYPE_MEMORY_MAP_INFO_KHR,NULL,VK_MEMORY_MAP_PLACED_BIT_EXT,pm,0,POOL_SZ};void *pp=NULL;
    g_map_ptr=pool;CHECK(map2(dev,&mi,&pp)==VK_SUCCESS);g_map_ptr=scr;CHECK(map(dev,sm,0,VK_WHOLE_SIZE,0,&pp)==VK_SUCCESS);
    VkBuffer PB=(VkBuffer)(uintptr_t)0x5001,SC=(VkBuffer)(uintptr_t)0x5003;
    CHECK(bind(dev,PB,pm,0)==VK_SUCCESS);CHECK(bind(dev,SC,sm,0)==VK_SUCCESS);
    VkImageCreateInfo ci;memset(&ci,0,sizeof ci);ci.sType=VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;ci.imageType=VK_IMAGE_TYPE_2D;ci.format=VK_FORMAT_R8G8B8A8_UNORM;
    ci.extent=(VkExtent3D){MC7_TM_ROW,ROWS,1};ci.mipLevels=1;ci.arrayLayers=1;ci.samples=VK_SAMPLE_COUNT_1_BIT;
    VkBufferImageCopy host={0x100,MC7_TM_ROW,0,{VK_IMAGE_ASPECT_COLOR_BIT,0,0,1},{0,0,0},{MC7_TM_ROW,ROWS,1}};
    VkImage colours,places;
    CHECK(cimg(dev,&ci,NULL,&colours)==VK_SUCCESS);
    ci.format=VK_FORMAT_R16G16B16A16_SFLOAT;CHECK(cimg(dev,&ci,NULL,&places)==VK_SUCCESS);
    /* the CPU writes the colours at their own place, which no GPU copy comes near; the same bytes lie, for now, where the GPU writes */
    fill(pool+OWN,SZ,7);memcpy(pool+COPY,pool+OWN,SZ);
    VkBufferCopy near={SRC,COPY+0x8000,0x4000};cbuf(cb,PB,PB,1,&near);
    memcpy(scr+0x100,pool+OWN,SZ);
    for(int i=0;i<2;i++)up(cb,SC,colours,VK_IMAGE_LAYOUT_GENERAL,1,&host);
    /* then the GPU writes something else there */
    fill(pool+SRC,0x4000,99);cbuf(cb,PB,PB,1,&near);
    const int up0=n_up;
    for(int i=0;i<4;i++){up(cb,SC,colours,VK_IMAGE_LAYOUT_GENERAL,1,&host);rp(cb,NULL,VK_SUBPASS_CONTENTS_INLINE);}
    int wrong=0,own=0;
    for(int q=up0;q<n_up&&q<1024;q++)if(up_log[q].img==colours){if(up_log[q].buf==SC)own++;else wrong++;}
    printf("the colours: %d uploads of the host's own bytes, %d from the other place\n",own,wrong);
    CHECK(fault?wrong>0:!wrong&&own==4);
    /* the table of 8-byte texels, which the GPU does write, is followed as before */
    fill(pool+SRC,0x200000-0x8000,11);VkBufferCopy all={SRC,TWIN,SZ*2-0x8000};cbuf(cb,PB,PB,1,&all);memcpy(pool+TWIN,pool+SRC,SZ*2-0x8000);
    host.bufferOffset=0x100;memcpy(scr+0x100,pool+TWIN,SZ*2);
    for(int i=0;i<2;i++)up(cb,SC,places,VK_IMAGE_LAYOUT_GENERAL,1,&host);
    struct mc7_tm_img *im=mc7_tm_img_find((uint64_t)(uintptr_t)places);
    CHECK(im&&im->base==pool+TWIN);
    CHECK(!!mc7_tm_img_find((uint64_t)(uintptr_t)colours)==fault);
    puts(fault?"the fault of the 226 run: shown":"the crowd's colours are the host's own: PASS");
    return 0;
}
