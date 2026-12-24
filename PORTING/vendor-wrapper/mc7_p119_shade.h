/* SPDX-License-Identifier: GPL-3.0-or-later */
/* P119 (118.40.196): FC 27's dark tones a little lighter, always by the same amount, in the host's own last draw (the shaders P103 knows).
 *
 * 195 left the light to the game. Its video is right in the wide views (the pitch at 116 to 120 of 255; the recording that serves as model has 108), but low shots
 * and cutscenes have the pitch at 78 to 92 and the darkest tenth of the picture at 8 to 12, the model 12 to 29. Here a colour whose largest part is m is scaled by
 * 1 + k (1-m)^3: with k = 0.6 a grey of 10 becomes 15, 80 becomes 96,
 * 118 becomes 129, 200 becomes 201 (a pitch of luma 80, whose green is brighter: 92; one of 118: 125), white stays white, the hue stays, nothing clips. It depends on the pixel alone,
 * not on the picture, the shot or the frame before: nothing can flicker or jump with it, unlike what 178 to 194 did. No measurement, no descriptor, no pass.
 * 197: before it, in the same draw, P106 holds shots brighter than play at play's level (p119_last): see p197_level in mc7_vendor_hal.c.
 * MC7_FC_SHADE=<k in percent, 1 to 100>, 60 unless set; 0 off. With MC7_FC_LIGHT=1 (the curves of 193) it is not used.
 * FSR 1's first pass (EASU) is left as it is: RCAS follows it, and it would count twice. */
#pragma once
#include "mc7_p103_present.h"
enum { P119_SHADE = 60, P119_EVEN = 120 };
/* MC7_FC_EVEN: percent of P106's level, 40 to 160; 0 off; anything else the default */
static inline uint32_t p119_even(const char *s) {
    if (!s || !*s) return P119_EVEN;
    char *end; const long v = strtol(s, &end, 10);
    return *end || v < 0 ? P119_EVEN : !v ? 0u : v < 40 ? 40u : v > 160 ? 160u : (uint32_t)v;
}
static inline uint32_t p119_percent(const char *s) {
    if (!s || !*s) return P119_SHADE;
    char *end; const long v = strtol(s, &end, 10);
    return *end || v < 0 ? P119_SHADE : v > 100 ? 100u : (uint32_t)v;
}
/* the tone itself, for the tests: the factor for a colour whose largest part is m */
static inline float p119_factor(float m, uint32_t percent) { const float d = 1.0f - m; return d > 0 ? 1.0f + (float)percent / 100.0f * d * d * d : 1.0f; }
/* The patched words (malloc'd), or NULL: not one pixel shader entry point with one plain vec4 at location 0, or nothing to do. */
static inline uint32_t *p119_shade(const uint32_t *w, size_t n, uint32_t percent, size_t *on) {
    if (!w || n < 6 || w[0] != 0x07230203u || !percent || percent > 100) return NULL;
    uint32_t id = w[3]; if (id < 2 || id > (1u << 22)) return NULL;
    uint32_t entry = 0, flt = 0, vec = 0, boolean = 0, ptr = 0, var = 0, nloc = 0; size_t fn = 0, returns = 0; bool in = false;
    for (size_t i = 5; i < n;) {
        const uint32_t len = w[i] >> 16, op = w[i] & 0xffffu; if (!len || len > n - i) return NULL;
        if (op == 15 && len >= 4) { if (w[i + 1] != 4 || entry) return NULL; entry = w[i + 2]; }
        else if (op == 22 && len == 3 && w[i + 2] == 32) flt = w[i + 1];
        else if (op == 20 && len == 2) boolean = w[i + 1];
        else if (op == 23 && len == 4 && flt && w[i + 2] == flt && w[i + 3] == 4) vec = w[i + 1];
        else if (op == 32 && len == 4 && w[i + 2] == 3 && vec && w[i + 3] == vec && !ptr) ptr = w[i + 1];
        else if (op == 54 && len == 5) { if (!fn) fn = i; in = w[i + 2] == entry; }
        else if (op == 56) in = false;
        else if (op == 253 && in) returns++;
        i += len;
    }
    if (!entry || !flt || !vec || !ptr || !fn || !returns) return NULL;
    for (size_t i = 5; i < fn; i += w[i] >> 16) if ((w[i] & 0xffffu) == 59 && (w[i] >> 16) >= 4 && w[i + 3] == 3 && w[i + 1] == ptr) {
        bool zero = false, odd = false;
        for (size_t j = 5; j < fn; j += w[j] >> 16) if ((w[j] & 0xffffu) == 71 && (w[j] >> 16) >= 3 && w[j + 1] == w[i + 2]) {
            if (w[j + 2] == 30) zero = (w[j] >> 16) == 4 && w[j + 3] == 0;
            if (w[j + 2] == 31 || (w[j + 2] == 32 && (w[j] >> 16) == 4 && w[j + 3])) odd = true;
        }
        if (zero) { nloc++; if (odd) return NULL; var = w[i + 2]; }
    }
    if (nloc != 1) return NULL;
    uint32_t *o = malloc((n + 16 + returns * 110) * 4); if (!o) return NULL;   /* 107 words before each return */
    size_t k = 0;
#define P(...) do { const uint32_t x_[] = {__VA_ARGS__}; memcpy(o + k, x_, sizeof x_); k += sizeof x_ / 4; } while (0)
    memcpy(o, w, fn * 4); k = fn;
    if (!boolean) { boolean = id++; P(2u << 16 | 20u, boolean); }
    const float val[3] = {0.0f, 1.0f, (float)percent / 100.0f}; uint32_t c[3];
    for (unsigned j = 0; j < 3; j++) { uint32_t b; memcpy(&b, &val[j], 4); c[j] = id++; P(4u << 16 | 43u, flt, c[j], b); }
    in = false;
    for (size_t i = fn; i < n;) {
        const uint32_t len = w[i] >> 16, op = w[i] & 0xffffu;
        if (op == 54) in = w[i + 2] == entry;
        else if (op == 56) in = false;
        else if (op == 253 && in) {
            const uint32_t t = id; id += 20;
            P(4u << 16 | 61u, vec, t, var);
            for (uint32_t j = 0; j < 4; j++) P(5u << 16 | 81u, flt, t + 1 + j, t, j);
            P(5u << 16 | 186u, boolean, t + 5, t + 1, t + 2, 6u << 16 | 169u, flt, t + 6, t + 5, t + 1, t + 2);                    /* the largest part */
            P(5u << 16 | 186u, boolean, t + 7, t + 6, t + 3, 6u << 16 | 169u, flt, t + 8, t + 7, t + 6, t + 3);
            P(5u << 16 | 131u, flt, t + 9, c[1], t + 8, 5u << 16 | 186u, boolean, t + 10, t + 9, c[0]);                             /* d = 1-m; d > 0: false for not a number */
            P(5u << 16 | 133u, flt, t + 11, t + 9, t + 9, 5u << 16 | 133u, flt, t + 12, t + 11, t + 9, 5u << 16 | 133u, flt, t + 13, t + 12, c[2]);
            P(5u << 16 | 129u, flt, t + 14, t + 13, c[1], 6u << 16 | 169u, flt, t + 15, t + 10, t + 14, c[1]);
            for (uint32_t j = 0; j < 3; j++) P(5u << 16 | 133u, flt, t + 16 + j, t + 1 + j, t + 15);
            P(7u << 16 | 80u, vec, t + 19, t + 16, t + 17, t + 18, t + 4, 3u << 16 | 62u, var, t + 19);
        }
        memcpy(o + k, w + i, len * 4); k += len; i += len;
    }
#undef P
    o[3] = id; *on = k; return o;
}
/* The host's last pixel shader with P106's level (its vertex shader hands it on; no bend for the whites) and then the lighter dark tones, or without them (0). */
static inline uint32_t *p119_last(const uint32_t *w, size_t n, uint64_t state, uint32_t percent, size_t *on) {
    size_t k = 0; uint32_t *a = p103_curve_level(w, n, 0, 0, true, state, &k);
    if (!a || !percent) { *on = k; return a; }
    uint32_t *b = p119_shade(a, k, percent, on); free(a);
    return b;
}
