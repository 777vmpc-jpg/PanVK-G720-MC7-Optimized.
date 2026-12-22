/* SPDX-License-Identifier: GPL-3.0-or-later */
/* 118.40.139: the float-target classification of the P68 hold (mc7_nr_f32) in its three modes (mc7_nr_expand). */
#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <vulkan/vulkan.h>
#include "mc7_p1_host.h"
#define LOGI(...) do{}while(0)
static bool nx_compat_mode(void){return true;}
static int mc7_spv_stage(const uint32_t *w,size_t n){(void)w;(void)n;return 0;}
#include "mc7_narrow_rt.h"
static int mc7_bg69_on(void){return 0;}
static int kinds(int mode,VkFormat f){mc7_nr_expand=mode;return mc7_nr_f32(&f,1);}
int main(void){
    /* 0: the Builder's baa800a. Every 32-bit float is 1, the 16-bit floats 2, nothing else */
    assert(kinds(0,VK_FORMAT_R32_SFLOAT)==1&&kinds(0,VK_FORMAT_R32G32_SFLOAT)==1&&kinds(0,VK_FORMAT_R32G32B32A32_SFLOAT)==1);
    assert(kinds(0,VK_FORMAT_R16G16B16A16_SFLOAT)==2&&kinds(0,VK_FORMAT_R16_SFLOAT)==2);
    assert(kinds(0,VK_FORMAT_B10G11R11_UFLOAT_PACK32)==0&&kinds(0,VK_FORMAT_R8G8B8A8_UNORM)==0);
    /* 1: the 118.40.130 set. Multi-channel 32-bit is 5 (1 and the Inf hold), B10G11R11 is a 16-bit-class twin candidate */
    assert(kinds(1,VK_FORMAT_R32_SFLOAT)==1&&kinds(1,VK_FORMAT_R32G32_SFLOAT)==5&&kinds(1,VK_FORMAT_R32G32B32A32_SFLOAT)==5);
    assert(kinds(1,VK_FORMAT_R16G16B16A16_SFLOAT)==2&&kinds(1,VK_FORMAT_B10G11R11_UFLOAT_PACK32)==2&&kinds(1,VK_FORMAT_R8G8B8A8_UNORM)==0);
    /* 2: the 118.40.139 handheld default: as 1 without B10G11R11 */
    assert(kinds(2,VK_FORMAT_R32_SFLOAT)==1&&kinds(2,VK_FORMAT_R32G32_SFLOAT)==5&&kinds(2,VK_FORMAT_R32G32B32A32_SFLOAT)==5);
    assert(kinds(2,VK_FORMAT_R16G16B16A16_SFLOAT)==2&&kinds(2,VK_FORMAT_R16G16_SFLOAT)==2);
    assert(kinds(2,VK_FORMAT_B10G11R11_UFLOAT_PACK32)==0&&kinds(2,VK_FORMAT_R8G8B8A8_UNORM)==0);
    /* two targets: the kinds add up */
    VkFormat two[2]={VK_FORMAT_R32G32B32A32_SFLOAT,VK_FORMAT_R16G16B16A16_SFLOAT};
    mc7_nr_expand=2;assert(mc7_nr_f32(two,2)==7);
    mc7_nr_expand=0;assert(mc7_nr_f32(two,2)==3);
    /* P94 docked: one FP32 colour only, no B10G11R11 and no new MRT hold. */
    assert(kinds(3,VK_FORMAT_R32_SFLOAT)==1&&kinds(3,VK_FORMAT_R32G32_SFLOAT)==5);
    assert(kinds(3,VK_FORMAT_R32G32B32A32_SFLOAT)==5&&kinds(3,VK_FORMAT_B10G11R11_UFLOAT_PACK32)==0);
    mc7_nr_expand=3;assert(mc7_nr_f32(two,2)==3);
    VkFormat sparse[2]={VK_FORMAT_UNDEFINED,VK_FORMAT_R32G32B32A32_SFLOAT};
    assert(mc7_nr_f32(sparse,2)==5);
    VkFormat mixed[2]={VK_FORMAT_R32G32B32A32_SFLOAT,VK_FORMAT_R8G8B8A8_SRGB};
    assert(mc7_nr_f32(mixed,2)==1);
    assert(mc7_nr_half_format(VK_FORMAT_R16G16_SFLOAT,VK_ATTACHMENT_LOAD_OP_LOAD,VK_ATTACHMENT_STORE_OP_STORE)==2);
    assert(mc7_nr_half_format(VK_FORMAT_R16G16B16A16_SFLOAT,VK_ATTACHMENT_LOAD_OP_LOAD,VK_ATTACHMENT_STORE_OP_STORE)==4);
    assert(!mc7_nr_half_format(VK_FORMAT_R32G32B32A32_SFLOAT,VK_ATTACHMENT_LOAD_OP_LOAD,VK_ATTACHMENT_STORE_OP_STORE));
    assert(!mc7_nr_half_format(VK_FORMAT_R16G16_SFLOAT,VK_ATTACHMENT_LOAD_OP_CLEAR,VK_ATTACHMENT_STORE_OP_STORE));
    assert(!mc7_nr_half_format(VK_FORMAT_R16G16_SFLOAT,VK_ATTACHMENT_LOAD_OP_LOAD,VK_ATTACHMENT_STORE_OP_DONT_CARE));
    setenv("MC7_NARROW_RT","1",1);
    VkAttachmentDescription att={.format=VK_FORMAT_R16G16_SFLOAT,.loadOp=VK_ATTACHMENT_LOAD_OP_LOAD,.storeOp=VK_ATTACHMENT_STORE_OP_STORE};
    VkAttachmentReference ar={.attachment=0};VkSubpassDescription sd={.colorAttachmentCount=1,.pColorAttachments=&ar};
    VkRenderPassCreateInfo ri={.attachmentCount=1,.pAttachments=&att,.subpassCount=1,.pSubpasses=&sd};
    VkRenderPass rp=(VkRenderPass)(uintptr_t)0x123;
    mc7_nr_note_rp1(rp,&ri);assert(mc7_nr_rp_half(rp,0)==2);mc7_nr_rp_del(rp);assert(!mc7_nr_rp_half(rp,0));
    att.loadOp=VK_ATTACHMENT_LOAD_OP_DONT_CARE;mc7_nr_note_rp1(rp,&ri);assert(!mc7_nr_rp_half(rp,0));mc7_nr_rp_del(rp);
    puts("P94 P68 float-target kinds (original / 130 / handheld / docked single target) PASS");
    return 0;
}
