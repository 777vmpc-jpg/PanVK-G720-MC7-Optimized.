/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdatomic.h>
#include <string.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include "mc7_fc159.h"
#define LOGI(...) do{if(0)printf(__VA_ARGS__);}while(0)
#define H(t,v) ((t)(uintptr_t)(v))
static bool nx_compat_mode(void){return true;}
static bool p1_title(const char *s){(void)s;return true;}
static int mc7_spv_stage(const uint32_t *w,size_t n){(void)w;(void)n;return 0;}
#include "mc7_narrow_rt.h"
static int mc7_bg69_on(void){return 0;}
static struct bc_cmd { struct fc159_record fc159; } cmd[2];
static struct bc_cmd *bc_find_cmd(VkCommandBuffer cb){return &cmd[(uintptr_t)cb-1];}
static uint64_t mc7_mod_hash(VkShaderModule m){return (uintptr_t)m;}
static int mc7_uw_class(VkShaderModule m){return (uintptr_t)m==1;}
static unsigned long long p65_crowd_refreshes(void){return 0;}
static unsigned p68_ptr_hash(uintptr_t v,unsigned m){return (unsigned)v&m;}
static pthread_mutex_t p68_mu=PTHREAD_MUTEX_INITIALIZER;
static VkPipeline p68_twin_find(VkPipeline p){return (uintptr_t)p==3?H(VkPipeline,4):VK_NULL_HANDLE;}
static _Atomic(PFN_vkCmdBindPipeline) p68_n_bind;
static VkPipeline last;
static void VKAPI_CALL bind(VkCommandBuffer cb,VkPipelineBindPoint point,VkPipeline pipeline){
    (void)cb;assert(point==VK_PIPELINE_BIND_POINT_GRAPHICS);last=pipeline;
}
static bool official;
static bool mc7_fc161(void){return official;}
#include "mc7_fc159_route.h"
int main(void){
    struct fc159_record legacy={.requested=H(VkPipeline,31),.bound=H(VkPipeline,31)};
    VkPipeline old=H(VkPipeline,31),hold=H(VkPipeline,32);
    VkRect2D bar={{0,0},{256,1}};
    assert(fc163_legacy_enter(true,true,bar));
    assert(!fc163_legacy_enter(false,true,bar)&&!fc163_legacy_enter(true,false,bar));
    assert(fc163_legacy_select(&legacy,true,hold)==hold);
    assert(!fc163_legacy_select(&legacy,true,hold));
    assert(fc163_legacy_select(&legacy,false,VK_NULL_HANDLE)==old);
    assert(!fc163_legacy_select(&legacy,false,VK_NULL_HANDLE));
    bar.extent.width=1;assert(fc163_legacy_enter(true,true,bar));
    bar.extent.width=257;assert(!fc163_legacy_enter(true,true,bar));
    bar.extent.width=0;assert(!fc163_legacy_enter(true,true,bar));
    assert(fc163_legacy_select(&legacy,true,hold)==hold);
    fc163_legacy_reset(&legacy);  /* reset and secondary execution invalidate all bound state */
    assert(!legacy.exposure&&!legacy.requested&&!legacy.bound&&!fc163_legacy_select(&legacy,false,hold));
    /* The 148 reference changes only explicit binds during the pass.
     * No host bind means preserve the prebound original, even in 256x1.
     * When a real hold bind occurs, restore it at exit (no 148 leak). */
    struct fc159_record reference_state={.requested=old,.bound=old};
    assert(!fc166_reference_scope(&reference_state,true));
    assert(reference_state.exposure&&reference_state.bound==old);
    assert(!fc166_reference_scope(&reference_state,false)&&reference_state.bound==old);
    assert(!fc166_reference_scope(&reference_state,true));
    assert(fc166_reference_bind(&reference_state,old,hold)==hold&&reference_state.bound==hold);
    assert(fc166_reference_scope(&reference_state,false)==old&&reference_state.bound==old);
    assert(!fc166_reference_scope(&reference_state,true)&&reference_state.bound==old);
    assert(!fc166_reference_scope(&reference_state,false)&&reference_state.bound==old);
    fc163_legacy_reset(&reference_state);
    assert(!fc166_reference_scope(&reference_state,true));
    assert(!fc166_reference_scope(&reference_state,false)&&!reference_state.bound);
    puts("PASS FC148 explicit-bind semantics, no prebound substitution, safe exit");
    setenv("MC7_NARROW_RT","1",1);
    p68_n_bind=bind;
    VkPipelineShaderStageCreateInfo shader[2]={{.stage=VK_SHADER_STAGE_VERTEX_BIT,.module=H(VkShaderModule,1)},
        {.stage=VK_SHADER_STAGE_FRAGMENT_BIT,.module=H(VkShaderModule,2)}};
    VkPipelineColorBlendAttachmentState blend={.colorWriteMask=15};
    VkPipelineColorBlendStateCreateInfo color={.attachmentCount=1,.pAttachments=&blend};
    VkPipelineMultisampleStateCreateInfo ms={.rasterizationSamples=VK_SAMPLE_COUNT_1_BIT};
    VkDynamicState states[]={VK_DYNAMIC_STATE_VIEWPORT,VK_DYNAMIC_STATE_DEPTH_TEST_ENABLE};
    VkPipelineDynamicStateCreateInfo dyn={.dynamicStateCount=2,.pDynamicStates=states};
    VkPipelineRenderingCreateInfo fmt={.sType=VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
    VkPipelineCreationFeedbackCreateInfo feedback={.sType=VK_STRUCTURE_TYPE_PIPELINE_CREATION_FEEDBACK_CREATE_INFO,.pNext=&fmt};
    VkGraphicsPipelineCreateInfo g={.stageCount=2,.pStages=shader,.pColorBlendState=&color,.pMultisampleState=&ms,
        .pNext=&feedback,.pDynamicState=&dyn};
    assert(fc159_input_chain(&g)==(const VkBaseInStructure *)&fmt);
    assert(fc159_pipeline_mask(&g,fc159_channels(VK_FORMAT_R16G16_SFLOAT))==3);
    assert(fc159_pipeline_mask(&g,fc159_channels(VK_FORMAT_R32G32B32A32_SFLOAT))==15);
    assert(!fc159_pipeline_mask(&g,fc159_channels(VK_FORMAT_R32_SFLOAT)));
    assert(!fc159_channels(VK_FORMAT_B10G11R11_UFLOAT_PACK32));
    blend.blendEnable=1;assert(!fc159_pipeline_mask(&g,15));blend.blendEnable=0;
    states[1]=VK_DYNAMIC_STATE_COLOR_WRITE_MASK_EXT;assert(!fc159_pipeline_mask(&g,15));
    states[1]=VK_DYNAMIC_STATE_DEPTH_TEST_ENABLE;
    g.flags=VK_PIPELINE_CREATE_FAIL_ON_PIPELINE_COMPILE_REQUIRED_BIT;
    assert(!fc159_pipeline_mask(&g,15));g.flags=0;
    VkCommandBuffer a=H(VkCommandBuffer,1),b=H(VkCommandBuffer,2);
    VkPipeline p=H(VkPipeline,3),q=H(VkPipeline,4);
    VkRenderingAttachmentInfo att={.imageView=H(VkImageView,1),.loadOp=VK_ATTACHMENT_LOAD_OP_LOAD,.storeOp=VK_ATTACHMENT_STORE_OP_STORE};
    VkRenderingInfo r={.colorAttachmentCount=1,.pColorAttachments=&att,.layerCount=1,.renderArea={{0,0},{256,1}}};
    assert(fc159_binding(a,p)==p);
    fc159_dynamic(a,&r);assert(last==q);
    assert(fc159_binding(b,p)==p&&fc159_binding(a,p)==q);
    fc159_scope(a,false,false,(VkRect2D){0});assert(last==p);
    for(unsigned i=1;i<=512;i++){
        r.renderArea.extent.width=i;
        assert(fc159_dynamic_load(&r)==(i==256));
    }
    r.renderArea.extent.width=256;
    att.loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR;fc159_dynamic(a,&r);assert(fc159_binding(a,p)==p);
    att.loadOp=VK_ATTACHMENT_LOAD_OP_LOAD;att.storeOp=VK_ATTACHMENT_STORE_OP_DONT_CARE;
    assert(!fc159_dynamic_load(&r));att.storeOp=VK_ATTACHMENT_STORE_OP_STORE;
    r.pDepthAttachment=&att;assert(!fc159_dynamic_load(&r));
    r.renderArea.extent=(VkExtent2D){1920,1080};
    fc159_note_pipeline(&g,p);fc159_dynamic(a,&r);assert(fc159_binding(a,p)==p&&fc159_views==1);
    fc159_forget_pipeline(p);fc159_dynamic(a,&r);assert(fc159_binding(a,p)==p&&fc159_views==1);
    assert(!fc159_screen((VkRect2D){{0,0},{1024,1024}}));
    VkAttachmentDescription ad={.format=VK_FORMAT_R16G16_SFLOAT,.samples=VK_SAMPLE_COUNT_1_BIT,
        .initialLayout=VK_IMAGE_LAYOUT_GENERAL,.loadOp=VK_ATTACHMENT_LOAD_OP_LOAD,.storeOp=VK_ATTACHMENT_STORE_OP_STORE};
    VkAttachmentReference ref={0};
    VkSubpassDescription sub={.colorAttachmentCount=1,.pColorAttachments=&ref};
    VkRenderPassCreateInfo ci={.attachmentCount=1,.pAttachments=&ad,.subpassCount=1,.pSubpasses=&sub};
    VkRenderPass rp=H(VkRenderPass,55);
    mc7_nr_note_rp1(rp,&ci);assert(fc159_rp_target(rp)==(3|FC159_LOAD_STORE));
    VkRenderPassBeginInfo bi={.renderPass=rp,.renderArea={{0,0},{256,1}}};
    fc159_classic(a,&bi,true);assert(last==q);
    fc159_scope(a,false,false,(VkRect2D){0});assert(last==p);
    mc7_nr_rp_del(rp);assert(!fc159_rp_target(rp));
    ad.loadOp=VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    mc7_nr_note_rp1(rp,&ci);fc159_classic(a,&bi,true);assert(fc159_binding(a,p)==p);
    mc7_nr_rp_del(rp);
    official=true;
    fc159_dynamic(a,NULL);
    assert(fc159_binding(a,p)==p);
    /* A compatible pass with CLEAR must not inherit a hold. A new
     * pipeline bind is not mandatory between render passes. */
    ad.loadOp=VK_ATTACHMENT_LOAD_OP_LOAD;
    mc7_nr_note_rp1(rp,&ci);fc159_classic(a,&bi,true);assert(last==q);
    fc159_scope(a,false,false,(VkRect2D){0});assert(last==p);
    mc7_nr_rp_del(rp);
    ad.loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR;
    mc7_nr_note_rp1(rp,&ci);fc159_classic(a,&bi,true);assert(last==p);
    mc7_nr_rp_del(rp);
    r.pDepthAttachment=NULL;r.renderArea=(VkRect2D){{0,0},{256,1}};
    fc159_dynamic(a,&r);assert(last==q);
    fc159_dynamic(a,NULL);assert(last==p);
    r.renderArea.offset.x=1;fc159_dynamic(a,&r);assert(last==p);
    r.renderArea=(VkRect2D){{0,0},{128,1}};fc159_dynamic(a,&r);assert(last==p);
    r.renderArea=(VkRect2D){{0,0},{256,1}};att.storeOp=VK_ATTACHMENT_STORE_OP_DONT_CARE;
    fc159_dynamic(a,&r);assert(last==p);
    blend.colorWriteMask=VK_COLOR_COMPONENT_R_BIT|VK_COLOR_COMPONENT_B_BIT;
    assert(fc159_pipeline_mask(&g,fc159_channels(VK_FORMAT_R16G16_SFLOAT))==1);
    assert(fc159_pipeline_mask(&g,fc159_channels(VK_FORMAT_R16G16B16A16_SFLOAT))==5);
    puts("PASS FC 161 b208 classic, dynamic, mask, CLEAR, offset, short rows and stale binding");
    puts("PASS FC 159 exposure selection, original bind, dynamic state, load/store, camera trace and CB isolation");
}
