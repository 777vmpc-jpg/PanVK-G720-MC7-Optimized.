/* SPDX-License-Identifier: GPL-3.0-or-later
 * P170 (118.40.230): the driver's own lines (cut out of mc7_vendor_hal.c into p170_driver.inc by the workflow) over the passes of a scene and of play, as the GPU profile lists them. */
#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mc7_p170_dof.h"
static unsigned told; static char last[400];
#define LOGI(...) do { snprintf(last, sizeof last, __VA_ARGS__); told++; } while (0)
static bool fc = true; static uint64_t clock_ = 5000;
static bool p1_title(const char *t) { return fc && !strcmp(t, "/0100C49025D3E000"); }
static bool nx_compat_mode(void) { return true; }
#include "p170_driver.inc"
static uint64_t p99_now_ms(void) { return clock_; }
#define H(T, x) ((T)(uintptr_t)(x))
static VkResult pipe_(uint64_t p, uint64_t module, bool blend, VkBlendFactor src, VkBlendFactor dst) {
    VkPipelineShaderStageCreateInfo st[2] = { { .stage = VK_SHADER_STAGE_VERTEX_BIT, .module = H(VkShaderModule, 0x900) }, { .stage = VK_SHADER_STAGE_FRAGMENT_BIT, .module = H(VkShaderModule, module) } };
    VkPipelineColorBlendAttachmentState x = { .blendEnable = blend, .srcColorBlendFactor = src, .dstColorBlendFactor = dst }; VkPipelineColorBlendStateCreateInfo b = { .attachmentCount = 1, .pAttachments = &x };
    VkGraphicsPipelineCreateInfo c[2] = { { .stageCount = 2, .pStages = st, .pColorBlendState = &b }, { .stageCount = 1, .pStages = st } }; VkPipeline out[2] = { H(VkPipeline, p), H(VkPipeline, p + 0x10000) };
    p170_made(2, c, out); return VK_SUCCESS; }
static void bind(VkCommandBuffer cb, uint64_t pipe) { if (atomic_load(&p170_pipes.used)) { if (p170_cb.cb != cb) { p170_cb.cb = cb; p170_cb.w = p170_cb.h = 0; } p170_cb.kind = p170_kind(&p170_pipes, pipe); } }   /* as p68_bind_pipe */
static bool drawn(VkCommandBuffer cb, uint64_t pipe, uint32_t w, uint32_t h) { p170_begin(cb, (VkExtent2D){ w, h }); bind(cb, pipe); return !p170_left_out(cb); }
enum { COPY = 0x1000, ACROSS = 0x2000, DOWN = 0x3000, OVER = 0x4000, OTHER = 0x5000 };
static unsigned scene(VkCommandBuffer cb) {   /* bits: what was drawn */
    unsigned d = 0;
    d |= (unsigned)drawn(cb, OTHER, 1920, 1080) << 0; d |= (unsigned)drawn(cb, COPY, 320, 180) << 1; d |= (unsigned)drawn(cb, COPY, 1920, 1080) << 2; d |= (unsigned)drawn(cb, OTHER, 1920, 1080) << 3;
    d |= (unsigned)drawn(cb, COPY, 960, 540) << 4; d |= (unsigned)drawn(cb, ACROSS, 960, 540) << 5; d |= (unsigned)drawn(cb, DOWN, 960, 540) << 6; d |= (unsigned)drawn(cb, OVER, 1920, 1080) << 7; d |= (unsigned)drawn(cb, OTHER, 1920, 1080) << 8;
    return d; }
int main(void) {
    setenv("DM_TEMP", "x", 1); assert(p170_on());
    VkCommandBuffer a = H(VkCommandBuffer, 1), b = H(VkCommandBuffer, 2);
    assert(scene(a) == 0x1ff);                                        /* nothing known yet: all of it */
    p170_note(H(VkShaderModule, 0x10), P170_COPY); p170_note(H(VkShaderModule, 0x20), P170_BLUR); p170_note(H(VkShaderModule, 0x30), P170_BLUR); p170_note(H(VkShaderModule, 0x40), P170_BLEND); p170_note(H(VkShaderModule, 0x50), P170_NONE);
    pipe_(COPY, 0x10, false, 0, 0); pipe_(ACROSS, 0x20, false, 0, 0); pipe_(DOWN, 0x30, false, 0, 0); pipe_(OTHER, 0x50, false, 0, 0);
    pipe_(OVER, 0x40, true, VK_BLEND_FACTOR_ONE, VK_BLEND_FACTOR_ZERO); assert(told == 1 && strstr(last, "drawn")); assert(scene(a) == 0x1ff && scene(a) == 0x1ff);   /* another blend: as the game has it, the small passes too */
    pipe_(OVER, 0x40, true, VK_BLEND_FACTOR_SRC_ALPHA, VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA); assert(told == 2 && strstr(last, "left out"));
    assert(scene(a) == 0x17f && told == 3);                           /* the first scene picture: the last draw goes */
    clock_ += 33; assert(scene(b) == 0x10f); clock_ += 33; assert(scene(a) == 0x10f);   /* from then on the four of them, and nothing else */
    clock_ += 1000; assert(drawn(a, COPY, 960, 540) && drawn(a, COPY, 320, 180) && drawn(a, OTHER, 1920, 1080));   /* play */
    /* another command buffer begun with nothing bound; a module and a pipeline gone, their handles come again as something else */
    bind(a, OVER); p170_begin(b, (VkExtent2D){ 1920, 1080 }); assert(!p170_left_out(b));
    p170_note(H(VkShaderModule, 0x40), P170_NONE); p170_put(&p170_pipes, OVER, P170_NONE); pipe_(OVER, 0x40, true, VK_BLEND_FACTOR_SRC_ALPHA, VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA); clock_ += 1000; assert(scene(a) == 0x1ff);
    puts("P170 order PASS"); return 0;
}
