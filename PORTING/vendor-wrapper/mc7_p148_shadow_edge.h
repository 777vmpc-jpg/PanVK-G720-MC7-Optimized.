/* SPDX-License-Identifier: GPL-3.0-or-later */
/* P148 (118.40.212): the edge of FC 27's shadows, less blurred.
 *
 * Every material of the game looks a shadow up the same way: four gathers with a depth test on a map of 1024 x 1024, sixteen answers weighted by where the point lies
 * between them, the sum times 1/15, kept between 0 and 1. An edge is 2.2 texels wide that way (10 to 90 %): arms and legs of a player's shadow are little wider than
 * that and run together in a grey patch. (213 has a larger map as well: P150.)
 *
 * Here the same sum gets more contrast about its middle before it is kept between 0 and 1: r k + (1 - k)/2. With k = 1.7 an edge is 1.1 texels wide; what is wholly lit
 * or wholly shaded stays so, the middle of the edge stays where it was (its stairs, 0.14 texel, are the game's own), and the weights' slight self shading on slanted
 * cloth goes with the rest. It is a multiply-add in place of a multiply: no cycle more by ARM's compiler.
 *
 * Only this very shape is touched: a pixel shader with a gather that tests depth, a product with exactly 1/15 (0x3d888889) or 1/61 that goes straight into a clamp to 0 and 1.
 * 213: on the map of 1024 that contrast made the map's stairs plain to see (a wavy post, a player as a blob). With P150's larger map an edge is a third narrower by itself, and k is 1.2.
 * 234: the map is 2048 and k 1.4; and the shadow mask of the whole picture, nine gathers and 1/61, is known too (missed in 212 and 213: its edge is the widest, 3.5 texels).
 * MC7_FC_SHADOW_EDGE=<k in percent, 100 to 300>, 140 unless set, 170 with MC7_FC_SHADOW_SIZE=0; 0 or 100 off. */
#ifndef MC7_P148_SHADOW_EDGE_H
#define MC7_P148_SHADOW_EDGE_H
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
enum { P148_EDGE = 170, P148_EDGE_LARGER = 140, P148_MOST = 8 };   /* the second: on P150's larger map */
static inline uint32_t p148_percent(const char *s) {
    if (!s || !*s) return P148_EDGE;
    char *end; const long v = strtol(s, &end, 10);
    return *end || v < 0 ? (uint32_t)P148_EDGE : v <= 100 ? 0u : v > 300 ? 300u : (uint32_t)v;
}
/* the words with every such sum changed (malloc'd), or NULL when there is none; *sums: how many */
static uint32_t *p148_edge(const uint32_t *w, size_t n, uint32_t percent, size_t *on, unsigned *sums) {
    if (!w || n < 5 || w[0] != 0x07230203u || percent <= 100 || percent > 300 || w[3] > UINT32_MAX - 2) return NULL;
    uint32_t flt = 0, ninth = 0, zero = 0, one = 0, glsl = 0; float part = 0; bool pixel = false, tests = false; size_t after = 0; unsigned found = 0;
    struct { size_t at; uint32_t id; } s[P148_MOST];
    for (size_t i = 5; i < n; ) {
        const uint32_t len = w[i] >> 16, op = w[i] & 65535u; const uint32_t *q = w + i;
        if (!len || i + len > n) return NULL;
        if (op == 11 && len >= 6 && !strncmp((const char *)(q + 2), "GLSL.std.450", (len - 2) * 4u)) glsl = q[1];
        else if (op == 15 && len > 1) pixel = q[1] == 4;
        else if (op == 22 && len == 3 && q[2] == 32) flt = q[1];
        else if (op == 43 && len == 4 && flt && q[1] == flt) {
            if ((q[3] == 0x3d888889u || q[3] == 0x3c864b8au) && !ninth) { ninth = q[2]; after = i + len; memcpy(&part, q + 3, 4); }
            else if (!q[3] && !zero) zero = q[2];
            else if (q[3] == 0x3f800000u && !one) one = q[2];
        } else if (op == 97) tests = true;
        else if (op == 133 && len == 5 && ninth && q[1] == flt && (q[3] == ninth) != (q[4] == ninth)) {   /* the product, and the clamp right behind it */
            const uint32_t *c = q + 5;
            if (i + 13 <= n && c[0] == (8u << 16 | 12u) && c[1] == flt && c[3] == glsl && (c[4] == 81 || c[4] == 43) && c[5] == q[2] && zero && one && c[6] == zero && c[7] == one) {
                if (found == P148_MOST) return NULL;
                s[found].at = i; s[found++].id = q[2];
            }
        }
        i += len;
    }
    if (!pixel || !tests || !glsl || !found) return NULL;
    /* nothing but the clamp may use the sum */
    for (size_t i = after; i < n; i += w[i] >> 16) for (unsigned k = 0; k < found; k++) if (i != s[k].at && i != s[k].at + 5) for (uint32_t j = 1; j < w[i] >> 16; j++) if (w[i + j] == s[k].id && (w[i] & 65535u) != 43) return NULL;
    uint32_t *o = malloc((n + 8 + 3 * found) * 4);
    if (!o) return NULL;
    const float k = (float)percent / 100.0f, a = k * part, b = (1.0f - k) / 2.0f; const uint32_t ka = w[3], kb = ka + 1; size_t m = 0; unsigned next = 0;
    memcpy(o, w, after * 4); m = after; o[3] = ka + 2;
    o[m++] = 4u << 16 | 43u; o[m++] = flt; o[m++] = ka; memcpy(o + m++, &a, 4);
    o[m++] = 4u << 16 | 43u; o[m++] = flt; o[m++] = kb; memcpy(o + m++, &b, 4);
    for (size_t i = after; i < n; ) {
        const uint32_t len = w[i] >> 16;
        if (next < found && s[next].at == i) {   /* Fma */
            const uint32_t x = w[i + 3] == ninth ? w[i + 4] : w[i + 3];
            o[m++] = 8u << 16 | 12u; o[m++] = flt; o[m++] = w[i + 2]; o[m++] = glsl; o[m++] = 50; o[m++] = x; o[m++] = ka; o[m++] = kb; next++;
        } else { memcpy(o + m, w + i, len * 4u); m += len; }
        i += len;
    }
    *on = m; *sums = found;
    return o;
}
#endif
