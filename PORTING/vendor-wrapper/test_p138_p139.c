/* SPDX-License-Identifier: GPL-3.0-or-later
 * P138 and P139 (118.40.207). argv: pixel.spv out.spv [more modules]. The texture reads lose the test in front, the light's stays, other stages and broken modules are left
 * as they are; out.spv goes to spirv-val. P139: three pictures counted, each draw of a wide pass once, the host's own queries never disturbed, the sums right, then nothing. */
#define _GNU_SOURCE
#include <assert.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vulkan/vulkan.h>
static char lines[64][256];static unsigned nl;
#define LOGI(...) ((void)(snprintf(lines[nl%64],256,__VA_ARGS__),nl++))
static bool p1_title(const char *t){(void)t;return true;}
struct mc7_dd_pipe{VkPipeline p;uint64_t v,f;int fmt,depth,dual;};
static struct mc7_dd_pipe mc7_dd_find(VkPipeline p){return (struct mc7_dd_pipe){p,7,(uint64_t)(uintptr_t)p&~1ull,0,0,0};}   /* pipelines 10 and 11 share a pixel shader */
#include "mc7_p138_coords.h"
#include "mc7_p139_costs.h"
static uint32_t *load(const char *p,size_t *n){FILE *f=fopen(p,"rb");assert(f);fseek(f,0,SEEK_END);*n=(size_t)ftell(f)/4;rewind(f);uint32_t *w=malloc(*n*4);assert(w&&fread(w,4,*n,f)==*n);fclose(f);return w;}
static unsigned count(const uint32_t *w,size_t n,uint32_t op){unsigned k=0;for(size_t i=5;i<n;i+=w[i]>>16)k+=(w[i]&65535u)==op;return k;}
static void coords(int c,char **v){
    size_t n;unsigned r;uint32_t *w=load(v[1],&n),*was=malloc(n*4),*o;memcpy(was,w,n*4);
    o=p138_coords(w,n,&r);assert(o&&r==3&&!memcmp(w,was,n*4));      /* the read whose place is put together from two tested numbers stays */
    unsigned diff=0;for(size_t i=0;i<n;i++)diff+=o[i]!=w[i];
    assert(diff==3&&count(o,n,P138_SELECT)==count(w,n,P138_SELECT));
    FILE *f=fopen(v[2],"wb");assert(f&&fwrite(o,4,n,f)==n);fclose(f);
    unsigned again;uint32_t *b=p138_coords(o,n,&again);assert(!b&&!again);free(o);
    for(size_t i=5;i<n;i+=w[i]>>16)if((w[i]&65535u)==P138_ENTRY){w[i+1]=5;o=p138_coords(w,n,&r);assert(!o&&!r);w[i+1]=4;}
    for(size_t k=0;k<n;k++){uint32_t *s=malloc(k?k*4:4);memcpy(s,w,k*4);free(p138_coords(s,k,&r));free(s);}   /* cut short anywhere: never outside it */
    srand(1);for(int t=0;t<20000;t++){memcpy(was,w,n*4);for(int j=0;j<4;j++)was[5+(size_t)rand()%(n-5)]=(uint32_t)rand();free(p138_coords(was,n,&r));}
    assert(!p138_coords(NULL,9,&r)&&!p138_coords(w,3,&r));free(w);free(was);
    for(int i=3;i<c;i++){w=load(v[i],&n);o=p138_coords(w,n,&r);assert(!o&&!r);free(w);}
}
static unsigned begun,ended,draws,resets,pools,gone,gets;static int ready=1;static uint32_t open_q=~0u;static uint64_t vals[P139_Q];
static VKAPI_ATTR void VKAPI_CALL f_bq(VkCommandBuffer cb,VkQueryPool p,uint32_t q,VkQueryControlFlags f){(void)cb;(void)p;(void)f;assert(open_q==~0u);open_q=q;begun++;}
static VKAPI_ATTR void VKAPI_CALL f_eq(VkCommandBuffer cb,VkQueryPool p,uint32_t q){(void)cb;(void)p;assert(open_q==q);open_q=~0u;ended++;}
static VKAPI_ATTR void VKAPI_CALL f_draw(VkCommandBuffer cb,uint32_t a,uint32_t b,uint32_t c,uint32_t d){(void)cb;(void)b;(void)c;(void)d;draws++;if(open_q<P139_Q)vals[open_q]=a;}
static VKAPI_ATTR void VKAPI_CALL f_drawi(VkCommandBuffer cb,uint32_t a,uint32_t b,uint32_t c,int32_t e,uint32_t d){(void)e;f_draw(cb,a,b,c,d);}
static VKAPI_ATTR void VKAPI_CALL f_drawn(VkCommandBuffer cb,VkBuffer b,VkDeviceSize o,uint32_t a,uint32_t s){(void)b;(void)o;f_draw(cb,a,0,s,0);}
static VKAPI_ATTR VkResult VKAPI_CALL f_create(VkDevice d,const VkQueryPoolCreateInfo *c,const VkAllocationCallbacks *a,VkQueryPool *p){(void)d;(void)a;assert(c->queryType==VK_QUERY_TYPE_OCCLUSION&&c->queryCount==P139_Q);*p=(VkQueryPool)(uintptr_t)5;pools++;return VK_SUCCESS;}
static VKAPI_ATTR void VKAPI_CALL f_destroy(VkDevice d,VkQueryPool p,const VkAllocationCallbacks *a){(void)d;(void)a;assert(p==(VkQueryPool)(uintptr_t)5);gone++;}
static VKAPI_ATTR void VKAPI_CALL f_reset(VkDevice d,VkQueryPool p,uint32_t a,uint32_t n){(void)d;(void)p;assert(!a&&n==P139_Q&&open_q==~0u);resets++;}
static VKAPI_ATTR VkResult VKAPI_CALL f_get(VkDevice d,VkQueryPool p,uint32_t a,uint32_t n,size_t s,void *o,VkDeviceSize st,VkQueryResultFlags f){(void)d;(void)p;assert(!a&&s==n*8u&&st==8&&f==VK_QUERY_RESULT_64_BIT);gets++;if(!ready)return VK_NOT_READY;memcpy(o,vals,s);return VK_SUCCESS;}
static VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL f_gdpa(VkDevice d,const char *n){(void)d;
    return !strcmp(n,"vkCreateQueryPool")?(PFN_vkVoidFunction)f_create:!strcmp(n,"vkResetQueryPool")?(PFN_vkVoidFunction)f_reset:!strcmp(n,"vkGetQueryPoolResults")?(PFN_vkVoidFunction)f_get:!strcmp(n,"vkDestroyQueryPool")?(PFN_vkVoidFunction)f_destroy:NULL;}
static void costs(void){
    setenv("DM_TEMP","x",1);const VkDevice dev=(VkDevice)(uintptr_t)16;
#define W(N,F) (PFN_##N)p139_wrap(dev,f_gdpa,#N,(PFN_vkVoidFunction)F)
    PFN_vkCmdDraw draw=W(vkCmdDraw,f_draw);PFN_vkCmdDrawIndexed drawi=W(vkCmdDrawIndexed,f_drawi);PFN_vkCmdDrawIndirect drawn=W(vkCmdDrawIndirect,f_drawn);PFN_vkCmdDrawIndexedIndirect drawin=W(vkCmdDrawIndexedIndirect,f_drawn);
    PFN_vkCmdEndQuery eq=W(vkCmdEndQuery,f_eq);PFN_vkCmdBeginQuery bq=W(vkCmdBeginQuery,f_bq);
    assert(draw==p139_draw&&W(vkCmdDraw,f_draw)==p139_draw&&bq==p139_begin_query&&p139_wrap(dev,f_gdpa,"vkCmdDispatch",(PFN_vkVoidFunction)f_draw)==(PFN_vkVoidFunction)f_draw&&!p139_wrap(dev,f_gdpa,"vkCmdDraw",NULL));
    unsigned made=0,counted=0;
    for(unsigned pic=0;pic<4000;pic++){
        p139_picture(pic>=100,pic*33ull);const bool now=p139_me.mine;counted+=now;
        const unsigned before=begun;
        p139_pass(256);p139_me.pipe=(VkPipeline)(uintptr_t)20;draw(NULL,9,1,0,0);made++;
        p139_pass(1920);draw(NULL,100,1,0,0);p139_me.pipe=(VkPipeline)(uintptr_t)10;drawi(NULL,1000,1,0,0,0);p139_me.pipe=(VkPipeline)(uintptr_t)11;drawn(NULL,VK_NULL_HANDLE,0,2000,0);made+=3;
        bq(NULL,VK_NULL_HANDLE,P139_Q+1,0);drawin(NULL,VK_NULL_HANDLE,0,5,0);made++;eq(NULL,VK_NULL_HANDLE,P139_Q+1);
        assert(begun-before==(now?4u:1u)&&begun==ended&&open_q==~0u&&draws==made);
        ready=pic%7>3;
    }
    assert(counted==3&&resets==3&&pools==1&&gone==1&&gets>=3&&p139.shots==3&&!p139.pool);
    unsigned heads=0;for(unsigned i=0;i<nl;i++){heads+=strstr(lines[i],"P139 a scene")!=NULL;if(strstr(lines[i],"P139 a scene"))assert(strstr(lines[i],"3 draws, 1 not counted")&&strstr(lines[i+1],"0.001 in pass 2: 2 draws, fs 000000000000000a vs 0000000000000007")&&strstr(lines[i+2],"1 draws, fs 0000000000000014"));}
    assert(heads==3&&nl==9);
    const unsigned g=gets;for(unsigned pic=0;pic<1000;pic++)p139_picture(true,(5000+pic)*33ull);
    assert(gets==g&&resets==3&&pools==1);
    /* more draws than places: the rest are drawn, not counted; a second device gets nothing */
    memset(&p139,0,sizeof p139);p139.dev=dev;p139.create=f_create;p139.reset=f_reset;p139.get=f_get;p139.destroy=f_destroy;
    for(unsigned pic=0;pic<P139_STEADY;pic++)p139_picture(true,50000);
    assert(p139_me.mine);p139_pass(1920);
    for(unsigned i=0;i<P139_Q+50;i++)draw(NULL,1,1,0,0);
    assert(p139.n==P139_Q&&p139.missed==50&&begun==ended);
    p139_wrap((VkDevice)(uintptr_t)32,f_gdpa,"vkCmdBeginQuery",(PFN_vkVoidFunction)f_bq);assert(p139.dead);
}
int main(int c,char **v){assert(c>2);coords(c,v);puts("P138 PASS");costs();puts("P139 PASS");return 0;}
