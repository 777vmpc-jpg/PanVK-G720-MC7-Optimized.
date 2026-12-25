/* SPDX-License-Identifier: GPL-3.0-or-later */
/* P108 (118.40.191): the host's look for data in a new texture's storage, done faster.
 *
 * Before the host makes an image it asks whether the texture's storage holds anything (vka_tex.c mem_any_mapped): 8 bytes at a time until the first byte that is
 * not zero. Guest memory is not cached for the CPU on this Mali, so each of those reads goes to the RAM, about 300 ns one after the other. A storage that is still
 * empty is read to its end, up to three times in a row for one decision: in the 190 log Sparking! ZERO's replay thread stood still 16.3 s in all there (5 images
 * 3.6 s, 180 images 4.1 s), FC 27's 2.6 s.
 *
 * What this does: the function is found in the host's library by its exact machine code (every word; only the addresses in its calls are left open), and its plain
 * loop is replaced by a jump to the function below. The answer is the same one: 1 as soon as a byte is not zero, 0 when all are. It reads 64 bytes at a time, and
 * from 64 KiB on shares the range with the helper threads of mc7_tm_scan178.h; the caller waits for the answer as before. An empty answer is kept for 0.2 ms for
 * the same range on the same thread: the repeated look of the same decision.
 *
 * Nothing is read outside the range. The host's other path (storage with pages the guest has not mapped) is left as it is. The code is changed only when exactly
 * one place in the library fits word for word; else nothing is written and the log says so with the library's build ID. MC7_HOST_SCAN=0 leaves the host alone.
 *
 * 210: from 0.2.3 on the loop is a function of its own (vka_tex_upload.c mem_any, 18 words, none of them an address), called by mem_any_mapped: that one is replaced
 * as a whole then. */
#pragma once
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <elf.h>
#include <errno.h>
#include <link.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#include "mc7_tm_scan178.h"
#if defined(__aarch64__)
#include <arm_neon.h>
#endif

enum { MC7_HS_BLOCK = 1024, MC7_HS_WORDS = 96, MC7_HS_AT = 0x44 / 4, MC7_HS_BACK = 0xb8 / 4, MC7_HS_HEAD = 4096 };

/* All of n bytes zero? n is a multiple of 64; no branch inside 1 KiB, so the reads do not wait for each other's answer. */
static bool mc7_hs_zero(const uint8_t *p, size_t n) {
    for (const uint8_t *end = p + n; p < end;) {
        const uint8_t *stop = (size_t)(end - p) > MC7_HS_BLOCK ? p + MC7_HS_BLOCK : end;
#if defined(__aarch64__)
        uint8x16_t o = vdupq_n_u8(0);
        for (; p < stop; p += 64) {
            uint8x16_t a, b, c, d;
            __asm__("ldp %q0, %q1, [%4]\n\tldp %q2, %q3, [%4, #32]" : "=w"(a), "=w"(b), "=w"(c), "=&w"(d) : "r"(p) : "memory");
            o = vorrq_u8(o, vorrq_u8(vorrq_u8(a, b), vorrq_u8(c, d)));
        }
        if (vmaxvq_u32(vreinterpretq_u32_u8(o))) return false;
#else
        uint64_t o = 0, v;
        for (; p < stop; p += 8) { memcpy(&v, p, 8); o |= v; }
        if (o) return false;
#endif
    }
    return true;
}
static atomic_ullong mc7_hs_calls, mc7_hs_bytes, mc7_hs_ns, mc7_hs_max, mc7_hs_kept;
static void (*mc7_hs_say)(const char *);   /* a log line, set by the driver */
static inline uint64_t mc7_hs_now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint64_t)t.tv_sec * 1000000000u + (uint64_t)t.tv_nsec; }

/* Once, over a range just found empty: what a read costs here, by its size. For the log. */
static void mc7_hs_measure(const uint8_t *p, size_t n) {
#if defined(__aarch64__)
    static atomic_int done;
    if (!mc7_hs_say || n < 65536 || atomic_exchange(&done, 1)) return;
    uint64_t t[5]; const size_t part = 16384;
    t[0] = mc7_hs_now();
    for (const uint8_t *a = p, *e = p + part; a < e; a += 8) { uint64_t v; __asm__ volatile("ldr %0, [%1]" : "=r"(v) : "r"(a)); }
    t[1] = mc7_hs_now();
    for (const uint8_t *a = p + part, *e = p + 2 * part; a < e; a += 32) __asm__ volatile("ldp q16, q17, [%0]" : : "r"(a) : "v16", "v17");
    t[2] = mc7_hs_now();
    for (const uint8_t *a = p + 2 * part, *e = p + 3 * part; a < e; a += 32) __asm__ volatile("ldnp q16, q17, [%0]" : : "r"(a) : "v16", "v17");
    t[3] = mc7_hs_now();
    for (const uint8_t *a = p + 3 * part, *e = p + 4 * part; a < e; a += 64) __asm__ volatile("ld1 {v16.16b-v19.16b}, [%0]" : : "r"(a) : "v16", "v17", "v18", "v19");
    t[4] = mc7_hs_now();
    char s[200];
    snprintf(s, sizeof s, "P108 guest memory, us for 16 KiB on one core: 8 bytes a read %.1f, 32 %.1f, 32 without the cache %.1f, 64 %.1f",
             (double)(t[1] - t[0]) / 1000.0, (double)(t[2] - t[1]) / 1000.0, (double)(t[3] - t[2]) / 1000.0, (double)(t[4] - t[3]) / 1000.0);
    mc7_hs_say(s);
#else
    (void)p; (void)n;
#endif
}
/* The host's mem_any(p, n): 1 = some byte is not zero. */
__attribute__((used)) static int mc7_hs_any(const uint8_t *p, uint64_t n) {
    static _Thread_local struct { const uint8_t *p; uint64_t n, at; } last;
    uint64_t v = 0;
    if (n >= 8) { memcpy(&v, p, 8); if (v) return 1; }   /* most storages hold data from their first word on */
    const uint64_t t0 = mc7_hs_now();
    if (n && last.p == p && last.n == n && t0 - last.at < 200000) { atomic_fetch_add_explicit(&mc7_hs_kept, 1, memory_order_relaxed); last.at = 0; last.p = NULL; return 0; }
    last.p = NULL;
    bool zero = true;
    uint64_t i = n < MC7_HS_HEAD ? n & ~(uint64_t)63 : MC7_HS_HEAD;
    if (i) zero = mc7_hs_zero(p, (size_t)i);
    if (zero && n - i >= MC7_HS_BLOCK) {
        struct mc7_ts_job j = {.lo = (uintptr_t)p + (uintptr_t)i, .n = (size_t)((n - i) / MC7_HS_BLOCK), .step = MC7_HS_BLOCK, .zero = mc7_hs_zero};
        mc7_ts_share(&j);
        zero = !atomic_load(&j.nhit);
        i += (uint64_t)j.n * MC7_HS_BLOCK;
    }
    if (zero && n - i >= 64) { const uint64_t k = (n - i) & ~(uint64_t)63; zero = mc7_hs_zero(p + i, (size_t)k); i += k; }
    for (; zero && i < n; i++) zero = !p[i];
    const uint64_t t1 = mc7_hs_now(), dt = t1 - t0;
    atomic_fetch_add_explicit(&mc7_hs_calls, 1, memory_order_relaxed);
    atomic_fetch_add_explicit(&mc7_hs_ns, dt, memory_order_relaxed);
    if (zero) atomic_fetch_add_explicit(&mc7_hs_bytes, n, memory_order_relaxed);
    if (dt > atomic_load_explicit(&mc7_hs_max, memory_order_relaxed)) atomic_store_explicit(&mc7_hs_max, dt, memory_order_relaxed);
    if (!zero) return 1;
    mc7_hs_measure(p, (size_t)n);
    last.p = p; last.n = n; last.at = mc7_hs_now();
    return 0;
}

/* mem_any_mapped of host 0.2.2.1 (b208b0cc8ca4, vka_tex.c:828), NDK r28c, word for word. */
static const uint32_t mc7_hs_code[MC7_HS_WORDS] = {
    0xa9ba7bfd, 0xf9000bfc, 0xa90267fa, 0xa9035ff8, 0xa90457f6, 0xa9054ff4, 0x910003fd, 0xd14007ff,
    0xd10043ff, 0xd53bd055, 0xaa0103f4, 0xaa0003f3, 0xf94016a8, 0xf81f83a8, 0xf9402c28, 0xeb00011f,
    0x54000260, 0xf9401a88, 0xaa1f03e9, 0x9100212a, 0xeb08015f, 0x540000c8, 0xf8696a6b, 0xaa0a03e9,
    0xb4ffff6b, 0x52800020, 0x14000014, 0xeb090108, 0x54000229, 0x8b090269, 0x3840152a, 0x35ffff4a,
    0xf1000508, 0x54ffffa1, 0x1400000b, 0xf9401a81, 0xaa1303e0, 0x94000000, 0xb4fffd60, 0xf9401a88,
    0x8b130116, 0xeb1302df, 0x54000069, 0x910023f7, 0x14000013, 0x2a1f03e0, 0xf94016a8, 0xf85f83a9,
    0xeb09011f, 0x540005c1, 0x914007ff, 0x910043ff, 0xa9454ff4, 0xf9400bfc, 0xa94457f6, 0xa9435ff8,
    0xa94267fa, 0xa8c67bfd, 0xd65f03c0, 0x2a1f03e0, 0xeb16031f, 0xaa1903f3, 0x54fffe02, 0x9274ce68,
    0xaa1303e0, 0x52800021, 0x91400518, 0xeb16031f, 0x9a963319, 0x94000000, 0xb5fffea0, 0xcb130334,
    0x910023e0, 0xaa1303e1, 0xaa1403e2, 0x910023fa, 0x94000000, 0xaa1f03e9, 0xcb190268, 0x9100212a,
    0xeb14015f, 0x540000e8, 0xf8696aeb, 0x91002108, 0x9100235a, 0xaa0a03e9, 0xb4ffff2b, 0x17ffffc2,
    0xeb14013f, 0x54fffc42, 0x38401749, 0x35fff7c9, 0xb1000508, 0x54ffffa3, 0x17ffffdd, 0x94000000,
};
/* A call: its opcode only. */
static inline bool mc7_hs_same(uint32_t sig, uint32_t w) { return (sig & 0xfc000000u) == 0x94000000u ? (w & 0xfc000000u) == 0x94000000u : sig == w; }
/* The places in n words where the function is: their number, *at the first. */
static unsigned mc7_hs_find(const uint32_t *w, size_t n, size_t *at) {
    unsigned hits = 0;
    if (n < MC7_HS_WORDS) return 0;
    for (size_t i = 0; i <= n - MC7_HS_WORDS; i++) {
        if (w[i] != mc7_hs_code[0] || w[i + 1] != mc7_hs_code[1]) continue;
        unsigned k = 2;
        while (k < MC7_HS_WORDS && mc7_hs_same(mc7_hs_code[k], w[i + k])) k++;
        if (k == MC7_HS_WORDS && !hits++) *at = i;
    }
    return hits;
}
/* mem_any of host 0.2.3 (cd676cc6d68d, vka_tex_upload.c:4), NDK r28c, word for word. */
enum { MC7_HS_ANY_WORDS = 18 };
static const uint32_t mc7_hs_any_code[MC7_HS_ANY_WORDS] = {
    0xaa1f03e9, 0x91002128, 0xeb01011f, 0x540000c8, 0xf869680a, 0xaa0803e9, 0xb4ffff6a, 0x52800020, 0xd65f03c0,
    0xeb090028, 0x540000c9, 0x8b090009, 0x3840152a, 0x35ffff4a, 0xf1000508, 0x54ffffa1, 0x2a1f03e0, 0xd65f03c0,
};
static unsigned mc7_hs_find_any(const uint32_t *w, size_t n, size_t *at) {
    unsigned hits = 0;
    for (size_t i = 0; i + MC7_HS_ANY_WORDS <= n; i++)
        if (w[i] == mc7_hs_any_code[0] && !memcmp(w + i, mc7_hs_any_code, sizeof mc7_hs_any_code) && !hits++) *at = i;
    return hits;
}
/* In its place. The host also asks it about single 16-byte blocks: those are answered without the clock and the figures. */
__attribute__((used)) static int mc7_hs_any_whole(const uint8_t *p, uint64_t n) {
    if (n > 256) return mc7_hs_any(p, n);
    uint64_t i = 0, v;
    for (; i + 8 <= n; i += 8) { memcpy(&v, p + i, 8); if (v) return 1; }
    for (; i < n; i++) if (p[i]) return 1;
    return 0;
}
struct mc7_hs_lib { unsigned libs, hits; uint32_t *fn; char id[41]; uintptr_t base; bool whole; unsigned any_hits; uint32_t *any; };   /* whole: fn is mem_any, else mem_any_mapped */
static int mc7_hs_lib_cb(struct dl_phdr_info *info, size_t size, void *arg) {
    (void)size;
    struct mc7_hs_lib *l = arg;
    const char *b = info->dlpi_name ? strrchr(info->dlpi_name, '/') : NULL;
    b = b ? b + 1 : info->dlpi_name ? info->dlpi_name : "";
    if (strncmp(b, "libnxhost", 9)) return 0;
    l->libs++;
    for (unsigned i = 0; i < info->dlpi_phnum; i++) {
        const ElfW(Phdr) *ph = &info->dlpi_phdr[i];
        if (ph->p_type == PT_NOTE && !l->id[0]) {
            const uint8_t *q = (const uint8_t *)(uintptr_t)(info->dlpi_addr + ph->p_vaddr), *e = q + ph->p_memsz;
            while (e - q >= 12) {
                uint32_t h[3]; memcpy(h, q, 12);
                const size_t nm = ((size_t)h[0] + 3) & ~(size_t)3, ds = ((size_t)h[1] + 3) & ~(size_t)3;
                if ((size_t)(e - q) < 12 + nm + ds) break;
                if (h[2] == 3 && h[0] == 4 && !memcmp(q + 12, "GNU", 4)) { for (unsigned k = 0; k < h[1] && k < 20; k++) snprintf(l->id + 2 * k, 3, "%02x", q[12 + nm + k]); break; }
                q += 12 + nm + ds;
            }
        }
        if (ph->p_type != PT_LOAD || !(ph->p_flags & PF_X) || !(ph->p_flags & PF_R)) continue;
        uint32_t *w = (uint32_t *)(uintptr_t)(info->dlpi_addr + ph->p_vaddr); size_t at = 0;
        if ((uintptr_t)w & 3) continue;
        const unsigned h = mc7_hs_find(w, ph->p_filesz / 4, &at);
        if (h && !l->hits) { l->fn = w + at; l->base = (uintptr_t)info->dlpi_addr; }
        l->hits += h;
        const unsigned g = mc7_hs_find_any(w, ph->p_filesz / 4, &at);
        if (g && !l->any_hits) l->any = w + at;
        l->any_hits += g;
        if ((h || g) && !l->base) l->base = (uintptr_t)info->dlpi_addr;
    }
    return 0;
}
#if defined(__aarch64__)
static uintptr_t mc7_hs_ret __attribute__((used));
/* From the loop's first word: x19 = the storage, [x20, #0x30] = its size, both kept by the call; the host's frame holds x30. To the function's end with w0. */
__attribute__((naked, used)) static void mc7_hs_entry(void) {
    __asm__("mov x0, x19\n\tldr x1, [x20, #0x30]\n\tbl mc7_hs_any\n\tadrp x16, mc7_hs_ret\n\tldr x16, [x16, :lo12:mc7_hs_ret]\n\tbr x16");
}
static int mc7_hs_patch(uint32_t *fn, bool whole) {   /* 0 = done, else errno */
    const uintptr_t pg = (uintptr_t)sysconf(_SC_PAGESIZE), a = (uintptr_t)(fn + (whole ? 0 : MC7_HS_AT)), lo = a & ~(pg - 1), hi = (a + 16 + pg - 1) & ~(pg - 1);
    struct { uint32_t c[2]; uint64_t to; } j = {{0x58000050u /* ldr x16, #8 */, 0xd61f0200u /* br x16 */}, (uint64_t)(whole ? (uintptr_t)mc7_hs_any_whole : (uintptr_t)mc7_hs_entry)};
    mc7_hs_ret = (uintptr_t)(fn + MC7_HS_BACK);
    /* never without PROT_EXEC: other threads run code of these pages, and Android does not give it back to a changed page of a file */
    if (mprotect((void *)lo, hi - lo, PROT_READ | PROT_WRITE | PROT_EXEC)) return errno ? errno : EPERM;
    memcpy((void *)a, &j, 16);
    __builtin___clear_cache((char *)a, (char *)a + 16);
    (void)mprotect((void *)lo, hi - lo, PROT_READ | PROT_EXEC);
    return 0;
}
#endif
/* 0 patched, 1 no library, 2 the function is not there, 3 more than one place, 4 the page did not become writable (*err), 5 not this processor. */
static int mc7_hs_install(struct mc7_hs_lib *l, int *err) {
    memset(l, 0, sizeof *l); *err = 0;
    dl_iterate_phdr(mc7_hs_lib_cb, l);
    if (!l->libs) return 1;
    if (!l->hits && l->any_hits) { l->hits = l->any_hits; l->fn = l->any; l->whole = true; }
    if (l->hits != 1) return l->hits ? 3 : 2;
#if defined(__aarch64__)
    return (*err = mc7_hs_patch(l->fn, l->whole)) ? 4 : 0;
#else
    return 5;
#endif
}
/* The figures since the start, for a summary line; 0 = nothing looked at yet. */
static int mc7_hs_format(char *d, size_t cap) {
    const unsigned long long c = atomic_load(&mc7_hs_calls), k = atomic_load(&mc7_hs_kept);
    if (!c) return 0;
    return snprintf(d, cap, "P108 host scan: %llu storages looked through (%.1f MiB of them empty) in %.0f ms, longest %.1f ms; %llu repeated looks answered at once",
                    c, (double)atomic_load(&mc7_hs_bytes) / 1048576.0, (double)atomic_load(&mc7_hs_ns) / 1e6, (double)atomic_load(&mc7_hs_max) / 1e6, k);
}
