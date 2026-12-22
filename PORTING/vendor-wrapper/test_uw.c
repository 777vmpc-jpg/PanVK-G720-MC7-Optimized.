/* SPDX-License-Identifier: GPL-3.0-or-later
 * Test of mc7_uw.h's vertex pass (written for spirv-val):
 *   argv 1 -> 2  3D with vertex attributes: the squeeze, class 1
 *   argv 3       a full-screen pass without attributes: left as it is
 *   argv 4 -> 5  3D pulling vertices from a buffer (no attributes): class 1
 *   argv 6 -> 7  2D with attributes: class 2 when MC7_UW_UI=1, left as it is when 0
 *   argv 8 -> 9  a fragment shader taking NDC x from gl_FragCoord.x into a
 *                matrix (SSA form): that value times 1/k (SpecId 19780)
 * and (118.40.118) the classic render passes whose subpasses draw into
 * 16-bit depth (shadow maps, never squeezed), kept until destroyed.
 * Run with MC7_UW=1 and MC7_UW_UI=0 or 1. */
#include <assert.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <vulkan/vulkan_core.h>
#define LOGI(...) (printf(__VA_ARGS__),printf("\n"))
static bool nx_compat_mode(void){return true;}
static PFN_vkVoidFunction vendor_device_proc(VkDevice d,const char *n){(void)d;(void)n;return NULL;}
#include "mc7_p1_host.h"
#include "mc7_uw.h"
static uint32_t *load(const char *p,size_t *n){
    FILE *f=fopen(p,"rb");if(!f)return NULL;
    fseek(f,0,SEEK_END);long b=ftell(f);fseek(f,0,SEEK_SET);
    uint32_t *w=malloc((size_t)b);if(!w||fread(w,1,(size_t)b,f)!=(size_t)b){fclose(f);free(w);return NULL;}
    fclose(f);*n=(size_t)b/4;return w;
}
static uintptr_t next_rp=0x10000;
static unsigned destroyed;
static VKAPI_ATTR VkResult VKAPI_CALL fake_crp(VkDevice d,const VkRenderPassCreateInfo *ci,const VkAllocationCallbacks *a,VkRenderPass *rp){
    (void)d;(void)ci;(void)a;*rp=(VkRenderPass)(next_rp+=0x40);return VK_SUCCESS;}
static VKAPI_ATTR VkResult VKAPI_CALL fake_crp2(VkDevice d,const VkRenderPassCreateInfo2 *ci,const VkAllocationCallbacks *a,VkRenderPass *rp){
    (void)d;(void)ci;(void)a;*rp=(VkRenderPass)(next_rp+=0x40);return VK_SUCCESS;}
static VKAPI_ATTR void VKAPI_CALL fake_drp(VkDevice d,VkRenderPass rp,const VkAllocationCallbacks *a){(void)d;(void)rp;(void)a;destroyed++;}
static int render_passes(void){
    PFN_vkCreateRenderPass crp=(PFN_vkCreateRenderPass)mc7_uw_route("vkCreateRenderPass",(PFN_vkVoidFunction)fake_crp);
    PFN_vkCreateRenderPass2 crp2=(PFN_vkCreateRenderPass2)mc7_uw_route("vkCreateRenderPass2KHR",(PFN_vkVoidFunction)fake_crp2);
    PFN_vkDestroyRenderPass drp=(PFN_vkDestroyRenderPass)mc7_uw_route("vkDestroyRenderPass",(PFN_vkVoidFunction)fake_drp);
    if(crp==fake_crp||crp2==fake_crp2||drp==fake_drp){printf("render pass hooks not routed\n");return 1;}
    VkAttachmentDescription at[3]={{.format=VK_FORMAT_R8G8B8A8_UNORM},{.format=VK_FORMAT_D16_UNORM},{.format=VK_FORMAT_D24_UNORM_S8_UINT}};
    VkAttachmentReference c0={0,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL},d16={1,VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL},
        d24={2,VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL},none={VK_ATTACHMENT_UNUSED,VK_IMAGE_LAYOUT_UNDEFINED};
    VkSubpassDescription sp[4]={{.colorAttachmentCount=1,.pColorAttachments=&c0,.pDepthStencilAttachment=&d24},
        {.pDepthStencilAttachment=&d16},{.colorAttachmentCount=1,.pColorAttachments=&c0},{.pDepthStencilAttachment=&none}};
    VkRenderPassCreateInfo ci={.sType=VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO,.attachmentCount=3,.pAttachments=at,.subpassCount=4,.pSubpasses=sp};
    VkRenderPass mixed=VK_NULL_HANDLE,scene=VK_NULL_HANDLE,shadow2=VK_NULL_HANDLE;
    if(crp(NULL,&ci,NULL,&mixed)!=VK_SUCCESS)return 1;
    ci.subpassCount=1;   /* the scene alone: 24-bit depth */
    if(crp(NULL,&ci,NULL,&scene)!=VK_SUCCESS)return 1;
    VkAttachmentDescription2 at2={.sType=VK_STRUCTURE_TYPE_ATTACHMENT_DESCRIPTION_2,.format=VK_FORMAT_D16_UNORM_S8_UINT};
    VkAttachmentReference2 r2={.sType=VK_STRUCTURE_TYPE_ATTACHMENT_REFERENCE_2,.attachment=0,.layout=VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
    VkSubpassDescription2 sp2={.sType=VK_STRUCTURE_TYPE_SUBPASS_DESCRIPTION_2,.pDepthStencilAttachment=&r2};
    VkRenderPassCreateInfo2 ci2={.sType=VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO_2,.attachmentCount=1,.pAttachments=&at2,.subpassCount=1,.pSubpasses=&sp2};
    if(crp2(NULL,&ci2,NULL,&shadow2)!=VK_SUCCESS)return 1;
    bool ok=!mc7_uw_rp_d16(mixed,0)&&mc7_uw_rp_d16(mixed,1)&&!mc7_uw_rp_d16(mixed,2)&&!mc7_uw_rp_d16(mixed,3)&&
        !mc7_uw_rp_d16(scene,0)&&mc7_uw_rp_d16(shadow2,0)&&!mc7_uw_rp_d16(VK_NULL_HANDLE,0);
    /* many shadow passes, every other one destroyed: the rest still found */
    enum { N=2000 };
    static VkRenderPass many[N];
    ci.subpassCount=2;
    for(unsigned i=0;i<N;i++)if(crp(NULL,&ci,NULL,&many[i])!=VK_SUCCESS)return 1;
    for(unsigned i=0;i<N;i+=2)drp(NULL,many[i],NULL);
    for(unsigned i=0;i<N;i++)ok=ok&&mc7_uw_rp_d16(many[i],1)==(bool)(i&1u)&&!mc7_uw_rp_d16(many[i],0);
    drp(NULL,mixed,NULL);drp(NULL,shadow2,NULL);
    ok=ok&&!mc7_uw_rp_d16(mixed,1)&&!mc7_uw_rp_d16(shadow2,0)&&destroyed==N/2+2;
    for(unsigned i=1;i<N;i+=2)drp(NULL,many[i],NULL);
    ok=ok&&mc7_uw_rpn==0;
    printf("classic render passes: 16-bit depth subpasses kept until destroyed: %s\n",ok?"yes":"no");
    return ok?0:1;
}
/* the class the pass gives (0 = left as it is); the module written to out if any */
static int run(const char *in,const char *out){
    size_t n=0,on=0;uint32_t *w=load(in,&n);if(!w){printf("cannot read %s\n",in);exit(2);}
    int cls=0,trace=0;
    uint32_t *original=malloc(n*4);assert(original);memcpy(original,w,n*4);
    assert(!mc7_uw_vs(w,n,NULL,&trace)&&!memcmp(original,w,n*4));
    free(original);
    uint32_t *o=mc7_uw_vs(w,n,&on,&cls);
    assert(!trace||cls==1);
    if(o&&out){FILE *f=fopen(out,"wb");if(!f||fwrite(o,4,on,f)!=on)exit(2);fclose(f);}
    free(o);free(w);
    return o?cls:0;
}
static void *pair_replace(void *arg){
    VkPipeline pipe=(VkPipeline)arg;
    assert(mc7_uw_pair_take(pipe)==(VkPipeline)(uintptr_t)21);
    assert(mc7_uw_pair_put(pipe,(VkPipeline)(uintptr_t)22));
    return NULL;
}
static void automatic(void){
    assert(!mc7_uw_on()); /* title-less readiness */
    setenv("DM_TEMP","/t/0100000000010000",1);
    setenv("DM_BUILD_COMMIT","8d8214e74b60",1);
    assert(mc7_uw_on()&&mc7_uw_ui_on());
    float aspect=21.f/9.f;uint32_t bits;memcpy(&bits,&aspect,4);
    atomic_store(&mc7_uw_aspect_bits,bits);
    assert(fabsf(mc7_uw_k()-0.8f)<1e-6f);
    assert(mc7_uw_shape(1920,1080)&&mc7_uw_shape(1280,-720));
    assert(!mc7_uw_shape(256,1)&&!mc7_uw_shape(1024,1024)&&!mc7_uw_shape(2400,1080));
    VkPipeline pipe=(VkPipeline)(uintptr_t)11,other=(VkPipeline)(uintptr_t)12;
    assert(mc7_uw_pair_put(other,(VkPipeline)(uintptr_t)23));
    assert(!mc7_uw_twin(pipe));
    assert(mc7_uw_pair_put(pipe,(VkPipeline)(uintptr_t)21));
    assert(mc7_uw_twin(pipe)==(VkPipeline)(uintptr_t)21);
    pthread_t worker;
    assert(!pthread_create(&worker,NULL,pair_replace,(void *)pipe));
    assert(!pthread_join(worker,NULL));
    assert(mc7_uw_twin(pipe)==(VkPipeline)(uintptr_t)22);
    assert(mc7_uw_pair_take(pipe)&&!mc7_uw_twin(pipe));
    assert(mc7_uw_pair_take(other));
    assert(!render_passes());
    puts("automatic 20:9, viewport filters, handle reuse across threads PASS");
}
#include "test_fc160.h"
int main(int argc,char **argv){
    if(argc==2&&!strcmp(argv[1],"fc148")){
        assert(!mc7_uw_on()); /* readiness has no title */
        setenv("DM_TEMP","/data/files/0100C49025D3E000",1);
        setenv("DM_BUILD_COMMIT","b208b0cc8ca4",1);
        setenv("PN_BUILD_ID",MC7_FC_BUILD_655360,1);
        setenv("DM_VK_STRETCH","1",1);
        assert(mc7_display_enabled()&&!fc160_launch());
        assert(!mc7_uw_on()&&!fc160_active());
        assert(!strcmp(getenv("DM_VK_PICTURE_ASPECT"),"20:9"));
        assert(!strcmp(getenv("DM_VK_STRETCH"),"0"));
        PFN_vkVoidFunction original=(PFN_vkVoidFunction)forward_present;
        assert(mc7_uw_route("vkQueuePresentKHR",original)==original);
        assert(!getenv("DM_RES_SCALE"));
        puts("FC148 official 20:9, no heuristic squeeze or scale PASS");
        return 0;
    }
    if((argc==2||argc==6)&&!strcmp(argv[1],"fc160")){test_fc160(argc,argv);return 0;}
    /* Explicitly enable the legacy camera only in its own test cases.
     * The unmodified Witcher launch must inherit the app's settings. */
    if(argc!=2||strcmp(argv[1],"witcher"))assert(!setenv("MC7_AUTO_20_9","1",1));
    if(argc==6&&!strcmp(argv[1],"wide")){
        setenv("DM_TEMP","/t/01003D100E9C6000",1);
        setenv("DM_BUILD_COMMIT","8d8214e74b60",1);
        setenv("PN_BUILD_ID","4BC4A8A814FD46A4831B3AA8E689886B0104C339000000000000000000000000",1);
        setenv("DM_VK_STRETCH","1",1);
        setenv("MC7_UW_UI","1",1);
        assert(mc7_w5_witcher_defaults(getenv("DM_BUILD_COMMIT")));
        assert(mc7_uw_on()&&!mc7_uw_ui_on()&&fabsf(mc7_uw_k()-.8f)<1e-6f);
        assert(!strcmp(getenv("DM_VK_PICTURE_ASPECT"),"20:9"));
        assert(!strcmp(getenv("DM_VK_STRETCH"),"0")&&!getenv("DM_RES_SCALE"));
        assert(run(argv[2],NULL)==1&&run(argv[3],NULL)==0&&run(argv[4],NULL)==0);
        size_t n=0,on=0;unsigned cnt=0;uint32_t *w=load(argv[5],&n);
        assert(w&&!mc7_uw_fs(w,n,&on,&cnt)&&!cnt);free(w);
        puts("Witcher 4.04b projected 20:9, screen UV isolation PASS");return 0;
    }
    if(argc==2&&!strcmp(argv[1],"witcher")){
        setenv("DM_TEMP","/t/01003D100E9C6000",1);
        setenv("DM_BUILD_COMMIT","8d8214e74b60",1);
        setenv("DM_VK_STRETCH","1",1);
        setenv("MC7_UW","1",1);
        assert(mc7_w5_witcher_defaults(getenv("DM_BUILD_COMMIT")));
        assert(!mc7_uw_on()&&!mc7_uw_ui_on());
        assert(!getenv("DM_VK_PICTURE_ASPECT"));
        assert(!strcmp(getenv("DM_VK_STRETCH"),"1"));
        puts("Witcher application aspect and stretch retained without shader squeeze PASS");return 0;
    }
    if(argc==2&&!strcmp(argv[1],"auto")){automatic();return 0;}
    if(argc<10)return 2;
    const char *e=getenv("MC7_UW_UI");bool ui=e&&strcmp(e,"0")!=0;
    int a=run(argv[1],argv[2]),b=run(argv[3],NULL),c=run(argv[4],argv[5]),d=run(argv[6],argv[7]);
    printf("3D with attributes %d, full-screen %d, 3D pulled %d, 2D %d (2D layers %s)\n",a,b,c,d,ui?"on":"off");
    if(a!=1||b!=0||c!=1||d!=(ui?2:0)){printf("FAIL\n");return 1;}
    {size_t n=0,on=0;unsigned cnt=0;uint32_t *w=load(argv[8],&n);if(!w)return 2;
     uint32_t *o=mc7_uw_fs(w,n,&on,&cnt);
     printf("fragment shader: %u values taken back by 1/k\n",cnt);
     if(!o||cnt!=1){printf("FAIL\n");return 1;}
     FILE *f=fopen(argv[9],"wb");if(!f||fwrite(o,4,on,f)!=on)return 2;fclose(f);free(o);free(w);}
    if(render_passes()){printf("FAIL\n");return 1;}
    printf("PASS\n");
    (void)mc7_uw_route;(void)mc7_uw_forget;(void)mc7_uw_remember;(void)mc7_uw_gate_module;
    return 0;
}
