/* SPDX-License-Identifier: GPL-3.0-or-later */
/* P150 (118.40.213, back in 234): FC 27's shadow map twice as large on each side.
 *
 * The game draws the shadows of players and goal into one map of 1024 x 1024 with 16 bits of depth, once a picture. On the pitch one of its texels is wider than an arm or a
 * goal post: P148 (212) made the edge less blurred and what came to light were the map's own stairs, a wavy post and a player as a blob. More detail has to come from the map. In
 * 213 it became 1536 x 1536 and no difference was seen: an edge 1.8 times as sharp. 2048 x 2048 with P148 at 1.4 makes it 2.8 times as sharp: 8 MiB in place of 2, one pass a picture
 * whose time is spent on its vertices (0.7 to 4 ms).
 *
 * Neither game nor host know. An image with 16 bits of depth, 1024 x 1024, one level, one sample, that is a depth target is made larger, and wherever it is drawn to all that
 * is counted in pixels grows with it: the framebuffer (a second one of the larger size is made beside each that fits, for the host names the image only when the pass begins), the
 * area, viewport, scissor and the rectangles cleared inside the pass. What the host set last comes back at the pass's end. Its barriers, views and whole clears name no size.
 * A copy between two such images grows as well, and a blit on whichever side is one; a copy from or to anything else is left as it is and named in the log (none known: the game only samples the map).
 *
 * The materials look a shadow up in texels of the size the game's constants give (1024). p150_lookup() makes them ask the texture, as the host's own words right behind already do:
 * u = fma(p, C.x, 0.5), floor(u) C.z + 1/(512 size) becomes u = fma(p, size, 0.5), floor(u) (1/size) + the same, in both filters they have. With a map of the game's own size
 * nothing changes. 234: the shadow mask of the whole picture (5eaf3662815ee289, nine gathers, sum / 61) keeps its size as a whole number and was missed in 213: on the map of 1536 it went on
 * by the grid of 1024 and its light jumped by a quarter at every texel (0.24; 0.014 in the game's own, 0.028 now), stairs where the larger map should have made them smaller. It asks as well.
 * The constants are known by that very shape, on a texture that is read by gathers with a depth test. Where they are not found the game's grid stays.
 *
 * It sits below every other part of the driver (P125 still sees the pass of 1024). 241 defaults to 1536 x 1536 now that 5eaf3662815ee289 queries textureSize (44% less raster/PCF work than 2048); MC7_FC_SHADOW_SIZE=<1024 to 2048, steps of 128>, 1536 unless set; 0 or 1024 off. */
#ifndef MC7_P150_SHADOW_SIZE_H
#define MC7_P150_SHADOW_SIZE_H
#include <vulkan/vulkan.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#ifndef P150_LOG
#define P150_LOG LOGI
#endif
enum { P150_SIDE = 1024, P150_SIZE = 1536, P150_KEPT = 128, P150_VPS = 16, P150_RECTS = 32 };
static inline uint32_t p150_size_of(const char *s) {
    if (!s || !*s) return P150_SIZE;
    char *end; const long v = strtol(s, &end, 10);
    if (*end || v < 0) return P150_SIZE;
    return v <= P150_SIDE ? (uint32_t)P150_SIDE : v >= 2048 ? 2048u : (uint32_t)(v / 128 * 128);
}
static uint32_t p150_size(void) {
    static atomic_uint v; uint32_t k = atomic_load_explicit(&v, memory_order_relaxed);
    if (!k) { k = p150_size_of(getenv("MC7_FC_SHADOW_SIZE")); atomic_store_explicit(&v, k, memory_order_relaxed); }
    return k;
}
/* ---- what was made larger: images, their views, framebuffers with a larger one beside them */
struct p150_set { _Atomic(uint64_t) of[P150_KEPT], to[P150_KEPT]; atomic_uint used; };
static struct p150_set p150_images, p150_views, p150_fbs;
static bool p150_put(struct p150_set *s, uint64_t h, uint64_t to) {
    for (unsigned i = 0; i < P150_KEPT; i++) {
        uint64_t none = 0;
        if (!atomic_compare_exchange_strong(&s->of[i], &none, UINT64_MAX)) continue;   /* taken, not yet to be found */
        atomic_store(&s->to[i], to); atomic_store(&s->of[i], h);
        unsigned u = atomic_load(&s->used); while (u < i + 1 && !atomic_compare_exchange_weak(&s->used, &u, i + 1)) { }
        return true;
    }
    return false;
}
static uint64_t p150_get(struct p150_set *s, uint64_t h) {   /* 0: not one of them */
    const unsigned n = atomic_load_explicit(&s->used, memory_order_acquire);
    if (h) for (unsigned i = 0; i < n; i++) if (atomic_load_explicit(&s->of[i], memory_order_acquire) == h) return atomic_load_explicit(&s->to[i], memory_order_relaxed);
    return 0;
}
static uint64_t p150_take(struct p150_set *s, uint64_t h) {
    const unsigned n = atomic_load_explicit(&s->used, memory_order_acquire);
    if (h) for (unsigned i = 0; i < n; i++) if (atomic_load(&s->of[i]) == h) { const uint64_t t = atomic_load(&s->to[i]); atomic_store(&s->of[i], 0); return t; }
    return 0;
}
#define P150_H(x) ((uint64_t)(uintptr_t)(x))
/* ---- sizes: x of the map's 1024 in the larger one; an end is rounded up, a start down */
static inline int32_t p150_low(int64_t x) { const int64_t p = x * p150_size(); return (int32_t)(p >= 0 ? p / P150_SIDE : -((-p + P150_SIDE - 1) / P150_SIDE)); }
static inline int32_t p150_high(int64_t x) { return -p150_low(-x); }
static VkRect2D p150_rect(VkRect2D r) {
    const int64_t x1 = (int64_t)r.offset.x + r.extent.width, y1 = (int64_t)r.offset.y + r.extent.height;
    VkRect2D o; o.offset.x = p150_low(r.offset.x); o.offset.y = p150_low(r.offset.y);
    o.extent.width = x1 >= INT32_MAX / 2 ? r.extent.width : (uint32_t)(p150_high(x1) - o.offset.x); o.extent.height = y1 >= INT32_MAX / 2 ? r.extent.height : (uint32_t)(p150_high(y1) - o.offset.y);
    return o;
}
static VkViewport p150_vp(VkViewport v) { const float k = (float)p150_size() / P150_SIDE; v.x *= k; v.y *= k; v.width *= k; v.height *= k; return v; }
/* ---- the driver's own entry points */
#define P150_CALLS(X) X(vkCreateImage) X(vkDestroyImage) X(vkCreateImageView) X(vkDestroyImageView) X(vkCreateFramebuffer) X(vkDestroyFramebuffer) X(vkCmdBeginRenderPass) X(vkCmdEndRenderPass) \
    X(vkCmdSetViewport) X(vkCmdSetScissor) X(vkCmdClearAttachments) X(vkCmdCopyImage) X(vkCmdBlitImage) X(vkCmdCopyBufferToImage) X(vkCmdCopyImageToBuffer)
#define P150_SLOT(n) static _Atomic(PFN_##n) p150_n_##n;
P150_CALLS(P150_SLOT)
static _Atomic(PFN_vkCmdBeginRendering) p150_n_begin; static _Atomic(PFN_vkCmdEndRendering) p150_n_end;
#undef P150_SLOT
#define P150_N(n) atomic_load_explicit(&p150_n_##n, memory_order_relaxed)
static atomic_uint p150_made, p150_passes, p150_foreign;
static bool p150_fits(const VkImageCreateInfo *c) {
    return c && c->imageType == VK_IMAGE_TYPE_2D && c->format == VK_FORMAT_D16_UNORM && c->extent.width == P150_SIDE && c->extent.height == P150_SIDE && c->extent.depth == 1 && c->mipLevels == 1
        && c->samples == VK_SAMPLE_COUNT_1_BIT && c->tiling == VK_IMAGE_TILING_OPTIMAL && (c->usage & VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT) && (c->usage & VK_IMAGE_USAGE_SAMPLED_BIT)
        && !(c->flags & (VK_IMAGE_CREATE_SPARSE_BINDING_BIT | VK_IMAGE_CREATE_ALIAS_BIT));
}
static VKAPI_ATTR VkResult VKAPI_CALL p150_vkCreateImage(VkDevice d, const VkImageCreateInfo *c, const VkAllocationCallbacks *a, VkImage *out) {
    if (!p150_fits(c)) return P150_N(vkCreateImage)(d, c, a, out);
    VkImageCreateInfo m = *c; m.extent.width = m.extent.height = p150_size();
    VkResult r = P150_N(vkCreateImage)(d, &m, a, out);
    if (r == VK_SUCCESS && !p150_put(&p150_images, P150_H(*out), 1)) { P150_N(vkDestroyImage)(d, *out, a); r = VK_ERROR_UNKNOWN; }
    if (r != VK_SUCCESS) return P150_N(vkCreateImage)(d, c, a, out);
    const unsigned k = atomic_fetch_add(&p150_made, 1) + 1;
    if (!(k & (k - 1))) P150_LOG("P150 shadow map: %u made %u x %u in place of %u x %u, %u layers (MC7_FC_SHADOW_SIZE=1024 to 2048, 0 off)", k, m.extent.width, m.extent.height, c->extent.width, c->extent.height, c->arrayLayers);
    return r;
}
static VKAPI_ATTR void VKAPI_CALL p150_vkDestroyImage(VkDevice d, VkImage i, const VkAllocationCallbacks *a) { p150_take(&p150_images, P150_H(i)); P150_N(vkDestroyImage)(d, i, a); }
static VKAPI_ATTR VkResult VKAPI_CALL p150_vkCreateImageView(VkDevice d, const VkImageViewCreateInfo *c, const VkAllocationCallbacks *a, VkImageView *out) {
    const VkResult r = P150_N(vkCreateImageView)(d, c, a, out);
    if (r == VK_SUCCESS && p150_get(&p150_images, P150_H(c->image)) && !p150_put(&p150_views, P150_H(*out), 1)) P150_LOG("P150 shadow map: more views than counted on");
    return r;
}
static VKAPI_ATTR void VKAPI_CALL p150_vkDestroyImageView(VkDevice d, VkImageView v, const VkAllocationCallbacks *a) { p150_take(&p150_views, P150_H(v)); P150_N(vkDestroyImageView)(d, v, a); }
/* One attachment of the map's size, named when the pass begins: a larger one beside it, for the passes that turn out to draw into the map */
static VKAPI_ATTR VkResult VKAPI_CALL p150_vkCreateFramebuffer(VkDevice d, const VkFramebufferCreateInfo *c, const VkAllocationCallbacks *a, VkFramebuffer *out) {
    const VkFramebufferAttachmentsCreateInfo *n = NULL;
    if (c->attachmentCount == 1 && c->width == P150_SIDE && c->height == P150_SIDE) {
        if (!(c->flags & VK_FRAMEBUFFER_CREATE_IMAGELESS_BIT)) {
            if (!c->pAttachments || !p150_get(&p150_views, P150_H(c->pAttachments[0]))) return P150_N(vkCreateFramebuffer)(d, c, a, out);
            VkFramebufferCreateInfo m = *c; m.width = m.height = p150_size();
            const VkResult r = P150_N(vkCreateFramebuffer)(d, &m, a, out);
            if (r == VK_SUCCESS) p150_put(&p150_fbs, P150_H(*out), P150_H(*out));
            return r;
        }
        for (const VkBaseInStructure *p = c->pNext; p; p = p->pNext) if (p->sType == VK_STRUCTURE_TYPE_FRAMEBUFFER_ATTACHMENTS_CREATE_INFO) n = (const void *)p;
    }
    const VkResult r = P150_N(vkCreateFramebuffer)(d, c, a, out);
    if (r != VK_SUCCESS || !n || n->attachmentImageInfoCount != 1 || n != c->pNext || n->pNext) return r;
    const VkFramebufferAttachmentImageInfo *i = n->pAttachmentImageInfos;
    if (i->width != P150_SIDE || i->height != P150_SIDE || !(i->usage & VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT)) return r;
    VkFramebufferAttachmentImageInfo big = *i; big.width = big.height = p150_size();
    VkFramebufferAttachmentsCreateInfo nb = *n; nb.pAttachmentImageInfos = &big;
    VkFramebufferCreateInfo m = *c; m.pNext = &nb; m.width = m.height = p150_size(); VkFramebuffer f = VK_NULL_HANDLE;
    if (P150_N(vkCreateFramebuffer)(d, &m, a, &f) == VK_SUCCESS && !p150_put(&p150_fbs, P150_H(*out), P150_H(f))) P150_N(vkDestroyFramebuffer)(d, f, a);
    return r;
}
static VKAPI_ATTR void VKAPI_CALL p150_vkDestroyFramebuffer(VkDevice d, VkFramebuffer f, const VkAllocationCallbacks *a) {
    const uint64_t big = p150_take(&p150_fbs, P150_H(f));
    if (big && big != P150_H(f)) P150_N(vkDestroyFramebuffer)(d, (VkFramebuffer)(uintptr_t)big, a);
    P150_N(vkDestroyFramebuffer)(d, f, a);
}
/* ---- inside a pass that draws into it. What the host set last, in its own pixels; one recorder to a command buffer at a time, as P125 */
static _Thread_local struct { VkCommandBuffer cb; bool in, vp, sc; VkViewport v; VkRect2D s; } p150_cb;
static void p150_of(VkCommandBuffer cb) { if (p150_cb.cb != cb) { memset(&p150_cb, 0, sizeof p150_cb); p150_cb.cb = cb; } }
static void p150_enter(VkCommandBuffer cb) {
    p150_of(cb); p150_cb.in = true;
    if (p150_cb.vp) { const VkViewport v = p150_vp(p150_cb.v); P150_N(vkCmdSetViewport)(cb, 0, 1, &v); }
    if (p150_cb.sc) { const VkRect2D s = p150_rect(p150_cb.s); P150_N(vkCmdSetScissor)(cb, 0, 1, &s); }
    atomic_fetch_add_explicit(&p150_passes, 1, memory_order_relaxed);
}
static void p150_leave(VkCommandBuffer cb) {
    if (p150_cb.cb != cb || !p150_cb.in) return;
    p150_cb.in = false;
    if (p150_cb.vp) P150_N(vkCmdSetViewport)(cb, 0, 1, &p150_cb.v);
    if (p150_cb.sc) P150_N(vkCmdSetScissor)(cb, 0, 1, &p150_cb.s);
}
static inline bool p150_in(VkCommandBuffer cb) { return p150_cb.in && p150_cb.cb == cb; }
static VKAPI_ATTR void VKAPI_CALL p150_vkCmdBeginRenderPass(VkCommandBuffer cb, const VkRenderPassBeginInfo *b, VkSubpassContents s) {
    if (p150_cb.cb == cb) p150_cb.in = false;
    uint64_t big = 0;
    if (atomic_load_explicit(&p150_fbs.used, memory_order_relaxed) && b->renderArea.extent.width <= P150_SIDE && (big = p150_get(&p150_fbs, P150_H(b->framebuffer))) && big != P150_H(b->framebuffer)) {
        const VkRenderPassAttachmentBeginInfo *n = NULL;
        for (const VkBaseInStructure *p = b->pNext; p; p = p->pNext) if (p->sType == VK_STRUCTURE_TYPE_RENDER_PASS_ATTACHMENT_BEGIN_INFO) n = (const void *)p;
        if (!n || n->attachmentCount != 1 || !p150_get(&p150_views, P150_H(n->pAttachments[0]))) big = 0;   /* another depth target of that size */
    }
    if (!big) { P150_N(vkCmdBeginRenderPass)(cb, b, s); return; }
    VkRenderPassBeginInfo m = *b; m.framebuffer = (VkFramebuffer)(uintptr_t)big; m.renderArea = p150_rect(b->renderArea);
    P150_N(vkCmdBeginRenderPass)(cb, &m, s);
    if (s == VK_SUBPASS_CONTENTS_INLINE) p150_enter(cb);
}
static VKAPI_ATTR void VKAPI_CALL p150_vkCmdEndRenderPass(VkCommandBuffer cb) { P150_N(vkCmdEndRenderPass)(cb); p150_leave(cb); }
static VKAPI_ATTR void VKAPI_CALL p150_begin(VkCommandBuffer cb, const VkRenderingInfo *i) {   /* a host without render passes */
    const PFN_vkCmdBeginRendering f = atomic_load_explicit(&p150_n_begin, memory_order_relaxed);
    if (p150_cb.cb == cb) p150_cb.in = false;
    if (i->colorAttachmentCount || !i->pDepthAttachment || !p150_get(&p150_views, P150_H(i->pDepthAttachment->imageView))) { f(cb, i); return; }
    VkRenderingInfo m = *i; m.renderArea = p150_rect(i->renderArea); f(cb, &m); p150_enter(cb);
}
static VKAPI_ATTR void VKAPI_CALL p150_end(VkCommandBuffer cb) { atomic_load_explicit(&p150_n_end, memory_order_relaxed)(cb); p150_leave(cb); }
static VKAPI_ATTR void VKAPI_CALL p150_vkCmdSetViewport(VkCommandBuffer cb, uint32_t first, uint32_t n, const VkViewport *v) {
    p150_of(cb); if (!first && n) { p150_cb.v = v[0]; p150_cb.vp = true; }
    if (!p150_cb.in || n > P150_VPS) { P150_N(vkCmdSetViewport)(cb, first, n, v); return; }
    VkViewport m[P150_VPS]; for (uint32_t i = 0; i < n; i++) m[i] = p150_vp(v[i]);
    P150_N(vkCmdSetViewport)(cb, first, n, m);
}
static VKAPI_ATTR void VKAPI_CALL p150_vkCmdSetScissor(VkCommandBuffer cb, uint32_t first, uint32_t n, const VkRect2D *s) {
    p150_of(cb); if (!first && n) { p150_cb.s = s[0]; p150_cb.sc = true; }
    if (!p150_cb.in || n > P150_VPS) { P150_N(vkCmdSetScissor)(cb, first, n, s); return; }
    VkRect2D m[P150_VPS]; for (uint32_t i = 0; i < n; i++) m[i] = p150_rect(s[i]);
    P150_N(vkCmdSetScissor)(cb, first, n, m);
}
static VKAPI_ATTR void VKAPI_CALL p150_vkCmdClearAttachments(VkCommandBuffer cb, uint32_t na, const VkClearAttachment *a, uint32_t n, const VkClearRect *r) {
    if (!p150_in(cb)) { P150_N(vkCmdClearAttachments)(cb, na, a, n, r); return; }
    for (uint32_t i = 0; i < n; i += P150_RECTS) {
        VkClearRect m[P150_RECTS]; const uint32_t k = n - i < P150_RECTS ? n - i : P150_RECTS;
        for (uint32_t j = 0; j < k; j++) { m[j] = r[i + j]; m[j].rect = p150_rect(r[i + j].rect); }
        P150_N(vkCmdClearAttachments)(cb, na, a, k, m);
    }
}
static void p150_other(const char *what) { if (atomic_fetch_add_explicit(&p150_foreign, 1, memory_order_relaxed) < 4) P150_LOG("P150 shadow map: %s with something of the game's own size, a part of it only", what); }
static VKAPI_ATTR void VKAPI_CALL p150_vkCmdCopyImage(VkCommandBuffer cb, VkImage s, VkImageLayout sl, VkImage t, VkImageLayout tl, uint32_t n, const VkImageCopy *r) {
    const bool a = p150_get(&p150_images, P150_H(s)) != 0, b = p150_get(&p150_images, P150_H(t)) != 0;
    if (!a || !b) { if (a || b) p150_other("copied"); P150_N(vkCmdCopyImage)(cb, s, sl, t, tl, n, r); return; }
    for (uint32_t i = 0; i < n; i++) {
        VkImageCopy m = r[i]; const VkRect2D q = p150_rect((VkRect2D){{r[i].srcOffset.x, r[i].srcOffset.y}, {r[i].extent.width, r[i].extent.height}});
        m.srcOffset.x = q.offset.x; m.srcOffset.y = q.offset.y; m.extent.width = q.extent.width; m.extent.height = q.extent.height; m.dstOffset.x = p150_low(r[i].dstOffset.x); m.dstOffset.y = p150_low(r[i].dstOffset.y);
        if (m.dstOffset.x + m.extent.width > p150_size()) m.extent.width = p150_size() - (uint32_t)m.dstOffset.x;
        if (m.dstOffset.y + m.extent.height > p150_size()) m.extent.height = p150_size() - (uint32_t)m.dstOffset.y;
        P150_N(vkCmdCopyImage)(cb, s, sl, t, tl, 1, &m);
    }
}
static VKAPI_ATTR void VKAPI_CALL p150_vkCmdBlitImage(VkCommandBuffer cb, VkImage s, VkImageLayout sl, VkImage t, VkImageLayout tl, uint32_t n, const VkImageBlit *r, VkFilter f) {
    const bool a = p150_get(&p150_images, P150_H(s)) != 0, b = p150_get(&p150_images, P150_H(t)) != 0;
    if (!a && !b) { P150_N(vkCmdBlitImage)(cb, s, sl, t, tl, n, r, f); return; }
    for (uint32_t i = 0; i < n; i++) {
        VkImageBlit m = r[i];
        for (unsigned j = 0; j < 2; j++) {
            if (a) { m.srcOffsets[j].x = p150_low(m.srcOffsets[j].x); m.srcOffsets[j].y = p150_low(m.srcOffsets[j].y); }
            if (b) { m.dstOffsets[j].x = p150_low(m.dstOffsets[j].x); m.dstOffsets[j].y = p150_low(m.dstOffsets[j].y); }
        }
        P150_N(vkCmdBlitImage)(cb, s, sl, t, tl, 1, &m, f);
    }
}
static VKAPI_ATTR void VKAPI_CALL p150_vkCmdCopyBufferToImage(VkCommandBuffer cb, VkBuffer s, VkImage t, VkImageLayout l, uint32_t n, const VkBufferImageCopy *r) {
    if (p150_get(&p150_images, P150_H(t))) p150_other("filled from a buffer");
    P150_N(vkCmdCopyBufferToImage)(cb, s, t, l, n, r);
}
static VKAPI_ATTR void VKAPI_CALL p150_vkCmdCopyImageToBuffer(VkCommandBuffer cb, VkImage s, VkImageLayout l, VkBuffer t, uint32_t n, const VkBufferImageCopy *r) {
    if (p150_get(&p150_images, P150_H(s))) p150_other("read into a buffer");
    P150_N(vkCmdCopyImageToBuffer)(cb, s, l, t, n, r);
}
/* fc: only for that title. The driver asks for its calls by name, too, so this stands where every name is looked up. A second device keeps its own entry points, as P77. */
static PFN_vkVoidFunction p150_route(const char *name, PFN_vkVoidFunction next, bool fc) {
    if (!name || !next || !fc || p150_size() == P150_SIDE) return next;
#define P150_R(n) if (!strcmp(name, #n)) { PFN_##n f = NULL, t = (PFN_##n)next; return atomic_compare_exchange_strong(&p150_n_##n, &f, t) || f == t ? (PFN_vkVoidFunction)p150_##n : next; }
    P150_CALLS(P150_R)
#undef P150_R
    if (!strcmp(name, "vkCmdBeginRendering") || !strcmp(name, "vkCmdBeginRenderingKHR")) { PFN_vkCmdBeginRendering f = NULL, t = (PFN_vkCmdBeginRendering)next; return atomic_compare_exchange_strong(&p150_n_begin, &f, t) || f == t ? (PFN_vkVoidFunction)p150_begin : next; }
    if (!strcmp(name, "vkCmdEndRendering") || !strcmp(name, "vkCmdEndRenderingKHR")) { PFN_vkCmdEndRendering f = NULL, t = (PFN_vkCmdEndRendering)next; return atomic_compare_exchange_strong(&p150_n_end, &f, t) || f == t ? (PFN_vkVoidFunction)p150_end : next; }
    return next;
}
/* a constant of one word with that value? */
static inline bool p150_is(const uint32_t *w, const uint32_t *def, uint32_t bound, uint32_t id, uint32_t v) { return id < bound && def[id] && w[def[id]] == (4u << 16 | 43u) && w[def[id] + 3] == v; }
/* ---- the lookup in the materials */
enum { P150_MAPS = 4 };
/* the words with the grid of every such map asked of the texture (malloc'd), or NULL when there is none; *reads: how many reads of the constants. */
static uint32_t *p150_lookup(const uint32_t *w, size_t n, size_t *on, unsigned *reads) {
    if (!w || n < 5 || w[0] != 0x07230203u || w[3] < 2 || w[3] > 0x3fffff) return NULL;
    const uint32_t bound = w[3]; uint32_t *def = calloc(bound, 4), *shade = calloc((bound + 31) / 32, 4), *o = NULL;   /* where each id is made; variables read with a depth test */
    struct { uint32_t var, img, image, size, vec, zero, integer, flt, one, buffer, row, made; } s[P150_MAPS]; unsigned found = 0; bool pixel = false;
    if (!def || !shade) goto out;
    for (size_t i = 5; i < n; ) {
        const uint32_t len = w[i] >> 16, op = w[i] & 65535u;
        if (!len || i + len > n) goto out;
        if (op == 15 && len > 1) pixel = w[i + 1] == 4;
        if (len > 2 && (op == 61 || op == 65 || op == 12 || op == 43 || op == 81 || op == 100 || op == 103 || op == 111 || op == 112 || op == 133 || op == 136) && w[i + 2] < bound) def[w[i + 2]] = (uint32_t)i;
        i += len;
    }
    if (!pixel) goto out;
#define D(id, o_, l_) ((id) < bound && def[id] && (w[def[id]] & 65535u) == (o_) && w[def[id]] >> 16 >= (l_) ? w + def[id] : NULL)
#define V(id, v) p150_is(w, def, bound, id, v)
    for (size_t i = 5; i < n; i += w[i] >> 16) if ((w[i] & 65535u) == 97 && w[i] >> 16 >= 6) { const uint32_t *l = D(w[i + 3], 61, 4); if (l && l[3] < bound) shade[l[3] / 32] |= 1u << l[3] % 32; }
    for (size_t i = 5; i < n && found < P150_MAPS; i += w[i] >> 16) {
        if ((w[i] & 65535u) != 129 || w[i] >> 16 != 5) continue;                                            /* somewhere on the grid + 1/(size 512) */
        for (int t = 0; t < 2; t++) {
            const uint32_t *q = D(w[i + 4 - t], 136, 5); if (!q || !V(q[3], 0x3f800000u)) continue;
            const uint32_t *k = D(q[4], 133, 5); if (!k) continue;
            const uint32_t *c = V(k[4], 0x44000000u) ? D(k[3], 111, 4) : V(k[3], 0x44000000u) ? D(k[4], 111, 4) : NULL; if (!c) continue;
            const uint32_t *e = D(c[3], 81, 5); if (!e || e[4]) continue;                                   /* across; down is the same size */
            const uint32_t *z = D(e[3], 103, 5); if (!z || !V(z[4], 0)) continue;
            const uint32_t *g = D(z[3], 100, 4); if (!g) continue;
            const uint32_t *l = D(g[3], 61, 4); if (!l || l[3] >= bound || !(shade[l[3] / 32] >> l[3] % 32 & 1)) continue;
            /* the constant one texel is wide: floor(u) Z, or, where the filter takes steps, a variable that goes on by 2 Z */
            const uint32_t at = w[i + 3 + t], *m = D(at, 133, 5), *x = D(at, 61, 4), *a = NULL;
            for (int j = 0; m && j < 2 && !a; j++) { const uint32_t *f = D(m[3 + j], 12, 6), *y = D(m[4 - j], 61, 4); if (f && f[4] == 8 && y) a = D(y[3], 65, 7); }
            for (size_t j = 5; !m && x && !a && j < n; j += w[j] >> 16) if ((w[j] & 65535u) == 62 && w[j + 1] == x[3]) {
                const uint32_t *f = D(w[j + 2], 12, 8); if (!f || f[4] != 50 || !V(f[6], 0x40000000u)) continue;
                const uint32_t *y = D(f[5], 61, 4); if (y) a = D(y[3], 65, 7);
            }
            /* the mask over the whole picture: floor(u) (1 / size), the size a whole number of the game's */
            uint32_t made = 0;
            for (int j = 0; m && !a && j < 2; j++) {
                const uint32_t *f = D(m[3 + j], 12, 6), *y = D(m[4 - j], 136, 5), *u = f && f[4] == 8 ? D(f[5], 12, 8) : NULL, *whole = y ? D(y[4], 112, 4) : NULL;
                if (whole && V(y[3], 0x3f800000u) && y[1] == c[1] && u && u[4] == 50 && (u[5] == y[4] || u[6] == y[4])) made = y[4];
            }
            if (made) {
                bool have = false; for (unsigned j = 0; j < found; j++) have |= s[j].made == made;
                if (!have) { s[found].var = l[3]; s[found].img = l[1]; s[found].image = g[1]; s[found].size = z[1]; s[found].vec = z[4]; s[found].integer = e[1]; s[found].flt = c[1]; s[found].one = q[3]; s[found].zero = 0; s[found].buffer = s[found].row = 0; s[found].made = made; found++; }
                break;
            }
            if (!a || w[a - w] >> 16 != 7 || !V(a[4], 0) || !V(a[6], 2)) continue;
            bool have = false; for (unsigned j = 0; j < found; j++) have |= s[j].buffer == a[3] && s[j].row == a[5];
            if (!have) { s[found].var = l[3]; s[found].img = l[1]; s[found].image = g[1]; s[found].size = z[1]; s[found].vec = z[4]; s[found].integer = e[1]; s[found].flt = c[1]; s[found].one = q[3]; s[found].zero = 0; s[found].buffer = a[3]; s[found].row = a[5]; s[found].made = 0; found++; }
            break;
        }
    }
    if (!found) goto out;
    size_t all = 0; for (int pass = 0; pass < 2; pass++) {
        size_t m = 5; unsigned k = 0; uint32_t id = bound;
        if (pass) { o = malloc((n + 27 * all) * 4); if (!o) goto out; memcpy(o, w, 20); }
        for (size_t i = 5; i < n; i += w[i] >> 16) {
            const uint32_t len = w[i] >> 16; const uint32_t *a = (w[i] & 65535u) == 61 && len == 4 ? D(w[i + 3], 65, 7) : NULL; unsigned j = found;
            if (a && w[a - w] >> 16 == 7 && V(a[4], 0) && (V(a[6], 0) || V(a[6], 2))) for (j = 0; j < found && !(!s[j].made && s[j].buffer == a[3] && s[j].row == a[5] && s[j].flt == w[i + 1]); j++) { }
            const bool whole = (w[i] & 65535u) == 112; if (whole) for (j = 0; j < found && s[j].made != w[i + 2]; j++) { }
            if (j == found) { if (pass) { memcpy(o + m, w + i, len * 4u); m += len; } continue; }
            k++;
            if (!pass) continue;
            const bool over = !whole && V(a[6], 2);
            const uint32_t v[22] = {4u << 16 | 61u, s[j].img, id, s[j].var, 4u << 16 | 100u, s[j].image, id + 1, id, 5u << 16 | 103u, s[j].size, id + 2, id + 1, s[j].vec,
                                    5u << 16 | 81u, s[j].integer, id + 3, id + 2, 0, 4u << 16 | 111u, s[j].flt, over ? id + 4 : w[i + 2], id + 3};
            memcpy(o + m, v, sizeof v); m += 22;
            if (over) { const uint32_t r[5] = {5u << 16 | 136u, s[j].flt, w[i + 2], s[j].one, id + 4}; memcpy(o + m, r, sizeof r); m += 5; }
            id += 5;
        }
        all = k;
        if (pass) { o[3] = id; *on = m; *reads = k; }
        else if (!all) goto out;
    }
#undef D
#undef V
out:
    free(def); free(shade);
    return o;
}
#endif
