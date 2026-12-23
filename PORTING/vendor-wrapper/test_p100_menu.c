/* SPDX-License-Identifier: GPL-3.0-or-later
 * P100 without a device: the mark in a module, the modules' and twins' tables, and which draws get the twin.
 * argv: a vertex shader, then the files for its marked, photo and room versions (for spirv-val). */
#include <assert.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <vulkan/vulkan_core.h>
static unsigned logs;
static void test_log(const char *f,...){va_list a;va_start(a,f);vprintf(f,a);va_end(a);puts("");logs++;}
#define LOGI(...) test_log(__VA_ARGS__)
static bool nx_compat_mode(void){return true;}
static PFN_vkVoidFunction vendor_device_proc(VkDevice d,const char *n){(void)d;(void)n;return NULL;}
#include "mc7_p1_host.h"
#include "mc7_p100_menu.h"
#define P(x) ((VkPipeline)(uintptr_t)(x))
#define M(x) ((VkShaderModule)(uintptr_t)(x))
#define C(x) ((VkCommandBuffer)(uintptr_t)(x))
static char trace[256];
static void add(const char *f,unsigned v){size_t n=strlen(trace);snprintf(trace+n,sizeof trace-n,f,v);}
static VKAPI_ATTR void VKAPI_CALL n_bind(VkCommandBuffer cb,VkPipelineBindPoint b,VkPipeline p){(void)cb;(void)b;add("b%u ",(unsigned)(uintptr_t)p);}
static VKAPI_ATTR void VKAPI_CALL n_draw(VkCommandBuffer cb,uint32_t a,uint32_t b,uint32_t c,uint32_t d){(void)cb;(void)b;(void)c;(void)d;add("d%u ",a);}
static VKAPI_ATTR void VKAPI_CALL n_drawi(VkCommandBuffer cb,uint32_t a,uint32_t b,uint32_t c,int32_t d,uint32_t e){(void)cb;(void)b;(void)c;(void)d;(void)e;add("i%u ",a);}
static VKAPI_ATTR void VKAPI_CALL n_destroy(VkDevice d,VkPipeline p,const VkAllocationCallbacks *a){(void)d;(void)a;add("x%u ",(unsigned)(uintptr_t)p);}
static void want(const char *w){if(strcmp(trace,w)){printf("FAIL: \"%s\", not \"%s\"\n",trace,w);exit(1);}trace[0]=0;}
static void save(const char *f,const uint32_t *w,size_t n){FILE *o=fopen(f,"wb");assert(o&&fwrite(w,4,n,o)==n);fclose(o);}
int main(int argc,char **argv){
    assert(argc==5);
    FILE *f=fopen(argv[1],"rb");assert(f);uint32_t w[8192];const size_t n=fread(w,4,8192,f);fclose(f);assert(n>5&&n<8192);
    size_t on=0,sn=0;int cls=0;
    assert(!p100_kind(w,n)&&!p100_mark(w,n,0,&on)&&!p100_mark(w,4,1,&on)&&!p100_kind(w,3));
    for(int k=1;k<=3;k++){
        uint32_t *o=p100_mark(w,n,k,&on);assert(o&&on==n+5&&o[3]==w[3]+1&&p100_kind(o,on)==k);
        uint32_t *s=mc7_bg_vs_ex(o,on,&sn,&cls,k==1?&mc7_p100_quad:&mc7_p100_mesh);assert(s&&cls==1&&p100_kind(s,sn)==k);
        size_t z=0;assert(!mc7_bg_vs_ex(o,on,&z,&cls,&mc7_bg_band_p69)&&!mc7_bg_vs(o,on,&z,&cls));   /* P62, P69: still not the 3D world */
        if(k==1){save(argv[2],o,on);save(argv[3],s,sn);}else save(argv[4],s,sn);
        free(o);free(s);
    }
    assert(p100_key_kind(P100_KEY_QUAD)==1&&p100_key_kind(P100_KEY_MESH)==2&&p100_key_kind(P100_KEY_MESH_DEPTH)==3&&!p100_key_kind(1));
    /* undecided until FC 27 and its camera plan are known */
    unsetenv("DM_TEMP");unsetenv("PN_BUILD_ID");unsetenv("DM_ASPECT_PLAN");assert(!p100_on());
    setenv("PN_BUILD_ID","464512b32a94dd3b6517a5b5d711d0d0",1);setenv("DM_ASPECT_PLAN",mc7_fc_camera_plan,1);
    const char *e=getenv("MC7_FC_MENU_FILL3");const bool off=e&&!strcmp(e,"0");
    assert(p100_on()==(off?0:1));
    /* modules */
    uint32_t *a=malloc(8);assert(a);a[0]=1;a[1]=2;p100_mod_put(M(16),P100_MESH,a,2);
    uint32_t *g=NULL;size_t gn=0;
    assert(p100_mod_get(M(16),&g,&gn)==P100_MESH&&gn==2&&g[1]==2&&!p100_mod_get(M(32),NULL,NULL));free(g);
    p100_mod_forget(M(32));p100_mod_forget(M(16));assert(!p100_mod_get(M(16),NULL,NULL)&&!atomic_load(&p100_nmod));
    /* draws */
    PFN_vkCmdBindPipeline bind=(PFN_vkCmdBindPipeline)p100_wrap("vkCmdBindPipeline",(PFN_vkVoidFunction)n_bind);
    PFN_vkCmdDraw draw=(PFN_vkCmdDraw)p100_wrap("vkCmdDraw",(PFN_vkVoidFunction)n_draw);
    PFN_vkCmdDrawIndexed drawi=(PFN_vkCmdDrawIndexed)p100_wrap("vkCmdDrawIndexed",(PFN_vkVoidFunction)n_drawi);
    PFN_vkDestroyPipeline destroy=(PFN_vkDestroyPipeline)p100_wrap("vkDestroyPipeline",(PFN_vkVoidFunction)n_destroy);
    assert(p100_wrap("vkCmdDispatch",(PFN_vkVoidFunction)n_draw)==(PFN_vkVoidFunction)n_draw&&!p100_wrap("vkCmdDraw",NULL));
    const VkPipelineBindPoint G=VK_PIPELINE_BIND_POINT_GRAPHICS;
    bind(C(1),G,P(7));draw(C(1),108,1,0,0);want("b7 d108 ");
    assert(p100_twin_put(P(7),P(70),P100_MESH)&&p100_twin_put(P(8),P(80),P100_MESH_DEPTH));
    bind(C(1),G,P(7));draw(C(1),108,1,0,0);drawi(C(1),108,1,0,0,0);want("b7 b70 d108 b7 b70 i108 b7 ");
    draw(C(1),5000,1,0,0);drawi(C(1),5000,1,0,0,0);want("d5000 i5000 ");              /* a player */
    draw(C(2),108,1,0,0);want("d108 ");                                                /* another command buffer */
    bind(C(1),VK_PIPELINE_BIND_POINT_COMPUTE,P(9));draw(C(1),6,1,0,0);want("b9 b70 d6 b7 ");
    bind(C(1),G,P(8));drawi(C(1),108,1,0,0,0);want("b8 b80 i108 b8 ");assert(atomic_load(&p100_armed)==1);
    bind(C(1),G,P(9));draw(C(1),108,1,0,0);want("b9 d108 ");assert(!atomic_load(&p100_armed));
    destroy(VK_NULL_HANDLE,P(7),NULL);destroy(VK_NULL_HANDLE,P(9),NULL);want("x70 x7 x9 ");
    bind(C(1),G,P(7));draw(C(1),108,1,0,0);want("b7 d108 ");
    unsigned kept=1;while(p100_twin_put(P(1000+kept),P(5),P100_MESH))kept++;assert(kept==P100_TWINS);
    printf("P100 mark, tables and draw choice PASS (%u lines logged)\n",logs);
    (void)mc7_uw_route;(void)mc7_uw_forget;(void)mc7_uw_remember;(void)mc7_uw_gate_module;(void)mc7_uw_vs;(void)mc7_uw_fs;(void)mc7_bg_note;(void)mc7_bg_classify;
    (void)mc7_bg69_put;(void)mc7_bg69_forget;(void)mc7_bg69_words;(void)mc7_b20_flat_fill;
    return 0;
}
