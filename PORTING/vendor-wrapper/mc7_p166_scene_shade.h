/* SPDX-License-Identifier: GPL-3.0-or-later */
/* P166 (118.40.225): in FC 27's scenes, replays and close shots the big materials work their colour out once for 2 x 2 pixels.
 *
 * Asked for by the user: more pictures a second in scenes and replays, with simpler textures there if need be. Those pictures cost 20 to 36 ms of GPU where play costs 16, and by the
 * profile of 22 of them four fifths of it is the pass that draws the scene, most of that the pixel shaders of the players, the pitch and the stadium. With
 * VK_KHR_fragment_shading_rate the picture, its depth and every outline stay at the size chosen in the app; only what is inside an outline is worked out for four pixels at once.
 * 213 did this to the people in the stands alone (P151): it gained nothing, as they cost little, and they looked blurred. They are left out here.
 *
 * Which pipelines: a pixel shader of P166_LEAST words or more (as the host made it), whose vertex shader does not draw the people in the stands (told by how it reads its
 * instances, as P47 found them to be made). A pixel shader that drops pixels by itself, more often than the host's one alpha test at the end, is left out: the scene is drawn
 * again over the depth of an earlier pass, and a square dropped as one would leave a hole there. The host's own alpha test is off in that pass (vka_draw.c: the earlier pass cuts).
 * When: from the first coloured pass of a close shot (P101 tells it by its depth pass, in the same picture) to P166_HOLD pictures after the last, so that a shot whose depth pass
 * comes and goes does not change back and forth. Play has one pixel each, as before.
 *
 * Without the extension or the feature nothing is changed. MC7_FC_SCENE_SHADE=<0 off, 1: 2 x 1, 2: 2 x 2>, 2 unless set. */
#ifndef MC7_P166_SCENE_SHADE_H
#define MC7_P166_SCENE_SHADE_H
#include <vulkan/vulkan.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#ifndef P166_LOG
#define P166_LOG LOGI
#endif
#define P166_EXT "VK_KHR_fragment_shading_rate"
enum { P166_LEAST = 4000, P166_HOLD = 8, P166_MODS = 1024, P166_PIPES = 4096, P166_BATCH = 32, P166_STATES = 48 };
static inline unsigned p166_level(const char *s) { return !s || !*s ? 2u : !strcmp(s, "0") ? 0u : !strcmp(s, "1") ? 1u : 2u; }
/* May the device be asked for it? The feature is asked of the vendor itself. */
static bool p166_ask(VkPhysicalDevice pd, bool fc, bool listed, PFN_vkGetPhysicalDeviceFeatures2 q, const char *e) {
    if (!fc || !listed || !q || !p166_level(e)) return false;
    VkPhysicalDeviceFragmentShadingRateFeaturesKHR r = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FRAGMENT_SHADING_RATE_FEATURES_KHR};
    VkPhysicalDeviceFeatures2 f = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, .pNext = &r}; q(pd, &f);
    return r.pipelineFragmentShadingRate == VK_TRUE;
}
/* A vertex shader that reads the instance's number and a buffer texture */
static bool p166_crowd(const uint32_t *w, size_t n) {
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
static bool p166_pixel(const uint32_t *w, size_t n) {
    for (size_t i = 5; i < n; ) { const uint32_t len = w[i] >> 16; if (!len || i + len > n) return false; if ((w[i] & 65535u) == 15 && len > 1) return w[i + 1] == 4; i += len; }
    return false;
}
/* A pixel shader that drops pixels in two places or more */
static bool p166_drops(const uint32_t *w, size_t n) {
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
struct p166_set { _Atomic(uint64_t) *of; unsigned size; atomic_uint used; };
static _Atomic(uint64_t) p166_mod_of[P166_MODS], p166_vs_of[P166_MODS], p166_pipe_of[P166_PIPES];
static struct p166_set p166_mods = {p166_mod_of, P166_MODS, 0}, p166_people = {p166_vs_of, P166_MODS, 0}, p166_pipes = {p166_pipe_of, P166_PIPES, 0};
#define P166_GONE UINT64_MAX
static unsigned p166_at(uint64_t h, unsigned size) { h ^= h >> 17; h *= 0x9e3779b97f4a7c15ull; return (unsigned)(h >> 40) & (size - 1); }
static bool p166_put(struct p166_set *s, uint64_t h) {
    if (!h || h == P166_GONE || atomic_load(&s->used) >= s->size / 4 * 3) return false;
    for (unsigned i = p166_at(h, s->size), k = 0; k < s->size; k++, i = (i + 1) & (s->size - 1)) {
        uint64_t v = atomic_load(&s->of[i]);
        if (v == h) return true;
        if (v && v != P166_GONE) continue;
        if (atomic_compare_exchange_strong(&s->of[i], &v, h)) { atomic_fetch_add(&s->used, 1); return true; }
        k--; i = (i - 1) & (s->size - 1);   /* somebody else's now: look at it again */
    }
    return false;
}
static bool p166_has(const struct p166_set *s, uint64_t h) {
    if (!h || !atomic_load_explicit(&s->used, memory_order_acquire)) return false;
    for (unsigned i = p166_at(h, s->size), k = 0; k < s->size; k++, i = (i + 1) & (s->size - 1)) { const uint64_t v = atomic_load_explicit(&s->of[i], memory_order_acquire); if (v == h) return true; if (!v) return false; }
    return false;
}
static void p166_drop(struct p166_set *s, uint64_t h) {
    if (!h || !atomic_load(&s->used)) return;
    for (unsigned i = p166_at(h, s->size), k = 0; k < s->size; k++, i = (i + 1) & (s->size - 1)) { uint64_t v = atomic_load(&s->of[i]); if (v == h) { if (atomic_compare_exchange_strong(&s->of[i], &v, P166_GONE)) atomic_fetch_sub(&s->used, 1); return; } if (!v) return; }
}
#define P166_H(x) ((uint64_t)(uintptr_t)(x))
static atomic_bool p166_on; static atomic_uint p166_which, p166_n_pipes;
static void p166_result(bool on) {
    atomic_store(&p166_which, p166_level(getenv("MC7_FC_SCENE_SHADE"))); atomic_store(&p166_on, on);
    P166_LOG("P166 players, pitch and stadium of scenes and replays coloured in squares of 2 x %u: %s (MC7_FC_SCENE_SHADE=0 off, 1: 2 x 1, 2: 2 x 2)", atomic_load(&p166_which) == 1 ? 1u : 2u, on ? "on" : "off");
}
/* every module as the host hands it over, with the handle it got */
static void p166_module(VkShaderModule m, const uint32_t *w, size_t n) {
    if (!atomic_load_explicit(&p166_on, memory_order_relaxed)) return;
    if (n >= P166_LEAST && w && w[0] == 0x07230203u && p166_pixel(w, n) && !p166_drops(w, n)) p166_put(&p166_mods, P166_H(m)); else p166_drop(&p166_mods, P166_H(m));   /* a handle used again */
    if (p166_crowd(w, n)) p166_put(&p166_people, P166_H(m)); else p166_drop(&p166_people, P166_H(m));
}
static void p166_forget(VkShaderModule m) { p166_drop(&p166_mods, P166_H(m)); p166_drop(&p166_people, P166_H(m)); }
/* Is this pass drawn coarser? kind: the scene a pass begins (0 none, 1 play or a menu, 2 a close shot), over: a coloured pass drawn over the scene before it. One caller at a time. */
struct p166_state { unsigned hold; bool far; };
static bool p166_step(struct p166_state *s, int kind, bool over) {
    if (kind == 2) { s->hold = P166_HOLD; s->far = true; }
    else if (kind == 1) { s->far = s->hold > 0; if (s->hold) s->hold--; }
    else if (!over) return false;
    return s->far;
}
/* ---- the driver's own entry points */
#define P166_CALLS(X) X(vkCreateGraphicsPipelines) X(vkDestroyPipeline) X(vkCmdBindPipeline)
#define P166_SLOT(n) static _Atomic(PFN_##n) p166_n_##n;
P166_CALLS(P166_SLOT)
#undef P166_SLOT
#define P166_N(n) atomic_load_explicit(&p166_n_##n, memory_order_relaxed)
static _Atomic(PFN_vkCmdSetFragmentShadingRateKHR) p166_set_rate;
static VKAPI_ATTR VkResult VKAPI_CALL p166_vkCreateGraphicsPipelines(VkDevice d, VkPipelineCache c, uint32_t n, const VkGraphicsPipelineCreateInfo *ci, const VkAllocationCallbacks *a, VkPipeline *out) {
    const PFN_vkCreateGraphicsPipelines f = P166_N(vkCreateGraphicsPipelines);
    bool mine[P166_BATCH] = {0}, any = false;
    for (uint32_t i = 0; ci && i < n && n <= P166_BATCH; i++) {
        const VkPipelineDynamicStateCreateInfo *y = ci[i].pDynamicState; bool plain = y ? !y->pNext && y->dynamicStateCount < P166_STATES : true, people = false, fs = false;
        for (uint32_t j = 0; y && j < y->dynamicStateCount; j++) plain = plain && y->pDynamicStates[j] != VK_DYNAMIC_STATE_FRAGMENT_SHADING_RATE_KHR;
        for (const VkBaseInStructure *p = ci[i].pNext; p; p = p->pNext) plain = plain && p->sType != VK_STRUCTURE_TYPE_PIPELINE_FRAGMENT_SHADING_RATE_STATE_CREATE_INFO_KHR && p->sType != VK_STRUCTURE_TYPE_PIPELINE_LIBRARY_CREATE_INFO_KHR;
        for (uint32_t j = 0; j < ci[i].stageCount; j++) { const VkPipelineShaderStageCreateInfo *t = &ci[i].pStages[j]; if (t->stage == VK_SHADER_STAGE_FRAGMENT_BIT) fs = p166_has(&p166_mods, P166_H(t->module)); else people |= p166_has(&p166_people, P166_H(t->module)); }
        any |= mine[i] = plain && fs && !people;
    }
    if (!any) return f(d, c, n, ci, a, out);
    struct one { VkPipelineDynamicStateCreateInfo y; VkDynamicState s[P166_STATES]; } *s = calloc(n, sizeof *s); VkGraphicsPipelineCreateInfo *k = s ? malloc(n * sizeof *k) : NULL;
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
        if (mine[i] && !p166_put(&p166_pipes, P166_H(out[i]))) {   /* no room: as the host asked, so that no draw is without a rate */
            P166_N(vkDestroyPipeline)(d, out[i], a); did--;
            const VkResult o = f(d, c, 1, &ci[i], a, &out[i]); if (o != VK_SUCCESS) return o;
        }
    }
    if (r == VK_SUCCESS && did) { const unsigned t = atomic_fetch_add(&p166_n_pipes, did) + did; if (t == did || !(t & (t - 1))) P166_LOG("P166 %u pipelines of big materials ready for it", t); }
    return r;
}
static VKAPI_ATTR void VKAPI_CALL p166_vkDestroyPipeline(VkDevice d, VkPipeline p, const VkAllocationCallbacks *a) { p166_drop(&p166_pipes, P166_H(p)); P166_N(vkDestroyPipeline)(d, p, a); }
/* ---- while recording. The rate belongs to the command buffer and is lost with every pipeline that does not name it, so it is said after each bind of one that does */
static _Thread_local struct { VkCommandBuffer cb; bool mine, far; } p166_cb;
static void p166_say(VkCommandBuffer cb) {
    const VkExtent2D e = p166_cb.far ? (VkExtent2D){2, atomic_load_explicit(&p166_which, memory_order_relaxed) == 1 ? 1u : 2u} : (VkExtent2D){1, 1};
    const VkFragmentShadingRateCombinerOpKHR keep[2] = {VK_FRAGMENT_SHADING_RATE_COMBINER_OP_KEEP_KHR, VK_FRAGMENT_SHADING_RATE_COMBINER_OP_KEEP_KHR};
    atomic_load_explicit(&p166_set_rate, memory_order_relaxed)(cb, &e, keep);
}
/* P101's word on each render pass, before it begins */
static void p166_pass(VkCommandBuffer cb, bool far) {
    if (!atomic_load_explicit(&p166_on, memory_order_relaxed)) return;
    if (p166_cb.cb != cb) { p166_cb.cb = cb; p166_cb.mine = false; p166_cb.far = false; }
    if (p166_cb.far == far) return;
    p166_cb.far = far; if (p166_cb.mine) p166_say(cb);   /* bound before the pass began */
}
static VKAPI_ATTR void VKAPI_CALL p166_vkCmdBindPipeline(VkCommandBuffer cb, VkPipelineBindPoint b, VkPipeline p) {
    P166_N(vkCmdBindPipeline)(cb, b, p);
    if (b != VK_PIPELINE_BIND_POINT_GRAPHICS) return;
    if (p166_cb.cb != cb) { p166_cb.cb = cb; p166_cb.far = false; }
    if ((p166_cb.mine = p166_has(&p166_pipes, P166_H(p)))) p166_say(cb);
}
/* name: as asked for. rate: the device's own vkCmdSetFragmentShadingRateKHR, asked for beside it. A second device keeps its own entry points, as P77. */
static PFN_vkVoidFunction p166_route(const char *name, PFN_vkVoidFunction next, PFN_vkVoidFunction rate) {
    if (!name || !next || !rate || !atomic_load_explicit(&p166_on, memory_order_relaxed)) return next;
    PFN_vkCmdSetFragmentShadingRateKHR none = NULL, mine = (PFN_vkCmdSetFragmentShadingRateKHR)rate;
    if (!atomic_compare_exchange_strong(&p166_set_rate, &none, mine) && none != mine) return next;
#define P166_R(n) if (!strcmp(name, #n) || !strcmp(name, #n "KHR") || !strcmp(name, #n "EXT")) { PFN_##n f = NULL, t = (PFN_##n)next; return atomic_compare_exchange_strong(&p166_n_##n, &f, t) || f == t ? (PFN_vkVoidFunction)p166_##n : next; }
    P166_CALLS(P166_R)
#undef P166_R
    return next;
}
#endif
