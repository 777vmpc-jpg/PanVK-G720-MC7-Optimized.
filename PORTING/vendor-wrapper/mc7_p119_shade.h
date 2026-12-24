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
 * FSR 1's first pass (EASU) is left as it is: RCAS follows it, and it would count twice.
 *
 * P122 (118.40.198): the match in the light of the game's Switch 2 version. The user's copy is the one for the first Switch (the host log: NVN1), whose own light is
 * bright: public captures of it have the pitch at 85/110/54 to 116/146/82, ours 98/119/43. Captures of the Switch 2 version, which the user wants it to look like,
 * have 47/61/13 to 67/105/43, a middle tone of 30 to 80 where ours is 80 to 120, and white shirts at 219 to 226 where ours end at 255. A colour whose largest part is m
 * is scaled by a + (1-a)(1-m)^5 + (t-a) m^3, a = 0.74, t = 0.92: black as the game has it (no lift, no crush), middle tones a quarter lower, white at 235 of 255; and
 * green that is neither yellow nor cyan loses up to a tenth of its red. In play, replays and scenes only (the depth P101 gives the draw); menus as in 197.
 * 199: by the 198 run, one match at night and one by day. By day a tenth of the picture was below 20 of 255 (the stand in the shade, black kits, the tunnel; the captures: about
 * a twentieth) and white still above them: a + (b-a)(1-m)^5 + (t-a) m^3 with b = 1.8, a = 0.75, t = 0.88. A grey of 13 becomes 20, 26 becomes 35, 51 becomes 56, 112 becomes 92
 * (198: 86), white ends at 224. The shade of players and stands on the grass is a quarter lighter than in 198, darker still than in 197.
 * 202: b = 2.2. In the 201 video a tenth of the picture was below 20 in scenes and replays (stands in the shade, dark kits), in the captures a twentieth: 10 becomes 19 (201: 16),
 * 30 becomes 46 (39), 50 62 (55), a pitch of 92 84 (80).
 * By the pixel alone, like the above. MC7_FC_LOOK=<0 to 100>, 100 unless set; 0 as in 197, between them a mix. Needs P106's level (MC7_FC_EVEN not 0). */
#pragma once
#include "mc7_p103_present.h"
enum { P119_SHADE = 60, P119_EVEN = 115, P122_LOOK = 100, P124_RAISE = 108 };
#define P122_DARK 2.2f     /* at black (199 to 201: 1.8) */
#define P122_MID 0.75f
#define P122_TOP 0.88f
#define P122_RED 0.10f
#define P122_GREEN 0.18f   /* how far green must lead for all of it */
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
/* P124 (118.40.199): P106's level goes up too. At night the replays' wide camera had the pitch at 39/65/34 beside play's 52/86/46 a second before, by day the camera behind the goal at
 * 47/62/20 beside 65/87/31. A picture whose pitch is darker than this part of play's light is brought up to it, at most 1.3 of the level: the screen value v becomes
 * s s v/(1+(s s-1) v), black and white stay. Only as far as grass fills the picture, not where it fades in or out; held from picture to picture like the rest of the level.
 * MC7_FC_RAISE=<percent, 40 to 150>, 108 unless set; 0 off. */
static inline uint32_t p124_raise(const char *s) {
    if (!s || !*s) return P124_RAISE;
    char *end; const long v = strtol(s, &end, 10);
    return *end || v < 0 ? P124_RAISE : !v ? 0u : v < 40 ? 40u : v > 150 ? 150u : (uint32_t)v;
}
/* MC7_FC_LOOK: 0 to 100; anything else the default */
static inline uint32_t p122_percent(const char *s) {
    if (!s || !*s) return P122_LOOK;
    char *end; const long v = strtol(s, &end, 10);
    return *end || v < 0 || v > 100 ? P122_LOOK : (uint32_t)v;
}
/* P122 for the tests: the factor for a colour whose largest part is m, and what red is scaled by besides */
static inline float p122_factor(float m) {
    const float c = m < 1.0f ? m : 1.0f, d = 1.0f - c;
    return (P122_MID + (P122_DARK - P122_MID) * d * d * d * d * d + (P122_TOP - P122_MID) * c * c * c) / (m > 1.0f ? m : 1.0f);
}
static inline float p122_red(float r, float g, float b, uint32_t look) {
    const float e = g - (r > b ? r : b), w = e > 0.0f && g > 0.0f ? e / (g * P122_GREEN) : 0.0f;
    return 1.0f - P122_RED * (float)look / 100.0f * (w < 1.0f ? w : 1.0f);
}
/* the tone itself, for the tests: the factor for a colour whose largest part is m */
static inline float p119_factor(float m, uint32_t percent) { const float d = 1.0f - m; return d > 0 ? 1.0f + (float)percent / 100.0f * d * d * d : 1.0f; }
/* The patched words (malloc'd), or NULL: not one pixel shader entry point with one plain vec4 at location 0, or nothing to do. */
/* look: P122's percent, for a shader that has gl_FragCoord (P106's level brings it): NULL without */
static inline uint32_t *p122_tone(const uint32_t *w, size_t n, uint32_t percent, uint32_t look, size_t *on) {
    if (!w || n < 6 || w[0] != 0x07230203u || (!percent && !look) || percent > 100 || look > 100) return NULL;
    uint32_t coord = 0;
    uint32_t id = w[3]; if (id < 2 || id > (1u << 22)) return NULL;
    uint32_t entry = 0, flt = 0, vec = 0, boolean = 0, ptr = 0, var = 0, nloc = 0; size_t fn = 0, returns = 0; bool in = false;
    for (size_t i = 5; i < n;) {
        const uint32_t len = w[i] >> 16, op = w[i] & 0xffffu; if (!len || len > n - i) return NULL;
        if (op == 15 && len >= 4) { if (w[i + 1] != 4 || entry) return NULL; entry = w[i + 2]; }
        else if (op == 22 && len == 3 && w[i + 2] == 32) flt = w[i + 1];
        else if (op == 20 && len == 2) boolean = w[i + 1];
        else if (op == 23 && len == 4 && flt && w[i + 2] == flt && w[i + 3] == 4) vec = w[i + 1];
        else if (op == 32 && len == 4 && w[i + 2] == 3 && vec && w[i + 3] == vec && !ptr) ptr = w[i + 1];
        else if (op == 71 && len == 4 && w[i + 2] == 11 && w[i + 3] == 15) coord = w[i + 1];
        else if (op == 54 && len == 5) { if (!fn) fn = i; in = w[i + 2] == entry; }
        else if (op == 56) in = false;
        else if (op == 253 && in) returns++;
        i += len;
    }
    if (!entry || !flt || !vec || !ptr || !fn || !returns || (look && !coord)) return NULL;
    for (size_t i = 5; i < fn; i += w[i] >> 16) if ((w[i] & 0xffffu) == 59 && (w[i] >> 16) >= 4 && w[i + 3] == 3 && w[i + 1] == ptr) {
        bool zero = false, odd = false;
        for (size_t j = 5; j < fn; j += w[j] >> 16) if ((w[j] & 0xffffu) == 71 && (w[j] >> 16) >= 3 && w[j + 1] == w[i + 2]) {
            if (w[j + 2] == 30) zero = (w[j] >> 16) == 4 && w[j + 3] == 0;
            if (w[j + 2] == 31 || (w[j + 2] == 32 && (w[j] >> 16) == 4 && w[j + 3])) odd = true;
        }
        if (zero) { nloc++; if (odd) return NULL; var = w[i + 2]; }
    }
    if (nloc != 1) return NULL;
    uint32_t *o = malloc((n + 80 + returns * 340) * 4); if (!o) return NULL;   /* 107 words before each return, 211 more with P122 */
    size_t k = 0;
#define P(...) do { const uint32_t x_[] = {__VA_ARGS__}; memcpy(o + k, x_, sizeof x_); k += sizeof x_ / 4; } while (0)
    memcpy(o, w, fn * 4); k = fn;
    if (!boolean) { boolean = id++; P(2u << 16 | 20u, boolean); }
    const float val[3] = {0.0f, 1.0f, (float)percent / 100.0f}; uint32_t c[3];
    for (unsigned j = 0; j < 3; j++) { uint32_t b; memcpy(&b, &val[j], 4); c[j] = id++; P(4u << 16 | 43u, flt, c[j], b); }
    /* P122's: 0 a, 1 b-a, 2 t-a, 3 its share, 4 one less it, 5 how far green leads, 6 red's part, 7 and 8 the depths of play and replays, a little wider */
    const float lval[9] = {P122_MID, P122_DARK - P122_MID, P122_TOP - P122_MID, (float)look / 100.0f, 1.0f - (float)look / 100.0f, P122_GREEN, P122_RED * (float)look / 100.0f,
                           P101_Z_PLAY - 0.5f * P101_Z_SPAN, P101_Z_PLAY + 1.5f * P101_Z_SPAN}; uint32_t lc[9] = {0};
    if (look) for (unsigned j = 0; j < 9; j++) { uint32_t b; memcpy(&b, &lval[j], 4); lc[j] = id++; P(4u << 16 | 43u, flt, lc[j], b); }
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
            uint32_t by = t + 15, red = 0;
            if (look) {
                const uint32_t q = id, m = t + 8; id += 39;
                P(4u << 16 | 61u, vec, q, coord); P(5u << 16 | 81u, flt, q + 1, q, 2u);                                             /* a depth that names play or a replay */
                P(5u << 16 | 186u, boolean, q + 2, q + 1, lc[7], 5u << 16 | 184u, boolean, q + 3, q + 1, lc[8], 5u << 16 | 167u, boolean, q + 4, q + 2, q + 3);
                P(5u << 16 | 184u, boolean, q + 5, m, c[1], 6u << 16 | 169u, flt, q + 6, q + 5, m, c[1]);                           /* c = min(m,1), d = 1-c; 1 for not a number */
                P(5u << 16 | 186u, boolean, q + 7, m, c[1], 6u << 16 | 169u, flt, q + 8, q + 7, m, c[1], 5u << 16 | 131u, flt, q + 9, c[1], q + 6);
                P(5u << 16 | 133u, flt, q + 10, q + 9, q + 9, 5u << 16 | 133u, flt, q + 11, q + 10, q + 10, 5u << 16 | 133u, flt, q + 12, q + 11, q + 9, 5u << 16 | 133u, flt, q + 13, q + 12, lc[1]);
                P(5u << 16 | 133u, flt, q + 14, q + 6, q + 6, 5u << 16 | 133u, flt, q + 15, q + 14, q + 6, 5u << 16 | 133u, flt, q + 16, q + 15, lc[2]);
                P(5u << 16 | 129u, flt, q + 17, q + 13, q + 16, 5u << 16 | 129u, flt, q + 18, q + 17, lc[0], 5u << 16 | 136u, flt, q + 19, q + 18, q + 8);
                P(5u << 16 | 133u, flt, q + 20, q + 19, lc[3], 5u << 16 | 133u, flt, q + 21, t + 15, lc[4], 5u << 16 | 129u, flt, q + 22, q + 20, q + 21); /* mixed with P119's */
                by = q + 23; P(6u << 16 | 169u, flt, by, q + 4, q + 22, t + 15);
                P(5u << 16 | 186u, boolean, q + 24, t + 1, t + 3, 6u << 16 | 169u, flt, q + 25, q + 24, t + 1, t + 3, 5u << 16 | 131u, flt, q + 26, t + 2, q + 25); /* how far green leads */
                P(5u << 16 | 186u, boolean, q + 27, q + 26, c[0], 5u << 16 | 186u, boolean, q + 28, t + 2, c[0], 5u << 16 | 167u, boolean, q + 29, q + 27, q + 28);
                P(5u << 16 | 167u, boolean, q + 30, q + 29, q + 4, 5u << 16 | 133u, flt, q + 31, t + 2, lc[5], 5u << 16 | 136u, flt, q + 32, q + 26, q + 31);
                P(5u << 16 | 184u, boolean, q + 33, q + 32, c[1], 6u << 16 | 169u, flt, q + 34, q + 33, q + 32, c[1]);
                P(5u << 16 | 133u, flt, q + 35, q + 34, lc[6], 5u << 16 | 131u, flt, q + 36, c[1], q + 35, 6u << 16 | 169u, flt, q + 37, q + 30, q + 36, c[1]);
                red = q + 38; P(5u << 16 | 133u, flt, red, by, q + 37);
            }
            for (uint32_t j = 0; j < 3; j++) P(5u << 16 | 133u, flt, t + 16 + j, t + 1 + j, !j && red ? red : by);
            P(7u << 16 | 80u, vec, t + 19, t + 16, t + 17, t + 18, t + 4, 3u << 16 | 62u, var, t + 19);
        }
        memcpy(o + k, w + i, len * 4); k += len; i += len;
    }
#undef P
    o[3] = id; *on = k; return o;
}
static inline uint32_t *p119_shade(const uint32_t *w, size_t n, uint32_t percent, size_t *on) { return p122_tone(w, n, percent, 0, on); }
/* The host's last pixel shader with P106's level (its vertex shader hands it on; no bend for the whites) and then the lighter dark tones (percent) and P122's light (look), or without them (0). */
static inline uint32_t *p119_last(const uint32_t *w, size_t n, uint64_t state, uint32_t percent, uint32_t look, size_t *on) {
    size_t k = 0; uint32_t *a = p103_curve_level(w, n, 0, 0, true, state, &k);
    if (!a || (!percent && !look)) { *on = k; return a; }
    uint32_t *b = p122_tone(a, k, percent, look, on); free(a);
    return b;
}
