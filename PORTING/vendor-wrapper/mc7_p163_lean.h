/* SPDX-License-Identifier: GPL-3.0-or-later
 * P163 (118.40.222): FC 27's pixel shaders without what the host's translator leaves in them for other cases. The same picture.
 *
 * Every fetch by pixel in them goes through a helper that asks for the texture's resolution scale: render_scale[] of the "support buffer", 73 floats 16 bytes apart from byte 192 on. The host
 * writes 1.0 into every one of them at start and leaves them there unless DM_RES_SCALE is set (vka_bind.c, vka_draw.c). The helper has three ways out, one with a remainder of the
 * pixel's place, and stands four times in the loop that looks for a shadow's cascade and in every loop over lights. Here those reads become the 1.0 they are, and Khronos's own optimizer
 * (already in the driver; mc7_p163_optimize in mc7_shader_opt.cpp) takes away what then can no longer happen: the helper, the ways out, sums done twice, sums in a loop that
 * do not change in it. NoContraction stays where the game's shader has it.
 *
 * It takes some 60 ms a shader, so what comes out is kept in the app's private cache, by the content of what went in: from the second start on it is only read.
 * Counted with ARM's compiler for the ten that cost most of a scene: see MC7-222-LEAN.md. */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>

/* 118.40.224: only the big ones, the materials of the players, the pitch and the stadium. In 222 and 223 the small ones were done too, and with them the three that work out the
 * game's exposure: mc7_fc169_half.h, which keeps their results inside what a 16-bit float holds, knows them by their exact words and no longer did. What they wrote was then
 * infinite now and then, and stays in the game's own tables from one picture to the next. All eight below this gave back 2 of 2254 cycles, so nothing is lost. */
#define P163_LEAST 4000u   /* words */
static inline bool p163_wanted(size_t n) { return n >= P163_LEAST; }
/* DM_RES_SCALE: is it 1 (or not set)? */
static inline bool p163_native(const char *scale) {
    if (!scale || !*scale) return true;
    char *end; const double v = strtod(scale, &end);
    return !*end && v == 1.0;
}
/* A pixel shader's words (malloc'd) with every read of render_scale the constant 1.0, or NULL where there is none. reads: how many */
static uint32_t *p163_plain(const uint32_t *w, size_t n, size_t *on, unsigned *reads) {
    *on = 0; *reads = 0;
    if (!w || n < 6 || w[0] != 0x07230203u) return NULL;
    const uint32_t bound = w[3]; if (bound < 2 || bound > (1u << 22)) return NULL;
    enum { NAME = 5, ENTRY = 15, TFLOAT = 22, TPOINTER = 32, CONSTANT = 43, FUNCTION = 54, VARIABLE = 59, LOAD = 61, CHAIN = 65, INCHAIN = 66, MEMBER = 72, COPY = 83 };
    uint32_t sup = 0, st = 0, flt = 0, one = 0, entries = 0, member = ~0u; size_t fn = 0, k = 0;
    uint32_t *val = calloc(bound, 4), *of = calloc(bound, 4); uint8_t *is = calloc(bound, 1);   /* is: 1 an int constant, 2 a pointer to a render_scale */
    uint32_t *o = malloc((n + 4) * 4); if (!val || !of || !is || !o) goto no;
    for (size_t i = 5; i < n;) {
        const uint32_t len = w[i] >> 16, op = w[i] & 0xffffu; if (!len || len > n - i) goto no;
        if (op == ENTRY) { if (len < 4 || w[i + 1] != 4 || entries++) goto no; }   /* one entry point, a pixel shader */
        if (op == NAME && len == 6 && w[i + 1] < bound && !memcmp(w + i + 2, "support_buffer\0", 16)) sup = w[i + 1];
        if (op == TFLOAT && len == 3 && w[i + 2] == 32) flt = w[i + 1];
        if (op == TPOINTER && len == 4 && w[i + 1] < bound) of[w[i + 1]] = w[i + 3];
        if (op == CONSTANT && len == 4 && w[i + 2] < bound) { val[w[i + 2]] = w[i + 3]; is[w[i + 2]] = 1; if (flt && w[i + 1] == flt) { is[w[i + 2]] = 0; if (w[i + 3] == 0x3f800000u) one = w[i + 2]; } }
        if (op == VARIABLE && len >= 4 && sup && w[i + 2] == sup && w[i + 1] < bound && w[i + 3] == 2) st = of[w[i + 1]];
        if (op == FUNCTION && !fn) fn = i;
        i += len;
    }
    if (!entries || !fn || !flt || !st) goto no;
    for (size_t i = 5; i < fn; i += w[i] >> 16) if ((w[i] & 0xffffu) == MEMBER && w[i] >> 16 == 5 && w[i + 1] == st && w[i + 3] == 35 && w[i + 4] == 192) member = w[i + 2];
    memcpy(o, w, 20); k = 5;
    for (size_t i = 5; i < n;) {
        const uint32_t len = w[i] >> 16, op = w[i] & 0xffffu;
        if (i == fn && !one) { one = bound; o[3] = bound + 1; o[k++] = 4u << 16 | CONSTANT; o[k++] = flt; o[k++] = one; o[k++] = 0x3f800000u; }
        if ((op == CHAIN || op == INCHAIN) && len == 6 && w[i + 3] == sup && w[i + 2] < bound && w[i + 4] < bound && is[w[i + 4]] == 1 && val[w[i + 4]] == member) is[w[i + 2]] = 2;
        memcpy(o + k, w + i, len * 4);
        if (op == LOAD && len >= 4 && w[i + 1] == flt && w[i + 3] < bound && is[w[i + 3]] == 2) { o[k] = 4u << 16 | COPY; o[k + 3] = one; k += 4; i += len; ++*reads; continue; }
        k += len; i += len;
    }
    if (!*reads) goto no;
    free(val); free(of); free(is); *on = k; return o;
no:
    free(val); free(of); free(is); free(o); *on = 0; *reads = 0; return NULL;
}

/* ---- what came out, kept ---- one file for each, named by the first of two hashes of what went in; written beside and renamed, read only whole and when all of the header agrees */
#define P163_KEPT UINT64_C(0x3130333631504d37)   /* another value whenever what comes out changes */
#define P163_MOST (1u << 20)
struct p163_head { uint64_t kept, in, in2, out; uint32_t n, on; };
static inline uint64_t p163_hash(const uint32_t *w, size_t n, uint64_t h) { for (size_t i = 0; i < n; i++) { h ^= w[i]; h *= UINT64_C(0x9fb21c651e98df25); h ^= h >> 29; } return h; }
static inline bool p163_all(int fd, void *p, size_t n, bool put) {
    for (uint8_t *b = p; n;) { const ssize_t k = put ? write(fd, b, n) : read(fd, b, n); if (k <= 0) return false; b += k; n -= (size_t)k; }
    return true;
}
/* 1 and malloc'd words, 2: known to stay as it is, 0: not there */
static int p163_kept(int dir, const uint32_t *w, size_t n, uint32_t **o, size_t *on) {
    *o = NULL; *on = 0; if (dir < 0) return 0;
    const uint64_t a = p163_hash(w, n, 1), b = p163_hash(w, n, 0x1234567); char name[24]; snprintf(name, sizeof name, "%016llx", (unsigned long long)a);
    const int fd = openat(dir, name, O_RDONLY | O_NOFOLLOW | O_CLOEXEC); if (fd < 0) return 0;
    struct p163_head h; struct stat st; int r = 0;
    if (!fstat(fd, &st) && S_ISREG(st.st_mode) && p163_all(fd, &h, sizeof h, false) && h.kept == P163_KEPT && h.in == a && h.in2 == b && h.n == n && h.on <= P163_MOST && st.st_size == (off_t)(sizeof h + h.on * 4u)) {
        if (!h.on) r = 2;
        else if ((*o = malloc(h.on * 4u))) { if (p163_all(fd, *o, h.on * 4u, false) && p163_hash(*o, h.on, 1) == h.out) { *on = h.on; r = 1; } else { free(*o); *o = NULL; } }
    }
    close(fd); return r;
}
static bool p163_keep(int dir, const uint32_t *w, size_t n, const uint32_t *o, size_t on) {
    if (dir < 0 || on > P163_MOST) return false;
    static unsigned turn; const struct p163_head h = { P163_KEPT, p163_hash(w, n, 1), p163_hash(w, n, 0x1234567), on ? p163_hash(o, on, 1) : 0, (uint32_t)n, (uint32_t)on };
    char name[24], part[48]; snprintf(name, sizeof name, "%016llx", (unsigned long long)h.in); snprintf(part, sizeof part, "part-%ld-%u", (long)getpid(), __atomic_add_fetch(&turn, 1, __ATOMIC_RELAXED));
    const int fd = openat(dir, part, O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW | O_CLOEXEC, 0600); if (fd < 0) return false;
    bool ok = p163_all(fd, (void *)&h, sizeof h, true) && (!on || p163_all(fd, (void *)(uintptr_t)o, on * 4u, true)); if (close(fd)) ok = false;
    if (!ok || renameat(dir, part, dir, name)) { unlinkat(dir, part, 0); return false; }
    return true;
}
extern int mc7_p163_optimize(const uint32_t *words, size_t n, uint32_t **out, size_t *out_n);
extern int mc7_spv_validate(const uint32_t *w, size_t n, char *err, size_t cap);
/* The whole of it: malloc'd words, or NULL and the shader stays. from: 0 made now, 1 read from where it is kept */
static uint32_t *p163_lean(int dir, const uint32_t *w, size_t n, size_t *on, unsigned *reads, int *from) {
    *on = 0; *from = 0; size_t pn = 0; uint32_t *p = p163_plain(w, n, &pn, reads), *o = NULL; if (!p) return NULL;
    const int k = p163_kept(dir, w, n, &o, on);
    if (k) { free(p); *from = 1; return o; }
    char err[160] = { 0 };
    if (mc7_p163_optimize(p, pn, &o, on) != 1 || mc7_spv_validate(o, *on, err, sizeof err) != 1) { free(o); o = NULL; *on = 0; }
    free(p); p163_keep(dir, w, n, o, *on); return o;
}
