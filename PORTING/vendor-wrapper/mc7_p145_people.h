/* SPDX-License-Identifier: GPL-3.0-or-later */
/* P145 (118.40.211): the light of P122 for the pitch, a lighter one for what is not green: players, kits, faces, stands, boards.
 *
 * P122 took a quarter off every middle tone, the pitch's and the players' alike. The pitch is right with it; players, seen against it, are not: in the 210 run's play camera their
 * luma has quartiles 16/58/84/96 of 255, and the user finds them too dark in play and in parts of replays and scenes. So the curve now depends on whether green leads:
 *
 *   green leads by 8 % or more (grass: more than 95 % of its pixels)  f = 0.75 + 1.45 (1-m)^5 + 0.13 m^3, P122 as it was;
 *   it does not lead                                                  f = 1.00 + 1.50 (1-m)^4 - 0.12 m^3,
 *
 * a mix in between, m the largest part of the colour after P106's level. A grey of 26 gets 51 (P122: 42), 51 82 (63), 100 120 (88), 128 138 (104), 178 173 (142), 230 210 (194),
 * white 224 as before; both rise with the input everywhere. The pitch gets 1 to 3 % lighter (its few pixels with less lead). Red goes down by up to a tenth where green leads, as before.
 *
 * It is written together with P106's level in one piece, in two ways the depth of the draw picks (the same for the whole picture): play, replays and scenes, or a menu (P119's part
 * alone). By ARM's compiler it costs what 210's did: 2.41 -> 2.40 cycles a pixel in SGSR's long way, 0.46 -> 0.42 in the turned copy; a menu's 0.67 -> 0.34.
 *
 * P147 (118.40.212): two levels, and bright skin. In a replay of the 211 run the game's pitch was near white (0.77 0.96 0.53) while the stand behind it was as always: one level for the whole
 * picture either leaves the pitch blazing or puts out the stand and the kits. The compute shader (level.vert, LIGHT) now keeps one for the pitch and one for the rest; here each pixel
 * takes its own by how far green leads. And skin, which ended as near to white as a shirt (1.0 0.78 0.53 in a close shot), loses up to P145_SKIN_DEFAULT percent at the top, s m^2 of
 * it (m^3 left the top of a face flat). It is skin where red leads green, and green blue, by 0.1 to 0.2 of green: a yellow kit's red leads by 0.07, white has no lead, in pink blue is above green;
 * and red leads blue by less than 1.1 to 1.6 (a red graphic: 2.2). Everything dark stays. MC7_FC_SKIN=<percent, 0 to 20>.
 *
 * P152 (118.40.213): only grass is a pitch, and it is greener. Whatever green led in took the pitch's level and curve, the teal and pure green clothes in the stands and the green of the
 * boards as well: other colours than the people beside them. Grass has blue at 0.29 to 0.56 of green (washed out by the game: 0.65) and red at 0.55 to 0.87; from 0.66 to 0.80 of blue, and
 * from 0.50 down to 0.35 of red, a colour now goes over to the others'. The pitch itself: 0.78 for its middle tones (0.75 until 212), and red down by 15 % (10 %), more where the pitch
 * is held back, for what the game washed out is yellow. In the 212 video its median goes from 68 94 33 to 67 98 34; captures of the Switch 2 version have 62 103 42.
 *
 * P153 (118.40.214): the pitch keeps the colour the game gives it. By day it has red at 0.81 and blue at 0.35 of green, late in the afternoon 0.77 and 0.44, at night 0.66 and 0.51: that is what tells
 * the hours apart, and 213's 15 % less red made one deep green of them ("too strong"). Now 5 %, and 12 % (25 %) of the part it is held back by; its colours come 8 % (P153_SOFT) nearer to
 * their own grey, as in captures of the Switch 2 version, whose blue is at 0.33 to 0.50 of green. Middle tones at 0.80. What is not green: 0.92 and 2.2 (1.0 and 2.5), a little less light in
 * faces, kits and stands and deeper dark tones: a morning's scenes were too bright, with a middle tone of 90 of 255 where those captures have 57. White as before. */
/*
 * P161 (118.40.221): replays and scenes a little softer. The user finds them lighter than play and the sun on shirts, faces and stands too strong. Two things, neither of them in play:
 * the light of all of it is brought to 90 % of what it was (MC7_FC_SCENE, 60 to 110; level.vert's SCENE), and what is not grass loses up to P161_SOFT_DEFAULT percent more at the top,
 * s m^2 of it like bright skin (MC7_FC_SOFT, 0 to 20), together with skin's never more than 20 %, where the curve still rises everywhere. level's third part says how much of a replay
 * or scene the picture is, 0 to 1; it comes with the compute shader's two levels only.
 *
 * P171 (118.40.231): one pitch in one match. level's fourth part carries what the pitch's red and blue are taken by, so that it has in replays and scenes the colour play has shown
 * (level.vert, ONE); by how much of a pixel is grass, like the pitch's own level. */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#define P122_DARK 2.2f     /* the pitch: at black (199 to 201: 1.8) */
#define P122_MID 0.80f
#define P122_TOP 0.88f     /* white, for both */
#define P122_RED 0.05f
#define P153_SOFT 0.08f
#define P152_WASHED 0.12f  /* and this much more of the part the pitch is held back by */
#define P152_BLUE 0.80f    /* blue over green: not grass from here on, */
#define P152_BLUE_IN 0.14f
#define P152_RED 0.35f     /* red over green: not grass below */
#define P152_RED_IN 0.15f
#define P122_GREEN 0.18f   /* how far green must lead for all of red's part */
#define P145_DARK 2.2f     /* what is not green */
#define P145_MID 0.92f
#define P145_LEAD 0.08f    /* from this lead on: the pitch */
#define P145_SKIN_LOW 0.10f   /* red over green, green over blue, of green: from here */
#define P145_SKIN_FULL 0.20f
#define P145_SKIN_FROM 1.10f  /* red over blue: to here */
#define P145_SKIN_HIGH 1.60f
enum { P145_SKIN_DEFAULT = 16 };
enum { P171_SAME_DEFAULT = 100, P161_SCENE_DEFAULT = 90, P161_SOFT_DEFAULT = 12, P161_MOST = 20 };
#define P161_SOFT(percent) ((uint32_t)(percent) << 16)  /* the same */
static inline uint32_t p161_percent(const char *s, long low, long high, uint32_t none) {
    if (!s || !*s) return none;
    char *end; const long v = strtol(s, &end, 10);
    if (!v && low && !*end) return 100;   /* 0: as play */
    return *end || v < 0 ? none : (uint32_t)(v < low ? low : v > high ? high : v);
}
#define P145_SKIN(percent) ((uint32_t)(percent) << 8)   /* beside look, in one number */
#define P171_SAME(percent) ((uint32_t)(percent) << 16)  /* beside the scenes' level, in one number */
/* MC7_FC_SAME: 0 (as 230) to 100, the default */
static inline uint32_t p171_same(const char *s) {
    if (!s || !*s) return P171_SAME_DEFAULT;
    char *end; const long v = strtol(s, &end, 10);
    return *end || v < 0 || v > 100 ? (uint32_t)P171_SAME_DEFAULT : (uint32_t)v;
}
/* MC7_FC_SKIN: 0 to 20 (from 23 on the curve falls); anything else the default */
static inline uint32_t p145_skin_percent(const char *s) {
    if (!s || !*s) return P145_SKIN_DEFAULT;
    char *end; const long v = strtol(s, &end, 10);
    return *end || v < 0 ? (uint32_t)P145_SKIN_DEFAULT : v > 20 ? 20u : (uint32_t)v;
}
/* For the tests, in C. m: the largest part; a colour above 1 ends where white does */
static inline float p122_factor(float m) {
    const float c = m < 1.0f ? m : 1.0f, d = 1.0f - c;
    return (P122_MID + (P122_DARK - P122_MID) * d * d * d * d * d + (P122_TOP - P122_MID) * c * c * c) / (m > 1.0f ? m : 1.0f);
}
static inline float p145_factor(float m) {
    const float c = m < 1.0f ? m : 1.0f, d = 1.0f - c;
    return (P145_MID + (P145_DARK - P145_MID) * d * d * d * d + (P122_TOP - P145_MID) * c * c * c) / (m > 1.0f ? m : 1.0f);
}
/* how far green leads, over `full`: 0 to 1 */
static inline float p145_lead(float r, float g, float b, float full) {
    const float y = g > 0.004f ? g : 0.004f, w = (y - (r > b ? r : b)) / (y * full);
    return w > 0.0f ? w < 1.0f ? w : 1.0f : 0.0f;
}
/* how much of it is grass: 0 to 1 */
static inline float p152_grass(float r, float g, float b) {
    const float y = g > 0.004f ? g : 0.004f, w = p145_lead(r, g, b, P145_LEAD), x = (P152_BLUE - b / y) / P152_BLUE_IN, z = (r / y - P152_RED) / P152_RED_IN, v = x < z ? x : z;
    return v < w ? v > 0.0f ? v : 0.0f : w;
}
/* how much of it is skin: 0 to 1 */
static inline float p145_skin(float r, float g, float b) {
    const float y = g > 0.004f ? g : 0.004f, x = (r - b) / y, p = (r - g < g - b ? r - g : g - b) / y, a = (p - P145_SKIN_LOW) / (P145_SKIN_FULL - P145_SKIN_LOW), z = (P145_SKIN_HIGH - x) / (P145_SKIN_HIGH - P145_SKIN_FROM), v = a < z ? a : z;
    return v > 0.0f ? v < 1.0f ? v : 1.0f : 0.0f;
}
/* what bright skin keeps, m as above */
static inline float p145_skin_factor(float skin, float m, uint32_t percent) { const float c = m < 1.0f ? m : 1.0f; return 1.0f - (float)percent / 100.0f * skin * c * c; }
/* P161: skin's and a scene's together; kind: 0 play, 1 replay or scene */
static inline float p161_factor(float skin, float m, uint32_t percent, float kind, uint32_t soft) {
    const float c = m < 1.0f ? m : 1.0f, s = (float)percent / 100.0f * skin + (float)soft / 100.0f * kind, most = (float)P161_MOST / 100.0f; return 1.0f - (s < most ? s : most) * c * c;
}
/* level: the pitch's */
static inline float p122_red(float r, float g, float b, uint32_t look, float level) { return 1.0f - (P122_RED + P152_WASHED * (level < 1.0f ? 1.0f - level : 0.0f)) * (float)look / 100.0f * p145_lead(r, g, b, P122_GREEN) * p152_grass(r, g, b); }
/* and its colours nearer to their grey: c as shown, r g b as the game has them */
static inline void p153_soften(float *c, float r, float g, float b, uint32_t look) {
    const float l = 0.2126f * c[0] + 0.7152f * c[1] + 0.0722f * c[2], s = P153_SOFT * (float)look / 100.0f * p152_grass(r, g, b);
    for (int i = 0; i < 3; i++) c[i] += (l - c[i]) * s;
}

/* The words. s: where they go (room is the caller's), id: the next free id */
struct p145 { uint32_t *o; size_t k; uint32_t id, flt, vec, boolean, ext, percent, look, skin, soft; bool two; uint32_t c[36]; };
enum { P145_CONSTS = 36 * 4, P145_WORDS = 720 };   /* at most, before the functions and before each return */
static inline uint32_t p145_op(struct p145 *s, uint32_t op, uint32_t type, uint32_t a, uint32_t b) {
    uint32_t *w = s->o + s->k; w[0] = 5u << 16 | op; w[1] = type; w[2] = s->id; w[3] = a; w[4] = b; s->k += 5; return s->id++;
}
static inline uint32_t p145_mul(struct p145 *s, uint32_t a, uint32_t b) { return p145_op(s, 133, s->flt, a, b); }
static inline uint32_t p145_add(struct p145 *s, uint32_t a, uint32_t b) { return p145_op(s, 129, s->flt, a, b); }
static inline uint32_t p145_sub(struct p145 *s, uint32_t a, uint32_t b) { return p145_op(s, 131, s->flt, a, b); }
static inline uint32_t p145_div(struct p145 *s, uint32_t a, uint32_t b) { return p145_op(s, 136, s->flt, a, b); }
static inline uint32_t p145_glsl(struct p145 *s, uint32_t which, uint32_t a, uint32_t b) {   /* 37 FMin, 40 FMax */
    uint32_t *w = s->o + s->k; w[0] = 7u << 16 | 12u; w[1] = s->flt; w[2] = s->id; w[3] = s->ext; w[4] = which; w[5] = a; w[6] = b; s->k += 7; return s->id++;
}
static inline uint32_t p145_floor(struct p145 *s, uint32_t a) { uint32_t *w = s->o + s->k; w[0] = 6u << 16 | 12u; w[1] = s->flt; w[2] = s->id; w[3] = s->ext; w[4] = 8; w[5] = a; s->k += 6; return s->id++; }
#define P145_MIN(a, b) p145_glsl(s, 37, a, b)
#define P145_MAX(a, b) p145_glsl(s, 40, a, b)
static inline void p145_label(struct p145 *s, uint32_t l) { s->o[s->k++] = 2u << 16 | 248u; s->o[s->k++] = l; }
static inline void p145_go(struct p145 *s, uint32_t l) { s->o[s->k++] = 2u << 16 | 249u; s->o[s->k++] = l; }
static inline uint32_t p145_part(struct p145 *s, uint32_t v, uint32_t i) { return p145_op(s, 81, s->flt, v, i); }
static inline uint32_t p145_load(struct p145 *s, uint32_t p) { uint32_t *w = s->o + s->k; w[0] = 4u << 16 | 61u; w[1] = s->vec; w[2] = s->id; w[3] = p; s->k += 4; return s->id++; }
static inline void p145_store(struct p145 *s, uint32_t p, uint32_t r, uint32_t g, uint32_t b, uint32_t a) {
    const uint32_t w[10] = {7u << 16 | 80u, s->vec, s->id, r, g, b, a, 3u << 16 | 62u, p, s->id}; memcpy(s->o + s->k, w, sizeof w); s->k += 10; s->id++;
}
enum { P145_0, P145_1, P145_LR, P145_LG, P145_LB, P145_ZLO, P145_ZHI, P145_TINY, P145_ILEAD, P145_IGREEN, P145_REDPART, P145_NA, P145_ND, P145_NT, P145_GA, P145_GD, P145_GT, P145_SHADE, P145_SHARE, P145_REST, P145_SX, P145_SA, P145_SB, P145_SC, P145_SKINPART, P145_BA, P145_BX, P145_RA, P145_RX, P145_WASHED, P145_SOFTPART, P145_SCENEPART, P145_MOSTPART, P145_BY1024, P145_2, P145_N };
static inline void p145_consts(struct p145 *s, float zlo, float zhi) {
    const float share = (float)s->look / 100.0f;
    const float v[P145_N] = {0.0f, 1.0f, 0.2126f, 0.7152f, 0.0722f, zlo, zhi, 0.004f, 1.0f / P145_LEAD, 1.0f / P122_GREEN, P122_RED * share, P145_MID, P145_DARK - P145_MID, P122_TOP - P145_MID,
                             P122_MID, P122_DARK - P122_MID, P122_TOP - P122_MID, (float)s->percent / 100.0f, share, 1.0f - share,
                             1.0f / (P145_SKIN_FULL - P145_SKIN_LOW), -P145_SKIN_LOW / (P145_SKIN_FULL - P145_SKIN_LOW), 1.0f / (P145_SKIN_HIGH - P145_SKIN_FROM), P145_SKIN_HIGH / (P145_SKIN_HIGH - P145_SKIN_FROM), (float)s->skin / 100.0f,
                             P152_BLUE / P152_BLUE_IN, 1.0f / P152_BLUE_IN, -P152_RED / P152_RED_IN, 1.0f / P152_RED_IN, P152_WASHED * share, P153_SOFT * share, (float)s->soft / 100.0f, (float)P161_MOST / 100.0f, 1.0f / 1024.0f, 2.0f};
    for (unsigned j = 0; j < P145_N; j++) { uint32_t *w = s->o + s->k; w[0] = 4u << 16 | 43u; w[1] = s->flt; w[2] = s->c[j] = s->id++; memcpy(w + 3, &v[j], 4); s->k += 4; }
}
/* P119's factor for the largest part m, at most 1 */
static inline uint32_t p145_shade(struct p145 *s, uint32_t m) {
    const uint32_t d = p145_sub(s, s->c[P145_1], m), d3 = p145_mul(s, p145_mul(s, d, d), d);
    return p145_add(s, p145_mul(s, d3, s->c[P145_SHADE]), s->c[P145_1]);
}
/* Before a return: the colour in `var` toned. coord: gl_FragCoord loaded, level: P106's vec4 loaded */
static inline void p145_tail(struct p145 *s, uint32_t var, uint32_t coord, uint32_t level) {
    const uint32_t *c = s->c, v = p145_load(s, var), r = p145_part(s, v, 0), g = p145_part(s, v, 1), b = p145_part(s, v, 2), a = p145_part(s, v, 3), z = p145_part(s, coord, 2);
    const uint32_t in = p145_op(s, 167, s->boolean, p145_op(s, 186, s->boolean, z, c[P145_ZLO]), p145_op(s, 184, s->boolean, z, c[P145_ZHI]));
    const uint32_t play = s->id++, menu = s->id++, on = s->id++;
    { const uint32_t w[7] = {3u << 16 | 247u, on, 0u, 4u << 16 | 250u, in, play, s->percent ? menu : on}; memcpy(s->o + s->k, w, sizeof w); s->k += 7; }
    p145_label(s, play);
    {
        const uint32_t rb = P145_MAX(r, b), y = P145_MAX(g, c[P145_TINY]), iy = p145_div(s, c[P145_1], y), lead = p145_mul(s, p145_sub(s, y, rb), iy);
        const uint32_t blue_ = p145_sub(s, c[P145_BA], p145_mul(s, p145_mul(s, b, iy), c[P145_BX])), red_ = p145_add(s, p145_mul(s, p145_mul(s, r, iy), c[P145_RX]), c[P145_RA]);   /* P152: grass */
        const uint32_t w = P145_MIN(P145_MAX(P145_MIN(p145_mul(s, lead, c[P145_ILEAD]), P145_MIN(blue_, red_)), c[P145_0]), c[P145_1]);
        uint32_t e = p145_part(s, level, 0); const uint32_t field = s->two ? p145_part(s, level, 1) : e;
        if (s->two) e = p145_add(s, e, p145_mul(s, p145_sub(s, field, e), w));                                        /* P147: the pitch's own */
        const uint32_t k = p145_mul(s, e, e);                                                                                           /* P106: s s/(1+(s s-1) l) */
        const uint32_t l = p145_add(s, p145_add(s, p145_mul(s, r, c[P145_LR]), p145_mul(s, g, c[P145_LG])), p145_mul(s, b, c[P145_LB]));
        const uint32_t f1 = p145_div(s, k, p145_add(s, p145_mul(s, p145_sub(s, k, c[P145_1]), l), c[P145_1]));
        const uint32_t top = p145_mul(s, P145_MAX(rb, y), f1), m = P145_MIN(top, c[P145_1]), d = p145_sub(s, c[P145_1], m), d2 = p145_mul(s, d, d), d4 = p145_mul(s, d2, d2);
        const uint32_t m2 = p145_mul(s, m, m), m3 = p145_mul(s, m2, m);
        uint32_t fn = p145_add(s, p145_add(s, p145_mul(s, d4, c[P145_ND]), c[P145_NA]), p145_mul(s, m3, c[P145_NT]));
        if (s->skin || s->soft) {
            uint32_t less = 0;   /* s m^2 */
            if (s->skin) {
                const uint32_t rg = p145_sub(s, r, g), gb = p145_sub(s, g, b), p = p145_mul(s, P145_MIN(rg, gb), iy), x = p145_mul(s, p145_sub(s, r, b), iy), up = p145_add(s, p145_mul(s, p, c[P145_SX]), c[P145_SA]), down = p145_sub(s, c[P145_SC], p145_mul(s, x, c[P145_SB]));
                const uint32_t skin = P145_MIN(P145_MAX(P145_MIN(up, down), c[P145_0]), c[P145_1]);
                less = s->soft ? p145_mul(s, skin, c[P145_SKINPART]) : p145_mul(s, p145_mul(s, skin, m2), c[P145_SKINPART]);
            }
            if (s->soft) {   /* P161 */
                const uint32_t scene = p145_mul(s, p145_part(s, level, 2), c[P145_SCENEPART]);
                less = p145_mul(s, P145_MIN(less ? p145_add(s, less, scene) : scene, c[P145_MOSTPART]), m2);
            }
            fn = p145_mul(s, fn, p145_sub(s, c[P145_1], less));
        }
        const uint32_t fg = p145_add(s, p145_add(s, p145_mul(s, p145_mul(s, d4, d), c[P145_GD]), c[P145_GA]), p145_mul(s, m3, c[P145_GT]));
        uint32_t f = p145_add(s, fn, p145_mul(s, p145_sub(s, fg, fn), w));
        f = p145_div(s, f, P145_MAX(top, c[P145_1]));                                                                                  /* above 1 only where the level raised it */
        if (s->look < 100) f = p145_add(s, p145_mul(s, f, c[P145_SHARE]), p145_mul(s, p145_shade(s, m), c[P145_REST]));
        f = p145_mul(s, f, f1);
        const uint32_t less = p145_mul(s, P145_MIN(P145_MAX(p145_mul(s, lead, c[P145_IGREEN]), c[P145_0]), c[P145_1]), p145_mul(s, w, p145_add(s, c[P145_REDPART], p145_mul(s, p145_sub(s, c[P145_1], P145_MIN(field, c[P145_1])), c[P145_WASHED]))));
        uint32_t red = p145_mul(s, r, p145_mul(s, f, p145_sub(s, c[P145_1], less))), green = p145_mul(s, g, f), blue = p145_mul(s, b, f);
        if (s->two) {   /* P171: 1 + (by - 1) w, red's in 1024ths, half of blue's as the rest */
            const uint32_t both = p145_part(s, level, 3), whole = p145_floor(s, both), rest = p145_mul(s, p145_sub(s, both, whole), c[P145_2]), by[2] = {p145_mul(s, whole, c[P145_BY1024]), rest};
            red = p145_mul(s, red, p145_add(s, p145_mul(s, p145_sub(s, by[0], c[P145_1]), w), c[P145_1])); blue = p145_mul(s, blue, p145_add(s, p145_mul(s, p145_sub(s, by[1], c[P145_1]), w), c[P145_1]));
        }
        const uint32_t soft = p145_mul(s, w, c[P145_SOFTPART]), grey = p145_mul(s, p145_add(s, p145_add(s, p145_mul(s, red, c[P145_LR]), p145_mul(s, green, c[P145_LG])), p145_mul(s, blue, c[P145_LB])), soft), keep = p145_sub(s, c[P145_1], soft);   /* P153 */
        red = p145_add(s, p145_mul(s, red, keep), grey); green = p145_add(s, p145_mul(s, green, keep), grey); blue = p145_add(s, p145_mul(s, blue, keep), grey);
        p145_store(s, var, red, green, blue, a);
    }
    p145_go(s, on);
    if (s->percent) {
        p145_label(s, menu);
        const uint32_t f = p145_shade(s, P145_MIN(P145_MAX(P145_MAX(r, g), b), c[P145_1]));
        const uint32_t red = p145_mul(s, r, f), green = p145_mul(s, g, f), blue = p145_mul(s, b, f);
        p145_store(s, var, red, green, blue, a);
        p145_go(s, on);
    }
    p145_label(s, on);
}
#undef P145_MIN
#undef P145_MAX
