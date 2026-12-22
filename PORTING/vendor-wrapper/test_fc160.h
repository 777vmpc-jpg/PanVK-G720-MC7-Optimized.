/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Mock the downstream Vulkan functions, not the driver's dispatch or state.
 * A missing/changed stadium signal models a transition, not a real replay. */
static unsigned long long ticks,traffic;
static unsigned long long fake_count(void){return ticks;}
static unsigned long long fake_kib(void){return traffic;}
static VkPipeline last;
static VkCommandBuffer cmd=(VkCommandBuffer)(uintptr_t)11;
static VkPipeline orig=(VkPipeline)(uintptr_t)21,wide=(VkPipeline)(uintptr_t)22;
static VkSwapchainKHR surface=(VkSwapchainKHR)(uintptr_t)31;
static VkRenderPass pass;
static VkViewport full={0,1080,1920,-1080,0,1};
static unsigned calls;
static VkResult outcome;
static VKAPI_ATTR void VKAPI_CALL track_bind(VkCommandBuffer c,VkPipelineBindPoint b,VkPipeline p){
    assert(c==cmd&&b==VK_PIPELINE_BIND_POINT_GRAPHICS);last=p;
}
static VKAPI_ATTR VkResult VKAPI_CALL track_pipes(VkDevice d,VkPipelineCache cache,uint32_t n,
        const VkGraphicsPipelineCreateInfo *ci,const VkAllocationCallbacks *a,VkPipeline *out){
    (void)d;(void)cache;(void)a;
    assert(n==1);
    if(calls++==0){
        assert(ci->pNext&&!ci->pStages[0].pSpecializationInfo);
        *out=orig;
    }else{
        assert(calls==2&&!ci->pNext);
        const VkSpecializationInfo *sp=ci->pStages[0].pSpecializationInfo;
        float k=0;
        assert(sp&&sp->mapEntryCount==1&&sp->pMapEntries[0].constantID==19779&&sp->dataSize==4);
        memcpy(&k,sp->pData,4);assert(k==0.8f);
        *out=wide;
    }
    return VK_SUCCESS;
}
static VKAPI_ATTR VkResult VKAPI_CALL forward_present(VkQueue q,const VkPresentInfoKHR *pi){
    assert(q==NULL&&pi);return outcome;
}
static VkImage presented;
static VkSemaphore sem=(VkSemaphore)(uintptr_t)45;
static int fence;
static unsigned releases,disposals;
static VKAPI_ATTR VkResult VKAPI_CALL fake_release(VkQueue q,uint32_t count,const VkSemaphore *wait,VkImage img,int *fd){
    assert(!q&&count==1&&wait==&sem&&img==presented&&fd==&fence);
    ++releases;*fd=-1;return outcome;
}
static VKAPI_ATTR VkResult VKAPI_CALL fake_image(VkDevice dev,const VkImageCreateInfo *ci,const VkAllocationCallbacks *a,VkImage *out){
    (void)dev;(void)ci;(void)a;*out=(VkImage)(uintptr_t)99;return VK_SUCCESS;
}
static VKAPI_ATTR void VKAPI_CALL fake_dispose(VkDevice dev,VkImage img,const VkAllocationCallbacks *a){
    (void)dev;(void)a;assert(img==presented);++disposals;
}
static void display_frame(void){
    if(presented){
        unsigned before=releases;fence=71;
        assert(fc160_release(NULL,1,&sem,presented,&fence)==outcome);
        assert(fence==-1&&releases==before+1);return;
    }
    VkPresentInfoKHR pi={.sType=VK_STRUCTURE_TYPE_PRESENT_INFO_KHR,.swapchainCount=1,.pSwapchains=&surface};
    assert(fc160_present(NULL,&pi)==outcome);
}
static void draw_frame(unsigned kib,bool expect){
    if(kib){ticks++;traffic+=kib;}
    VkRenderPassBeginInfo info={.renderPass=pass,.renderArea={{0,0},{1920,1080}}};
    mc7_uw_rp_common(cmd,&info,true);
    mc7_uw_bind(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,orig);
    assert(last==(expect?wide:orig));
    if(expect){
        VkViewport partial=full;partial.x=1;
        mc7_uw_viewport(cmd,0,1,&partial);assert(last==orig);
        mc7_uw_viewport(cmd,0,1,&full);assert(last==wide);
    }
    mc7_uw_end_common(cmd);assert(last==orig);
    /* A menu/HUD overlay in the same frame, even with the old viewport. */
    info.renderArea.extent.width=1024;
    mc7_uw_rp_common(cmd,&info,true);assert(last==orig);mc7_uw_end_common(cmd);
    info.renderArea.extent.width=1920;
    mc7_uw_rp_common(cmd,&info,false);assert(last==orig);mc7_uw_end_common(cmd);
    VkRenderingInfo ri={.renderArea={{0,0},{1920,1080}},.layerCount=1};
    mc7_uw_begin_common(cmd,&ri);assert(last==orig);mc7_uw_end_common(cmd);
    VkRenderingAttachmentInfo depth={.imageView=(VkImageView)(uintptr_t)77};
    ri.pDepthAttachment=&depth;
    mc7_uw_begin_common(cmd,&ri);assert(last==(expect?wide:orig));mc7_uw_end_common(cmd);
    ri.viewMask=1;
    mc7_uw_begin_common(cmd,&ri);assert(last==orig);mc7_uw_end_common(cmd);
    display_frame();
}
static void test_fc160(int argc,char **argv){
    assert(!mc7_uw_on());
    setenv("DM_TEMP","/data/files/0100C49025D3E000",1);
    setenv("DM_BUILD_COMMIT","24ce8a91a101",1);
    setenv("PN_BUILD_ID",MC7_FC_BUILD_655360,1);
    setenv("DM_VK_STRETCH","1",1);
    assert(!mc7_uw_on()); /* not yet recognized by process guard */
    atomic_store(&mc7_fc157_active,true);
    assert(fc160_launch());
    setenv("DM_BUILD_COMMIT","b208b0cc8ca4",1);
    /* The official 148 route now caches a different process-wide
     * decision. Do not initialise it inside this Core 24ce process
     * fixture; test it in a fresh process (test-uw fc148). */
    assert(!fc160_launch()&&mc7_display_enabled());
    setenv("DM_TEMP","/data/files/010035F022078000",1);assert(!fc160_launch()&&!mc7_display_enabled());
    setenv("DM_TEMP","/data/files/0100C49025D3E000/",1);
    setenv("PN_BUILD_ID",MC7_FC_CAMERA_BUILD,1);assert(!fc160_launch()&&mc7_display_enabled());
    setenv("PN_BUILD_ID",MC7_FC_BUILD_655360,1);
    setenv("DM_VK_PICTURE_ASPECT","20:9",1);assert(!fc160_launch());unsetenv("DM_VK_PICTURE_ASPECT");
    setenv("DM_ASPECT_PLAN",MC7_FC_BUILD_655360 ",x",1);assert(!fc160_launch());unsetenv("DM_ASPECT_PLAN");
    setenv("DM_BUILD_COMMIT","24ce8a91a101",1);
    unsetenv("DM_VK_STRETCH");assert(!mc7_uw_on());
    setenv("DM_VK_STRETCH","0",1);
    PFN_vkVoidFunction present=(PFN_vkVoidFunction)forward_present;
    assert(mc7_uw_route("vkQueuePresentKHR",present)==present&&!fc160_active());
    setenv("DM_VK_STRETCH","1",1);
    assert(mc7_uw_route("vkQueuePresentKHR",present)==(PFN_vkVoidFunction)fc160_present);
    assert(mc7_uw_on()==2&&fc160_active()&&!mc7_uw_ui_on()&&!mc7_display_enabled());
    assert(!getenv("DM_RES_SCALE")&&!getenv("DM_ASPECT_PLAN")&&!getenv("DM_VK_PICTURE_ASPECT"));
    if(argc==6){
        assert(run(argv[2],"/tmp/fc160-scene.spv")==1);
        for(int i=3;i<6;i++)assert(run(argv[i],NULL)==0);
    }
    mc7_uw_crowd_count=fake_count;fc160_crowd_kib=fake_kib;
    atomic_store(&mc7_uw_crp_next,fake_crp);atomic_store(&mc7_uw_bind_next,track_bind);
    atomic_store(&mc7_uw_pipes_next,track_pipes);
    VkAttachmentDescription d={.format=VK_FORMAT_D24_UNORM_S8_UINT};
    VkAttachmentReference ref={.attachment=0};
    VkSubpassDescription sub={.pDepthStencilAttachment=&ref};
    VkRenderPassCreateInfo rp={.subpassCount=1,.pSubpasses=&sub,.attachmentCount=1,.pAttachments=&d};
    assert(mc7_uw_crp(NULL,&rp,NULL,&pass)==VK_SUCCESS&&mc7_uw_rp_flags(pass)==FC160_SCENE_PASS);
    d.format=VK_FORMAT_D16_UNORM;
    VkRenderPass shadow;
    assert(mc7_uw_crp(NULL,&rp,NULL,&shadow)==VK_SUCCESS&&mc7_uw_rp_d16(shadow,0));
    VkPipelineShaderStageCreateInfo vs={.stage=VK_SHADER_STAGE_VERTEX_BIT,.module=(VkShaderModule)(uintptr_t)3};
    mc7_uw_remember(vs.module,1);
    VkPipelineCreationFeedbackCreateInfo feedback={.sType=VK_STRUCTURE_TYPE_PIPELINE_CREATION_FEEDBACK_CREATE_INFO};
    VkPipelineDepthStencilStateCreateInfo ds={.depthTestEnable=VK_TRUE};
    VkPipelineRasterizationStateCreateInfo rs={0};
    VkPipelineViewportStateCreateInfo viewport={.viewportCount=1};
    VkDynamicState state=VK_DYNAMIC_STATE_VIEWPORT;
    VkPipelineDynamicStateCreateInfo dynamic={.dynamicStateCount=1,.pDynamicStates=&state};
    VkGraphicsPipelineCreateInfo ci={.pNext=&feedback,.pDepthStencilState=&ds,.pRasterizationState=&rs,
        .pViewportState=&viewport,.pDynamicState=&dynamic,.pStages=&vs,.stageCount=1,.renderPass=pass};
    VkPipeline result;
    assert(mc7_uw_pipelines(NULL,NULL,1,&ci,NULL,&result)==VK_SUCCESS&&calls==2);
    assert(result==orig&&mc7_uw_twin(orig)==wide&&ci.pNext==&feedback&&!vs.pSpecializationInfo);
    ds.depthTestEnable=VK_FALSE;assert(!fc160_pipeline(&ci));
    ds.depthTestEnable=VK_TRUE;
    ci.flags=VK_PIPELINE_CREATE_DERIVATIVE_BIT;assert(!fc160_pipeline(&ci));
    ci.flags=0;ci.renderPass=VK_NULL_HANDLE;
    VkPipelineRenderingCreateInfo ri={.sType=VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO,.depthAttachmentFormat=VK_FORMAT_D16_UNORM};
    ci.pNext=&ri;assert(!fc160_pipeline(&ci));
    ri.depthAttachmentFormat=VK_FORMAT_D32_SFLOAT;assert(fc160_pipeline(&ci));
    assert(fc160_panel((VkExtent2D){2400,1080})&&!fc160_panel((VkExtent2D){1920,1080}));
    mc7_uw_viewport(cmd,0,1,&full);
    assert(mc7_uw_route("vkQueueSignalReleaseImageANDROID",(PFN_vkVoidFunction)fake_release)==(PFN_vkVoidFunction)fc160_release);
    assert(mc7_uw_route("vkCreateImage",(PFN_vkVoidFunction)fake_image)==(PFN_vkVoidFunction)fc160_image);
    assert(mc7_uw_route("vkDestroyImage",(PFN_vkVoidFunction)fake_dispose)==(PFN_vkVoidFunction)fc160_destroy);
    VkImageCreateInfo create={.imageType=VK_IMAGE_TYPE_2D,.arrayLayers=1,.mipLevels=1,.extent={1220,2712,1}};
    assert(fc160_image(NULL,&create,NULL,&presented)==VK_SUCCESS);
    draw_frame(0,false); /* first HAL release identifies this image */
    assert(fc160.android);
    for(int i=0;i<FC160_SETTLE;i++)draw_frame(526,false);
    draw_frame(526,true);draw_frame(0,false);
    for(int i=0;i<FC160_SETTLE;i++)draw_frame(526,false);
    outcome=VK_ERROR_DEVICE_LOST;draw_frame(526,true);outcome=VK_SUCCESS;
    assert(!fc160.android&&!fc160.streak);
    draw_frame(526,false);
    fc160_destroy(NULL,presented,NULL);assert(disposals==1&&!fc160.android);
    create.extent=(VkExtent3D){1920,1080,1};
    assert(fc160_image(NULL,&create,NULL,&presented)==VK_SUCCESS);
    for(int i=0;i<8;i++)draw_frame(526,false);
    assert(!fc160.android);
    fc160_destroy(NULL,presented,NULL);
    presented=VK_NULL_HANDLE;
    puts("PASS FC 160 Android HAL presentation, native fence forwarding and reused image handle");
    fc160_display(surface,(VkExtent2D){1920,1080});
    for(int i=0;i<8;i++)draw_frame(526,false);
    fc160_display(surface,(VkExtent2D){1220,2712});
    draw_frame(0,false);draw_frame(8758,false);draw_frame(109,false);
    for(int i=0;i<FC160_SETTLE;i++)draw_frame(526,false);
    draw_frame(526,true);draw_frame(526,true);draw_frame(0,false);
    draw_frame(526,false);draw_frame(109,false);
    for(int i=0;i<FC160_SETTLE;i++)draw_frame(526,false);
    draw_frame(526,true);setenv("DM_VK_STRETCH","0",1);draw_frame(526,false);
    setenv("DM_VK_STRETCH","1",1);
    for(int i=0;i<FC160_SETTLE;i++)draw_frame(526,false);
    outcome=VK_ERROR_OUT_OF_DATE_KHR;draw_frame(526,true);
    outcome=VK_SUCCESS;draw_frame(526,false);
    for(int i=1;i<FC160_SETTLE;i++)draw_frame(526,false);
    draw_frame(526,true);
    fc160_display(surface,(VkExtent2D){1220,2712});draw_frame(526,false);
    assert(mc7_uw_pair_take(orig)==wide);
    puts("PASS FC 160 Fit bypass, scoped projection, viewport restore, fresh P47 signal and display reset");
}
