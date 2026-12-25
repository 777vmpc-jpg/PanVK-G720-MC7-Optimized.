/* SPDX-License-Identifier: GPL-3.0-or-later
 * Test of mc7_tbuf_mirror.h for two live images of one shape (118.40.201). In the 199 and 200 runs a second 16384x16 image of 8-byte texels, written by the GPU every few
 * frames, was offered the first one's storage as a guess, refused it after three uploads and was offered it again, 978 times in 236 s: its own storage was never looked
 * for, so it was drawn from the host's late bytes. In the 214 and 215 runs it had 6 uploads in five minutes, too few for it to refuse anything (118.40.216).
 * usage: test-tbuf-twins [q|l|r]   (q: the second one's first uploads say nothing at all, as in the 196 run; l: it is made after the first one's last upload, as one that
 * takes its place would be, and may be offered that storage once; r: its uploads are rare) */
#define main tbuf_mirror_main
#include "test_tbuf_mirror.c"
#undef main
int main(int argc,char **argv){
    const int quiet=argc>1&&argv[1][0]=='q',later=argc>1&&argv[1][0]=='l',rare=argc>1&&argv[1][0]=='r';
    setenv("MC7_TBUF_MIRROR","1",1);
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
    enum{POOL_SZ=0x400000,SCR_SZ=0x100000,N=0x8000,SLOTS=4};
    const uint64_t A=0x20000,B=0x100000,SRC=0x300000,SZ=(uint64_t)MC7_TM_ROW*4*4;
    uint8_t *pool=aligned_alloc(4096,POOL_SZ),*scr=aligned_alloc(4096,SCR_SZ);
    CHECK(pool&&scr);memset(pool,0,POOL_SZ);memset(scr,0,SCR_SZ);
    VkMemoryAllocateInfo ai={VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,NULL,POOL_SZ,0};VkDeviceMemory pm,sm;
    CHECK(alloc(dev,&ai,NULL,&pm)==VK_SUCCESS);ai.allocationSize=SCR_SZ;CHECK(alloc(dev,&ai,NULL,&sm)==VK_SUCCESS);
    VkMemoryMapInfoKHR mi={VK_STRUCTURE_TYPE_MEMORY_MAP_INFO_KHR,NULL,VK_MEMORY_MAP_PLACED_BIT_EXT,pm,0,POOL_SZ};void *pp=NULL;
    g_map_ptr=pool;CHECK(map2(dev,&mi,&pp)==VK_SUCCESS);g_map_ptr=scr;CHECK(map(dev,sm,0,VK_WHOLE_SIZE,0,&pp)==VK_SUCCESS);
    VkBuffer PB=(VkBuffer)(uintptr_t)0x5001,SC=(VkBuffer)(uintptr_t)0x5003;
    CHECK(bind(dev,PB,pm,0)==VK_SUCCESS);CHECK(bind(dev,SC,sm,0)==VK_SUCCESS);
    VkImageCreateInfo ci;memset(&ci,0,sizeof ci);ci.sType=VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;ci.imageType=VK_IMAGE_TYPE_2D;ci.format=VK_FORMAT_R32_SFLOAT;
    ci.extent=(VkExtent3D){MC7_TM_ROW,4,1};ci.mipLevels=1;ci.arrayLayers=1;ci.samples=VK_SAMPLE_COUNT_1_BIT;
    VkBufferImageCopy host={0x100,MC7_TM_ROW,0,{VK_IMAGE_ASPECT_COLOR_BIT,0,0,1},{0,0,0},{MC7_TM_ROW,4,1}};
    VkImage first,second;
    CHECK(cimg(dev,&ci,NULL,&second)==VK_SUCCESS);CHECK(cimg(dev,&ci,NULL,&first)==VK_SUCCESS);
#define IM(x) mc7_tm_img_find((uint64_t)(uintptr_t)(x))
    /* the first one: one GPU copy of all of it, found at its uploads; it stays alive */
    fill(pool+SRC,SZ,5);VkBufferCopy all={SRC,A,SZ};cbuf(cb,PB,PB,1,&all);memcpy(pool+A,pool+SRC,SZ);
    memcpy(scr+0x100,pool+A,SZ);up(cb,SC,first,VK_IMAGE_LAYOUT_GENERAL,1,&host);up(cb,SC,first,VK_IMAGE_LAYOUT_GENERAL,1,&host);
    CHECK(IM(first)->base==pool+A&&!IM(first)->weak);
    if(later)IM(second)->made=++mc7_tm_turn;
    /* the second one: a ring of four slots, one written by the GPU before each of the host's uploads, which are one slot behind */
    uint8_t *late=calloc(1,SZ);CHECK(late);
    unsigned known_at=0,took=0;const uint8_t *was=NULL;
    for(unsigned f=0;f<64;f++){
        const uint64_t o=(uint64_t)(f%SLOTS)*N;
        if(quiet&&f<24)memset(pool+SRC,0,N);else fill(pool+SRC,N,1000+f);
        VkBufferCopy c={SRC,B+o,N};cbuf(cb,PB,PB,1,&c);
        memcpy(scr+0x100,late,SZ);up(cb,SC,second,VK_IMAGE_LAYOUT_GENERAL,1,&host);
        memcpy(pool+B+o,pool+SRC,N);memcpy(late,pool+B,SZ);
        struct mc7_tm_img *im=IM(second);
        if(rare)im->asked-=im->asked>1000?1000:im->asked;                 /* a second goes by */
        if(im->base==pool+A&&was!=pool+A)took++;
        was=im->base;
        if(im->base==pool+B&&!known_at)known_at=f+1;
        const int up0=n_up;rp(cb,NULL,VK_SUBPASS_CONTENTS_INLINE);
        for(int q=up0;q<n_up&&q<1024;q++)if(up_log[q].img==second)CHECK(up_log[q].buf==PB&&up_log[q].r[0].bufferOffset>=B&&up_log[q].r[0].bufferOffset<B+SZ);   /* never the first one's bytes */
    }
    printf("offered the first one's storage %u times, its own known at upload %u%s\n",took,known_at,quiet?" (24 quiet ones first)":"");
    CHECK(took==(later?1u:0u));
    CHECK(known_at&&known_at<=(quiet?36u:rare?3u:12u));
    CHECK(IM(second)->base==pool+B&&IM(first)->base==pool+A);
    /* a copy into its storage is in its rows at the next pass */
    VkBufferCopy c={SRC,B+N,N};cbuf(cb,PB,PB,1,&c);
    const int up1=n_up;rp(cb,NULL,VK_SUBPASS_CONTENTS_INLINE);
    int in=0;for(int q=up1;q<n_up&&q<1024;q++)if(up_log[q].img==second&&up_log[q].r[0].bufferOffset==B+N)in=1;
    CHECK(in||up1>=1024);
    puts("two live images of one shape: PASS");
    return 0;
}
