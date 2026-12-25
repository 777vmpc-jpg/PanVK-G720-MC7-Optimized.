/* SPDX-License-Identifier: GPL-3.0-or-later
 * Test of mc7_p108_host_scan.h (118.40.191): the fast look for data gives the host's own answer for every size, start and place of the data,
 * reads nothing outside the range, finds the host's function only where every word fits, and (on ARM) the changed function answers as before.
 * An argument: a libnxhost.so to look through (the function has to be there once). */
#define _GNU_SOURCE
#include <assert.h>
#include <stdlib.h>
#include "mc7_p108_host_scan.h"
static int plain(const uint8_t *p, uint64_t n) { uint64_t i = 0, v; for (; i + 8 <= n; i += 8) { memcpy(&v, p + i, 8); if (v) return 1; } for (; i < n; i++) if (p[i]) return 1; return 0; }
static uint64_t rs = 88172645463325252ull;
static uint64_t rnd(void) { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return rs; }
static void say(const char *s) { printf("  %s\n", s); }
int main(int argc, char **argv) {
    const size_t pg = (size_t)sysconf(_SC_PAGESIZE), room = (size_t)6 << 20;
    uint8_t *m = mmap(NULL, room + 2 * pg, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    assert(m != MAP_FAILED && !mprotect(m, pg, PROT_NONE) && !mprotect(m + pg + room, pg, PROT_NONE));
    uint8_t *lo = m + pg, *hi = lo + room; unsigned any = 0, none = 0;
    mc7_hs_say = say;
    assert(!mc7_hs_any(lo, 0));
    for (unsigned i = 0; i < 6000; i++) {
        size_t n = i < 1500 ? i : i % 40 ? rnd() % 200000 : rnd() % room;
        const size_t skew = i & 1 ? rnd() % 64 : 0;
        if (n + skew > room) n = room - skew;
        uint8_t *p = i & 2 ? hi - n - skew : lo + skew;   /* against one of the two walls */
        uint8_t *at = NULL;
        if (n && rnd() % 3) { at = p + (rnd() % 4 ? rnd() % n : n - 1); *at = (uint8_t)(1u << (rnd() & 7)); }
        /* a byte next to the range is not part of it */
        uint8_t *l = p > lo ? p - 1 : NULL, *r = p + n < hi ? p + n : NULL;
        if (l) *l = 7;
        if (r) *r = 7;
        const int want = plain(p, n);
        assert(want == !!at && mc7_hs_any_whole(p, n) == want && mc7_hs_any(p, n) == want);
        if (!want && n) {   /* asked again: the kept answer; another range, or data known at the start: looked at */
            assert(!mc7_hs_any(p, n));
            p[0] = 1; assert(mc7_hs_any(p, n)); p[0] = 0;
        }
        if (want) any++; else none++;
        if (at) *at = 0;
        if (l) *l = 0;
        if (r) *r = 0;
    }
    assert(any > 1000 && none > 1000 && atomic_load(&mc7_hs_kept) > 500);
    /* the kept answer lasts for one look, and 0.2 ms */
    memset(lo, 0, 300000); assert(!mc7_hs_any(lo, 300000));
    usleep(1000); lo[299999] = 1; assert(mc7_hs_any(lo, 300000)); lo[299999] = 0;

    /* the finder */
    static uint32_t code[8192]; size_t at = 0;
    for (size_t i = 0; i < 8192; i++) code[i] = i % 7 ? (uint32_t)rnd() : mc7_hs_code[0];
    assert(!mc7_hs_find(code, 8192, &at) && !mc7_hs_find(code, 3, &at));
    for (unsigned k = 0; k < MC7_HS_WORDS; k++) code[8192 - MC7_HS_WORDS + k] = mc7_hs_code[k] == 0x94000000u ? 0x97f7e212u : mc7_hs_code[k];
    assert(mc7_hs_find(code, 8192, &at) == 1 && at == 8192 - MC7_HS_WORDS && !mc7_hs_find(code, 8191, &at));
    for (unsigned k = 0; k < MC7_HS_WORDS; k++) { code[at + k] ^= 1u << 27; assert(!mc7_hs_find(code, 8192, &at)); code[at + k] ^= 1u << 27; }
    memcpy(code + 100, code + at, MC7_HS_WORDS * 4); assert(mc7_hs_find(code, 8192, &at) == 2 && at == 100);
    /* 0.2.3's mem_any, of its own */
    { size_t k = 0; memset(code, 0, sizeof code); for (size_t i = 0; i < 8192; i += 5) code[i] = mc7_hs_any_code[0];
      assert(!mc7_hs_find_any(code, 8192, &k) && !mc7_hs_find_any(code, 3, &k)); memcpy(code + 8192 - MC7_HS_ANY_WORDS, mc7_hs_any_code, sizeof mc7_hs_any_code);
      assert(mc7_hs_find_any(code, 8192, &k) == 1 && k == 8192 - MC7_HS_ANY_WORDS && !mc7_hs_find_any(code, 8191, &k));
      for (unsigned i = 0; i < MC7_HS_ANY_WORDS; i++) { code[k + i] ^= 1u << 5; size_t j; assert(!mc7_hs_find_any(code, 8192, &j)); code[k + i] ^= 1u << 5; }
      memcpy(code + 9, mc7_hs_any_code, sizeof mc7_hs_any_code); assert(mc7_hs_find_any(code, 8192, &k) == 2 && k == 9); }
    struct mc7_hs_lib l; int e; assert(mc7_hs_install(&l, &e) == 1);
#if defined(__aarch64__)
    /* the host's own code, before and after the change (its other path, asked for with t->mem == c, is not taken here) */
    uint32_t *fn = mmap(NULL, 2 * pg, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    assert(fn != MAP_FAILED);
    uint32_t *f = fn + pg / 4 - 19;   /* the changed words lie across two pages */
    memcpy(f, mc7_hs_code, sizeof mc7_hs_code);
    __builtin___clear_cache((char *)fn, (char *)fn + 2 * pg);
    assert(!mprotect(fn, 2 * pg, PROT_READ | PROT_EXEC));
    int (*ask)(const uint8_t *, const void *) = (int (*)(const uint8_t *, const void *))(uintptr_t)f;
    for (unsigned pass = 0; pass < 2; pass++) {
        for (unsigned i = 0; i < 400; i++) {
            const size_t n = i < 200 ? i : rnd() % 300000; uint8_t *p = hi - n; uint64_t t[12] = {0};
            t[6] = n; t[11] = 1;
            if (n && i % 3) p[rnd() % n] = 9;
            const unsigned long long c = atomic_load(&mc7_hs_calls) + atomic_load(&mc7_hs_kept);
            const int want = plain(p, n);
            assert(ask(p, t) == want);
            assert(pass || c == atomic_load(&mc7_hs_calls) + atomic_load(&mc7_hs_kept));
            memset(p, 0, n);
        }
        if (!pass) assert(!mc7_hs_patch(f, false) && !memcmp(f, mc7_hs_code, MC7_HS_AT * 4) && !memcmp(f + MC7_HS_AT + 4, mc7_hs_code + MC7_HS_AT + 4, (MC7_HS_WORDS - MC7_HS_AT - 4) * 4));
    }
    puts("P108: the host's function with the new look answers as before");
#endif
    if (argc > 1) {
        FILE *q = fopen(argv[1], "rb"); assert(q && !fseek(q, 0, SEEK_END)); const long sz = ftell(q); rewind(q);
        uint32_t *w = malloc((size_t)sz); assert(w && fread(w, 1, (size_t)sz, q) == (size_t)sz); fclose(q);
        const unsigned h = mc7_hs_find(w, (size_t)sz / 4, &at) + mc7_hs_find_any(w, (size_t)sz / 4, &at);
        printf("P108: %u place(s) in %s, first at %#zx\n", h, argv[1], at * 4); assert(h == 1); free(w);
    }
    (void)mc7_tm_scan178; (void)mc7_tm_cached182;   /* the other users of the helpers */
    char s[300]; assert(mc7_hs_format(s, sizeof s) > 0); puts(s);
    double t0 = (double)mc7_hs_now(); assert(!plain(lo, room)); double t1 = (double)mc7_hs_now(); assert(!mc7_hs_any(lo, room)); double t2 = (double)mc7_hs_now();
    printf("P108 PASS: %u ranges with data, %u empty; 6 MiB empty: %.2f ms as the host does it, %.2f ms here (cached memory, %u helpers)\n", any, none, (t1 - t0) / 1e6, (t2 - t1) / 1e6, mc7_ts.threads);
    return 0;
}
