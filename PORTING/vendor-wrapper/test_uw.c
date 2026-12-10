/* SPDX-License-Identifier: GPL-3.0-or-later
 * Test of mc7_uw.h's vertex pass (written for spirv-val):
 *   argv 1 -> 2  3D with vertex attributes: the squeeze, class 1
 *   argv 3       a full-screen pass without attributes: left as it is
 *   argv 4 -> 5  3D pulling vertices from a buffer (no attributes): class 1
 *   argv 6 -> 7  2D with attributes: class 2 when MC7_UW_UI=1, left as it is when 0
 *   argv 8 -> 9  a fragment shader taking NDC x from gl_FragCoord.x into a
 *                matrix (SSA form): that value times 1/k (SpecId 19780)
 * Run with MC7_UW=1 and MC7_UW_UI=0 or 1, or MC7_TEST_FILL=1 (P61: 2D always,
 * a projected shader widened only where w = 1). */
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
/* the class the pass gives (0 = left as it is); the module written to out if any */
static int run(const char *in,const char *out){
    size_t n=0,on=0;uint32_t *w=load(in,&n);if(!w){printf("cannot read %s\n",in);exit(2);}
    int cls=0;uint32_t *o=mc7_uw_vs(w,n,&on,&cls);
    if(o&&out){FILE *f=fopen(out,"wb");if(!f||fwrite(o,4,on,f)!=on)exit(2);fclose(f);}
    free(o);free(w);
    return o?cls:0;
}
int main(int argc,char **argv){
    if(argc<10)return 2;
    /* MC7_TEST_FILL=1: the P61 menu fill (FC 27 with its native camera plan) */
    if(getenv("MC7_TEST_FILL")&&!strcmp(getenv("MC7_TEST_FILL"),"1")){
        setenv("PN_BUILD_ID","464512b32a94dd3b6517a5b5d711d0d0",1);
        setenv("DM_ASPECT_PLAN",mc7_fc_camera_plan,1);setenv("DM_VK_PICTURE_ASPECT","20:9",1);
        if(mc7_uw_fill_on()<=0||mc7_uw_on()>0){printf("FAIL: fill mode not selected\n");return 1;}
        printf("fill mode, k %.4f\n",mc7_uw_k());
        if(mc7_uw_k()<1.24f||mc7_uw_k()>1.26f){printf("FAIL\n");return 1;}
    }
    const char *e=getenv("MC7_UW_UI");bool ui=(e&&strcmp(e,"0")!=0)||mc7_uw_fill_on()>0;
    int a=run(argv[1],argv[2]),b=run(argv[3],NULL),c=run(argv[4],argv[5]),d=run(argv[6],argv[7]);
    printf("3D with attributes %d, full-screen %d, 3D pulled %d, 2D %d (2D layers %s)\n",a,b,c,d,ui?"on":"off");
    if(a!=1||b!=0||c!=1||d!=(ui?2:0)){printf("FAIL\n");return 1;}
    {size_t n=0,on=0;unsigned cnt=0;uint32_t *w=load(argv[8],&n);if(!w)return 2;
     uint32_t *o=mc7_uw_fs(w,n,&on,&cnt);
     printf("fragment shader: %u values taken back by 1/k\n",cnt);
     if(!o||cnt!=1){printf("FAIL\n");return 1;}
     FILE *f=fopen(argv[9],"wb");if(!f||fwrite(o,4,on,f)!=on)return 2;fclose(f);free(o);free(w);}
    printf("PASS\n");
    (void)mc7_uw_route;(void)mc7_uw_forget;(void)mc7_uw_remember;(void)mc7_uw_gate_module;
    return 0;
}
