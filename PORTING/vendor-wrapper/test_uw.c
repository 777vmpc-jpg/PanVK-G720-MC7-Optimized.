/* SPDX-License-Identifier: GPL-3.0-or-later
 * Test of mc7_uw.h's vertex pass (written for spirv-val):
 *   argv 1 -> 2  3D with vertex attributes: the squeeze, class 1
 *   argv 3       a full-screen pass without attributes: 2D (class 2) when
 *                MC7_UW_UI=1 (its vertices on the edges stay), else left alone
 *   argv 4 -> 5  3D pulling vertices from a buffer (no attributes): class 1
 *   argv 6 -> 7  2D with attributes: class 2 when MC7_UW_UI=1, left as it is when 0
 *   argv 8 -> 9  a fragment shader taking NDC x from gl_FragCoord.x into a
 *                matrix (SSA form): that value times 1/k (SpecId 19780)
 * Run with MC7_UW=1 and MC7_UW_UI=0 or 1. */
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
#include "mc7_shadow_trace.h"
static uint32_t *load(const char *p,size_t *n){
    FILE *f=fopen(p,"rb");if(!f)return NULL;
    fseek(f,0,SEEK_END);long b=ftell(f);fseek(f,0,SEEK_SET);
    uint32_t *w=malloc((size_t)b);if(!w||fread(w,1,(size_t)b,f)!=(size_t)b){fclose(f);free(w);return NULL;}
    fclose(f);*n=(size_t)b/4;return w;
}
/* the class the pass gives (0 = left as it is); the module written to out if any */
static int run(const char *in,const char *out){
    size_t n=0,on=0;uint32_t *w=load(in,&n);if(!w){printf("cannot read %s\n",in);exit(2);}
    int cls=0;uint32_t *o=mc7_uw_vs(w,n,&on,&cls,false);
    if(o&&out){FILE *f=fopen(out,"wb");if(!f||fwrite(o,4,on,f)!=on)exit(2);fclose(f);}
    free(o);free(w);
    return o?cls:0;
}
int main(int argc,char **argv){
    if(argc==2&&!strcmp(argv[1],"--policy")){
        const char *e=getenv("MC7_UW");
        bool expected=e?strcmp(e,"0")!=0:(p1_title("/010035F022078000")||p1_title("/0100C49025D3E000"));
        const char *d=getenv("MC7_FC_DUAL2");
        bool dual=d?strcmp(d,"0")!=0:p1_title("/0100C49025D3E000");
        if((mc7_uw_on()>0)!=expected||(mc7_dual_on()>0)!=dual)return 1;
        if(!expected&&mc7_uw_ui_on()>0)return 1;
        if(!mc7_fc_crowd_pair(0xe38404aa6d2bcaa9ull,0x0e09992859d1573cull)||mc7_fc_crowd_pair(1,0x0e09992859d1573cull)||mc7_fc_crowd_pair(0xe38404aa6d2bcaa9ull,0))return 1;
        VkPipelineColorBlendAttachmentState ca={.blendEnable=VK_TRUE,.srcColorBlendFactor=VK_BLEND_FACTOR_ONE,.dstColorBlendFactor=VK_BLEND_FACTOR_ONE,.colorBlendOp=VK_BLEND_OP_ADD,.srcAlphaBlendFactor=VK_BLEND_FACTOR_ONE,.dstAlphaBlendFactor=VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,.alphaBlendOp=VK_BLEND_OP_ADD};
        if(!mc7_fc_crowd_blend(&ca))return 1;
        ca.dstColorBlendFactor=VK_BLEND_FACTOR_ONE_MINUS_SRC1_COLOR;if(mc7_fc_crowd_blend(&ca))return 1;
        VkFormat fmt=VK_FORMAT_B10G11R11_UFLOAT_PACK32;
        VkPipelineRenderingCreateInfo cr={.colorAttachmentCount=1,.pColorAttachmentFormats=&fmt,.depthAttachmentFormat=VK_FORMAT_D32_SFLOAT};
        if(!mc7_fc_crowd_format(&cr))return 1;
        cr.depthAttachmentFormat=VK_FORMAT_D16_UNORM;if(mc7_fc_crowd_format(&cr))return 1;
        if(mc7_uw_keep_any_edge(1,false,true)||!mc7_uw_keep_any_edge(2,false,true)||!mc7_uw_keep_any_edge(1,false,false))return 1;
        if(mc7_uw_fc_ndc_id(0x5eaf3662815ee289ull)!=974||mc7_uw_fc_ndc_id(0)!=0)return 1;
        if(expected&&!getenv("MC7_UW_UI")&&mc7_uw_ui_on()>0)return 1;
        if(!mc7_uw_native_overlay(4,true,false,false,true)||mc7_uw_native_overlay(4,true,true,true,true)||mc7_uw_native_overlay(1,true,false,false,true))return 1;
        VkPipelineRenderingCreateInfo ri={.depthAttachmentFormat=VK_FORMAT_D32_SFLOAT};
        VkPipelineRasterizationStateCreateInfo rs={.depthBiasEnable=VK_TRUE};
        if(!mc7_uw_shadow_target(&ri,&rs))return 1;
        rs.depthBiasEnable=VK_FALSE;if(mc7_uw_shadow_target(&ri,&rs))return 1;
        ri.depthAttachmentFormat=VK_FORMAT_D16_UNORM;
        if(mc7_uw_shadow_reconstruct(0x5eaf3662815ee289ull,3,true,&ri))return 1;
        ri.colorAttachmentCount=1;ri.pColorAttachmentFormats=&fmt;
        if(!mc7_uw_shadow_target(&ri,&rs)||!mc7_uw_shadow_reconstruct(0x5eaf3662815ee289ull,3,true,&ri))return 1;
        if(mc7_uw_shadow_reconstruct(0x5eaf3662815ee289ull,5,true,&ri)||mc7_uw_shadow_reconstruct(1,3,true,&ri)||mc7_uw_shadow_reconstruct(0x5eaf3662815ee289ull,3,false,&ri))return 1;
        ri.pColorAttachmentFormats=NULL;if(mc7_uw_shadow_reconstruct(0x5eaf3662815ee289ull,3,true,&ri))return 1;
        if(mc7_uw_fc_uv_target(0x95a95d7d12b39ec4ull).mul!=6555||mc7_uw_fc_uv_target(0).mul!=0)return 1;
        /* UV samples and inverse-NDC reconstruction have different semantics. */
        if(fabsf(mc7_uw_fragment_factor(MC7_UW_CLASS_CAMERA_UV,0.8f)-0.8f)>1e-6f||
           fabsf(mc7_uw_fragment_factor(3,0.8f)-1.25f)>1e-6f||
           fabsf(mc7_uw_fragment_factor(MC7_UW_CLASS_CAMERA_UV,1.0f)-1.0f)>1e-6f)return 1;
        float u=0.75f,factor=mc7_uw_fragment_factor(MC7_UW_CLASS_CAMERA_UV,0.8f);
        if(fabsf(u+(u-0.5f)*(factor-1.0f)-0.70f)>1e-6f)return 1;
        const char *uvenv=getenv("MC7_UW_SHADOW_UV");
        if(mc7_uw_fc_uv_on()!=(uvenv&&strcmp(uvenv,"1")==0))return 1;
        if(mc7_st_binding(0x95a95d7d12b39ec4ull)!=265||mc7_st_binding(1)!=0)return 1;
        (void)mc7_st_route;
        const char *maskenv=getenv("MC7_UW_SHADOW_MASK");
        if(mc7_uw_mask_on()!=(!maskenv||strcmp(maskenv,"0")!=0))return 1;
        VkFormat maskfmt=VK_FORMAT_R8_UNORM;
        ri.depthAttachmentFormat=VK_FORMAT_UNDEFINED;ri.pColorAttachmentFormats=&maskfmt;
        if(!mc7_uw_mask_pair(0x0f6080bc4731ec13ull,0x9d6361aacc5ba0ccull,6,true,&ri)||
           !mc7_uw_mask_pair(0xd03a44e8d1de4592ull,0x9d6361aacc5ba0ccull,6,true,&ri)||
           mc7_uw_mask_pair(0x0f6080bc4731ec13ull,0x9d6361aacc5ba0ccull,5,true,&ri)||
           mc7_uw_mask_pair(0xd03a44e8d1de4592ull,1,6,true,&ri)||
           mc7_uw_mask_pair(0xd03a44e8d1de4592ull,0x9d6361aacc5ba0ccull,6,false,&ri))return 1;
        ri.depthAttachmentFormat=VK_FORMAT_D16_UNORM;
        if(mc7_uw_mask_pair(0xd03a44e8d1de4592ull,0x9d6361aacc5ba0ccull,6,true,&ri))return 1;
        struct mc7_uw_cbs state={.rendering=true,.gate=true,.vp_set=true,.vp=true,.area=false};
        if(p1_title("/0100C49025D3E000")&&mc7_uw_screen(&state))return 1;
        state.area=true;if(!mc7_uw_screen(&state))return 1;
        /* Pipeline route remains enabled for the independent crowd repair. */
        PFN_vkVoidFunction f=(PFN_vkVoidFunction)vendor_device_proc;
        PFN_vkVoidFunction p=mc7_uw_route("vkCreateGraphicsPipelines",f);
        if(p!=((expected||dual)?(PFN_vkVoidFunction)mc7_uw_pipelines:f))return 1;
        printf("PASS projection/crowd policy\n");return 0;
    }
    if(argc==4&&!strcmp(argv[1],"--mask-vertex")){
        size_t n=0,on=0;int cls=0;uint32_t *in=load(argv[2],&n);if(!in)return 2;
        uint32_t *out=mc7_uw_vs(in,n,&on,&cls,true);free(in);
        if(!out||cls!=6){free(out);return 1;}
        FILE *f=fopen(argv[3],"wb");if(!f){free(out);return 2;}
        bool ok=fwrite(out,4,on,f)==on;fclose(f);free(out);return ok?0:2;
    }
    if(argc==4&&!strcmp(argv[1],"--shadow-uv")){
        size_t n=0,on=0;unsigned cnt=0;uint32_t *in=load(argv[2],&n);if(!in)return 2;
        struct mc7_uw_uv_target target={0};
        uint32_t div=0;
        for(size_t i=5;i<n;){uint32_t op=in[i]&65535u,k=in[i]>>16;
            if(!k||k>n-i)break;
            if(op==136&&k==5)div=in[i+2];
            if(op==133&&k==5&&div&&in[i+3]==div){target=(struct mc7_uw_uv_target){in[i+2],div,in[i+4]};break;}
            i+=k;
        }
        uint32_t *out=mc7_uw_fc_uv(in,n,&on,&cnt,target);
        struct mc7_uw_uv_target bad=target;bad.scale=0;
        size_t bn=0;unsigned bc=0;uint32_t *badout=mc7_uw_fc_uv(in,n,&bn,&bc,bad);
        free(in);if(badout||!out||cnt!=1){free(badout);free(out);return 1;}
        FILE *f=fopen(argv[3],"wb");if(!f){free(out);return 2;}
        bool ok=fwrite(out,4,on,f)==on;fclose(f);free(out);return ok?0:2;
    }
    if(argc==4&&!strcmp(argv[1],"--fragment-known")){
        size_t n=0,on=0;unsigned cnt=0;uint32_t *in=load(argv[2],&n);if(!in)return 2;
        uint32_t id=0;for(size_t i=5;i<n;){uint32_t op=in[i]&65535u,k=in[i]>>16;if(!k||k>n-i)break;if(op==12&&k==8&&in[i+4]==50){id=in[i+2];break;}i+=k;}
        uint32_t *out=mc7_uw_fc_ndc(in,n,&on,&cnt,id,2);free(in);
        if(!out||cnt!=1){free(out);return 1;}
        FILE *f=fopen(argv[3],"wb");if(!f){free(out);return 2;}
        bool ok=fwrite(out,4,on,f)==on;fclose(f);free(out);return ok?0:2;
    }
    if(argc==4&&!strcmp(argv[1],"--fragment")){
        size_t n=0,on=0;unsigned cnt=0;uint32_t *in=load(argv[2],&n);if(!in)return 2;
        uint32_t *out=mc7_uw_fs(in,n,&on,&cnt);free(in);
        if(!out||cnt!=1){free(out);return 1;}
        FILE *f=fopen(argv[3],"wb");if(!f){free(out);return 2;}
        bool ok=fwrite(out,4,on,f)==on;fclose(f);free(out);return ok?0:2;
    }
    if(argc<10)return 2;
    const char *e=getenv("MC7_UW_UI");bool ui=e&&strcmp(e,"0")!=0;
    int a=run(argv[1],argv[2]),b=run(argv[3],NULL),c=run(argv[4],argv[5]),d=run(argv[6],argv[7]);
    printf("3D with attributes %d, full-screen %d, 3D pulled %d, 2D %d (2D layers %s)\n",a,b,c,d,ui?"on":"off");
    if(a!=1||b!=(ui?2:0)||c!=4||d!=(ui?2:0)){printf("FAIL\n");return 1;}
    {size_t n=0,on=0;unsigned cnt=0;uint32_t *w=load(argv[8],&n);if(!w)return 2;
     uint32_t *o=mc7_uw_fs(w,n,&on,&cnt);
     printf("fragment shader: %u values taken back by 1/k\n",cnt);
     if(!o||cnt!=1){printf("FAIL\n");return 1;}
     FILE *f=fopen(argv[9],"wb");if(!f||fwrite(o,4,on,f)!=on)return 2;fclose(f);free(o);free(w);}
    printf("PASS\n");
    (void)mc7_uw_route;(void)mc7_uw_forget;(void)mc7_uw_remember;(void)mc7_uw_gate_module;(void)mc7_dual_note;(void)mc7_dual_forget;
    return 0;
}
