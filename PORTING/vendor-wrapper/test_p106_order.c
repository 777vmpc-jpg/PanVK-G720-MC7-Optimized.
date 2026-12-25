/* SPDX-License-Identifier: GPL-3.0-or-later
 * P106 (118.40.190): the order of the commands around the host's last pass, with the driver's own lines (test_p97.sh cuts them out of
 * mc7_vendor_hal.c into p106_order.inc). The compute shader must be outside the pass, after the host's barrier and before its draw, once a picture. */
#include <assert.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <vulkan/vulkan.h>
#include "mc7_p101_scene.h"
static struct { VkCommandBuffer cb; bool present; } p101_cb;
static pthread_mutex_t p103_mu = PTHREAD_MUTEX_INITIALIZER; static int p103_scene; static uint64_t p103_ms, clock_ = 100000; static unsigned p103_since;
static uint64_t p99_now_ms(void) { return clock_; }
static struct { VkPipelineLayout layout; VkPipeline pipe; PFN_vkCmdBindPipeline bind; PFN_vkCmdBindDescriptorSets sets; PFN_vkCmdPushConstants push; PFN_vkCmdDispatch dispatch; PFN_vkCmdPipelineBarrier barrier; } p106_cs;
static atomic_bool p106_cs_on;
#include "p106_order.inc"
static char got[64]; static uint32_t close_;
static void put(char c) { const size_t n = strlen(got); assert(n < 63); got[n] = c; }
static VKAPI_ATTR void VKAPI_CALL t_bind(VkCommandBuffer c, VkPipelineBindPoint p, VkPipeline x) { (void)c; assert(p == VK_PIPELINE_BIND_POINT_COMPUTE && x == p106_cs.pipe); put('p'); }
static VKAPI_ATTR void VKAPI_CALL t_sets(VkCommandBuffer c, VkPipelineBindPoint p, VkPipelineLayout l, uint32_t f, uint32_t n, const VkDescriptorSet *s, uint32_t d, const uint32_t *o) {
    (void)c; (void)o; assert(!f && n == 1 && !d && s[0] == (VkDescriptorSet)(uintptr_t)77); put(p == VK_PIPELINE_BIND_POINT_COMPUTE ? 's' : 'S'); assert(p != VK_PIPELINE_BIND_POINT_COMPUTE || l == p106_cs.layout); }
static VKAPI_ATTR void VKAPI_CALL t_push(VkCommandBuffer c, VkPipelineLayout l, VkShaderStageFlags f, uint32_t o, uint32_t n, const void *v) { (void)c; assert(l == p106_cs.layout && f == VK_SHADER_STAGE_COMPUTE_BIT && !o && n == 4); memcpy(&close_, v, 4); put('k'); }
static VKAPI_ATTR void VKAPI_CALL t_dispatch(VkCommandBuffer c, uint32_t x, uint32_t y, uint32_t z) { (void)c; assert(x == 1 && y == 1 && z == 1); put('d'); }
static VKAPI_ATTR void VKAPI_CALL t_barrier(VkCommandBuffer c, VkPipelineStageFlags a, VkPipelineStageFlags b, VkDependencyFlags f, uint32_t n, const VkMemoryBarrier *m, uint32_t bn, const VkBufferMemoryBarrier *bb, uint32_t in, const VkImageMemoryBarrier *ib) {
    (void)c; (void)bb; (void)ib; assert(a == VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT && (b & VK_PIPELINE_STAGE_VERTEX_SHADER_BIT) && (b & VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT) && !f && n == 1 && !bn && !in && (m->srcAccessMask & VK_ACCESS_SHADER_WRITE_BIT) && (m->dstAccessMask & VK_ACCESS_SHADER_READ_BIT)); put('b'); }
static VKAPI_ATTR void VKAPI_CALL t_begin(VkCommandBuffer c, const VkRenderingInfo *r) { (void)c; assert(r->renderArea.extent.width == 2712 && r->colorAttachmentCount == 1 && r->pColorAttachments[0].clearValue.color.float32[3] == 1); put('B'); }
/* the host's present: begin, (sets), draw, end; its structures are gone after the call that takes them */
static const char *present(VkCommandBuffer cb, bool shown, bool sets, bool next) {
    memset(got, 0, sizeof got); p101_cb.cb = cb; p101_cb.present = shown;
    { VkRenderingAttachmentInfo a = { .sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO, .clearValue = { .color = { { 0, 0, 0, 1 } } } }; VkBaseInStructure x = { 0 };
      VkRenderingInfo r = { .sType = VK_STRUCTURE_TYPE_RENDERING_INFO, .pNext = next ? &x : NULL, .renderArea = { { 0, 0 }, { 2712, 1220 } }, .layerCount = 1, .colorAttachmentCount = 1, .pColorAttachments = &a };
      if (!p106_later(cb, &r, t_begin)) t_begin(cb, &r);
      memset(&a, 0xee, sizeof a); memset(&r, 0xee, sizeof r); }
    const VkDescriptorSet s = (VkDescriptorSet)(uintptr_t)77;
    if (sets) p106_sets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, (VkPipelineLayout)(uintptr_t)9, 0, 1, &s, 0, NULL);
    p106_begin_now(cb); put('D'); p106_begin_now(cb); put('E');   /* as p101_draw and p68_end_rend start */
    return got;
}
#define IS(want, ...) do { const char *g = present(__VA_ARGS__); if (strcmp(g, want)) { printf("FAIL order %s, not %s (line %d)\n", g, want, __LINE__); return 1; } } while (0)
int main(void) {
    VkCommandBuffer a = (VkCommandBuffer)(uintptr_t)1, b = (VkCommandBuffer)(uintptr_t)2;
    p106_cs.layout = (VkPipelineLayout)(uintptr_t)5; p106_cs.pipe = (VkPipeline)(uintptr_t)6; p106_cs.bind = t_bind; p106_cs.sets = t_sets; p106_cs.push = t_push; p106_cs.dispatch = t_dispatch; p106_cs.barrier = t_barrier;
    atomic_store(&p106_n_sets, t_sets);
    IS("BSDE", a, true, true, false);         /* no compute shader: as the host has it */
    atomic_store(&p106_cs_on, true);
    /* 214: what it is told of the picture: 8 a menu; 2 a scene was drawn for it; 1 and that a replay; 4 none for half a second and a dozen pictures (a stall alone is nothing) */
    IS("pskdbBSDE", a, true, true, false); if (close_ != 8) return 1;
    p103_scene = P101_SCENE_PLAY; p103_ms = clock_; IS("pskdbBSDE", b, true, true, false); if (close_ != 2) return 1;
    p103_scene = P101_SCENE_CLOSE; IS("pskdbBSDE", b, true, true, false); if (close_ != 3) return 1;
    p103_since = 20; IS("pskdbBSDE", b, true, true, false); if (close_ != 1) return 1;
    clock_ += 501; IS("pskdbBSDE", b, true, true, false); if (close_ != 5) return 1;
    p103_since = 3; IS("pskdbBSDE", b, true, true, false); if (close_ != 1) return 1;
    p103_since = 20; clock_ = p103_ms - 1; IS("pskdbBSDE", b, true, true, false); if (close_ != 1) return 1;   /* the scene's clock read after the present's */
    IS("BSDE", a, false, true, false);        /* the overlay, the game's passes */
    IS("BDE", a, true, false, false);         /* a picture with nothing to show */
    IS("BSDE", a, true, true, true);          /* a structure that could not be kept */
    IS("pskdbBSDE", a, true, true, false);
    puts("P106 order PASS"); return 0;
}
