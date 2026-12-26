/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
/* P170 (118.40.230): FC 27's replays and scenes without the blur of the camera's depth of field.
 *
 * Seen in the GPU profiles of 49 runs: in every one of the 17 scene pictures, and in none of the 45 of play, the game takes the finished light picture
 * (R11G11B10), makes it half as large, blurs it across and down with five points each, and blends the result over the sharp picture by how far a pixel is from
 * the focus. The blur knows nothing of what stands in front: a player's shirt runs into the stand behind him and the stand's sky into the heads, a soft rim of
 * some ten pixels around everybody (photo of the 229 run: "the picture in this replay is awful"). Blended over the picture, so without that draw what stays is
 * the sharp picture, whole. About 1 ms of the 25 to 30 a scene takes goes with it.
 *
 * The last draw is left out always; the two blurs and the smaller copy, whose picture nothing else reads, only while it is being left out (P170_RECENT), and the
 * copy, a shader the game uses elsewhere too, only into a picture of exactly half that size. The shaders are known by what is in them, not by a hash, so that
 * another version of the host does not matter; what does not fit is drawn. MC7_FC_DOF=1: as the game has it. */
#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <vulkan/vulkan.h>

enum { P170_NONE = 0, P170_BLEND, P170_BLUR, P170_COPY };
#define P170_RECENT 250u          /* ms */
#define P170_N 1024u              /* pipelines, a power of two; three quarters at most */

/* What a pixel shader is, by its reads and its sums. */
static inline int p170_module(const uint32_t *w, size_t n) {
    if (!w || n < 100 || n > 2200 || w[0] != 0x07230203u) return P170_NONE;
    unsigned entries = 0, frag = 0, near_ = 0, other = 0, images = 0, outs = 0, fma = 0, trunc = 0, fabs_ = 0, ext = 0, mul = 0, loops = 0;
    for (size_t i = 5; i < n;) {
        const uint32_t c = w[i] >> 16, op = w[i] & 65535u;
        if (!c || c > n - i) return P170_NONE;
        if (op == 15 && c >= 3) { entries++; frag += w[i + 1] == 4; }
        else if (op == 59 && c >= 4) { images += w[i + 3] == 0; outs += w[i + 3] == 3; }
        else if (op == 87) near_++;
        else if (op >= 88 && op <= 99) other++;
        else if (op == 12 && c >= 5) { ext++; fma += w[i + 4] == 50; trunc += w[i + 4] == 3; fabs_ += w[i + 4] == 4; }
        else if (op == 133) mul++;
        else if (op == 246) loops++;
        i += c;
    }
    if (entries != 1 || frag != 1 || other || loops || outs != 1) return P170_NONE;
    if (near_ == 2 && images == 2 && fma == 1 && trunc == 1 && fabs_ == 1) return P170_BLEND;
    if (near_ == 5 && images == 1 && fma >= 16 && fma <= 17 && !trunc && !fabs_) return P170_BLUR;
    if (near_ == 1 && images == 1 && !ext && mul >= 4 && mul <= 10) return P170_COPY;
    return P170_NONE;
}
/* Whether a pipeline with that shader does what is said above: one picture; the last draw blended over it, the others plain. */
static inline int p170_pipeline(int kind, const VkPipelineColorBlendStateCreateInfo *b) {
    if (!kind || !b || b->attachmentCount != 1 || !b->pAttachments || b->logicOpEnable) return P170_NONE;
    const VkPipelineColorBlendAttachmentState *x = b->pAttachments;
    if (kind != P170_BLEND) return x->blendEnable ? P170_NONE : kind;
    const bool over = x->srcColorBlendFactor == VK_BLEND_FACTOR_SRC_ALPHA && x->dstColorBlendFactor == VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
               under = x->srcColorBlendFactor == VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA && x->dstColorBlendFactor == VK_BLEND_FACTOR_SRC_ALPHA;
    return x->blendEnable && x->colorBlendOp == VK_BLEND_OP_ADD && (over || under) ? kind : P170_NONE;
}
/* The pipelines, read at every bind without a lock: the handle, its kind in a second word written before it. */
typedef struct { _Atomic uint64_t pipe[P170_N]; _Atomic uint8_t kind[P170_N]; atomic_uint used; } p170_set;
static inline unsigned p170_slot(uint64_t p) { p ^= p >> 32; return (unsigned)((p ^ (p >> 7) ^ (p >> 17)) & (P170_N - 1u)); }
static inline int p170_kind(p170_set *s, uint64_t p) {
    if (!p || !atomic_load_explicit(&s->used, memory_order_acquire)) return P170_NONE;
    for (unsigned i = p170_slot(p), k = 0; k < P170_N; k++, i = (i + 1) & (P170_N - 1u)) {
        const uint64_t q = atomic_load_explicit(&s->pipe[i], memory_order_acquire);
        if (q == p) return atomic_load_explicit(&s->kind[i], memory_order_relaxed);
        if (!q) return P170_NONE;
    }
    return P170_NONE;
}
/* One writer at a time (the caller's lock). A destroyed pipeline keeps its place with kind 0: its handle may come again, as anything. */
static inline void p170_put(p170_set *s, uint64_t p, int kind) {
    if (!p) return;
    for (unsigned i = p170_slot(p), k = 0; k < P170_N; k++, i = (i + 1) & (P170_N - 1u)) {
        const uint64_t q = atomic_load_explicit(&s->pipe[i], memory_order_relaxed);
        if (q == p) { atomic_store_explicit(&s->kind[i], (uint8_t)kind, memory_order_relaxed); return; }
        if (q) continue;
        if (!kind || atomic_load_explicit(&s->used, memory_order_relaxed) >= P170_N * 3u / 4u) return;
        atomic_store_explicit(&s->kind[i], (uint8_t)kind, memory_order_relaxed);
        atomic_store_explicit(&s->pipe[i], p, memory_order_release);
        atomic_fetch_add_explicit(&s->used, 1, memory_order_release);
        return;
    }
}
/* The last draw left out: when, and into how large a picture. One thread records the game's pictures; a second one at worst draws a blur nobody sees. */
typedef struct { _Atomic uint64_t ms; _Atomic uint64_t size; atomic_uint blends, others; } p170_state;
static inline bool p170_skip(p170_state *s, int kind, uint32_t w, uint32_t h, uint64_t now) {
    if (!kind || !w || !h) return false;
    if (kind == P170_BLEND) {
        atomic_store_explicit(&s->size, (uint64_t)w << 32 | h, memory_order_relaxed); atomic_store_explicit(&s->ms, now, memory_order_release);
        atomic_fetch_add_explicit(&s->blends, 1, memory_order_relaxed); return true;
    }
    const uint64_t at = atomic_load_explicit(&s->ms, memory_order_acquire), z = atomic_load_explicit(&s->size, memory_order_relaxed);
    if (!at || now < at || now - at > P170_RECENT || (z >> 32) != (uint64_t)w * 2u || (z & 0xffffffffu) != (uint64_t)h * 2u) return false;
    atomic_fetch_add_explicit(&s->others, 1, memory_order_relaxed); return true;
}
