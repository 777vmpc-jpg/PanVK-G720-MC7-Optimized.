/* SPDX-License-Identifier: GPL-3.0-or-later
 * Test of mc7_p128_watch.h and mc7_p129_crowd.h (118.40.202), which only count: which module is taken for the picture without the interface; its reads in the frames
 * looked at, as a texture, a target and a copy's source, and no others; the crowd's places that stayed, that changed where the GPU copies and elsewhere.
 * argv: [any number of modules that must be it] [- any that must not]. */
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
#define CHECK(c) do{if(!(c)){printf("FAIL %s:%d: %s\n",__FILE__,__LINE__,#c);exit(1);}}while(0)
#define H(t,v) ((t)(uintptr_t)(v))
static unsigned calls;
static VKAPI_ATTR void VKAPI_CALL f_begin(VkCommandBuffer c,const VkRenderingInfo *i){(void)c;(void)i;calls++;}
static VKAPI_ATTR void VKAPI_CALL f_end(VkCommandBuffer c){(void)c;calls++;}
static VKAPI_ATTR void VKAPI_CALL f_draw(VkCommandBuffer c,uint32_t a,uint32_t b,uint32_t d,uint32_t e){(void)c;(void)a;(void)b;(void)d;(void)e;calls++;}
static VKAPI_ATTR void VKAPI_CALL f_pipe(VkCommandBuffer c,VkPipelineBindPoint b,VkPipeline p){(void)c;(void)b;(void)p;calls++;}
static VKAPI_ATTR void VKAPI_CALL f_push(VkCommandBuffer c,VkPipelineBindPoint b,VkPipelineLayout l,uint32_t s,uint32_t n,const VkWriteDescriptorSet *w){(void)c;(void)b;(void)l;(void)s;(void)n;(void)w;calls++;}
static VKAPI_ATTR void VKAPI_CALL f_copy(VkCommandBuffer c,VkImage s,VkImageLayout a,VkImage d,VkImageLayout b,uint32_t n,const VkImageCopy *r){(void)c;(void)s;(void)a;(void)d;(void)b;(void)n;(void)r;calls++;}
static VKAPI_ATTR VkResult VKAPI_CALL f_bcb(VkCommandBuffer c,const VkCommandBufferBeginInfo *i){(void)c;(void)i;calls++;return VK_SUCCESS;}
static const VkCommandBuffer cb=(VkCommandBuffer)(uintptr_t)0x100;
enum { V_EARLY=0x11,V_EARLY2=0x12,V_OTHER=0x13,I_EARLY=0x21,I_OTHER=0x22,P_EARLY=0x31,P_OTHER=0x32 };
static void pass(uint64_t view,uint64_t pipe){
    VkRenderingAttachmentInfo a={.sType=VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,.imageView=H(VkImageView,view),.storeOp=VK_ATTACHMENT_STORE_OP_STORE};
    VkRenderingInfo i={.sType=VK_STRUCTURE_TYPE_RENDERING_INFO,.renderArea={{0,0},{1920,1080}},.layerCount=1,.colorAttachmentCount=1,.pColorAttachments=&a};
    p111_begin(cb,&i);p111_bind_pipe(cb,VK_PIPELINE_BIND_POINT_GRAPHICS,H(VkPipeline,pipe));p111_cmd_draw(cb,3,1,0,0);p111_end(cb);
}
static void texture(uint64_t view,VkPipelineBindPoint bp){
    VkDescriptorImageInfo im={.imageView=H(VkImageView,view)};VkWriteDescriptorSet w={.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,.dstBinding=257,.descriptorCount=1,.descriptorType=VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,.pImageInfo=&im};
    p111_cmd_pushk(cb,bp,H(VkPipelineLayout,0x41),0,1,&w);
}
static uint32_t *load(const char *p,size_t *n){FILE *f=fopen(p,"rb");CHECK(f);fseek(f,0,SEEK_END);*n=(size_t)ftell(f)/4;rewind(f);uint32_t *w=malloc(*n*4);CHECK(fread(w,4,*n,f)==*n);fclose(f);return w;}
int main(int argc,char **argv){
    bool want=true;
    for(int i=1;i<argc;i++){if(!strcmp(argv[i],"-")){want=false;continue;}size_t n;uint32_t *w=load(argv[i],&n);const uint32_t f=p111_module(w,n);if(!!(f&P128_EARLY)!=want){printf("FAIL %s: flags %u\n",argv[i],f);return 1;}free(w);}
    /* a made-up module: header, a fragment entry point, types, bindings, two samples; then one thing changed at a time */
    {uint32_t w[4000]={0x07230203u,0x10300,0,200,0};size_t k=5;
#define E(...) do{const uint32_t v[]={__VA_ARGS__};w[k++]=(uint32_t)(sizeof v/4)<<16|v[0];memcpy(w+k,v+1,sizeof v-4);k+=sizeof v/4-1;}while(0)
     E(15,4,1,0x6e69616du,0);const size_t at=k;for(uint32_t b=0;b<5;b++)E(71,10+b,33,256+b);const size_t ty=k;E(25,20,4,1,0,0,0,1,0);E(25,21,4,2,0,0,0,1,0);const size_t rd=k;E(88,5,30,31,32,2,33);E(88,5,34,31,32,2,33);while(k<3800)E(0);
     CHECK(p111_module(w,3800)&P128_EARLY);CHECK(!(p111_module(w,3300)&P128_EARLY));
     w[at+3]=270;CHECK(!(p111_module(w,3800)&P128_EARLY));w[at+3]=256;w[ty+3]=2;CHECK(!(p111_module(w,3800)&P128_EARLY));w[ty+3]=1;
     w[rd]=7u<<16|87;CHECK(!(p111_module(w,3800)&P128_EARLY));w[rd]=7u<<16|88;w[7]=4;w[6]=0;CHECK(!(p111_module(w,3800)&P128_EARLY));w[6]=4;w[7]=1;CHECK(p111_module(w,3800)&P128_EARLY);}
    atomic_store(&p111_n_br,f_begin);atomic_store(&p111_n_er,f_end);atomic_store(&p111_n_draw,f_draw);atomic_store(&p111_n_pipe,f_pipe);atomic_store(&p111_n_pushk,f_push);atomic_store(&p111_n_bcb,f_bcb);atomic_store(&p128_n_ci,f_copy);
    p111_put(&p111_views,V_EARLY,I_EARLY);p111_put(&p111_views,V_EARLY2,I_EARLY);p111_put(&p111_views,V_OTHER,I_OTHER);p111_put(&p111_pipes,P_EARLY,P128_EARLY);p111_put(&p111_pipes,P_OTHER,0);
    VkCommandBufferBeginInfo bi={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};CHECK(!p111_begin_cb(cb,&bi));
    /* 160 frames nobody reads: ten looked at (the last still open), nothing found, though other pictures are read, drawn and copied; and what is outside them does not count */
    for(int f=0;f<160;f++){pass(V_EARLY,P_EARLY);if(f%16!=15)texture(V_EARLY2,VK_PIPELINE_BIND_POINT_COMPUTE);texture(V_OTHER,VK_PIPELINE_BIND_POINT_GRAPHICS);pass(V_OTHER,P_OTHER);p128_ci(cb,H(VkImage,I_OTHER),1,H(VkImage,I_EARLY),1,0,NULL);}
    CHECK(atomic_load(&p128_frames)==160&&atomic_load(&p128_windows)==9&&!atomic_load(&p128_read_in)&&!atomic_load(&p128_seen[P128_PUSH])&&!atomic_load(&p128_seen[P128_TARGET])&&!atomic_load(&p128_seen[P128_COPY]));
    for(int f=0;f<80;f++){pass(V_EARLY,P_EARLY);if(f<16)texture(V_EARLY2,VK_PIPELINE_BIND_POINT_COMPUTE);else if(f<32)pass(V_EARLY2,P_OTHER);else if(f<48)p128_ci(cb,H(VkImage,I_EARLY),1,H(VkImage,I_OTHER),1,0,NULL);}
    CHECK(atomic_load(&p128_seen[P128_PUSH])==1&&atomic_load(&p128_seen[P128_TARGET])==1&&atomic_load(&p128_seen[P128_COPY])==1&&atomic_load(&p128_read_in)==3&&strstr(last,"P128 FC picture"));puts(last);
    /* P129 */
    static uint8_t mem[4*16384*16];struct mc7_tm_img im={.h=7,.bpt=16,.rows=4,.base=mem,.nr=1};im.r[0]=(struct mc7_tm_range){1,0,16384*16+8192,4096,0};
    p129_look(&im,mem,0,4,16);CHECK(!p129_same&&!p129_copied&&!p129_other);
    mem[16384*16+8192+5]^=1;mem[3*16384*16+63]^=1;mem[2*16384*16+100]^=1;p129_look(&im,mem,0,4,16);CHECK(p129_same==4*64-2&&p129_copied==1&&p129_other==1&&p129_rows==3);
    mem[0]^=1;p129_look(&im,mem,0,4,32);CHECK(p129_same==4*64-2&&p129_other==1);p129_look(&im,mem+16384*16,1,2,32);CHECK(p129_same==6*64-2);
    im.rows=65;p129_look(&im,mem,0,4,32);CHECK(p129_same==6*64-2);
    CHECK(!p129_wrap("vkCmdDraw",NULL)&&calls);puts("P128, P129 PASS");return 0;
}
