/* SPDX-License-Identifier: GPL-3.0-or-later
 * Test of mc7_p141_unread.h (118.40.209). A driver that only keeps what every picture holds, under random runs of the ways FC 27 uses, or could use, the picture without
 * the interface. The same commands go through with the part off and on, and everything that was ever read is compared: equal, but for the frames in which a use begins
 * after hundreds without one (after P141_WRONG of them the part is off; pictures left out before that may still be met). Every command that needs a pass is in one, none that must not be is.
 * argv: [modules that must be the picture] [- modules that only draw over everything] [- modules that are neither]. */
#define _GNU_SOURCE
#include <pthread.h>
#include <semaphore.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vulkan/vulkan.h>
static char last[600];
static void LOGI(const char *f,...){va_list a;va_start(a,f);vsnprintf(last,sizeof last,f,a);va_end(a);if(getenv("T_LOG"))puts(last);}
static bool nx_compat_mode(void){return true;}
static bool p1_title(const char *t){return !strcmp(t,"/0100C49025D3E000");}
#include "mc7_p141_unread.h"
#define CHECK(c) do{if(!(c)){printf("FAIL %s:%d: %s\n",__FILE__,__LINE__,#c);exit(1);}}while(0)
#define H(t,v) ((t)(uintptr_t)(v))
enum { W0=1,W1,W2,UI,MENU,TMP,DEPTH,NIMG };                           /* pictures; a view is 0x100 + its picture */
enum { P_EARLY=0x31,P_FULL,P_UI,P_COMP,RP_LOAD1=0x41,RP_CLEAR1,RP_LOADZ,RP_ODD,RP_NONE,SET=0x1000 };
static uint64_t now[NIMG];static bool inside;static uint64_t cur;static uint32_t pipe_[2];static uint64_t frame,pushed[2],setimg[4096],bound[2];
static unsigned draws,early_draws,begins,ends;
struct log { uint32_t n,early,left,wrong,off;uint64_t v[400000],f[400000]; };static struct log *out;
static uint64_t mix(uint64_t a,uint64_t b){a=(a^b)*0x9e3779b97f4a7c15ull;return a^a>>29;}
static void seen(uint64_t v){CHECK(out->n<400000);out->f[out->n]=frame;out->v[out->n++]=v;}
static VKAPI_ATTR void VKAPI_CALL f_brp(VkCommandBuffer c,const VkRenderPassBeginInfo *i,VkSubpassContents s){(void)c;(void)s;CHECK(!inside);inside=true;begins++;
    const VkRenderPassAttachmentBeginInfo *a=i->pNext;cur=a?P111_U(a->pAttachments[0])-0x100:0;if(P111_U(i->renderPass)==RP_CLEAR1)now[cur]=7;}
static VKAPI_ATTR void VKAPI_CALL f_erp(VkCommandBuffer c){(void)c;CHECK(inside);inside=false;ends++;}
static VKAPI_ATTR void VKAPI_CALL f_br(VkCommandBuffer c,const VkRenderingInfo *i){(void)c;CHECK(!inside);inside=true;cur=P111_U(i->pColorAttachments[0].imageView)-0x100;if(i->pColorAttachments[0].loadOp==VK_ATTACHMENT_LOAD_OP_CLEAR)now[cur]=7;}
static VKAPI_ATTR void VKAPI_CALL f_er(VkCommandBuffer c){(void)c;CHECK(inside);inside=false;}
static void drawn(void){CHECK(inside);draws++;
    if(pipe_[0]==P_EARLY){now[cur]=mix(frame,11);early_draws++;}
    else if(pipe_[0]==P_FULL){const uint64_t r=now[bound[0]?setimg[bound[0]&4095]:pushed[0]];seen(r);now[cur]=mix(mix(frame,12),r);}
    else now[cur]=mix(now[cur],mix(frame,13));}
static VKAPI_ATTR void VKAPI_CALL f_draw(VkCommandBuffer c,uint32_t a,uint32_t b,uint32_t d,uint32_t e){(void)c;(void)a;(void)b;(void)d;(void)e;drawn();}
static VKAPI_ATTR void VKAPI_CALL f_drawi(VkCommandBuffer c,uint32_t a,uint32_t b,uint32_t d,int32_t e,uint32_t f){(void)c;(void)a;(void)b;(void)d;(void)e;(void)f;drawn();}
static VKAPI_ATTR void VKAPI_CALL f_pipe(VkCommandBuffer c,VkPipelineBindPoint b,VkPipeline p){(void)c;pipe_[b]=(uint32_t)P111_U(p);}
static VKAPI_ATTR void VKAPI_CALL f_sets(VkCommandBuffer c,VkPipelineBindPoint b,VkPipelineLayout l,uint32_t f,uint32_t n,const VkDescriptorSet *s,uint32_t nd,const uint32_t *o){(void)c;(void)l;(void)n;(void)nd;(void)o;if(!f)bound[b]=P111_U(s[0]);}
static VKAPI_ATTR void VKAPI_CALL f_push(VkCommandBuffer c,VkPipelineBindPoint b,VkPipelineLayout l,uint32_t s,uint32_t n,const VkWriteDescriptorSet *w){(void)c;(void)l;(void)s;(void)n;bound[b]=0;pushed[b]=P111_U(w[0].pImageInfo->imageView)-0x100;}
static VKAPI_ATTR void VKAPI_CALL f_cc(VkCommandBuffer c,VkImage i,VkImageLayout l,const VkClearColorValue *v,uint32_t n,const VkImageSubresourceRange *r){(void)c;(void)l;(void)v;(void)n;(void)r;CHECK(!inside);now[P111_U(i)]=7;}
static VKAPI_ATTR void VKAPI_CALL f_ca(VkCommandBuffer c,uint32_t n,const VkClearAttachment *a,uint32_t m,const VkClearRect *r){(void)c;(void)n;(void)a;(void)m;CHECK(inside);now[cur]=r->rect.extent.width==1920?7:mix(now[cur],14);}
static VKAPI_ATTR void VKAPI_CALL f_ci(VkCommandBuffer c,VkImage s,VkImageLayout a,VkImage d,VkImageLayout b,uint32_t n,const VkImageCopy *r){(void)c;(void)a;(void)b;(void)n;(void)r;CHECK(!inside);now[P111_U(d)]=now[P111_U(s)];}
static VKAPI_ATTR void VKAPI_CALL f_disp(VkCommandBuffer c,uint32_t x,uint32_t y,uint32_t z){(void)c;(void)x;(void)y;(void)z;CHECK(!inside);seen(now[bound[1]?setimg[bound[1]&4095]:pushed[1]]);}
static VKAPI_ATTR void VKAPI_CALL f_bar(VkCommandBuffer c,VkPipelineStageFlags a,VkPipelineStageFlags b,VkDependencyFlags d,uint32_t n,const VkMemoryBarrier *m,uint32_t o,const VkBufferMemoryBarrier *p,uint32_t q,const VkImageMemoryBarrier *r){
    (void)c;(void)a;(void)b;(void)d;(void)n;(void)m;(void)o;(void)p;(void)q;(void)r;CHECK(!inside);}
static VKAPI_ATTR VkResult VKAPI_CALL f_bcb(VkCommandBuffer c,const VkCommandBufferBeginInfo *i){(void)c;(void)i;CHECK(!inside);return VK_SUCCESS;}
static VKAPI_ATTR void VKAPI_CALL f_uds(VkDevice d,uint32_t n,const VkWriteDescriptorSet *w,uint32_t nc,const VkCopyDescriptorSet *c){(void)d;(void)nc;(void)c;for(uint32_t k=0;k<n;k++)setimg[P111_U(w[k].dstSet)&4095]=P111_U(w[k].pImageInfo->imageView)-0x100;}
static VKAPI_ATTR VkResult VKAPI_CALL f_ads(VkDevice d,const VkDescriptorSetAllocateInfo *i,VkDescriptorSet *o){static uint32_t k;(void)d;for(uint32_t e=0;e<i->descriptorSetCount;e++)o[e]=H(VkDescriptorSet,SET|(k++&1023u));return VK_SUCCESS;}
static uint64_t next_rp;static VKAPI_ATTR VkResult VKAPI_CALL f_crp(VkDevice d,const VkRenderPassCreateInfo *i,const VkAllocationCallbacks *a,VkRenderPass *o){(void)d;(void)i;(void)a;*o=H(VkRenderPass,next_rp);return VK_SUCCESS;}
static uint64_t next_h;static VKAPI_ATTR VkResult VKAPI_CALL f_csm(VkDevice d,const VkShaderModuleCreateInfo *i,const VkAllocationCallbacks *a,VkShaderModule *o){(void)d;(void)i;(void)a;*o=H(VkShaderModule,next_h);return VK_SUCCESS;}
static VKAPI_ATTR VkResult VKAPI_CALL f_cgp(VkDevice d,VkPipelineCache c,uint32_t n,const VkGraphicsPipelineCreateInfo *i,const VkAllocationCallbacks *a,VkPipeline *o){(void)d;(void)c;(void)n;(void)i;(void)a;*o=H(VkPipeline,next_h);return VK_SUCCESS;}
static VKAPI_ATTR void VKAPI_CALL f_di(VkDevice d,VkImage i,const VkAllocationCallbacks *a){(void)d;(void)i;(void)a;}

static PFN_vkCmdBeginRenderPass brp;static PFN_vkCmdEndRenderPass erp;static PFN_vkCmdBeginRendering br;static PFN_vkCmdEndRendering er;static PFN_vkCmdDraw draw;static PFN_vkCmdDrawIndexed drawi;static PFN_vkCmdBindPipeline bpipe;
static PFN_vkCmdBindDescriptorSets bsets;static PFN_vkCmdPushDescriptorSetKHR push;static PFN_vkCmdClearColorImage cc;static PFN_vkCmdClearAttachments ca;static PFN_vkCmdCopyImage ci;static PFN_vkCmdDispatch disp;static PFN_vkCmdPipelineBarrier bar;
static PFN_vkBeginCommandBuffer bcb;static PFN_vkUpdateDescriptorSets uds;static PFN_vkAllocateDescriptorSets ads;static PFN_vkCreateRenderPass crp;static PFN_vkCreateShaderModule csm;static PFN_vkCreateGraphicsPipelines cgp;static PFN_vkDestroyImage di;
#define GET(v,n,f) v=(PFN_##n)p141_route(#n,(PFN_vkVoidFunction)f)
static const VkCommandBuffer cb=(VkCommandBuffer)(uintptr_t)0x100,cb2=(VkCommandBuffer)(uintptr_t)0x200;static const VkDevice dev=(VkDevice)(uintptr_t)0x300;
static uint64_t rng;static uint32_t rnd(uint32_t n){rng^=rng<<13;rng^=rng>>7;rng^=rng<<17;return (uint32_t)((rng>>20)%n);}
/* a module of the shape looked for: five or seven bindings from 256 on, a picture and a table, two or three reads by level 0 */
static size_t module(uint32_t *w,uint32_t sets,uint32_t reads){
    size_t k=5;memset(w,0,4000*4);w[0]=0x07230203u;w[1]=0x10300;w[3]=200;
#define E(...) do{const uint32_t v[]={__VA_ARGS__};w[k++]=(uint32_t)(sizeof v/4)<<16|v[0];memcpy(w+k,v+1,sizeof v-4);k+=sizeof v/4-1;}while(0)
    E(15,4,1,0x6e69616du,0);for(uint32_t b=0;b<sets;b++)E(71,10+b,33,256+b);
    E(25,20,4,1,0,0,0,1,0);E(25,21,4,2,0,0,0,1,0);for(uint32_t i=0;i<reads;i++)E(88,5,30+i,31,32,2,33);
    while(k<3800)E(0);
    return k;}
static void rp_make(uint64_t h,uint32_t na,VkAttachmentLoadOp load){
    VkAttachmentDescription a[2]={{.format=VK_FORMAT_R8G8B8A8_UNORM,.samples=1,.loadOp=load,.storeOp=VK_ATTACHMENT_STORE_OP_STORE,.initialLayout=VK_IMAGE_LAYOUT_GENERAL,.finalLayout=VK_IMAGE_LAYOUT_GENERAL},
        {.format=VK_FORMAT_D32_SFLOAT,.samples=1,.loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR,.storeOp=VK_ATTACHMENT_STORE_OP_STORE,.initialLayout=VK_IMAGE_LAYOUT_GENERAL,.finalLayout=VK_IMAGE_LAYOUT_GENERAL}};
    VkAttachmentReference c={0,VK_IMAGE_LAYOUT_GENERAL},z={1,VK_IMAGE_LAYOUT_GENERAL};VkSubpassDescription s={.colorAttachmentCount=na?1:0,.pColorAttachments=&c,.pDepthStencilAttachment=na>1?&z:NULL,.pInputAttachments=&c,.inputAttachmentCount=h==RP_ODD};
    VkRenderPassCreateInfo i={.sType=VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO,.attachmentCount=na,.pAttachments=a,.subpassCount=1,.pSubpasses=&s};VkRenderPass o;next_rp=h;CHECK(!crp(dev,&i,NULL,&o));}
static void begin(uint64_t rp,uint32_t img,uint32_t n){
    VkImageView v[2]={H(VkImageView,0x100+img),H(VkImageView,0x100+DEPTH)};VkRenderPassAttachmentBeginInfo a={.sType=VK_STRUCTURE_TYPE_RENDER_PASS_ATTACHMENT_BEGIN_INFO,.attachmentCount=n,.pAttachments=v};
    VkRenderPassBeginInfo b={.sType=VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,.pNext=n?&a:NULL,.renderPass=H(VkRenderPass,rp),.renderArea={{0,0},{1920,1080}}};brp(cb,&b,VK_SUBPASS_CONTENTS_INLINE);}
static void use(uint32_t p){bpipe(cb,VK_PIPELINE_BIND_POINT_GRAPHICS,H(VkPipeline,p));}
static void end(void){erp(cb);bar(cb,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,0,NULL,0,NULL,0,NULL);}
static void tex(VkCommandBuffer c,uint32_t img,VkPipelineBindPoint bp,bool pushes){
    VkDescriptorImageInfo im={.imageView=H(VkImageView,0x100+img)};VkWriteDescriptorSet w={.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,.dstBinding=257,.descriptorCount=1,.descriptorType=VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,.pImageInfo=&im};
    if(pushes){push(c,bp,H(VkPipelineLayout,1),0,1,&w);return;}
    VkDescriptorSetLayout l=H(VkDescriptorSetLayout,2);VkDescriptorSetAllocateInfo i={.descriptorSetCount=1,.pSetLayouts=&l};VkDescriptorSet s;CHECK(!ads(dev,&i,&s));w.dstSet=s;uds(dev,1,&w,0,NULL);bsets(c,bp,H(VkPipelineLayout,1),0,1,&s,0,NULL);}
/* the thread that presents: sets of its own, written again only when the picture is another (the last one it wrote for each place) */
static sem_t go,done;static uint32_t show;static bool stop;
static void *presenter(void *a){(void)a;VkCommandBufferBeginInfo bi={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};static const VkDescriptorSet s[3]={H(VkDescriptorSet,SET|2001),H(VkDescriptorSet,SET|2002),H(VkDescriptorSet,SET|2003)};static uint32_t was[3];
    for(;;){sem_wait(&go);if(stop)return NULL;CHECK(!bcb(cb2,&bi));const uint32_t k=show%3;
        if(was[k]!=show){VkDescriptorImageInfo im={.imageView=H(VkImageView,0x100+show)};VkWriteDescriptorSet w={.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,.dstSet=s[k],.descriptorCount=1,.descriptorType=VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,.pImageInfo=&im};uds(dev,1,&w,0,NULL);was[k]=show;}
        const uint64_t kept=bound[0];bsets(cb2,VK_PIPELINE_BIND_POINT_GRAPHICS,H(VkPipelineLayout,1),0,1,&s[k],0,NULL);bound[0]=kept;seen(now[show]);sem_post(&done);}}
static void present(uint32_t img){show=img;sem_post(&go);sem_wait(&done);}
static void early(uint32_t img){begin(RP_LOAD1,img,1);use(P_EARLY);tex(cb,TMP,VK_PIPELINE_BIND_POINT_GRAPHICS,true);draw(cb,3,1,0,0);end();}
static void final(uint32_t img,uint32_t ui){begin(RP_LOAD1,img,1);use(P_FULL);tex(cb,ui,VK_PIPELINE_BIND_POINT_GRAPHICS,rnd(2));draw(cb,3,1,0,0);end();}
static void interface(uint32_t img,bool z){begin(z?RP_LOADZ:RP_LOAD1,img,z?2:1);use(P_UI);const uint32_t n=1+rnd(4);for(uint32_t k=0;k<n;k++)if(rnd(2))draw(cb,3,1,0,0);else drawi(cb,30,1,0,0,0);end();}
enum { PLAY,MENU_,CLEARED,CLEAR_LOAD,CLEAR_ATT,CALM=5,DIRECT=CALM,OVER,COPY,COMPUTE,COMP_BEFORE,PART,ODD,MORE_DRAWS,DYN,WAYS };
static const VkClearColorValue zero;static const VkImageSubresourceRange all={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
static void one(uint32_t way){
    VkCommandBufferBeginInfo bi={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};CHECK(!bcb(cb,&bi));
    const uint32_t w=W0+(uint32_t)(frame%3);
    switch(way){
    case PLAY:early(w);cc(cb,H(VkImage,UI),VK_IMAGE_LAYOUT_GENERAL,&zero,1,&all);interface(UI,true);final(w,UI);present(w);break;
    case MENU_:early(MENU);cc(cb,H(VkImage,UI),VK_IMAGE_LAYOUT_GENERAL,&zero,1,&all);interface(UI,true);final(w,UI);if(rnd(2))interface(w,false);present(w);break;
    case CLEARED:early(UI);cc(cb,H(VkImage,UI),VK_IMAGE_LAYOUT_GENERAL,&zero,1,&all);interface(UI,true);final(w,UI);present(w);break;
    case CLEAR_LOAD:early(UI);begin(RP_CLEAR1,UI,1);use(P_UI);draw(cb,3,1,0,0);end();final(w,UI);present(w);break;
    case CLEAR_ATT:{early(UI);begin(RP_LOAD1,UI,1);VkClearAttachment a={VK_IMAGE_ASPECT_COLOR_BIT,0,{.color=zero}};VkClearRect r={{{0,0},{1920,1080}},0,1};ca(cb,1,&a,1,&r);use(P_UI);draw(cb,3,1,0,0);end();final(w,UI);present(w);break;}
    case DIRECT:early(w);present(w);break;                             /* shown without the interface */
    case OVER:early(w);interface(w,rnd(2));present(w);break;           /* the interface straight over it */
    case COPY:early(MENU);ci(cb,H(VkImage,MENU),VK_IMAGE_LAYOUT_GENERAL,H(VkImage,TMP),VK_IMAGE_LAYOUT_GENERAL,1,NULL);final(w,TMP);present(w);break;
    case COMPUTE:early(MENU);tex(cb,MENU,VK_PIPELINE_BIND_POINT_COMPUTE,rnd(2));disp(cb,1,1,1);final(w,UI);present(w);break;
    case COMP_BEFORE:tex(cb,MENU,VK_PIPELINE_BIND_POINT_COMPUTE,frame&1);disp(cb,1,1,1);early(MENU);disp(cb,1,1,1);final(w,UI);present(w);break;   /* bound before the draw, read after it */
    case PART:{early(UI);begin(RP_LOAD1,UI,1);VkClearAttachment a={VK_IMAGE_ASPECT_COLOR_BIT,0,{.color=zero}};VkClearRect r={{{0,0},{100,1080}},0,1};ca(cb,1,&a,1,&r);end();final(w,UI);present(w);break;}
    case ODD:early(MENU);begin(RP_ODD,MENU,1);use(P_UI);draw(cb,3,1,0,0);end();final(w,MENU);present(w);break;                /* a pass of a kind not looked into */
    case MORE_DRAWS:begin(RP_LOAD1,w,1);use(P_EARLY);tex(cb,TMP,VK_PIPELINE_BIND_POINT_GRAPHICS,true);draw(cb,3,1,0,0);use(P_UI);drawi(cb,6,1,0,0,0);end();present(w);break;   /* its own pass goes on */
    case DYN:{early(w);VkRenderingAttachmentInfo a={.sType=VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,.imageView=H(VkImageView,0x100+w),.loadOp=VK_ATTACHMENT_LOAD_OP_LOAD,.storeOp=VK_ATTACHMENT_STORE_OP_STORE};
        VkRenderingInfo i={.sType=VK_STRUCTURE_TYPE_RENDERING_INFO,.renderArea={{0,0},{1920,1080}},.layerCount=1,.colorAttachmentCount=1,.pColorAttachments=&a};br(cb,&i);use(P_UI);draw(cb,3,1,0,0);er(cb);present(w);break;}
    }
    begin(RP_NONE,0,0);end();                                          /* a pass without targets */
    frame++;
}
static void setup(void){
    static uint32_t w[4096];VkShaderModule m;VkPipeline p;uint64_t f=0;
    for(uint64_t i=1;i<NIMG;i++)p111_put(&p111_views,0x100+i,i);
    GET(brp,vkCmdBeginRenderPass,f_brp);GET(erp,vkCmdEndRenderPass,f_erp);GET(br,vkCmdBeginRendering,f_br);GET(er,vkCmdEndRendering,f_er);GET(draw,vkCmdDraw,f_draw);GET(drawi,vkCmdDrawIndexed,f_drawi);GET(bpipe,vkCmdBindPipeline,f_pipe);
    GET(bsets,vkCmdBindDescriptorSets,f_sets);GET(push,vkCmdPushDescriptorSetKHR,f_push);GET(cc,vkCmdClearColorImage,f_cc);GET(ca,vkCmdClearAttachments,f_ca);GET(ci,vkCmdCopyImage,f_ci);GET(disp,vkCmdDispatch,f_disp);GET(bar,vkCmdPipelineBarrier,f_bar);
    GET(bcb,vkBeginCommandBuffer,f_bcb);GET(uds,vkUpdateDescriptorSets,f_uds);GET(ads,vkAllocateDescriptorSets,f_ads);GET(crp,vkCreateRenderPass,f_crp);GET(csm,vkCreateShaderModule,f_csm);GET(cgp,vkCreateGraphicsPipelines,f_cgp);GET(di,vkDestroyImage,f_di);
    rp_make(RP_LOAD1,1,VK_ATTACHMENT_LOAD_OP_LOAD);rp_make(RP_CLEAR1,1,VK_ATTACHMENT_LOAD_OP_CLEAR);rp_make(RP_LOADZ,2,VK_ATTACHMENT_LOAD_OP_LOAD);rp_make(RP_ODD,1,VK_ATTACHMENT_LOAD_OP_LOAD);rp_make(RP_NONE,0,VK_ATTACHMENT_LOAD_OP_LOAD);
    for(uint32_t k=P_EARLY;k<=P_UI;k++){
        VkPipelineColorBlendAttachmentState at={.colorWriteMask=15,.blendEnable=k==P_UI};VkPipelineColorBlendStateCreateInfo bl={.sType=VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,.attachmentCount=1,.pAttachments=&at};
        VkShaderModuleCreateInfo i={.sType=VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,.pCode=w};i.codeSize=4*module(w,k==P_EARLY?5:7,k==P_EARLY?2:3);next_h=k;CHECK(!csm(dev,&i,NULL,&m));
        VkPipelineShaderStageCreateInfo s={.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,.stage=VK_SHADER_STAGE_FRAGMENT_BIT,.module=m};VkGraphicsPipelineCreateInfo g={.sType=VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,.stageCount=1,.pStages=&s,.pColorBlendState=&bl};
        CHECK(!cgp(dev,VK_NULL_HANDLE,1,&g,NULL,&p));if(getenv("MC7_FC_UNREAD"))continue;
        CHECK(p111_get(&p141_pipes,k,&f)==(k!=P_UI)&&(k==P_UI||f==(k==P_EARLY?3u:2u)));}                /* (blended: not one that draws over everything) */
}
static void finish(void){out->early=early_draws;out->left=(uint32_t)p141.left;out->wrong=p141.wrong;out->off=atomic_load(&p141_off);CHECK(begins==ends);}
/* seed 0: play and menus alone, as counted on the phone. else: every way, for random stretches. */
static void run(uint64_t seed){
    pthread_t t;rng=seed*0x9e3779b97f4a7c15ull+1;sem_init(&go,0,0);sem_init(&done,0,0);setup();CHECK(!pthread_create(&t,NULL,presenter,NULL));
    for(uint32_t part=0;part<(seed?14u:6u);part++){
        const uint32_t way=seed?part&1?rnd(WAYS):rnd(CALM):part%2?PLAY:MENU_,n=seed?1+rnd(700):900;
        for(uint32_t k=0;k<n;k++){const uint64_t kept=rng;rng=mix(seed,frame)|1;one(way);rng=kept;}
        if(seed&&!rnd(4)){const uint32_t g=W0+rnd(5);di(dev,H(VkImage,g),NULL);}
    }
    if(!seed)CHECK(draws);
    stop=true;sem_post(&go);pthread_join(t,NULL);finish();
}
static struct log *child(uint64_t seed,const char *off){
    out=mmap(NULL,sizeof *out,PROT_READ|PROT_WRITE,MAP_SHARED|MAP_ANONYMOUS,-1,0);CHECK(out!=MAP_FAILED);fflush(stdout);
    const pid_t p=fork();CHECK(p>=0);if(!p){setenv("DM_TEMP","/tmp",1);if(off)setenv("MC7_FC_UNREAD",off,1);run(seed);fflush(stdout);_exit(0);}
    int st;CHECK(waitpid(p,&st,0)==p&&WIFEXITED(st)&&!WEXITSTATUS(st));return out;}
static uint32_t *load(const char *p,size_t *n){FILE *f=fopen(p,"rb");CHECK(f);fseek(f,0,SEEK_END);*n=(size_t)ftell(f)/4;rewind(f);uint32_t *w=malloc(*n*4);CHECK(fread(w,4,*n,f)==*n);fclose(f);return w;}
int main(int argc,char **argv){
    for(int i=1,k=0;i<argc;i++){static const uint32_t want[]={P141_EARLY|P141_FULL,P141_FULL,0};if(!strcmp(argv[i],"-")){CHECK(++k<3);continue;}
        size_t n;uint32_t *w=load(argv[i],&n);const uint32_t f=p141_module(w,n);if(f!=want[k]){printf("FAIL %s: %u, %u wanted\n",argv[i],f,want[k]);return 1;}free(w);}
    {static uint32_t w[4096];size_t n=module(w,5,2);CHECK(p141_module(w,n)==(P141_EARLY|P141_FULL)&&!p141_module(w,2900));CHECK(p141_module(w,module(w,7,3))==P141_FULL);CHECK(!p141_module(w,module(w,6,3))&&!p141_module(w,module(w,5,3)));}
    uint64_t seeds=argc>1?0:60,left=0,frames=0,diff=0,wrong=0,offs=0;
    for(uint64_t s=0;s<=seeds;s++){
        struct log *a=child(s,"0"),*b=child(s,NULL);
        CHECK(a->n==b->n&&!a->left&&a->early==b->early+b->left);
        uint64_t d=0,lastf=~0ull;for(uint32_t k=0;k<a->n;k++){CHECK(a->f[k]==b->f[k]);if(a->v[k]!=b->v[k]&&a->f[k]!=lastf){d++;lastf=a->f[k];}}
        /* a use found by the recorder's own commands costs that frame (and what of it is still on screen after); one by the presenter's, up to the next */
        if(!s&&(d||b->wrong||b->left<4000)){printf("FAIL play and menus: %llu frames differ, %u left out\n",(unsigned long long)d,b->left);return 1;}
        if(d>2u*b->wrong||b->wrong>=P141_WRONG+P141_IMGS||(b->wrong>=P141_WRONG)!=(b->off!=0)){printf("FAIL seed %llu: %llu frames differ, %u uses met too late, off %u\n",(unsigned long long)s,(unsigned long long)d,b->wrong,b->off);return 1;}
        left+=b->left;frames+=a->early;diff+=d;wrong+=b->wrong;offs+=b->off;munmap(a,sizeof *a);munmap(b,sizeof *b);
    }
    printf("P141 PASS: %llu pictures, %llu left out; %llu uses begun after a long time without, %llu old pictures in them; off in %llu runs\n",(unsigned long long)frames,(unsigned long long)left,(unsigned long long)wrong,(unsigned long long)diff,(unsigned long long)offs);
    return 0;
}
