/* SPDX-License-Identifier: GPL-3.0-or-later
 * Test of mc7_fc_bg_fill.h (P62), written for spirv-val:
 *   argv 1 -> 2  3D with vertex attributes: left as it is
 *   argv 3 -> 4  a full-screen pass without attributes (constant w): class 3
 *   argv 5 -> 6  3D pulling vertices from a buffer: class 1
 *   argv 7 -> 8  2D with attributes: class 2
 *   argv 9 -> 10 2D with a plain BuiltIn Position variable (no gl_PerVertex): class 2
 * Each module P62 takes is also written with the P69 band (118.40.123) to
 * <out>.p69 (x stretched 1.29x: an OpFMul, no OpFNegate), and P69's switch
 * and its module registry are checked.
 * MC7_TEST_BG=on: the switch is undecided before the title is known (no
 * DM_TEMP, no build line), then on once FC 27's build line and its camera
 * plan are set. MC7_TEST_BG=off: another title (DM_TEMP set, no plan): off,
 * and every module left as it is. */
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
#include "mc7_fc_bg_fill.h"
static uint32_t *load(const char *p,size_t *n){
    FILE *f=fopen(p,"rb");if(!f)return NULL;
    fseek(f,0,SEEK_END);long b=ftell(f);fseek(f,0,SEEK_SET);
    uint32_t *w=malloc((size_t)b);if(!w||fread(w,1,(size_t)b,f)!=(size_t)b){fclose(f);free(w);return NULL;}
    fclose(f);*n=(size_t)b/4;return w;
}
static int run(const char *in,const char *out){
    size_t n=0,on=0;uint32_t *w=load(in,&n);if(!w){printf("cannot read %s\n",in);exit(2);}
    int cls=0;uint32_t *o=mc7_bg_on()>0?mc7_bg_vs(w,n,&on,&cls):NULL;
    /* Classification alone must return no generated words and preserve
     * the output-length sentinel. Compare against both emitted bands. */
    size_t untouched=123456;int only=0;
    uint32_t *discard=mc7_bg_vs_ex(w,n,&untouched,&only,NULL);
    if(discard||untouched!=123456||only!=mc7_bg_classify(w,n)||
       (mc7_bg_on()>0&&only!=(o?cls:0))){
        printf("FAIL: classification-only divergence (%s)\n",in);exit(1);
    }
    if(o){FILE *f=fopen(out,"wb");if(!f||fwrite(o,4,on,f)!=on)exit(2);fclose(f);}
    else{FILE *f=fopen(out,"wb");if(!f||fwrite(w,4,n,f)!=n)exit(2);fclose(f);}   /* as it was: spirv-val sees it too */
    /* P69: the same module with the wider band and the stretch */
    char p69[512];snprintf(p69,sizeof p69,"%s.p69",out);
    size_t pn=0;int pcls=0;uint32_t *po=o?mc7_bg_vs_ex(w,n,&pn,&pcls,&mc7_bg_band_p69):NULL;
    if(o&&(!po||pcls!=cls)){printf("FAIL: P69 band not taken where P62 was (%s)\n",in);exit(1);}
    {FILE *f=fopen(p69,"wb");if(!f||fwrite(po?po:w,4,po?pn:n,f)!=(po?pn:n))exit(2);fclose(f);}
    free(po);
    const bool took=o!=NULL;
    free(o);free(w);
    return took?cls:0;
}
/* P69's registry: kept per module, a copy handed out, forgotten */
static int registry(void){
    VkShaderModule a=(VkShaderModule)(uintptr_t)0x1000,b=(VkShaderModule)(uintptr_t)(0x1000+64*512);   /* the same bucket */
    uint32_t *wa=malloc(16),*wb=malloc(32);if(!wa||!wb)return 1;
    for(int i=0;i<4;i++)wa[i]=0xa0+i;
    for(int i=0;i<8;i++)wb[i]=0xb0+i;
    mc7_bg69_put(a,0x11,wa,4);mc7_bg69_put(b,0x22,wb,8);
    size_t n=0;uint64_t h=0;uint32_t *r=mc7_bg69_words(a,&n,&h);
    if(!r||n!=4||h!=0x11||r[3]!=0xa3){printf("FAIL: registry a\n");return 1;}
    free(r);
    r=mc7_bg69_words(b,&n,&h);
    if(!r||n!=8||h!=0x22||r[7]!=0xb7){printf("FAIL: registry b\n");return 1;}
    free(r);
    mc7_bg69_forget(a);
    if((r=mc7_bg69_words(a,&n,&h))){printf("FAIL: registry kept a forgotten module\n");free(r);return 1;}
    if(!(r=mc7_bg69_words(b,&n,&h))){printf("FAIL: registry lost b\n");return 1;}
    free(r);mc7_bg69_forget(b);
    if(mc7_bg69_total){printf("FAIL: registry total %zu\n",mc7_bg69_total);return 1;}
    printf("P69 registry: ok\n");
    return 0;
}
int main(int argc,char **argv){
    if(argc<11)return 2;
    VkGraphicsPipelineCreateInfo ci={.sType=VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    VkPipelineDepthStencilStateCreateInfo depth={.sType=VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    VkDynamicState states[]={VK_DYNAMIC_STATE_VIEWPORT,VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dyn={.sType=VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,.dynamicStateCount=2,.pDynamicStates=states};
    if(!mc7_b20_flat_fill(&ci)||mc7_b20_flat_fill(NULL))return 1;
    ci.pDepthStencilState=&depth;ci.pDynamicState=&dyn;
    if(!mc7_b20_flat_fill(&ci))return 1;
    depth.depthTestEnable=VK_TRUE;if(mc7_b20_flat_fill(&ci))return 1;depth.depthTestEnable=VK_FALSE;
    depth.depthWriteEnable=VK_TRUE;if(mc7_b20_flat_fill(&ci))return 1;depth.depthWriteEnable=VK_FALSE;
    depth.depthBoundsTestEnable=VK_TRUE;if(mc7_b20_flat_fill(&ci))return 1;depth.depthBoundsTestEnable=VK_FALSE;
    depth.stencilTestEnable=VK_TRUE;if(mc7_b20_flat_fill(&ci))return 1;depth.stencilTestEnable=VK_FALSE;
    const VkDynamicState unsafe[]={VK_DYNAMIC_STATE_DEPTH_TEST_ENABLE,VK_DYNAMIC_STATE_DEPTH_WRITE_ENABLE,VK_DYNAMIC_STATE_DEPTH_BOUNDS_TEST_ENABLE,VK_DYNAMIC_STATE_STENCIL_TEST_ENABLE};
    for(unsigned i=0;i<sizeof(unsafe)/sizeof(unsafe[0]);i++){states[1]=unsafe[i];if(mc7_b20_flat_fill(&ci))return 1;}
    dyn.pDynamicStates=NULL;if(mc7_b20_flat_fill(&ci))return 1;
    puts("B20: fixed/dynamic depth and stencil excluded from P69; flat viewport/scissor allowed PASS");
    uint32_t invalid[6]={0x07230203u,0x10000,0,2,0,0};
    if(mc7_bg_classify(NULL,0)||mc7_bg_classify(invalid,6)){
        puts("FAIL: invalid classification");return 1;
    }
    const char *m=getenv("MC7_TEST_BG");
    if(m&&(!strcmp(m,"hotfix")||!strcmp(m,"hotfix-iso")||!strcmp(m,"hotfix-on"))){
        /* B22: the hotfix takes the 114/B5 fill by default; the B20-r2
         * isolation (both fills off, explicit opt-in) only with
         * MC7_FC_FILL_ISOLATE=1. */
        const bool iso=strcmp(m,"hotfix")!=0;
        const bool enabled=!iso||!strcmp(m,"hotfix-on");
        setenv("DM_BUILD_COMMIT","b208b0cc8ca4",1);
        setenv("DM_TEMP","/t/0100C49025D3E000",1);
        setenv("PN_BUILD_ID","464512b32a94dd3b6517a5b5d711d0d0",1);
        setenv("DM_ASPECT_PLAN",mc7_fc_camera_plan,1);
        unsetenv("MC7_FC_BG_FILL");unsetenv("MC7_FC_MENU_FILL2");unsetenv("MC7_FC_FILL_ISOLATE");
        if(iso)setenv("MC7_FC_FILL_ISOLATE","1",1);
        if(iso&&enabled)setenv("MC7_FC_BG_FILL","1",1);
        if(mc7_b19_menu_variant_only("b208b0cc8ca4")!=iso){puts("FAIL: B22 isolation switch");return 1;}
        if(!mc7_fc_camera_plan_active()||mc7_bg_on()!=(int)enabled||
           mc7_bg69_on()!=(int)enabled||
           strcmp(getenv("DM_ASPECT_PLAN"),mc7_fc_camera_plan)){
            puts("FAIL: hotfix fill isolation");return 1;
        }
        if(!enabled){
            for(int k=1;k<11;k+=2)if(run(argv[k],argv[k+1]))return 1;
        }
        printf("B22 hotfix fill %s: P62/P69 %s, native camera unchanged PASS\n",m,enabled?"on":"off");
        return 0;
    }
    const bool want=!m||strcmp(m,"off")!=0;
    unsetenv("PN_BUILD_ID");unsetenv("DM_ASPECT_PLAN");
    if(want){
        unsetenv("DM_TEMP");
        if(mc7_bg_on()!=0){printf("FAIL: on before the title is known\n");return 1;}
        if(mc7_bg69_on()!=0){printf("FAIL: P69 on before the title is known\n");return 1;}
        setenv("PN_BUILD_ID","464512b32a94dd3b6517a5b5d711d0d0",1);
        if(mc7_bg_on()!=0){printf("FAIL: on without the camera plan\n");return 1;}
        if(mc7_bg69_on()!=0){printf("FAIL: P69 on without the camera plan\n");return 1;}
        setenv("DM_ASPECT_PLAN",mc7_fc_camera_plan,1);
        const char *e=getenv("MC7_FC_BG_FILL");const bool off=e&&!strcmp(e,"0");
        if(mc7_bg_on()!=(off?0:1)){printf("FAIL: not decided once FC 27 and its plan are known\n");return 1;}
        const char *e2=getenv("MC7_FC_MENU_FILL2");const bool off2=off||(e2&&!strcmp(e2,"0"));
        if(mc7_bg69_on()!=(off2?0:1)){printf("FAIL: P69 not as P62 and MC7_FC_MENU_FILL2 say\n");return 1;}
        if(off){printf("PASS (MC7_FC_BG_FILL=0: off)\n");return 0;}
        if(registry())return 1;
    } else {
        setenv("DM_TEMP","/t/010035F022078000",1);
        if(mc7_bg_on()!=0){printf("FAIL: on for another title\n");return 1;}
        setenv("PN_BUILD_ID","464512b32a94dd3b6517a5b5d711d0d0",1);setenv("DM_ASPECT_PLAN",mc7_fc_camera_plan,1);
        if(mc7_bg_on()!=0){printf("FAIL: the decision for another title changed\n");return 1;}
        if(mc7_bg69_on()!=0){printf("FAIL: P69 on for another title\n");return 1;}
    }
    int a=run(argv[1],argv[2]),b=run(argv[3],argv[4]),c=run(argv[5],argv[6]),d=run(argv[7],argv[8]),e=run(argv[9],argv[10]);
    printf("3D with attributes %d, full-screen %d, 3D pulled %d, 2D %d, 2D plain position %d\n",a,b,c,d,e);
    if(want?(a!=0||b!=3||c!=1||d!=2||e!=2):(a||b||c||d||e)){printf("FAIL\n");return 1;}
    printf("PASS: classification-only equals generated P62/P69 eligibility; no output emitted\n");
    (void)mc7_uw_route;(void)mc7_uw_forget;(void)mc7_uw_remember;(void)mc7_uw_gate_module;(void)mc7_uw_vs;(void)mc7_uw_fs;(void)mc7_bg_note;
    return 0;
}
