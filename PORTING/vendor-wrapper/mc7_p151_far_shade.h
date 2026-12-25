/* SPDX-License-Identifier: GPL-3.0-or-later */
/* P151 (118.40.213): in FC 27's scenes, replays and close shots the people in the stands are shaded in squares of 2 x 2 pixels.
 *
 * Those pictures cost 28 to 35 ms of GPU where play costs 15, two thirds of it in the pass that draws the scene, and a stand full of people fills half of the picture behind the
 * players. The user does not want a lower resolution and agreed to less work behind the players. With VK_KHR_fragment_shading_rate the picture, its depth and every outline stay at
 * full resolution; only the colour inside is worked out once for four pixels.
 *
 * What is behind the players is told by how it is drawn, not by the names of shaders, which change with the shader library: a vertex shader that is run once per instance and reads its
 * instances from a buffer texture (which the translator turns into an image of rows of 16384: a fetch at x & 0x3fff, x >> 14), as P47 found the crowd to be made. Players, pitch,
 * goal, ball, boards and stands without instances are not drawn so and keep every pixel. Of those pipelines only draws of P151_MANY instances or more (or whose count is the GPU's) in the
 * coloured passes of a close shot (P101 tells it by its depth pass) get the larger square. Everywhere else, play included, it is one pixel, as it was.
 * A pixel shader that drops pixels by itself (more often than the host's one alpha test at the end) keeps every pixel where only what an earlier pass left in the depth is
 * drawn (EQUAL): a square dropped as one would leave a hole where the earlier pass had none.
 *
 * Without the extension or the feature nothing is changed. MC7_FC_FAR_SHADE=<0 off, 1: 2 x 1, 2: 2 x 2>, 2 unless set. */
#ifndef MC7_P151_FAR_SHADE_H
#define MC7_P151_FAR_SHADE_H
#include <vulkan/vulkan.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#ifndef P151_LOG
#define P151_LOG LOGI
#endif
#define P151_EXT "VK_KHR_fragment_shading_rate"
enum { P151_MANY = 16, P151_MODS = 512, P151_PIPES = 1024, P151_BATCH = 32, P151_STATES = 48 };
static inline unsigned p151_level(const char *s) { return !s || !*s ? 2u : !strcmp(s, "0") ? 0u : !strcmp(s, "1") ? 1u : 2u; }
/* May the device be asked for it? The feature is asked of the vendor itself. */
static bool p151_ask(VkPhysicalDevice pd, bool fc, bool listed, PFN_vkGetPhysicalDeviceFeatures2 q, const char *e) {
    if (!fc || !listed || !q || !p151_level(e)) return false;
    VkPhysicalDeviceFragmentShadingRateFeaturesKHR r = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FRAGMENT_SHADING_RATE_FEATURES_KHR};
    VkPhysicalDeviceFeatures2 f = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, .pNext = &r}; q(pd, &f);
    return r.pipelineFragmentShadingRate == VK_TRUE;
}
/* A vertex shader that reads the instance's number and a buffer texture */
static bool p151_crowd(const uint32_t *w, size_t n) {
    if (!w || n < 5 || w[0] != 0x07230203u) return false;
    bool vertex = false, instance = false, fetch = false, row = false;
    for (size_t i = 5; i < n; ) {
        const uint32_t len = w[i] >> 16, op = w[i] & 65535u;
        if (!len || i + len > n) return false;
        if (op == 15 && len > 1) { vertex = w[i + 1] == 0; if (!vertex) return false; }
        else if (op == 71 && len == 4 && w[i + 2] == 11) instance |= w[i + 3] == 43 || w[i + 3] == 6;   /* BuiltIn InstanceIndex, InstanceId */
        else if (op == 43 && len == 4) row |= w[i + 3] == 0x3fffu;
        else if (op == 95) fetch = true;
        i += len;
    }
    return vertex && instance && fetch && row;
}
/* A pixel shader that drops pixels in two places or more */
static bool p151_drops(const uint32_t *w, size_t n) {
    if (!w || n < 5 || w[0] != 0x07230203u) return false;
    bool pixel = false; unsigned k = 0;
    for (size_t i = 5; i < n; ) {
        const uint32_t len = w[i] >> 16, op = w[i] & 65535u;
        if (!len || i + len > n) return false;
        if (op == 15 && len > 1) pixel = w[i + 1] == 4;
        k += op == 252 || op == 4416 || op == 5380;   /* OpKill, OpTerminateInvocation, OpDemoteToHelperInvocation */
        i += len;
    }
    return pixel && k > 1;
}
/* ---- small tables: shaders and pipelines. Written when one is made, read while recording */
struct p151_set { _Atomic(uint64_t) *of; unsigned size; atomic_uint used; };
static _Atomic(uint64_t) p151_mod_of[P151_MODS], p151_pipe_of[P151_PIPES], p151_drop_of[P151_PIPES], p151_dpipe_of[P151_PIPES];
static struct p151_set p151_mods = {p151_mod_of, P151_MODS, 0}, p151_pipes = {p151_pipe_of, P151_PIPES, 0}, p151_droppers = {p151_drop_of, P151_PIPES, 0}, p151_dpipes = {p151_dpipe_of, P151_PIPES, 0};
#define P151_GONE UINT64_MAX
static unsigned p151_at(uint64_t h, unsigned size) { h ^= h >> 17; h *= 0x9e3779b97f4a7c15ull; return (unsigned)(h >> 40) & (size - 1); }
static bool p151_put(struct p151_set *s, uint64_t h) {
    if (!h || h == P151_GONE || atomic_load(&s->used) >= s->size / 4 * 3) return false;
    for (unsigned i = p151_at(h, s->size), k = 0; k < s->size; k++, i = (i + 1) & (s->size - 1)) {
        uint64_t v = atomic_load(&s->of[i]);
        if (v == h) return true;
        if (v && v != P151_GONE) continue;
        if (atomic_compare_exchange_strong(&s->of[i], &v, h)) { atomic_fetch_add(&s->used, 1); return true; }
        k--; i = (i - 1) & (s->size - 1);   /* somebody else's now: look at it again */
    }
    return false;
}
static bool p151_has(const struct p151_set *s, uint64_t h) {
    if (!h || !atomic_load_explicit(&s->used, memory_order_acquire)) return false;
    for (unsigned i = p151_at(h, s->size), k = 0; k < s->size; k++, i = (i + 1) & (s->size - 1)) { const uint64_t v = atomic_load_explicit(&s->of[i], memory_order_acquire); if (v == h) return true; if (!v) return false; }
    return false;
}
static void p151_drop(struct p151_set *s, uint64_t h) {
    if (!h || !atomic_load(&s->used)) return;
    for (unsigned i = p151_at(h, s->size), k = 0; k < s->size; k++, i = (i + 1) & (s->size - 1)) { uint64_t v = atomic_load(&s->of[i]); if (v == h) { if (atomic_compare_exchange_strong(&s->of[i], &v, P151_GONE)) atomic_fetch_sub(&s->used, 1); return; } if (!v) return; }
}
#define P151_H(x) ((uint64_t)(uintptr_t)(x))
static atomic_bool p151_on; static atomic_uint p151_which, p151_n_mods, p151_n_pipes; static atomic_uint_fast64_t p151_draws;
static void p151_result(bool on) {
    atomic_store(&p151_which, p151_level(getenv("MC7_FC_FAR_SHADE"))); atomic_store(&p151_on, on);
    P151_LOG("P151 people in the stands of scenes and replays shaded in squares of 2 x %u: %s (MC7_FC_FAR_SHADE=0 off, 1: 2 x 1, 2: 2 x 2)", atomic_load(&p151_which) == 1 ? 1u : 2u, on ? "on" : "off");
}
/* every module as the host hands it over, with the handle it got */
static void p151_module(VkShaderModule m, const uint32_t *w, size_t n) {
    if (!atomic_load_explicit(&p151_on, memory_order_relaxed)) return;
    if (p151_crowd(w, n)) { if (p151_put(&p151_mods, P151_H(m))) atomic_fetch_add(&p151_n_mods, 1); }
    else p151_drop(&p151_mods, P151_H(m));   /* a handle used again */
    if (p151_drops(w, n)) p151_put(&p151_droppers, P151_H(m)); else p151_drop(&p151_droppers, P151_H(m));
}
static void p151_forget(VkShaderModule m) { p151_drop(&p151_mods, P151_H(m)); p151_drop(&p151_droppers, P151_H(m)); }
/* ---- the driver's own entry points */
#define P151_CALLS(X) X(vkCreateGraphicsPipelines) X(vkDestroyPipeline) X(vkCmdBindPipeline) X(vkCmdSetDepthCompareOp) X(vkCmdDraw) X(vkCmdDrawIndexed) X(vkCmdDrawIndirect) X(vkCmdDrawIndexedIndirect) X(vkCmdDrawIndirectCount) X(vkCmdDrawIndexedIndirectCount)
#define P151_SLOT(n) static _Atomic(PFN_##n) p151_n_##n;
P151_CALLS(P151_SLOT)
#undef P151_SLOT
#define P151_N(n) atomic_load_explicit(&p151_n_##n, memory_order_relaxed)
static _Atomic(PFN_vkCmdSetFragmentShadingRateKHR) p151_set_rate;
static VKAPI_ATTR VkResult VKAPI_CALL p151_vkCreateGraphicsPipelines(VkDevice d, VkPipelineCache c, uint32_t n, const VkGraphicsPipelineCreateInfo *ci, const VkAllocationCallbacks *a, VkPipeline *out) {
    const PFN_vkCreateGraphicsPipelines f = P151_N(vkCreateGraphicsPipelines);
    bool mine[P151_BATCH] = {0}, holes[P151_BATCH] = {0}, any = false;
    for (uint32_t i = 0; ci && i < n && n <= P151_BATCH; i++) {
        const VkPipelineDynamicStateCreateInfo *y = ci[i].pDynamicState; bool plain = y ? !y->pNext && y->dynamicStateCount < P151_STATES : true, vs = false, fs = false;
        for (uint32_t j = 0; y && j < y->dynamicStateCount; j++) plain = plain && y->pDynamicStates[j] != VK_DYNAMIC_STATE_FRAGMENT_SHADING_RATE_KHR;
        for (const VkBaseInStructure *p = ci[i].pNext; p; p = p->pNext) plain = plain && p->sType != VK_STRUCTURE_TYPE_PIPELINE_FRAGMENT_SHADING_RATE_STATE_CREATE_INFO_KHR && p->sType != VK_STRUCTURE_TYPE_PIPELINE_LIBRARY_CREATE_INFO_KHR;
        for (uint32_t j = 0; j < ci[i].stageCount; j++) { vs |= ci[i].pStages[j].stage == VK_SHADER_STAGE_VERTEX_BIT && p151_has(&p151_mods, P151_H(ci[i].pStages[j].module)); if (ci[i].pStages[j].stage == VK_SHADER_STAGE_FRAGMENT_BIT) { fs = true; holes[i] = p151_has(&p151_droppers, P151_H(ci[i].pStages[j].module)); } }
        any |= mine[i] = plain && vs && fs;
    }
    if (!any) return f(d, c, n, ci, a, out);
    struct one { VkPipelineDynamicStateCreateInfo y; VkDynamicState s[P151_STATES]; } *s = calloc(n, sizeof *s); VkGraphicsPipelineCreateInfo *k = s ? malloc(n * sizeof *k) : NULL;
    if (!k) { free(s); return f(d, c, n, ci, a, out); }
    unsigned did = 0;
    for (uint32_t i = 0; i < n; i++) {
        k[i] = ci[i]; if (!mine[i]) continue;
        s[i].y = ci[i].pDynamicState ? *ci[i].pDynamicState : (VkPipelineDynamicStateCreateInfo){.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
        if (s[i].y.dynamicStateCount) memcpy(s[i].s, s[i].y.pDynamicStates, s[i].y.dynamicStateCount * sizeof *s[i].s);
        s[i].s[s[i].y.dynamicStateCount++] = VK_DYNAMIC_STATE_FRAGMENT_SHADING_RATE_KHR; s[i].y.pDynamicStates = s[i].s; k[i].pDynamicState = &s[i].y; did++;
    }
    const VkResult r = f(d, c, n, k, a, out); free(k); free(s);
    if (r == VK_SUCCESS) for (uint32_t i = 0; i < n; i++) {
    if (mine[i] && !p151_put(&p151_pipes, P151_H(out[i]))) {   /* no room: as the host asked, so that no draw is without a rate */
        P151_N(vkDestroyPipeline)(d, out[i], a); did--;
        const VkResult o = f(d, c, 1, &ci[i], a, &out[i]); if (o != VK_SUCCESS) return o;
    } else if (mine[i] && holes[i]) { p151_put(&p151_dpipes, P151_H(out[i])); }
    }
    if (r == VK_SUCCESS && did) { const unsigned t = atomic_fetch_add(&p151_n_pipes, did) + did; if (t == did || !(t & (t - 1))) P151_LOG("P151 %u pipelines of the stands' people, from %u vertex shaders", t, atomic_load(&p151_n_mods)); }
    return r;
}
static VKAPI_ATTR void VKAPI_CALL p151_vkDestroyPipeline(VkDevice d, VkPipeline p, const VkAllocationCallbacks *a) { p151_drop(&p151_pipes, P151_H(p)); p151_drop(&p151_dpipes, P151_H(p)); P151_N(vkDestroyPipeline)(d, p, a); }
/* ---- while recording. The rate belongs to the command buffer and is lost with every pipeline that does not name it, so it is said again after each bind */
static _Thread_local struct { VkCommandBuffer cb; bool mine, holes, close, equal; uint8_t rate; } p151_cb;
static void p151_of(VkCommandBuffer cb) { if (p151_cb.cb != cb) { memset(&p151_cb, 0, sizeof p151_cb); p151_cb.cb = cb; } }
/* P101's word on the pass that begins: a coloured pass of a close shot, scene or replay? */
static void p151_pass(VkCommandBuffer cb, bool close) { if (atomic_load_explicit(&p151_on, memory_order_relaxed)) { p151_of(cb); p151_cb.close = close; } }
static void p151_draw(VkCommandBuffer cb, uint32_t instances) {
    if (p151_cb.cb != cb || !p151_cb.mine) return;
    const bool far = p151_cb.close && instances >= P151_MANY && !(p151_cb.holes && p151_cb.equal); const uint8_t want = far ? 2 : 1;
    if (far) { const uint64_t k = atomic_fetch_add_explicit(&p151_draws, 1, memory_order_relaxed) + 1; if (k == 1 || k == 1000 || k % 100000 == 0) P151_LOG("P151 %llu draws of people in the stands shaded coarser", (unsigned long long)k); }
    if (p151_cb.rate == want) return;
    p151_cb.rate = want;
    const VkExtent2D e = far ? (VkExtent2D){2, atomic_load_explicit(&p151_which, memory_order_relaxed) == 1 ? 1u : 2u} : (VkExtent2D){1, 1};
    const VkFragmentShadingRateCombinerOpKHR keep[2] = {VK_FRAGMENT_SHADING_RATE_COMBINER_OP_KEEP_KHR, VK_FRAGMENT_SHADING_RATE_COMBINER_OP_KEEP_KHR};
    atomic_load_explicit(&p151_set_rate, memory_order_relaxed)(cb, &e, keep);
}
static VKAPI_ATTR void VKAPI_CALL p151_vkCmdBindPipeline(VkCommandBuffer cb, VkPipelineBindPoint b, VkPipeline p) {
    P151_N(vkCmdBindPipeline)(cb, b, p);
    if (b == VK_PIPELINE_BIND_POINT_GRAPHICS) { p151_of(cb); p151_cb.mine = p151_has(&p151_pipes, P151_H(p)); p151_cb.holes = p151_cb.mine && p151_has(&p151_dpipes, P151_H(p)); p151_cb.rate = 0; }
}
static VKAPI_ATTR void VKAPI_CALL p151_vkCmdSetDepthCompareOp(VkCommandBuffer cb, VkCompareOp o) { p151_of(cb); p151_cb.equal = o == VK_COMPARE_OP_EQUAL; P151_N(vkCmdSetDepthCompareOp)(cb, o); }
static VKAPI_ATTR void VKAPI_CALL p151_vkCmdDraw(VkCommandBuffer cb, uint32_t v, uint32_t i, uint32_t fv, uint32_t fi) { p151_draw(cb, i); P151_N(vkCmdDraw)(cb, v, i, fv, fi); }
static VKAPI_ATTR void VKAPI_CALL p151_vkCmdDrawIndexed(VkCommandBuffer cb, uint32_t x, uint32_t i, uint32_t fx, int32_t o, uint32_t fi) { p151_draw(cb, i); P151_N(vkCmdDrawIndexed)(cb, x, i, fx, o, fi); }
static VKAPI_ATTR void VKAPI_CALL p151_vkCmdDrawIndirect(VkCommandBuffer cb, VkBuffer b, VkDeviceSize o, uint32_t n, uint32_t s) { p151_draw(cb, UINT32_MAX); P151_N(vkCmdDrawIndirect)(cb, b, o, n, s); }
static VKAPI_ATTR void VKAPI_CALL p151_vkCmdDrawIndexedIndirect(VkCommandBuffer cb, VkBuffer b, VkDeviceSize o, uint32_t n, uint32_t s) { p151_draw(cb, UINT32_MAX); P151_N(vkCmdDrawIndexedIndirect)(cb, b, o, n, s); }
static VKAPI_ATTR void VKAPI_CALL p151_vkCmdDrawIndirectCount(VkCommandBuffer cb, VkBuffer b, VkDeviceSize o, VkBuffer c, VkDeviceSize co, uint32_t n, uint32_t s) { p151_draw(cb, UINT32_MAX); P151_N(vkCmdDrawIndirectCount)(cb, b, o, c, co, n, s); }
static VKAPI_ATTR void VKAPI_CALL p151_vkCmdDrawIndexedIndirectCount(VkCommandBuffer cb, VkBuffer b, VkDeviceSize o, VkBuffer c, VkDeviceSize co, uint32_t n, uint32_t s) { p151_draw(cb, UINT32_MAX); P151_N(vkCmdDrawIndexedIndirectCount)(cb, b, o, c, co, n, s); }
/* name: as asked for. rate: the device's own vkCmdSetFragmentShadingRateKHR, asked for beside it. A second device keeps its own entry points, as P77. */
static PFN_vkVoidFunction p151_route(const char *name, PFN_vkVoidFunction next, PFN_vkVoidFunction rate) {
    if (!name || !next || !rate || !atomic_load_explicit(&p151_on, memory_order_relaxed)) return next;
    PFN_vkCmdSetFragmentShadingRateKHR none = NULL, mine = (PFN_vkCmdSetFragmentShadingRateKHR)rate;
    if (!atomic_compare_exchange_strong(&p151_set_rate, &none, mine) && none != mine) return next;
#define P151_R(n) if (!strcmp(name, #n) || !strcmp(name, #n "KHR") || !strcmp(name, #n "EXT")) { PFN_##n f = NULL, t = (PFN_##n)next; return atomic_compare_exchange_strong(&p151_n_##n, &f, t) || f == t ? (PFN_vkVoidFunction)p151_##n : next; }
    P151_CALLS(P151_R)
#undef P151_R
    return next;
}
#endif
