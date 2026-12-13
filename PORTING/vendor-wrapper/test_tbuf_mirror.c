/* SPDX-License-Identifier: GPL-3.0-or-later
 * Test of mc7_tbuf_mirror.h (118.40.85): GPU copies into the storage of a 16384-texel-row image are copied into the image
 * before the next render pass, once the storage's address is known (two different copies found in the host's upload).
 * usage: test-tbuf-mirror <expected state 0/1>   (the state is decided once per process: run once per environment) */
#include <pthread.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vulkan/vulkan.h>
static int g_logs,g_on_logs,g_learned_logs;
static void test_log(const char *fmt,...) __attribute__((format(printf,1,2)));
static void test_log(const char *fmt,...){
    char b[768];
    va_list ap;va_start(ap,fmt);vsnprintf(b,sizeof(b),fmt,ap);va_end(ap);
    g_logs++;
    if(strstr(b,"mirror: on")||strstr(b,"mirror: off"))g_on_logs++;
    if(strstr(b,"is guest memory"))g_learned_logs++;
    puts(b);
}
#define LOGI(...) test_log(__VA_ARGS__)
#include "mc7_p1_host.h"
static PFN_vkVoidFunction r56_cached_proc(VkDevice dev,const char *lit){(void)dev;(void)lit;return NULL;}
static bool nx_compat_mode(void){return true;}
#include "mc7_tbuf_mirror.h"
#define CHECK(c) do{if(!(c)){printf("%s:%d: %s\n",__FILE__,__LINE__,#c);return 1;}}while(0)
/* ---- the vendor's side: what the wrappers call ---- */
static int n_up,n_bar,n_cbuf,n_begin;
static struct{VkBuffer buf;VkImage img;VkImageLayout layout;uint32_t n;VkBufferImageCopy r[48];} up_log[1024];
static uint64_t g_next=0x1000;
static VkResult f_alloc(VkDevice d,const VkMemoryAllocateInfo *ai,const VkAllocationCallbacks *a,VkDeviceMemory *out){
    (void)d;(void)ai;(void)a;g_next+=0x100;*out=(VkDeviceMemory)(uintptr_t)g_next;return VK_SUCCESS;
}
static void f_free(VkDevice d,VkDeviceMemory m,const VkAllocationCallbacks *a){(void)d;(void)m;(void)a;}
static void *g_map_ptr;
static VkResult f_map(VkDevice d,VkDeviceMemory m,VkDeviceSize o,VkDeviceSize s,VkMemoryMapFlags f,void **pp){
    (void)d;(void)m;(void)o;(void)s;(void)f;*pp=g_map_ptr;return VK_SUCCESS;
}
static VkResult f_map2(VkDevice d,const VkMemoryMapInfoKHR *i,void **pp){(void)d;(void)i;*pp=g_map_ptr;return VK_SUCCESS;}
static void f_unmap(VkDevice d,VkDeviceMemory m){(void)d;(void)m;}
static VkResult f_unmap2(VkDevice d,const VkMemoryUnmapInfoKHR *i){(void)d;(void)i;return VK_SUCCESS;}
static VkResult f_bind(VkDevice d,VkBuffer b,VkDeviceMemory m,VkDeviceSize o){(void)d;(void)b;(void)m;(void)o;return VK_SUCCESS;}
static VkResult f_bind2(VkDevice d,uint32_t n,const VkBindBufferMemoryInfo *bi){(void)d;(void)n;(void)bi;return VK_SUCCESS;}
static VkResult f_cimg(VkDevice d,const VkImageCreateInfo *ci,const VkAllocationCallbacks *a,VkImage *out){
    (void)d;(void)ci;(void)a;g_next+=0x100;*out=(VkImage)(uintptr_t)g_next;return VK_SUCCESS;
}
static void f_dimg(VkDevice d,VkImage i,const VkAllocationCallbacks *a){(void)d;(void)i;(void)a;}
static void f_dbuf(VkDevice d,VkBuffer b,const VkAllocationCallbacks *a){(void)d;(void)b;(void)a;}
static void f_cbuf(VkCommandBuffer cb,VkBuffer s,VkBuffer d,uint32_t n,const VkBufferCopy *r){(void)cb;(void)s;(void)d;(void)n;(void)r;n_cbuf++;}
static void f_cbuf2(VkCommandBuffer cb,const VkCopyBufferInfo2 *i){(void)cb;(void)i;n_cbuf++;}
static void f_fill(VkCommandBuffer cb,VkBuffer b,VkDeviceSize o,VkDeviceSize s,uint32_t d){(void)cb;(void)b;(void)o;(void)s;(void)d;n_cbuf++;}
static void f_upd(VkCommandBuffer cb,VkBuffer b,VkDeviceSize o,VkDeviceSize s,const void *d){(void)cb;(void)b;(void)o;(void)s;(void)d;n_cbuf++;}
static void f_up(VkCommandBuffer cb,VkBuffer b,VkImage im,VkImageLayout l,uint32_t n,const VkBufferImageCopy *r){
    (void)cb;
    if(n_up<1024){up_log[n_up].buf=b;up_log[n_up].img=im;up_log[n_up].layout=l;up_log[n_up].n=n;memcpy(up_log[n_up].r,r,n*sizeof(*r));}
    n_up++;
}
static void f_bar(VkCommandBuffer cb,VkPipelineStageFlags s,VkPipelineStageFlags d,VkDependencyFlags f,uint32_t nm,const VkMemoryBarrier *m,
                  uint32_t nb,const VkBufferMemoryBarrier *b,uint32_t ni,const VkImageMemoryBarrier *i){
    (void)cb;(void)s;(void)d;(void)f;(void)nm;(void)m;(void)nb;(void)b;(void)ni;(void)i;n_bar++;
}
static void f_begin(VkCommandBuffer cb,const VkRenderingInfo *ri){(void)cb;(void)ri;n_begin++;}
static int check_copy_batch(void){
    struct mc7_tm_job j[6];
    for(unsigned i=0;i<6;i++){
        j[i]=(struct mc7_tm_job){.buf=(VkBuffer)1,.img=(VkImage)2,.layout=VK_IMAGE_LAYOUT_GENERAL,.n=1};
        CHECK(mc7_tm_regions(j[i].r,4*i,4*i,4,4,1,VK_IMAGE_ASPECT_COLOR_BIT)==1);
    }
    j[2].r[0].imageOffset.x=1;                  /* overlaps the second region */
    j[3].buf=(VkBuffer)3;                      /* a different buffer */
    j[4].img=(VkImage)4;                       /* a different image */
    j[5].img=(VkImage)4;
    j[5].layout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    CHECK(mc7_tm_emit_copies(VK_NULL_HANDLE,f_up,j,6,true)==5);
    CHECK(up_log[0].n==2&&up_log[0].r[0].bufferOffset==0&&up_log[0].r[1].bufferOffset==4);
    CHECK(up_log[1].n==1&&up_log[1].r[0].bufferOffset==8);
    CHECK(up_log[2].buf==j[3].buf&&up_log[3].img==j[4].img&&up_log[4].layout==j[5].layout);
    n_up=0;
    CHECK(mc7_tm_emit_copies(VK_NULL_HANDLE,f_up,j,6,false)==6);
    n_up=0;
    return 0;
}
static int check_restore_merge(bool enabled){
    const uint64_t pitch=MC7_TM_ROW*4u;
    const struct mc7_tm_img info={.h=2,.layout=VK_IMAGE_LAYOUT_GENERAL,
        .aspect=VK_IMAGE_ASPECT_COLOR_BIT,.bpt=4,.rows=8};
    struct mc7_tm_job jobs[6];
    mc7_tm_job_init(&jobs[0],&info,1,4*pitch,pitch,2*pitch);
    mc7_tm_job_init(&jobs[1],&info,1,3*pitch,0,2*pitch);
    mc7_tm_job_init(&jobs[2],&info,1,9*pitch,pitch,pitch); /* writes different bytes */
    mc7_tm_job_init(&jobs[3],&info,1,4*pitch,pitch,pitch); /* must stay after that write */
    mc7_tm_job_init(&jobs[4],&info,2,4*pitch,pitch,pitch);
    mc7_tm_job_init(&jobs[5],&info,2,7*pitch,4*pitch,pitch); /* gap in destination */
    uint64_t saved=0;
    CHECK(mc7_tm_merge_jobs(jobs,6,&saved)==5&&saved==pitch);
    CHECK(jobs[0].n==1&&jobs[0].r[0].bufferOffset==3*pitch&&jobs[0].r[0].imageExtent.height==3);
    CHECK(jobs[1].boff==9*pitch&&jobs[2].boff==4*pitch);
    CHECK(jobs[3].buf==(VkBuffer)2&&jobs[4].io==4*pitch);

    mc7_tm_imgs[0]=info;
    mc7_tm_imgs[0].r[0]=(struct mc7_tm_range){.buf=1,.boff=3*pitch,.n=2*pitch};
    mc7_tm_imgs[0].r[1]=(struct mc7_tm_range){.buf=1,.boff=4*pitch,.io=pitch,.n=2*pitch};
    mc7_tm_imgs[0].nr=2;
    mc7_tm_imgs[0].pending[0]=mc7_tm_imgs[0].pending[1]=1;
    mc7_tm_nimg=1;
    mc7_tm_n_up=f_up;
    mc7_tm_n_bar=f_bar;
    atomic_store(&mc7_tm_dirty,1);
    mc7_tm_replay(VK_NULL_HANDLE);
    CHECK(n_up==(enabled?1:2)&&n_bar==2&&!atomic_load(&mc7_tm_dirty));
    CHECK(up_log[0].n==1&&up_log[0].r[0].bufferOffset==3*pitch);
    CHECK(up_log[0].r[0].imageExtent.height==(enabled?3u:2u));
    CHECK(atomic_load(&mc7_tm_stats[MC7_TM_STAT_BYTES])==(enabled?3u:4u)*pitch);
    CHECK(atomic_load(&mc7_tm_stats[MC7_TM_STAT_RESTORE_MERGED])==(unsigned)enabled);
    CHECK(atomic_load(&mc7_tm_stats[MC7_TM_STAT_RESTORE_SAVED_BYTES])==(enabled?pitch:0));
    puts("P47 restore ranges and replay counters: PASS");
    return 0;
}
static uint32_t uploaded_regions(int from){
    uint32_t count=0;
    for(int n=from;n<n_up&&n<1024;n++)count+=up_log[n].n;
    return count;
}
static void f_rp(VkCommandBuffer cb,const VkRenderPassBeginInfo *bi,VkSubpassContents c){(void)cb;(void)bi;(void)c;n_begin++;}
/* ---- helpers ---- */
static void *wrap(const char *name,void *f){return (void *)mc7_tm_wrap(name,(PFN_vkVoidFunction)f);}
static void fill(uint8_t *p,size_t n,uint32_t seed){
    uint32_t x=seed*2654435761u+1;
    for(size_t i=0;i+4<=n;i+=4){x^=x<<13;x^=x>>17;x^=x<<5;memcpy(p+i,&x,4);}
}
/* every region of regions(boff, io, n) puts buffer byte (boff + k) at image byte (io + k), and together they cover n bytes (clamped) */
static int check_regions(uint64_t boff,uint64_t io,uint64_t n,uint32_t bpt,uint32_t rows,unsigned want_regions){
    VkBufferImageCopy r[3];
    unsigned c=mc7_tm_regions(r,boff,io,n,bpt,rows,VK_IMAGE_ASPECT_COLOR_BIT);
    const uint64_t pitch=(uint64_t)MC7_TM_ROW*bpt,total=pitch*rows;
    uint64_t want=n>total-io?total-io:n;
    if(want_regions&&c!=want_regions){printf("regions: %u, wanted %u (io %llu n %llu)\n",c,want_regions,(unsigned long long)io,(unsigned long long)n);return 0;}
    for(unsigned i=0;i<c;i++){
        if(r[i].bufferRowLength!=MC7_TM_ROW||r[i].bufferImageHeight!=0||r[i].imageExtent.depth!=1)return 0;
        for(uint32_t y=0;y<r[i].imageExtent.height;y++)
            for(uint32_t x=0;x<r[i].imageExtent.width;x++){
                uint64_t ib=((uint64_t)(r[i].imageOffset.y+y)*MC7_TM_ROW+(uint64_t)(r[i].imageOffset.x+x))*bpt;
                uint64_t bb=r[i].bufferOffset+((uint64_t)y*MC7_TM_ROW+x)*bpt;
                if(ib-io!=bb-boff)return 0;
                if(x>64&&x+64<r[i].imageExtent.width)x=r[i].imageExtent.width-65;   /* skip the middle of a long row: the mapping is linear */
            }
    }
    /* bytes covered, counted by extents */
    uint64_t cov=0;
    for(unsigned i=0;i<c;i++)cov+=(uint64_t)r[i].imageExtent.width*r[i].imageExtent.height*bpt;
    return cov==want;
}
int main(int argc,char **argv){
    if(argc<2)return 2;
    int want_on=atoi(argv[1]);
    CHECK(mc7_tm_on()==want_on);
    CHECK(g_on_logs==1);
    static const char *const names[]={"vkAllocateMemory","vkFreeMemory","vkMapMemory","vkMapMemory2","vkMapMemory2KHR","vkUnmapMemory","vkUnmapMemory2",
        "vkUnmapMemory2KHR","vkBindBufferMemory","vkBindBufferMemory2","vkBindBufferMemory2KHR","vkCreateImage","vkDestroyImage","vkDestroyBuffer",
        "vkCmdCopyBuffer","vkCmdCopyBuffer2","vkCmdCopyBuffer2KHR","vkCmdFillBuffer","vkCmdUpdateBuffer","vkCmdCopyBufferToImage","vkCmdBeginRendering","vkCmdBeginRenderingKHR",
        "vkCmdBeginRenderPass","vkCmdBeginRenderPass2","vkCmdBeginRenderPass2KHR"};
    PFN_vkVoidFunction dummy=(PFN_vkVoidFunction)f_free;
    for(size_t i=0;i<sizeof(names)/sizeof(names[0]);i++){
        PFN_vkVoidFunction r=mc7_tm_wrap(names[i],dummy);
        if(want_on?r==dummy:r!=dummy){printf("%s: wrapped=%d with state %d\n",names[i],r!=dummy,want_on);return 1;}
    }
    CHECK(mc7_tm_wrap("vkCmdPipelineBarrier",dummy)==dummy);
    CHECK(mc7_tm_wrap("vkCmdDraw",dummy)==dummy);
    if(!want_on){puts("buffer-texture mirror (off): PASS");return 0;}
    const int experiment=mc7_tm_experiment();
    if(argc>2)CHECK(experiment==atoi(argv[2]));
    CHECK(check_copy_batch()==0);
    if(argc>3&&!strcmp(argv[3],"restore"))return check_restore_merge(experiment&MC7_TM_RESTORE_MERGE);
    if(experiment&MC7_TM_MERGE){
        const uint64_t pitch=MC7_TM_ROW*4u;
        struct mc7_tm_img im={.base=(const uint8_t *)&im,.sbuf=1,.bpt=4,.sn=16*pitch};
        mc7_tm_span(&im,1,2);mc7_tm_span(&im,6,2);mc7_tm_span(&im,2,4);
        CHECK(im.nsp==1&&im.spio[0]==pitch&&im.spn[0]==7*pitch);
        mc7_tm_span(&im,3,1);
        CHECK(im.nsp==1&&im.spn[0]==7*pitch);
        mc7_tm_span(&im,15,2);
        CHECK(im.nsp==2&&im.spio[1]==15*pitch&&im.spn[1]==pitch);
        im.nsp=0;
        for(unsigned i=0;i<4;i++)mc7_tm_span(&im,i*2,1);
        CHECK(im.nsp==4);                                      /* gaps stay untouched */
        mc7_tm_span(&im,1,1);
        CHECK(im.nsp==3);                                      /* merge before checking the limit */
        mc7_tm_span(&im,8,1);mc7_tm_span(&im,10,1);
        CHECK(im.nsp==1&&im.spio[0]==0&&im.spn[0]==im.sn);      /* five disjoint spans */
        mc7_tm_span(&im,9,1);
        CHECK(im.nsp==1&&im.spio[0]==0&&im.spn[0]==im.sn);
        if(experiment&MC7_TM_PROFILE){
            CHECK(atomic_load(&mc7_tm_stats[MC7_TM_STAT_MERGE])==6);
            CHECK(atomic_load(&mc7_tm_stats[MC7_TM_STAT_FULL])==1);
        }
        atomic_store(&mc7_tm_dirty,0);
    }

    /* the region list: every byte range of an image of 16384-texel rows, several texel sizes */
    CHECK(check_regions(0x24000,0x4000,0x10000,4,4,2));          /* from the middle of row 0 into row 1 */
    CHECK(check_regions(0x8000,0x20000,0x8000,4,4,1));           /* inside row 2 */
    CHECK(check_regions(0,0,0x40000,4,4,1));                     /* all four rows */
    CHECK(check_regions(0x100,0x10000,0x30000,4,4,1));           /* rows 1..3 exactly */
    CHECK(check_regions(0x100,0x1000,0x38000,4,4,3));            /* partial first row, full rows, partial last row */
    CHECK(check_regions(0x40,0x30,0x20,4,4,1));                  /* a few texels */
    CHECK(check_regions(0x40,0x38000,0x10000,4,4,0));            /* runs past the image: clamped */
    CHECK(check_regions(0x100,0x1000,0x90000,8,34,0));           /* 8-byte texels */
    CHECK(check_regions(0x100,0x2000,0x30000,16,14,0));          /* 16-byte texels */
    VkBufferImageCopy none[3];
    CHECK(mc7_tm_regions(none,0x102,0,0x100,4,4,0)==0);           /* a buffer offset that is not a texel multiple */
    CHECK(mc7_tm_regions(none,0x100,0x2,0x100,4,4,0)==0);         /* an image offset that is not */
    CHECK(mc7_tm_regions(none,0x100,0x40000,0x100,4,4,0)==0);     /* past the image */
    CHECK(mc7_tm_regions(none,0x100,0,0x100,4,0,0)==0);

    /* the vendor's side */
    wrap("vkAllocateMemory",f_alloc);wrap("vkFreeMemory",f_free);
    PFN_vkMapMemory map=(PFN_vkMapMemory)wrap("vkMapMemory",f_map);
    PFN_vkMapMemory2KHR map2=(PFN_vkMapMemory2KHR)wrap("vkMapMemory2KHR",f_map2);
    wrap("vkMapMemory2",f_map2);wrap("vkUnmapMemory",f_unmap);wrap("vkUnmapMemory2",f_unmap2);wrap("vkUnmapMemory2KHR",f_unmap2);
    PFN_vkBindBufferMemory bind=(PFN_vkBindBufferMemory)wrap("vkBindBufferMemory",f_bind);
    wrap("vkBindBufferMemory2",f_bind2);wrap("vkBindBufferMemory2KHR",f_bind2);
    PFN_vkAllocateMemory alloc=(PFN_vkAllocateMemory)wrap("vkAllocateMemory",f_alloc);
    PFN_vkCreateImage cimg=(PFN_vkCreateImage)wrap("vkCreateImage",f_cimg);
    PFN_vkDestroyBuffer dbuf=(PFN_vkDestroyBuffer)wrap("vkDestroyBuffer",f_dbuf);
    PFN_vkDestroyImage dimg=(PFN_vkDestroyImage)wrap("vkDestroyImage",f_dimg);
    PFN_vkCmdCopyBuffer cbuf=(PFN_vkCmdCopyBuffer)wrap("vkCmdCopyBuffer",f_cbuf);
    wrap("vkCmdCopyBuffer2",f_cbuf2);wrap("vkCmdCopyBuffer2KHR",f_cbuf2);
    PFN_vkCmdFillBuffer fillb=(PFN_vkCmdFillBuffer)wrap("vkCmdFillBuffer",f_fill);
    PFN_vkCmdUpdateBuffer updb=(PFN_vkCmdUpdateBuffer)wrap("vkCmdUpdateBuffer",f_upd);
    PFN_vkCmdCopyBufferToImage up=(PFN_vkCmdCopyBufferToImage)wrap("vkCmdCopyBufferToImage",f_up);
    wrap("vkCmdPipelineBarrier",f_bar);
    PFN_vkCmdBeginRenderPass rp=(PFN_vkCmdBeginRenderPass)wrap("vkCmdBeginRenderPass",f_rp);
    PFN_vkCmdBeginRendering begin=(PFN_vkCmdBeginRendering)wrap("vkCmdBeginRendering",f_begin);
    wrap("vkCmdBeginRenderPass2",f_rp);wrap("vkCmdBeginRenderPass2KHR",f_rp);wrap("vkCmdBeginRenderingKHR",f_begin);
    VkDevice dev=(VkDevice)(uintptr_t)0x77;VkCommandBuffer cb=(VkCommandBuffer)(uintptr_t)0x88;
    enum{POOL_SZ=0x200000,SCR_SZ=0x200000};
    uint8_t *pool=aligned_alloc(4096,POOL_SZ),*scr=aligned_alloc(4096,SCR_SZ);
    CHECK(pool&&scr);
    memset(pool,0,POOL_SZ);memset(scr,0,SCR_SZ);
    VkMemoryAllocateInfo ai={VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,NULL,POOL_SZ,0};
    VkDeviceMemory pm,sm;
    CHECK(alloc(dev,&ai,NULL,&pm)==VK_SUCCESS);
    ai.allocationSize=SCR_SZ;
    CHECK(alloc(dev,&ai,NULL,&sm)==VK_SUCCESS);
    VkMemoryMapInfoKHR mi={VK_STRUCTURE_TYPE_MEMORY_MAP_INFO_KHR,NULL,VK_MEMORY_MAP_PLACED_BIT_EXT,pm,0,POOL_SZ};
    void *pp=NULL;
    g_map_ptr=pool;CHECK(map2(dev,&mi,&pp)==VK_SUCCESS&&pp==pool);          /* a placed pool: the guest's memory */
    g_map_ptr=scr;CHECK(map(dev,sm,0,VK_WHOLE_SIZE,0,&pp)==VK_SUCCESS&&pp==scr);   /* the host's scratch */
    VkBuffer PB=(VkBuffer)(uintptr_t)0x5001,STG=(VkBuffer)(uintptr_t)0x5002,SC=(VkBuffer)(uintptr_t)0x5003,OTHER=(VkBuffer)(uintptr_t)0x5004;
    CHECK(bind(dev,PB,pm,0)==VK_SUCCESS);CHECK(bind(dev,STG,pm,0x180000)==VK_SUCCESS);CHECK(bind(dev,SC,sm,0)==VK_SUCCESS);CHECK(bind(dev,OTHER,pm,0x1c0000)==VK_SUCCESS);
    VkImageCreateInfo ci;memset(&ci,0,sizeof(ci));ci.sType=VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ci.imageType=VK_IMAGE_TYPE_2D;ci.format=VK_FORMAT_R32_SFLOAT;ci.extent=(VkExtent3D){MC7_TM_ROW,4,1};ci.mipLevels=1;ci.arrayLayers=1;ci.samples=VK_SAMPLE_COUNT_1_BIT;
    VkImage I,small,wide;
    CHECK(cimg(dev,&ci,NULL,&I)==VK_SUCCESS);
    VkImageCreateInfo cs=ci;cs.extent.width=1024;CHECK(cimg(dev,&cs,NULL,&small)==VK_SUCCESS);   /* not 16384 wide: not tracked */
    VkImageCreateInfo cw=ci;cw.format=VK_FORMAT_D32_SFLOAT;CHECK(cimg(dev,&cw,NULL,&wide)==VK_SUCCESS);   /* a format with no texel size here */
    VkImageCreateInfo cb2=ci;cb2.extent.height=2048;CHECK(cimg(dev,&cb2,NULL,&wide)==VK_SUCCESS);   /* 128 MiB of rows: not tracked */
    CHECK(mc7_tm_nimg==1);
    const uint64_t G=0x20000,IMG_SZ=(uint64_t)MC7_TM_ROW*4*4;   /* the image's storage: pool[G, G + 256 KiB) */
    VkBufferImageCopy host={0x100,MC7_TM_ROW,0,{VK_IMAGE_ASPECT_COLOR_BIT,0,0,1},{0,0,0},{MC7_TM_ROW,4,1}};
    /* 1. a GPU copy before the storage is known: remembered; the host's upload shows it (the copy's probes are in the upload, the upload's probes
     *    are in memory around the copy's destination): the two ways name the same place, the storage is known at once, the copy's range is noted */
    fill(pool+0x180000,0x10000,1);
    VkBufferCopy c1={0,0x24000,0x10000};
    cbuf(cb,STG,PB,1,&c1);memcpy(pool+0x24000,pool+0x180000,0x10000);
    CHECK(n_cbuf==1&&mc7_tm_nrecent==1);
    memcpy(scr+0x100,pool+G,IMG_SZ);
    up(cb,SC,I,VK_IMAGE_LAYOUT_GENERAL,1,&host);
    CHECK(n_up==1&&mc7_tm_imgs[0].base==pool+G&&g_learned_logs==1&&mc7_tm_imgs[0].nr==2);       /* the copy's range, and the whole storage once */
    /* 2. the host uploads again: nothing changes in what is known */
    up(cb,SC,I,VK_IMAGE_LAYOUT_GENERAL,1,&host);
    CHECK(mc7_tm_imgs[0].base==pool+G&&g_learned_logs==1&&mc7_tm_imgs[0].nr==2);
    CHECK(mc7_tm_imgs[0].sbuf==(uint64_t)(uintptr_t)PB&&mc7_tm_imgs[0].soff==G&&mc7_tm_imgs[0].sn==IMG_SZ&&mc7_tm_nkn==1);
    /* 3. a second GPU copy into the storage is noted at once */
    fill(pool+0x180000+0x20000,0x8000,2);
    VkBufferCopy c2={0x20000,0x40000,0x8000};
    cbuf(cb,STG,PB,1,&c2);memcpy(pool+0x40000,pool+0x180000+0x20000,0x8000);
    CHECK(mc7_tm_imgs[0].nr==3);
    /* 4. the next render pass begins: both ranges, from the pool buffer, between two barriers */
    int up0=n_up,bar0=n_bar,begin0=n_begin;
    const int pu=mc7_tm_pool_upload_on();   /* 118.40.105: an upload read from the pool buffer is not followed by its rows again */
    rp(cb,NULL,VK_SUBPASS_CONTENTS_INLINE);
    CHECK(n_begin==begin0+1&&n_bar==bar0+2&&n_up==up0+(pu?3:4));      /* the ranges, the whole storage once, and the rows of the host's second upload */
    CHECK(up_log[up0].buf==PB&&up_log[up0].n==2&&up_log[up0].r[0].bufferOffset==0x24000&&up_log[up0].r[0].imageOffset.x==4096&&
          up_log[up0].r[0].imageOffset.y==0&&up_log[up0].r[0].imageExtent.width==12288&&up_log[up0].r[1].imageOffset.x==0&&
          up_log[up0].r[1].imageOffset.y==1&&up_log[up0].r[1].imageExtent.width==4096&&up_log[up0].r[1].bufferOffset==0x24000+49152);
    CHECK(up_log[up0+1].buf==PB&&up_log[up0+1].n==1&&up_log[up0+1].r[0].bufferOffset==G&&up_log[up0+1].r[0].imageOffset.y==0&&           /* the whole storage */
          up_log[up0+1].r[0].imageExtent.width==MC7_TM_ROW&&up_log[up0+1].r[0].imageExtent.height==4);
    CHECK(up_log[up0+2].buf==PB&&up_log[up0+2].n==1&&up_log[up0+2].r[0].bufferOffset==0x40000&&up_log[up0+2].r[0].imageOffset.y==2&&
          up_log[up0+2].r[0].imageExtent.width==8192);
    CHECK(pu||(up_log[up0+3].buf==PB&&up_log[up0+3].n==1&&up_log[up0+3].r[0].bufferOffset==G&&up_log[up0+3].r[0].imageExtent.height==4));
    CHECK(up_log[up0].img==I&&up_log[up0].layout==VK_IMAGE_LAYOUT_GENERAL);
    CHECK(mc7_tm_imgs[0].nr==2);                                                  /* the whole storage was for once */
    if(experiment&MC7_TM_PROFILE){
        CHECK(atomic_load(&mc7_tm_stats[MC7_TM_STAT_REFRESH])==1);
        CHECK(atomic_load(&mc7_tm_stats[MC7_TM_STAT_CALL])==(unsigned long long)(pu?3:4));
        CHECK(atomic_load(&mc7_tm_stats[MC7_TM_STAT_REGION])==(unsigned long long)(pu?4:5));
        CHECK(atomic_load(&mc7_tm_stats[MC7_TM_STAT_BYTES])==0x18000u+IMG_SZ*(pu?1u:2u));
        CHECK(atomic_load(&mc7_tm_stats[MC7_TM_STAT_POOL_CALL])==2u*(unsigned)pu);
        CHECK(atomic_load(&mc7_tm_stats[MC7_TM_STAT_POOL_BYTES])==2u*IMG_SZ*(unsigned)pu);
    }
    /* 5. clean again: another pass copies nothing */
    up0=n_up;bar0=n_bar;
    begin(cb,NULL);
    CHECK(n_up==up0&&n_bar==bar0);
    /* 6. a new GPU copy into the storage: that range only */
    VkBufferCopy c3={0x20000,0x60000-0x8000,0x4000};
    cbuf(cb,STG,PB,1,&c3);
    rp(cb,NULL,VK_SUBPASS_CONTENTS_INLINE);
    CHECK(n_up==up0+1&&n_bar==bar0+2&&up_log[up0].r[0].bufferOffset==0x60000-0x8000&&up_log[up0].r[0].imageOffset.y==3&&up_log[up0].r[0].imageOffset.x==8192&&
          up_log[up0].r[0].imageExtent.width==4096);
    /* 6b. a fill and an inline update into the storage are ranges as well */
    up0=n_up;bar0=n_bar;
    fillb(cb,PB,0x30000,0x1000,0xdeadbeefu);
    uint32_t inl[4]={1,2,3,4};
    updb(cb,PB,0x31000,16,inl);
    fillb(cb,PB,0x31000,VK_WHOLE_SIZE,0);                                   /* a whole-size fill is not a known range */
    rp(cb,NULL,VK_SUBPASS_CONTENTS_INLINE);
    const bool batched=(experiment&MC7_TM_BATCH)!=0;
    const VkBufferImageCopy *inl_region=batched?&up_log[up0].r[1]:&up_log[up0+1].r[0];
    CHECK(n_up==up0+(batched?1:2)&&uploaded_regions(up0)==2&&up_log[up0].r[0].bufferOffset==0x30000&&
          up_log[up0].r[0].imageExtent.width==1024&&inl_region->bufferOffset==0x31000&&inl_region->imageExtent.width==4);
    /* 7. a GPU copy that lands outside the storage, and one into scratch: nothing */
    up0=n_up;
    VkBufferCopy c4={0,0x100000,0x1000};cbuf(cb,STG,PB,1,&c4);
    VkBufferCopy c5={0,0x20000,0x1000};cbuf(cb,STG,OTHER,1,&c5);   /* a pool buffer bound elsewhere: pool[0x1c0000 + 0x20000] is outside */
    rp(cb,NULL,VK_SUBPASS_CONTENTS_INLINE);
    CHECK(n_up==up0);
    /* 8. the host uploads the rows again (its bytes may be older): every range again, and the rows it uploaded */
    up(cb,SC,I,VK_IMAGE_LAYOUT_GENERAL,1,&host);
    up0=n_up;
    rp(cb,NULL,VK_SUBPASS_CONTENTS_INLINE);
    CHECK(uploaded_regions(up0)==(pu?0u:7u));                               /* read from the pool buffer: nothing older to put back */
    /* 9. a pass that resumes a suspended render pass is left alone */
    VkRenderingInfo ri;memset(&ri,0,sizeof(ri));ri.sType=VK_STRUCTURE_TYPE_RENDERING_INFO;ri.flags=VK_RENDERING_RESUMING_BIT;
    up(cb,SC,I,VK_IMAGE_LAYOUT_GENERAL,1,&host);
    up0=n_up;begin(cb,&ri);
    CHECK(n_up==up0);
    ri.flags=0;begin(cb,&ri);
    CHECK(uploaded_regions(up0)==(pu?0u:7u));
    /* 9b. the host makes the image of the same texture again, over the same storage: its first upload is what guest memory holds, the storage
     *     is known at once, the whole of it goes into the rows */
    VkImage I2;CHECK(cimg(dev,&ci,NULL,&I2)==VK_SUCCESS);
    memcpy(scr+0x100,pool+G,IMG_SZ);
    up(cb,SC,I2,VK_IMAGE_LAYOUT_GENERAL,1,&host);
    CHECK(mc7_tm_img_find((uint64_t)(uintptr_t)I2)->base==pool+G&&g_learned_logs==2);
    up0=n_up;rp(cb,NULL,VK_SUBPASS_CONTENTS_INLINE);
    CHECK(n_up>=up0+2);                                                           /* the copy remembered while the first image was unknown, and the whole storage */
    int whole=0;
    for(int q=up0;q<n_up&&q<1024;q++)if(up_log[q].img==I2&&up_log[q].r[0].bufferOffset==G&&up_log[q].r[0].imageExtent.height==4)whole=1;
    CHECK(whole);
    /* 9c. an image of that shape whose upload is not what guest memory holds there: the one known storage is taken for now (the upload may be
     *     older than the pool), and let go when three uploads in a row disagree */
    VkImage I3;CHECK(cimg(dev,&ci,NULL,&I3)==VK_SUCCESS);
    fill(scr+0x100,IMG_SZ,77);
    up(cb,SC,I3,VK_IMAGE_LAYOUT_GENERAL,1,&host);
    CHECK(mc7_tm_img_find((uint64_t)(uintptr_t)I3)->base==pool+G&&mc7_tm_img_find((uint64_t)(uintptr_t)I3)->weak);
    up0=n_up;rp(cb,NULL,VK_SUBPASS_CONTENTS_INLINE);   /* not checked yet: nothing mirrored into it */
    int into3=0;for(int q=up0;q<n_up&&q<1024;q++)if(up_log[q].img==I3)into3=1;
    CHECK(!into3);
    up(cb,SC,I3,VK_IMAGE_LAYOUT_GENERAL,1,&host);
    up(cb,SC,I3,VK_IMAGE_LAYOUT_GENERAL,1,&host);
    CHECK(mc7_tm_img_find((uint64_t)(uintptr_t)I3)->base==NULL);
    /* 9d. an upload with nothing in it says nothing: not that storage yet; the next one, with the data, is */
    VkImage I4;CHECK(cimg(dev,&ci,NULL,&I4)==VK_SUCCESS);
    memset(scr+0x100,0,IMG_SZ);
    up(cb,SC,I4,VK_IMAGE_LAYOUT_GENERAL,1,&host);
    CHECK(mc7_tm_img_find((uint64_t)(uintptr_t)I4)->base==pool+G&&mc7_tm_img_find((uint64_t)(uintptr_t)I4)->weak);   /* the one storage of that shape, for now */
    memcpy(scr+0x100,pool+G,IMG_SZ);
    up(cb,SC,I4,VK_IMAGE_LAYOUT_GENERAL,1,&host);
    CHECK(mc7_tm_img_find((uint64_t)(uintptr_t)I4)->base==pool+G&&!mc7_tm_img_find((uint64_t)(uintptr_t)I4)->weak);  /* checked */
    /* 9e. taken for now on an empty upload, then an upload that is not what memory holds there: let go */
    VkImage I5;CHECK(cimg(dev,&ci,NULL,&I5)==VK_SUCCESS);
    memset(scr+0x100,0,IMG_SZ);
    up(cb,SC,I5,VK_IMAGE_LAYOUT_GENERAL,1,&host);
    CHECK(mc7_tm_img_find((uint64_t)(uintptr_t)I5)->base==pool+G);
    fill(scr+0x100,IMG_SZ,78);
    up(cb,SC,I5,VK_IMAGE_LAYOUT_GENERAL,1,&host);up(cb,SC,I5,VK_IMAGE_LAYOUT_GENERAL,1,&host);
    CHECK(mc7_tm_img_find((uint64_t)(uintptr_t)I5)->base==pool+G);         /* two disagreeing uploads: still taken */
    up(cb,SC,I5,VK_IMAGE_LAYOUT_GENERAL,1,&host);
    CHECK(mc7_tm_img_find((uint64_t)(uintptr_t)I5)->base==NULL&&mc7_tm_img_find((uint64_t)(uintptr_t)I5)->nr==0);
    dimg(dev,I5,NULL);
    dimg(dev,I2,NULL);dimg(dev,I3,NULL);dimg(dev,I4,NULL);
    CHECK(mc7_tm_nimg==1);
    /* 10. a destroyed pool buffer takes its ranges along */
    up(cb,SC,I,VK_IMAGE_LAYOUT_GENERAL,1,&host);
    dbuf(dev,PB,NULL);
    up0=n_up;rp(cb,NULL,VK_SUBPASS_CONTENTS_INLINE);
    CHECK(n_up==up0&&mc7_tm_imgs[0].nr==0&&mc7_tm_nkn==0&&mc7_tm_imgs[0].sbuf==0);
    /* 11. a destroyed image is forgotten */
    dimg(dev,I,NULL);
    CHECK(mc7_tm_nimg==0);
    /* 12. data that repeats says nothing about where the image is: four equal rows, a copy whose bytes are in every one of them */
    mc7_tm_nrecent=0;
    VkImage J;CHECK(cimg(dev,&ci,NULL,&J)==VK_SUCCESS);
    VkBuffer PB2=(VkBuffer)(uintptr_t)0x5005;CHECK(bind(dev,PB2,pm,0)==VK_SUCCESS);
    fill(pool+G,0x10000,7);
    for(int r=1;r<4;r++)memcpy(pool+G+(size_t)r*0x10000,pool+G,0x10000);   /* the storage: one row four times */
    fill(pool+0x180000,0x8000,9);
    memcpy(pool+0x180000,pool+G+0x2000,0x8000);                              /* the copy's bytes are part of the row */
    for(int k=0;k<4;k++){
        VkBufferCopy cc={0,0x22000+(uint64_t)k*0x10000,0x8000};
        cbuf(cb,STG,PB2,1,&cc);
        memcpy(scr+0x100,pool+G,IMG_SZ);
        up(cb,SC,J,VK_IMAGE_LAYOUT_GENERAL,1,&host);
    }
    CHECK(mc7_tm_img_find((uint64_t)(uintptr_t)J)->base==NULL);
    dimg(dev,J,NULL);
    /* 13. the source of the copies says nothing true (it is written by the GPU, the CPU sees old bytes), what landed does: found from the
     *     destination's probes at the second upload */
    mc7_tm_nrecent=0;
    VkImage K;CHECK(cimg(dev,&ci,NULL,&K)==VK_SUCCESS);
    fill(pool+G,IMG_SZ,21);
    fill(pool+0x180000,0x10000,22);                                           /* what the CPU sees in the source: not what the copy wrote */
    for(int k=0;k<2;k++){
        VkBufferCopy cc={0,0x24000+(uint64_t)k*0x10000,0x10000};
        cbuf(cb,STG,PB2,1,&cc);
        fill(pool+0x24000+(size_t)k*0x10000,0x10000,30+(uint32_t)k);          /* the copy lands */
        memcpy(scr+0x100,pool+G,IMG_SZ);
        up(cb,SC,K,VK_IMAGE_LAYOUT_GENERAL,1,&host);
    }
    CHECK(mc7_tm_img_find((uint64_t)(uintptr_t)K)->base==pool+G);
    dimg(dev,K,NULL);
    /* 14. only the guest memory around the copies tells: the upload holds the copy's bytes still pending (not in memory yet), the source says
     *     nothing true, but the rest of the image is what memory holds: found by looking for the upload's own probes in guest memory */
    mc7_tm_nrecent=0;
    VkImage L;CHECK(cimg(dev,&ci,NULL,&L)==VK_SUCCESS);
    memset(pool+G,0,IMG_SZ);fill(pool+G,0x18000,41);                         /* data in the first 96 KiB of the storage, zeros after it */
    fill(pool+0x180000,0x8000,42);                                            /* a source that is not what was copied */
    for(int k=0;k<2;k++){
        VkBufferCopy cc={0,0x24000+(uint64_t)k*0x8000,0x4000};
        cbuf(cb,STG,PB2,1,&cc);                                               /* a 16 KiB copy: remembered */
        memcpy(scr+0x100,pool+G,IMG_SZ);
        fill(scr+0x100+(0x24000-G)+(size_t)k*0x8000,0x4000,50+(uint32_t)k);   /* the host's overlay of the pending copy: neither memory nor the source */
        up(cb,SC,L,VK_IMAGE_LAYOUT_GENERAL,1,&host);
    }
    CHECK(mc7_tm_img_find((uint64_t)(uintptr_t)L)->base==pool+G);
    /* 14b. the host's upload holds what the GPU copied some frames ago: the copy that says where the image is is not among the newest ones.
     *      Twenty newer copies of other places (nothing to do with the image) come after it: found all the same, from the copy's source */
    dimg(dev,L,NULL);
    mc7_tm_nrecent=0;
    VkImage M;CHECK(cimg(dev,&ci,NULL,&M)==VK_SUCCESS);
    fill(pool+G,IMG_SZ,61);
    fill(pool+0x180000,0x10000,62);
    memcpy(pool+G+0x4000,pool+0x180000,0x10000);                              /* the old copy: its bytes are in the storage, and its source holds them */
    {
        VkBufferCopy cc={0,G+0x4000,0x10000};
        cbuf(cb,STG,PB2,1,&cc);
        for(int k=0;k<20;k++){
            fill(pool+0x190000+(size_t)k*0x1000,0x4000,100+(uint32_t)k);       /* newer copies: sources and destinations that are not in the upload */
            VkBufferCopy cn={0x10000+(uint64_t)k*0x1000,0x1b0000+(uint64_t)k*0x4000,0x4000};
            cbuf(cb,STG,PB2,1,&cn);
        }
    }
    CHECK(mc7_tm_nrecent>=21);
    memcpy(scr+0x100,pool+G,IMG_SZ);
    fill(scr+0x100+0x80000/8,0x2000,7);                                       /* (the upload is not exactly memory in one place: a probe of the pool scan mismatches) */
    memcpy(scr+0x100+0x4000,pool+0x180000,0x10000);
    up(cb,SC,M,VK_IMAGE_LAYOUT_GENERAL,1,&host);
    up(cb,SC,M,VK_IMAGE_LAYOUT_GENERAL,1,&host);
    CHECK(mc7_tm_img_find((uint64_t)(uintptr_t)M)->base==pool+G);
    /* 14c. two copies at different places that both are in the upload agree on one address: learned at the first upload */
    dimg(dev,M,NULL);
    mc7_tm_nrecent=0;mc7_tm_nkn=0;
    VkImage N;CHECK(cimg(dev,&ci,NULL,&N)==VK_SUCCESS);
    fill(pool+G,IMG_SZ,71);
    fill(pool+0x180000,0x20000,72);
    {
        for(int k=0;k<2;k++){
            VkBufferCopy cc={(uint64_t)k*0x8000,G+0x2000+(uint64_t)k*0x20000,0x8000};
            cbuf(cb,STG,PB2,1,&cc);
            memcpy(pool+G+0x2000+(size_t)k*0x20000,pool+0x180000+(size_t)k*0x8000,0x8000);
        }
    }
    memset(scr+0x100,0,IMG_SZ);
    for(int k=0;k<2;k++)memcpy(scr+0x100+0x2000+(size_t)k*0x20000,pool+0x180000+(size_t)k*0x8000,0x8000);   /* only the two copies' bytes are in the upload */
    mc7_tm_img_find((uint64_t)(uintptr_t)N)->skip=0;
    up(cb,SC,N,VK_IMAGE_LAYOUT_GENERAL,1,&host);
    CHECK(mc7_tm_img_find((uint64_t)(uintptr_t)N)->base==pool+G);
    /* 14d. a remade image of a known shape whose first upload holds one probe of what memory holds and old bytes elsewhere: adopted at once */
    VkImage O;CHECK(cimg(dev,&ci,NULL,&O)==VK_SUCCESS);
    CHECK(mc7_tm_nkn==1);
    memcpy(scr+0x100,pool+G,IMG_SZ);
    for(unsigned k=0;k<(unsigned)(IMG_SZ/0x400);k++)if(k!=36)fill(scr+0x100+(size_t)k*0x400,0x400,900+k);   /* old bytes everywhere but one 1 KiB piece */
    up(cb,SC,O,VK_IMAGE_LAYOUT_GENERAL,1,&host);
    CHECK(mc7_tm_img_find((uint64_t)(uintptr_t)O)->base==pool+G);
    /* 14e. nothing in it is what memory holds there: still taken (the one storage of the shape), and let go when three uploads say so */
    VkImage P;CHECK(cimg(dev,&ci,NULL,&P)==VK_SUCCESS);
    for(unsigned k=0;k<(unsigned)(IMG_SZ/0x400);k++)fill(scr+0x100+(size_t)k*0x400,0x400,1900+k);
    up(cb,SC,P,VK_IMAGE_LAYOUT_GENERAL,1,&host);
    CHECK(mc7_tm_img_find((uint64_t)(uintptr_t)P)->base==pool+G&&mc7_tm_img_find((uint64_t)(uintptr_t)P)->weak);
    up(cb,SC,P,VK_IMAGE_LAYOUT_GENERAL,1,&host);up(cb,SC,P,VK_IMAGE_LAYOUT_GENERAL,1,&host);
    CHECK(mc7_tm_img_find((uint64_t)(uintptr_t)P)->base==NULL);
    dimg(dev,N,NULL);dimg(dev,O,NULL);dimg(dev,P,NULL);
    /* 14f. one copy alone, found by one way only (its bytes are in the upload; memory holds nothing there yet and the rest of the upload is empty):
     *      not settled at the first upload, settled when a second one says the same */
    mc7_tm_nrecent=0;mc7_tm_nkn=0;
    VkImage Q;CHECK(cimg(dev,&ci,NULL,&Q)==VK_SUCCESS);
    memset(pool+G,0,IMG_SZ);
    fill(pool+0x180000,0x10000,81);
    {
        VkBufferCopy cq={0,G+0x4000,0x10000};
        cbuf(cb,STG,PB2,1,&cq);
    }
    memset(scr+0x100,0,IMG_SZ);memcpy(scr+0x100+0x4000,pool+0x180000,0x10000);
    up(cb,SC,Q,VK_IMAGE_LAYOUT_GENERAL,1,&host);
    CHECK(mc7_tm_img_find((uint64_t)(uintptr_t)Q)->base==NULL&&mc7_tm_img_find((uint64_t)(uintptr_t)Q)->cand==pool+G);
    up(cb,SC,Q,VK_IMAGE_LAYOUT_GENERAL,1,&host);
    CHECK(mc7_tm_img_find((uint64_t)(uintptr_t)Q)->base==pool+G);
    dimg(dev,Q,NULL);
    /* 14g. an image of few distinct values (indices 0..3) written by small GPU copies (4 KiB): no probe of 6 different words anywhere, so
     *      the guest-memory scan takes probes of 3 and wants 4 of them to agree, around the small copies' destinations */
    mc7_tm_nrecent=0;mc7_tm_nkn=0;mc7_tm_ndst=0;
    VkImage R;CHECK(cimg(dev,&ci,NULL,&R)==VK_SUCCESS);
    {
        uint32_t x=12345;
        for(uint64_t i=0;i<IMG_SZ;i+=4){x=x*1103515245u+12345u;uint32_t v=(x>>16)&3u;memcpy(pool+G+i,&v,4);}
        memcpy(pool+0x180000,pool+G+0x8000,0x1000);
        VkBufferCopy cs={0,G+0x8000,0x1000};
        cbuf(cb,STG,PB2,1,&cs);
        CHECK(mc7_tm_ndst==1&&mc7_tm_nrecent==0);
    }
    memcpy(scr+0x100,pool+G,IMG_SZ);
    mc7_tm_img_find((uint64_t)(uintptr_t)R)->skip=0;
    up(cb,SC,R,VK_IMAGE_LAYOUT_GENERAL,1,&host);
    CHECK(mc7_tm_img_find((uint64_t)(uintptr_t)R)->cand==pool+G);
    up(cb,SC,R,VK_IMAGE_LAYOUT_GENERAL,1,&host);
    CHECK(mc7_tm_img_find((uint64_t)(uintptr_t)R)->base==pool+G);

    /* 14h. a game ring longer than the old table of eight ranges: twenty copies, every one still a range; and a host upload of two rows only
     *     (older bytes) puts exactly those rows back from the pool buffer, ranges or not */
    {
        struct mc7_tm_img *m=mc7_tm_img_find((uint64_t)(uintptr_t)R);
        CHECK(m&&m->base==pool+G&&m->sbuf);
        rp(cb,NULL,VK_SUBPASS_CONTENTS_INLINE);
        for(unsigned q=0;q<20;q++){VkBufferCopy cq={0,G+0x1000u*q,0x400};cbuf(cb,STG,PB2,1,&cq);}
        CHECK(m->nr>=20);
        int u0=n_up;
        rp(cb,NULL,VK_SUBPASS_CONTENTS_INLINE);
        unsigned copies=0,copy_regions=0;
        for(int q=u0;q<n_up&&q<1024;q++){
            if(up_log[q].img!=R||up_log[q].buf!=PB2)continue;
            copies++;
            copy_regions+=up_log[q].n;
        }
        CHECK(copy_regions>=20);
        CHECK((experiment&MC7_TM_BATCH)?copies<copy_regions:copies==copy_regions);
        up(cb,SC,R,VK_IMAGE_LAYOUT_GENERAL,1,&host);rp(cb,NULL,VK_SUBPASS_CONTENTS_INLINE);   /* a whole upload first: nothing left to check */
        VkBufferImageCopy part=host;part.imageOffset.y=1;part.imageExtent.height=2;
        u0=n_up;                                                                /* with P53 the upload itself reads those rows from the pool buffer */
        up(cb,SC,R,VK_IMAGE_LAYOUT_GENERAL,1,&part);
        if(!pu)u0=n_up;
        for(int q=0;q<4;q++)rp(cb,NULL,VK_SUBPASS_CONTENTS_INLINE);   /* (other images of this test wait in the same passes) */
        int span=0;
        for(int q=u0;q<n_up&&q<1024;q++)
            if(up_log[q].img==R&&up_log[q].n==1&&up_log[q].r[0].bufferOffset==m->soff+(uint64_t)MC7_TM_ROW*4&&up_log[q].r[0].imageOffset.y==1&&up_log[q].r[0].imageExtent.height==2)span=1;
        CHECK(span);
        u0=n_up;rp(cb,NULL,VK_SUBPASS_CONTENTS_INLINE);
        CHECK(n_up==u0);                                                       /* and then nothing again */
    }
    dimg(dev,R,NULL);
    /* 15. probes: none in constant data, several in random data, never the same place twice */
    uint32_t po[MC7_TM_NPROBE];uint8_t pr[MC7_TM_NPROBE][MC7_TM_PROBE];
    memset(pool,0,0x10000);
    CHECK(mc7_tm_probes(pool,0x10000,3,po,pr)==0);
    fill(pool,0x10000,3);
    unsigned np=mc7_tm_probes(pool,0x10000,6,po,pr);
    CHECK(np==6);
    for(unsigned i=1;i<np;i++)CHECK(po[i]>po[i-1]&&!memcmp(pr[i],pool+po[i],MC7_TM_PROBE));
    CHECK(mc7_tm_probes(pool,100,3,po,pr)==0);
    memset(pool,0,0x40000);fill(pool+0x8000,0x6000,5);                      /* data only in 24 KiB, far from the start */
    np=mc7_tm_probes_spread(pool,0x40000,6,po,pr);
    CHECK(np==6&&po[0]>=0x8000&&po[np-1]<0xe000);
    for(unsigned i=0;i<np;i++)CHECK(!memcmp(pr[i],pool+po[i],MC7_TM_PROBE));
    memset(pool,0,0x40000);
    CHECK(mc7_tm_probes_spread(pool,0x40000,6,po,pr)==0);
    free(pool);free(scr);
    CHECK(g_logs<90);
    puts("buffer-texture mirror: PASS");
    return 0;
}
