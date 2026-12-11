/* SPDX-License-Identifier: GPL-3.0-or-later
 * Test of mc7_fc_bg_fill.h (P62), written for spirv-val:
 *   argv 1 -> 2  3D with vertex attributes: left as it is
 *   argv 3 -> 4  a full-screen pass without attributes (constant w): class 3
 *   argv 5 -> 6  3D pulling vertices from a buffer: class 1
 *   argv 7 -> 8  2D with attributes: class 2
 *   argv 9 -> 10 2D with a plain BuiltIn Position variable (no gl_PerVertex): class 2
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
    if(o){FILE *f=fopen(out,"wb");if(!f||fwrite(o,4,on,f)!=on)exit(2);fclose(f);}
    else{FILE *f=fopen(out,"wb");if(!f||fwrite(w,4,n,f)!=n)exit(2);fclose(f);}   /* as it was: spirv-val sees it too */
    free(o);free(w);
    return o?cls:0;
}
int main(int argc,char **argv){
    if(argc<11)return 2;
    const char *m=getenv("MC7_TEST_BG");
    const bool newhost=m&&!strcmp(m,"newhost");
    const bool want=!newhost&&(!m||strcmp(m,"off")!=0);
    unsetenv("PN_BUILD_ID");unsetenv("DM_ASPECT_PLAN");
    if(newhost){
        /* 118.40.116: FC 27 on the updated host (24f42e1b109d): the 20:9 fill
         * is 0.1.11-only, so it stays off and every module is left as it is. */
        setenv("DM_TEMP","/t/0100C49025D3E000",1);
        setenv("PN_BUILD_ID","464512b32a94dd3b6517a5b5d711d0d0",1);
        setenv("DM_ASPECT_PLAN",mc7_fc_camera_plan,1);
        setenv("DM_BUILD_COMMIT","24f42e1b109d",1);
        if(mc7_bg_on()!=0){printf("FAIL: on for the updated host (fill is 0.1.11-only)\n");return 1;}
    } else if(want){
        setenv("DM_BUILD_COMMIT","663e598b3c93",1);   /* 0.1.11: the fill applies */
        unsetenv("DM_TEMP");
        if(mc7_bg_on()!=0){printf("FAIL: on before the title is known\n");return 1;}
        setenv("PN_BUILD_ID","464512b32a94dd3b6517a5b5d711d0d0",1);
        if(mc7_bg_on()!=0){printf("FAIL: on without the camera plan\n");return 1;}
        setenv("DM_ASPECT_PLAN",mc7_fc_camera_plan,1);
        const char *e=getenv("MC7_FC_BG_FILL");const bool off=e&&!strcmp(e,"0");
        if(mc7_bg_on()!=(off?0:1)){printf("FAIL: not decided once FC 27 and its plan are known\n");return 1;}
        if(off){printf("PASS (MC7_FC_BG_FILL=0: off)\n");return 0;}
    } else {
        setenv("DM_BUILD_COMMIT","663e598b3c93",1);
        setenv("DM_TEMP","/t/010035F022078000",1);
        if(mc7_bg_on()!=0){printf("FAIL: on for another title\n");return 1;}
        setenv("PN_BUILD_ID","464512b32a94dd3b6517a5b5d711d0d0",1);setenv("DM_ASPECT_PLAN",mc7_fc_camera_plan,1);
        if(mc7_bg_on()!=0){printf("FAIL: the decision for another title changed\n");return 1;}
    }
    int a=run(argv[1],argv[2]),b=run(argv[3],argv[4]),c=run(argv[5],argv[6]),d=run(argv[7],argv[8]),e=run(argv[9],argv[10]);
    printf("3D with attributes %d, full-screen %d, 3D pulled %d, 2D %d, 2D plain position %d\n",a,b,c,d,e);
    if(want?(a!=0||b!=3||c!=1||d!=2||e!=2):(a||b||c||d||e)){printf("FAIL\n");return 1;}
    printf("PASS\n");
    (void)mc7_uw_route;(void)mc7_uw_forget;(void)mc7_uw_remember;(void)mc7_uw_gate_module;(void)mc7_uw_vs;(void)mc7_uw_fs;(void)mc7_bg_note;
    return 0;
}
