/* SPDX-License-Identifier: GPL-3.0-or-later
 * Test of mc7_p130_rows.h and mc7_p132_aniso.h (118.40.203). P130 with the real mirror (P47) under it and a GPU that is plain memory: after every upload of the host and
 * every pass the image holds what the storage holds, while most rows are no longer sent; a write that no GPU copy explains is found and the uploads are whole again.
 * P132: only the count is changed, and only downwards. */
#define _GNU_SOURCE
#include <pthread.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <vulkan/vulkan.h>
static char last[600];
static void LOGI(const char *f,...){va_list a;va_start(a,f);vsnprintf(last,sizeof last,f,a);va_end(a);if(getenv("T_LOG"))puts(last);}
static bool nx_compat_mode(void){return true;}
#include "mc7_p1_host.h"
static PFN_vkVoidFunction r56_cached_proc(VkDevice dev,const char *lit){(void)dev;(void)lit;return NULL;}
#include "mc7_tbuf_mirror.h"
#include "mc7_p111_overlap.h"
#include "mc7_p129_crowd.h"
#include "mc7_p130_rows.h"
#include "mc7_p132_aniso.h"
#define CHECK(c) do{if(!(c)){printf("FAIL %s:%d: %s\n",__FILE__,__LINE__,#c);exit(1);}}while(0)
enum{ROWS=32,BPT=16,PITCH=16384*BPT,SIZE=ROWS*PITCH,POOL=0x71,STAGE=0x72,IMG=0x73};
static uint8_t *pool,*stage,*image;static uint64_t sent;
static const uint8_t *at(uint64_t b){return b==POOL?pool:b==STAGE?stage:NULL;}
static VKAPI_ATTR void VKAPI_CALL gpu_up(VkCommandBuffer c,VkBuffer b,VkImage i,VkImageLayout l,uint32_t n,const VkBufferImageCopy *r){
    (void)c;(void)l;CHECK((uintptr_t)i==IMG&&n);
    for(uint32_t k=0;k<n;k++){const uint8_t *s=at((uintptr_t)b);CHECK(s&&r[k].imageExtent.height);
        for(uint32_t y=0;y<r[k].imageExtent.height;y++){const uint64_t row=(uint64_t)(r[k].bufferRowLength?r[k].bufferRowLength:r[k].imageExtent.width)*BPT;
            CHECK((uint32_t)r[k].imageOffset.y+y<ROWS);memcpy(image+((uint64_t)r[k].imageOffset.y+y)*PITCH+(uint64_t)r[k].imageOffset.x*BPT,s+r[k].bufferOffset+y*row,(size_t)r[k].imageExtent.width*BPT);}
        sent+=(uint64_t)r[k].imageExtent.height*r[k].imageExtent.width*BPT;}
}
static VKAPI_ATTR void VKAPI_CALL gpu_bar(VkCommandBuffer c,VkPipelineStageFlags a,VkPipelineStageFlags b,VkDependencyFlags f,uint32_t n,const VkMemoryBarrier *m,uint32_t bn,const VkBufferMemoryBarrier *bm,uint32_t in,const VkImageMemoryBarrier *im){(void)c;(void)a;(void)b;(void)f;(void)n;(void)m;(void)bn;(void)bm;(void)in;(void)im;}
static uint32_t rnd=77;static uint32_t rn(uint32_t n){rnd=rnd*1664525u+1013904223u;return (rnd>>8)%n;}
static VKAPI_ATTR void VKAPI_CALL gpu_copy(VkCommandBuffer c,VkBuffer s,VkBuffer d,uint32_t n,const VkBufferCopy *r){(void)c;(void)s;(void)d;(void)n;(void)r;}
static const VkCommandBuffer cb=(VkCommandBuffer)(uintptr_t)0x100;
static void gpu_write(uint64_t off,uint64_t n){for(uint64_t i=0;i<n;i+=4){const uint32_t v=rnd+=0x9e3779b9u;memcpy(pool+off+i,&v,4);}
    const VkBufferCopy r={0,off,n};PFN_vkCmdCopyBuffer c=(PFN_vkCmdCopyBuffer)p130_wrap("vkCmdCopyBuffer",(PFN_vkVoidFunction)mc7_tm_cbuf);c(cb,(VkBuffer)(uintptr_t)STAGE,(VkBuffer)(uintptr_t)POOL,1,&r);}
/* 204: in pieces of 14 rows, a call each, as the host sends an image of more than 4 MiB */
static bool weak;
static void host_up(void){for(uint32_t y=0;y<ROWS;y+=14){if(weak)mc7_tm_imgs[0].weak=1;const VkBufferImageCopy r={(uint64_t)y*PITCH,16384,0,{VK_IMAGE_ASPECT_COLOR_BIT,0,0,1},{0,(int32_t)y,0},{16384,ROWS-y<14?ROWS-y:14,1}};
    p130_up(cb,(VkBuffer)(uintptr_t)STAGE,(VkImage)(uintptr_t)IMG,VK_IMAGE_LAYOUT_GENERAL,1,&r);}}
static VkSamplerCreateInfo got;static VKAPI_ATTR VkResult VKAPI_CALL f_samp(VkDevice d,const VkSamplerCreateInfo *c,const VkAllocationCallbacks *a,VkSampler *o){(void)d;(void)a;(void)o;got=*c;return VK_SUCCESS;}
int main(void){
    pool=aligned_alloc(4096,SIZE);stage=aligned_alloc(4096,SIZE);image=aligned_alloc(4096,SIZE);CHECK(pool&&stage&&image);
    for(uint64_t i=0;i<SIZE;i+=4){const uint32_t v=rn(1u<<24);memcpy(pool+i,&v,4);}
    memset(image,0,SIZE);memcpy(stage,pool,SIZE);
    struct mc7_tm_mem *m=mc7_tm_mem_put(1);m->p=pool;m->size=SIZE;m->placed=1;m=mc7_tm_mem_put(2);m->p=stage;m->size=SIZE;
    struct mc7_tm_buf *b=mc7_tm_buf_put(POOL);b->mem=1;b=mc7_tm_buf_put(STAGE);b->mem=2;
    mc7_tm_imgs[0]=(struct mc7_tm_img){.h=IMG,.layout=VK_IMAGE_LAYOUT_GENERAL,.aspect=VK_IMAGE_ASPECT_COLOR_BIT,.bpt=BPT,.rows=ROWS,.sbuf=POOL,.sn=SIZE,.base=pool};mc7_tm_nimg=1;
    mc7_tm_n_up=gpu_up;mc7_tm_n_bar=gpu_bar;mc7_tm_n_cbuf=gpu_copy;p130_n_up=mc7_tm_up;
    /* 400 frames: the GPU copies into one of 24 or more places, then a pass (the mirror's turn) or the host's upload in the middle of one, in either order */
    for(int f=0;f<400;f++){
        const uint32_t places=f<200?20:f<300?64:3;
        for(uint32_t k=rn(4);k;k--){const uint32_t p=rn(places);gpu_write((uint64_t)p*(SIZE/64),4096+(p&3)*8192);}
        if(rn(3)){mc7_tm_replay(cb);if(rn(2)){const uint32_t p=rn(places);gpu_write((uint64_t)p*(SIZE/64),4096+(p&3)*8192);}}
        if(f%50==33)for(uint32_t p=0;p<40;p++)gpu_write((uint64_t)p*(SIZE/64),4096);      /* more at once than the mirror's table holds */
        host_up();CHECK(!memcmp(image,pool,SIZE));
        if(f&1)memcpy(stage,pool,SIZE);                          /* what the CPU sees comes later, as in the game */
        if(rn(3)==0){mc7_tm_replay(cb);CHECK(!memcmp(image,pool,SIZE));}
    }
    CHECK(p130_all==1200&&p130_cut+p130_none>600&&p130_none&&p130_rows_now*10<p130_rows_was*6&&!p130_odd);
    printf("P130: %llu uploads, %llu cut, %llu left out, %llu of %llu rows\n",(unsigned long long)p130_all,(unsigned long long)p130_cut,(unsigned long long)p130_none,(unsigned long long)p130_rows_now,(unsigned long long)p130_rows_was);
    /* the CPU writes a stretch itself: seen within the four quarters, and then every upload is whole for a while */
    mc7_tm_replay(cb);memcpy(stage,pool,SIZE);for(int i=0;i<8;i++)host_up();
    unsigned free_row=ROWS;for(unsigned y=0;y<ROWS;y++){bool in=false;for(unsigned k=0;k<mc7_tm_imgs[0].nr;k++)in|=mc7_tm_imgs[0].r[k].io<(uint64_t)(y+1)*PITCH&&mc7_tm_imgs[0].r[k].io+mc7_tm_imgs[0].r[k].n>(uint64_t)y*PITCH+PITCH/2;if(!in)free_row=y;}
    if(free_row==ROWS){mc7_tm_imgs[0].nr=0;free_row=3;}
    p130_imgs[0].lately[0]=p130_imgs[0].lately[1]=0;const uint64_t odd=p130_odd;memset(pool+(uint64_t)free_row*PITCH+PITCH/2,0x5a,PITCH/2);memcpy(stage,pool,SIZE);
    for(int i=0;i<4;i++)host_up();
    CHECK(p130_odd>odd&&!memcmp(image,pool,SIZE));
    const uint64_t was=p130_cut+p130_none;for(int i=0;i<20;i++)host_up();
    CHECK(p130_cut+p130_none==was);
    /* not proven, or no storage: the host's own */
    struct p130_img *g=&p130_imgs[0];g->hold_ms=0;host_up();CHECK(p130_cut+p130_none==was+3);
    weak=true;const uint64_t before=sent;memcpy(stage,pool,SIZE);host_up();CHECK(sent-before>=(uint64_t)SIZE&&p130_cut+p130_none==was+3&&!g->h);weak=false;mc7_tm_imgs[0].weak=0;
    /* P132 */
    VkSamplerCreateInfo s={.sType=VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,.anisotropyEnable=VK_TRUE,.maxAnisotropy=16,.mipLodBias=-.5f,.magFilter=VK_FILTER_LINEAR};
    CHECK(p132_limit(NULL)==4&&p132_limit("0")==0&&p132_limit("1")==2&&p132_limit("8")==8&&p132_limit("99")==16&&p132_limit("x")==4);
    CHECK(p132_wrap("vkCreateSampler",(PFN_vkVoidFunction)f_samp)==(PFN_vkVoidFunction)p132_sampler);CHECK(!p132_sampler(NULL,&s,NULL,NULL)&&got.maxAnisotropy==4&&got.anisotropyEnable&&got.mipLodBias==-.5f&&s.maxAnisotropy==16);
    s.maxAnisotropy=2;CHECK(!p132_sampler(NULL,&s,NULL,NULL)&&got.maxAnisotropy==2);s.anisotropyEnable=VK_FALSE;s.maxAnisotropy=16;CHECK(!p132_sampler(NULL,&s,NULL,NULL)&&got.maxAnisotropy==16);
    CHECK(atomic_load(&p132_seen[0])==1&&atomic_load(&p132_seen[1])==1&&atomic_load(&p132_seen[4])==1);
    puts("P130, P132 PASS");return 0;
}
