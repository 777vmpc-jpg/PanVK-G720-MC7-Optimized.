/* SPDX-License-Identifier: GPL-3.0-or-later
 * Test of mc7_uw.h: a transforming vertex shader gets the squeeze (written
 * for spirv-val), a full-screen one is left as it is. */
#include <stdatomic.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <vulkan/vulkan_core.h>
#define LOGI(...) (printf(__VA_ARGS__),printf("\n"))
static bool nx_compat_mode(void){return true;}
#include "mc7_uw.h"
#include "mc7_replay_depth.h"
static uint32_t *load(const char *p,size_t *n){
    FILE *f=fopen(p,"rb");if(!f)return NULL;
    fseek(f,0,SEEK_END);long b=ftell(f);fseek(f,0,SEEK_SET);
    uint32_t *w=malloc((size_t)b);if(!w||fread(w,1,(size_t)b,f)!=(size_t)b){fclose(f);free(w);return NULL;}
    fclose(f);*n=(size_t)b/4;return w;
}
int main(int argc,char **argv){
    if(!mc7_rd_hash(0x46f8f2037ad8e5baull)||mc7_rd_hash(1)||mc7_rd_hash(0x69a613b3b9c2f37dull))return 1;
    if(mc7_uw_fc_ndc_id(0x5eaf3662815ee289ull)!=974||mc7_uw_fc_ndc_id(0))return 1;
    if(argc==4&&!strcmp(argv[1],"--fragment-known")){
        size_t n=0,on=0;unsigned cnt=0;uint32_t *in=load(argv[2],&n);if(!in)return 2;
        uint32_t id=0;for(size_t i=5;i<n;){uint32_t op=in[i]&65535u,k=in[i]>>16;if(!k||k>n-i)break;if(op==12&&k==8&&in[i+4]==50){id=in[i+2];break;}i+=k;}
        uint32_t *out=mc7_uw_fc_ndc(in,n,&on,&cnt,id,2);free(in);
        if(!out||cnt!=1){free(out);return 1;}
        FILE *f=fopen(argv[3],"wb");if(!f){free(out);return 2;}
        bool ok=fwrite(out,4,on,f)==on;fclose(f);free(out);return ok?0:2;
    }
    VkRenderingAttachmentInfo depth={.imageView=(VkImageView)(uintptr_t)1};
    VkRenderingInfo ri={.pDepthAttachment=&depth,.layerCount=1,.renderArea={{0,0},{1280,720}}};
    if(!mc7_rd_area(&ri))return 1;
    ri.renderArea.extent.height=1280;if(mc7_rd_area(&ri))return 1;
    ri.renderArea.extent.height=720;ri.colorAttachmentCount=1;if(mc7_rd_area(&ri))return 1;
    VkPipelineRenderingCreateInfo pr={.depthAttachmentFormat=VK_FORMAT_D32_SFLOAT};
    if(!mc7_rd_format(&pr))return 1;
    pr.depthAttachmentFormat=VK_FORMAT_D16_UNORM;if(mc7_rd_format(&pr))return 1;
    (void)mc7_rd_pipelines;(void)mc7_rd_route;(void)mc7_rd_note;(void)mc7_rd_forget;
    if(argc<4)return 2;
    size_t n=0,on=0;uint32_t *w=load(argv[1],&n);if(!w)return 2;
    uint32_t *o=mc7_uw_vs(w,n,&on);
    if(!o){printf("transforming shader left as it is\n");return 1;}
    FILE *f=fopen(argv[2],"wb");if(!f||fwrite(o,4,on,f)!=on)return 2;fclose(f);free(o);free(w);
    w=load(argv[3],&n);if(!w)return 2;
    o=mc7_uw_vs(w,n,&on);
    if(o){printf("full-screen shader changed\n");return 1;}
    free(w);
    printf("squeeze added to the transforming shader, full-screen shader kept\n");
    (void)mc7_uw_pipelines;(void)mc7_uw_swapchain;(void)mc7_uw_forget;(void)mc7_uw_remember;(void)mc7_uw_has;
    return 0;
}
