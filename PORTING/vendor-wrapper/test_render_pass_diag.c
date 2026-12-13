/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>
#include <vulkan/vulkan.h>

#include "mc7_p1_host.h"

static bool nx_compat_mode(void){return true;}
static int mc7_bg69_on(void){return 0;}
static int mc7_spv_stage(const uint32_t *words,size_t count){(void)words;(void)count;return 4;}
static uint64_t mc7_mod_hash(VkShaderModule module){return (uintptr_t)module;}
static void test_log(const char *format,...) __attribute__((format(printf,1,2)));
static void test_log(const char *format,...){(void)format;}
#define LOGI(...) test_log(__VA_ARGS__)
#define MC7_IO_DIR "/unused-mc7-test-output"
static pthread_mutex_t mc7_io_mu=PTHREAD_MUTEX_INITIALIZER;

#include "mc7_draw_diag.h"
#include "mc7_narrow_rt.h"

int main(void){
    const VkRenderPass classic=(VkRenderPass)(uintptr_t)1;
    const VkPipeline pipe=(VkPipeline)(uintptr_t)2;
    const VkAttachmentDescription attachments[]={
        {.format=VK_FORMAT_R16G16B16A16_SFLOAT},
        {.format=VK_FORMAT_D24_UNORM_S8_UINT},
    };
    const VkAttachmentReference color={.attachment=0},depth={.attachment=1};
    const VkSubpassDescription subpass={
        .colorAttachmentCount=1,.pColorAttachments=&color,.pDepthStencilAttachment=&depth,
    };
    const VkRenderPassCreateInfo pass_info={
        .attachmentCount=2,.pAttachments=attachments,.subpassCount=1,.pSubpasses=&subpass,
    };
    assert(mc7_dd_init()==1);
    mc7_nr_note_rp1(classic,&pass_info);
    const VkFormat dynamic_color=VK_FORMAT_R8G8B8A8_UNORM;
    const VkPipelineRenderingCreateInfo dynamic={
        .sType=VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO,
        .colorAttachmentCount=1,.pColorAttachmentFormats=&dynamic_color,
    };
    VkGraphicsPipelineCreateInfo graphics={.renderPass=classic,.pNext=&dynamic};
    mc7_dd_note(pipe,&graphics);
    struct mc7_dd_pipe noted=mc7_dd_find(pipe);
    assert(noted.classic&&noted.formats.color==VK_FORMAT_R16G16B16A16_SFLOAT);
    assert(noted.formats.depth==VK_FORMAT_D24_UNORM_S8_UINT&&noted.formats.color_count==1);
    mc7_nr_rp_del(classic);
    assert(mc7_nr_rp_formats(classic,0).color==VK_FORMAT_UNDEFINED);
    graphics.renderPass=VK_NULL_HANDLE;
    mc7_dd_note(pipe,&graphics);
    noted=mc7_dd_find(pipe);
    assert(!noted.classic&&noted.formats.color==dynamic_color);

    const VkAttachmentDescription2 attachments2[]={
        {.format=VK_FORMAT_R16G16B16A16_SFLOAT},{.format=VK_FORMAT_D32_SFLOAT},
    };
    const VkAttachmentReference2 colors2[]={{.attachment=VK_ATTACHMENT_UNUSED},{.attachment=0}};
    const VkAttachmentReference2 depth2={.attachment=1};
    const VkSubpassDescription2 subpasses2[]={
        {.colorAttachmentCount=2,.pColorAttachments=colors2},
        {.colorAttachmentCount=1,.pColorAttachments=&colors2[1],.pDepthStencilAttachment=&depth2},
    };
    const VkRenderPassCreateInfo2 pass_info2={
        .attachmentCount=2,.pAttachments=attachments2,.subpassCount=2,.pSubpasses=subpasses2,
    };
    mc7_nr_note_rp2(classic,&pass_info2);
    assert(mc7_nr_rp_formats(classic,0).color==VK_FORMAT_UNDEFINED);
    assert(mc7_nr_rp_formats(classic,0).color_count==2);
    assert(mc7_nr_rp_formats(classic,1).depth==VK_FORMAT_D32_SFLOAT);
    assert(mc7_nr_rp_formats(classic,2).color_count==0);
    mc7_nr_rp_del(classic);
    /* Exercise the same format selection through all three Vulkan APIs,
     * with an irrelevant pNext chain on both classic paths. */
    VkPipelineColorBlendAttachmentState at={.colorWriteMask=15};
    VkPipelineColorBlendStateCreateInfo blend={.attachmentCount=1,.pAttachments=&at};
    const VkFormat fp[]={
        VK_FORMAT_R16_SFLOAT,VK_FORMAT_R16G16_SFLOAT,VK_FORMAT_R16G16B16_SFLOAT,VK_FORMAT_R16G16B16A16_SFLOAT,
        VK_FORMAT_R32_SFLOAT,VK_FORMAT_R32G32_SFLOAT,VK_FORMAT_R32G32B32_SFLOAT,VK_FORMAT_R32G32B32A32_SFLOAT,
    };
    for(unsigned j=0;j<8;j++){
        VkAttachmentDescription a={.format=fp[j]};
        VkSubpassDescription sp={.colorAttachmentCount=1,.pColorAttachments=&color};
        VkRenderPassCreateInfo ci={.attachmentCount=1,.pAttachments=&a,.subpassCount=1,.pSubpasses=&sp};
        graphics.renderPass=classic;
        mc7_nr_note_rp1(classic,&ci);
        struct mc7_nr_target t=mc7_nr_pipeline(&graphics);
        assert(t.formats.color==fp[j]&&mc7_hdr_width(fp[j])==(j<4?16:32));
        assert(mc7_hdr_channels(fp[j])==1+j%4);
        assert(mc7_hdr_choose(&t,MC7_HDR_FC,true,&blend)==MC7_HDR_HOLD);
        assert(mc7_hdr_choose(&t,MC7_HDR_FC,false,&blend)==MC7_HDR_SKIP);
        assert(mc7_hdr_choose(&t,MC7_HDR_OFF,true,&blend)==(j<4?MC7_HDR_SKIP:MC7_HDR_HOLD));
        mc7_nr_rp_del(classic);
        VkAttachmentDescription2 a2={.format=fp[j]};
        VkSubpassDescription2 sp2={.colorAttachmentCount=1,.pColorAttachments=&colors2[1]};
        VkRenderPassCreateInfo2 ci2={.attachmentCount=1,.pAttachments=&a2,.subpassCount=1,.pSubpasses=&sp2};
        mc7_nr_note_rp2(classic,&ci2);
        t=mc7_nr_pipeline(&graphics);
        assert(t.formats.color==fp[j]&&mc7_hdr_choose(&t,MC7_HDR_FC,true,&blend)==MC7_HDR_HOLD);
        mc7_nr_rp_del(classic);
        assert(mc7_nr_pipeline(&graphics).formats.color_count==0);
        VkPipelineRenderingCreateInfo dyn=dynamic;dyn.pColorAttachmentFormats=&fp[j];
        graphics.renderPass=VK_NULL_HANDLE;graphics.pNext=&dyn;
        t=mc7_nr_pipeline(&graphics);
        assert(t.formats.color==fp[j]&&mc7_hdr_choose(&t,MC7_HDR_FC,true,&blend)==MC7_HDR_HOLD);
        at.colorWriteMask=14;
        assert(mc7_hdr_choose(&t,MC7_HDR_FC,true,&blend)==MC7_HDR_SKIP);
        at.colorWriteMask=15;at.blendEnable=VK_TRUE;
        assert(mc7_hdr_choose(&t,MC7_HDR_FC,true,&blend)==MC7_HDR_SKIP);
        at.blendEnable=VK_FALSE;
        t.formats.color_count=2;
        assert(mc7_hdr_choose(&t,MC7_HDR_FC,true,&blend)==MC7_HDR_SKIP);
        t.formats.color_count=1;t.formats.depth=VK_FORMAT_D16_UNORM;
        assert(mc7_hdr_choose(&t,MC7_HDR_FC,true,&blend)==MC7_HDR_SKIP);
        graphics.pNext=&dynamic;
    }
    VkFormat packed=VK_FORMAT_B10G11R11_UFLOAT_PACK32;
    struct mc7_nr_target tw=mc7_nr_classify(&packed,1,VK_FORMAT_D24_UNORM_S8_UINT);
    assert(mc7_hdr_choose(&tw,MC7_HDR_TW,false,&blend)==MC7_HDR_GUARD);
    assert(mc7_hdr_choose(&tw,MC7_HDR_FC,true,&blend)==MC7_HDR_SKIP);
    tw.formats.depth=VK_FORMAT_UNDEFINED;
    assert(mc7_hdr_choose(&tw,MC7_HDR_TW,false,&blend)==MC7_HDR_SKIP);
    assert(mc7_hdr_width(VK_FORMAT_R16_UINT)==0);
    /* A readiness probe without the main ID must not cache "off". */
    unsetenv("MC7_HDR_FIX");
    unsetenv("PN_BUILD_ID");
    setenv("DM_BUILD_COMMIT","24f42e1b109d",1);
    setenv("DM_TEMP","/tmp/01003D100E9C6000",1);
    assert(mc7_hdr_profile()==MC7_HDR_OFF);
    setenv("PN_BUILD_ID","4BC4A8A814FD46A4831B3AA8E689886B0104C339000000000000000000000000",1);
    assert(mc7_hdr_profile()==MC7_HDR_TW);
    VkShaderModule module=(VkShaderModule)(uintptr_t)7;
    uint32_t words[]={0x07230203,0,0,1,0};
    mc7_nr_remember(module,words,sizeof(words));
    struct mc7_nr_entry *reader=mc7_nr_acquire(module),*reader2=mc7_nr_acquire(module);
    assert(reader&&reader==reader2&&reader->bytes==sizeof(words));
    mc7_nr_forget(module);
    assert(!mc7_nr_acquire(module)&&mc7_nr_total==0);
    words[3]=5;
    mc7_nr_remember(module,words,sizeof(words));
    struct mc7_nr_entry *fresh=mc7_nr_acquire(module);
    assert(fresh&&fresh!=reader&&fresh->w[3]==5&&reader->w[3]==1);
    mc7_nr_release(reader);mc7_nr_release(reader2);mc7_nr_release(fresh);
    mc7_nr_forget(module);
    atomic_store(&mc7_hdr_state,-1);
    setenv("DM_TEMP","/tmp/0100C49025D3E000",1);
    setenv("PN_BUILD_ID",MC7_FC_BUILD_655360,1);
    setenv("DM_OPMODE","1",1);
    assert(mc7_hdr_profile()==MC7_HDR_FC);
    atomic_store(&mc7_hdr_state,-1);
    setenv("MC7_HDR_FIX","0",1);
    assert(mc7_hdr_profile()==MC7_HDR_OFF);
    puts("render pass diagnostics, HDR profiles and shader lifetime: PASS");
    return 0;
}
