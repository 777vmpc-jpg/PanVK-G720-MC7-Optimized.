/* SPDX-License-Identifier: GPL-3.0-or-later */
/* P175 (118.40.235): the shadows of players and goal on FC 27's pitch, darker.
 *
 * A shadow takes the sun away and leaves the light of the sky, which on the pitch is about half of the picture's green: grey and weak under a player. The game has no number for that alone; its
 * strength constants belong to every material and the sky's light to the whole picture.
 *
 * The pitch's materials look two maps up: that of players and goal (D: 1 lit, 0 shaded) and that of the stadium (S), and take the lesser. What they add up before the haze is multiplied here by
 *     1 - k t (2 - t),   t = S - D kept between 0 and 1,   k = 0.5.
 * Fully lit t is 0 and the factor exactly 1: the pitch's light stays as it was, bit by bit. In the stadium's own shade S is 0 as well: nobody gets a shadow the sun could not throw there. (2 - t) helps
 * the faint ones of a night match, where every floodlight has its own.
 *
 * Only the pitch: a pixel shader with a tiling of 40 x 60 and one of 24 on the ground, the lesser of the two maps kept by itself, and three sums that take the haze by a colour's fourth value. Four
 * shaders of 567 (the grass and the lines, each in two makes). In play, scenes and replays it is the same shader and so the same shadow.
 * MC7_FC_SHADOW_DARK=<k in percent, 0 to 90>, 50 unless set, 0 off. */
#ifndef MC7_P175_SHADOW_DARK_H
#define MC7_P175_SHADOW_DARK_H
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
enum { P175_DARK = 50, P175_MOST = 90 };
static inline uint32_t p175_percent(const char *s) {
    if (!s || !*s) return P175_DARK;
    char *end; const long v = strtol(s, &end, 10);
    return *end || v < 0 ? (uint32_t)P175_DARK : v > P175_MOST ? (uint32_t)P175_MOST : (uint32_t)v;
}
/* the words with the shadow darker (malloc'd), or NULL when this is not the pitch */
static uint32_t *p175_dark(const uint32_t *w, size_t n, uint32_t percent, size_t *on) {
    if (!w || n < 5 || w[0] != 0x07230203u || !percent || percent > P175_MOST || w[3] > UINT32_MAX - 32 || w[3] > 1u << 20) return NULL;
    uint32_t flt = 0, one = 0, zero = 0, two = 0, glsl = 0, c24 = 0, c40 = 0, c60 = 0; bool pixel = false, tests = false; size_t body = 0; unsigned t24 = 0, t40 = 0, t60 = 0;
    size_t least = 0, keep = 0, sum[3] = {0}; unsigned leasts = 0, keeps = 0, sums = 0;
    uint32_t *neg = calloc(w[3], 4);   /* what an OpFNegate turned round */
    if (!neg) return NULL;
#define P175_OUT do { free(neg); return NULL; } while (0)
    for (size_t i = 5; i < n; ) {
        const uint32_t len = w[i] >> 16, op = w[i] & 65535u; const uint32_t *q = w + i;
        if (!len || i + len > n) P175_OUT;
        if (op == 11 && len >= 6 && !strncmp((const char *)(q + 2), "GLSL.std.450", (len - 2) * 4u)) glsl = q[1];
        else if (op == 15 && len > 1) pixel = q[1] == 4;
        else if (op == 22 && len == 3 && q[2] == 32) flt = q[1];
        else if (op == 43 && len == 4 && flt && q[1] == flt) {
            const uint32_t v = q[3];
            uint32_t *c = v == 0x3f800000u ? &one : !v ? &zero : v == 0x40000000u ? &two : v == 0x41c00000u ? &c24 : v == 0x42200000u ? &c40 : v == 0x42700000u ? &c60 : NULL;
            if (c && !*c) *c = q[2];
        } else if (op == 54 && !body) { if (!pixel || !glsl || !one || !zero || !c24 || !c40 || !c60) P175_OUT; body = i; }
        else if (op == 97) tests = true;
        else if (op == 133 && len == 5) { t24 += q[3] == c24 || q[4] == c24; t40 += q[3] == c40 || q[4] == c40; t60 += q[3] == c60 || q[4] == c60; }
        else if (op == 127 && len == 4 && q[2] < w[3]) neg[q[2]] = q[3];
        else if (op == 12 && len == 7 && q[3] == glsl && q[4] == 79 && i + 10 <= n && q[7] == (3u << 16 | 62u) && q[9] == q[2]) { least = i; leasts++; }   /* NMin, kept at once */
        else if (op == 12 && len == 8 && q[3] == glsl && q[4] == 50 && q[5] == q[7] && q[6] < w[3] && neg[q[6]]) { sum[sums % 3] = i; sums++; }   /* Fma(c, -a, c) */
        i += len;
    }
    /* the last three such sums: one a, straight behind one another */
    if (!body || !tests || t24 < 2 || !t40 || !t60 || !leasts || sums < 3) P175_OUT;
    const size_t s0 = sum[sums % 3], s1 = sum[(sums + 1) % 3], s2 = sum[(sums + 2) % 3];
    if (s2 - s0 > 40 || neg[w[s0 + 6]] != neg[w[s1 + 6]] || neg[w[s1 + 6]] != neg[w[s2 + 6]] || w[s0 + 5] == w[s1 + 5] || w[s1 + 5] == w[s2 + 5] || w[s0 + 5] == w[s2 + 5]) P175_OUT;
    /* D goes to where the lesser is kept (T) and to where the shadow is read from in the end (F), on the way to the stadium's map: OpStore T D, ..., OpStore F D */
    size_t mins[8]; unsigned nm = 0;
    if (leasts > 8) P175_OUT;
    for (size_t i = body; i < n; i += w[i] >> 16) if ((w[i] & 65535u) == 12 && w[i] >> 16 == 7 && w[i + 3] == glsl && w[i + 4] == 79 && i + 10 <= n && w[i + 7] == (3u << 16 | 62u) && w[i + 9] == w[i + 2]) mins[nm++] = i;
    least = 0;
    for (unsigned m = 0; m < nm; m++) for (unsigned side = 5; side < 7; side++) {
        const uint32_t d = w[mins[m] + side], t = w[mins[m] + 8]; bool to_t = false; size_t f = 0; unsigned fs = 0;
        for (size_t i = body; i < mins[m]; i += w[i] >> 16) if (w[i] == (3u << 16 | 62u) && w[i + 2] == d) { if (w[i + 1] == t) to_t = true; else { f = i; fs++; } }
        if (to_t && fs == 1) { if (keeps++) P175_OUT; least = mins[m]; keep = f; }
    }
    if (keeps != 1 || keep > s0 || least > s0) P175_OUT;
    const uint32_t d = w[keep + 2], other = w[least + 5] == d ? w[least + 6] : w[least + 5], f = w[keep + 1];
    /* the variable's own pointer type, and the end of the variables of its function */
    uint32_t ptr = 0; size_t var = 0, vars = 0;
    for (size_t i = body; i < n; i += w[i] >> 16) {
        if ((w[i] & 65535u) == 59) { if (w[i + 2] == f && w[i + 3] == 7) { ptr = w[i + 1]; var = i; } if (var) vars = i + (w[i] >> 16); }
        else if (var) break;
    }
    if (!ptr || !var || vars > keep) P175_OUT;
    free(neg);
#undef P175_OUT
    uint32_t *o = malloc((n + 128) * 4);
    if (!o) return NULL;
    const float k = (float)percent / 100.0f; uint32_t id = w[3]; const uint32_t kk = id++, tw = two ? two : id++, vd = id++, vs = id++; size_t m = 0;
#define P175_PUT(...) do { const uint32_t x_[] = { __VA_ARGS__ }; memcpy(o + m, x_, sizeof x_); m += sizeof x_ / 4; } while (0)
#define P175_OP(op, len) ((uint32_t)(len) << 16 | (op))
    uint32_t kb; memcpy(&kb, &k, 4); uint32_t factor = 0;
    for (size_t i = 0; i < n; ) {
        const uint32_t len = i < 5 ? 5 : w[i] >> 16;
        if (i == body) { P175_PUT(P175_OP(43, 4), flt, kk, kb); if (!two) P175_PUT(P175_OP(43, 4), flt, tw, 0x40000000u); }
        if (i == var) { P175_PUT(P175_OP(59, 4), ptr, vd, 7); P175_PUT(P175_OP(59, 4), ptr, vs, 7); }
        if (i == vars) { P175_PUT(P175_OP(62, 3), vd, one); P175_PUT(P175_OP(62, 3), vs, one); }
        if (i == s0) {
            const uint32_t a = id++, b = id++, c = id++, t = id++, u = id++, v = id++, x = id++; factor = id++;
            P175_PUT(P175_OP(61, 4), flt, a, vs); P175_PUT(P175_OP(61, 4), flt, b, vd); P175_PUT(P175_OP(131, 5), flt, c, a, b);
            P175_PUT(P175_OP(12, 8), flt, t, glsl, 81, c, zero, one); P175_PUT(P175_OP(131, 5), flt, u, tw, t); P175_PUT(P175_OP(133, 5), flt, v, t, u);
            P175_PUT(P175_OP(133, 5), flt, x, v, kk); P175_PUT(P175_OP(131, 5), flt, factor, one, x);
        }
        if (i == s0 || i == s1 || i == s2) {   /* the haze as it was, over a darker pitch */
            const uint32_t c = id++; P175_PUT(P175_OP(133, 5), flt, c, w[i + 5], factor);
            P175_PUT(w[i], w[i + 1], w[i + 2], w[i + 3], w[i + 4], c, w[i + 6], c);
        } else { memcpy(o + m, w + i, len * 4u); m += len; }
        if (i == keep) P175_PUT(P175_OP(62, 3), vd, d);
        if (i == least) P175_PUT(P175_OP(62, 3), vs, other);
        i += len;
    }
#undef P175_PUT
#undef P175_OP
    o[3] = id; *on = m;
    return o;
}
#endif
