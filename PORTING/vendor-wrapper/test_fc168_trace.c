#define _GNU_SOURCE
#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <sys/stat.h>
#include <unistd.h>
#include <vulkan/vulkan.h>
#ifndef MC7_IO_DIR
#define MC7_IO_DIR "/tmp/mc7-fc168-test"
#endif
#define LOGI(...) do {printf(__VA_ARGS__);puts("");} while(0)
static bool fc=true;
static bool p1_title(const char *s){return fc&&strcmp(s,"/0100C49025D3E000")==0;}
static int mc7_nr_f32(const VkFormat *f,uint32_t n){return n==1&&f[0]==VK_FORMAT_R16G16B16A16_SFLOAT?2:0;}
static uint64_t mc7_spv_hash(const uint32_t *w,size_t bytes){const unsigned char *p=(const unsigned char *)w;uint64_t h=1469598103934665603ull;for(size_t i=0;i<bytes;i++){h^=p[i];h*=1099511628211ull;}return h;}
static uint64_t mc7_mod_hash(VkShaderModule m){return m?0x1234u:0;}
static const uint32_t fixture[]={0x07230203u,0x10000,0,1,0};
static uint32_t *mc7_nr_words(VkShaderModule m,size_t *bytes){
    if(!m)return NULL;
    *bytes=sizeof fixture;uint32_t *w=malloc(*bytes);assert(w);memcpy(w,fixture,*bytes);return w;
}
#include "mc7_fc168_trace.h"
int main(void){
    VkPipelineShaderStageCreateInfo stage={.stage=VK_SHADER_STAGE_FRAGMENT_BIT,.module=(VkShaderModule)(uintptr_t)1};
    VkGraphicsPipelineCreateInfo ci={.stageCount=1,.pStages=&stage};
    fc=false;fc168_trace_pipeline(&ci,2,true,false,false);assert(!fc168_trace_files);
    fc=true;fc168_trace_pipeline(&ci,2,false,false,false);assert(!fc168_trace_files);
    fc168_trace_pipeline(&ci,2,false,true,true);
    fc168_trace_pipeline(&ci,2,false,true,true);
    assert(fc168_trace_files==1&&fc168_trace_bytes==sizeof fixture);
    char name[256];snprintf(name,sizeof name,MC7_IO_DIR "/fc168/%016llx-%016llx.spv",0x1234ull,(unsigned long long)mc7_spv_hash(fixture,sizeof fixture));
    struct stat st;assert(!stat(name,&st)&&(size_t)st.st_size==sizeof fixture);
    VkAttachmentDescription a={.format=VK_FORMAT_R16G16B16A16_SFLOAT,.loadOp=VK_ATTACHMENT_LOAD_OP_LOAD,.storeOp=VK_ATTACHMENT_STORE_OP_STORE};
    VkAttachmentReference r={.attachment=0};VkSubpassDescription sub={.colorAttachmentCount=1,.pColorAttachments=&r};
    VkRenderPassCreateInfo rp={.attachmentCount=1,.pAttachments=&a,.subpassCount=1,.pSubpasses=&sub};
    fc168_trace_rp1((VkRenderPass)(uintptr_t)2,&rp);assert(atomic_load(&fc168_trace_rps)==1);
    fc168_trace_rp2(VK_NULL_HANDLE,NULL);
    VkRect2D area={.extent={256,1}};
    fc168_trace_area((VkCommandBuffer)(uintptr_t)3,(VkRenderPass)(uintptr_t)2,area);
    area.extent.height=1024;fc168_trace_area((VkCommandBuffer)(uintptr_t)3,VK_NULL_HANDLE,area);
    assert(atomic_load(&fc168_trace_area_count)==1);
    unlink(name);rmdir(MC7_IO_DIR "/fc168");rmdir(MC7_IO_DIR);
    puts("PASS FC168 bounded selected shader dump, duplicate and non-FC exclusion, render pass trace");
}
