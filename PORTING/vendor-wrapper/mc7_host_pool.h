/* SPDX-License-Identifier: GPL-3.0-or-later */
/* P78 (118.40.129): a pool for the host's big temporary blocks.
 *
 * What the 118.40.126 log showed (host 0.2.2.1, FC 27, a phone with 12 MB free, 3-5 GB in swap): the replay thread took 50,000 minor faults a second and
 * its kernel time was higher than its user time. They are the host's own malloc: when a GPU copy is still pending over a texture's storage the host reads the
 * whole storage into a malloc'd block (vka_tex.c gw_content, 8.9 MB = 2,176 pages for the crowd's 16384x34 image of 16-byte texels), uploads it and frees it,
 * about 20 times a second. Android's allocator (scudo) maps every block over 128 KiB of its own and unmaps it at free (and holds the last 32 freed ones in a
 * quarantine, so mallopt(M_CACHE_SIZE_MAX) cannot make it reuse one: allocator_config.h AndroidConfig, Secondary::Cache QuarantineSize 32). Each cycle is
 * 2,176 page allocations (zeroed, charged, put on the LRU) and an munmap, ~200 MB a second through the kernel's page allocator, which at the low watermark
 * means direct reclaim for every page: the swap of the game's other memory, then the major faults that bring it back (7,000 a second on one guest thread),
 * and an mmap_lock write for each map and unmap that stops every other thread's page fault meanwhile.
 *
 * What this does: the host's library (libnxhost*.so) calls malloc and free through its GOT. The GOT words of those two imports are pointed at the functions
 * below (the same way a PLT hook does; the library's code is not touched). A block of 1 to 24 MiB the host frees is not given back: it waits in a pool of
 * four slots (48 MiB at most, a block unused for 8 s is freed) and the next malloc of about that size gets it, with its pages still resident. Nothing else
 * changes: a block is a real malloc block all its life (any other library may free it, realloc it, or pass it on), the host sees exactly what malloc
 * gives (memory with whatever it held before, as malloc allows), and any size outside the range goes straight to the allocator (one compare).
 *
 * Safety: no lock anywhere (the host's write-fault handler runs in signals; a lock held by a thread it interrupts would deadlock). Slots are claimed with
 * an atomic exchange; a block that does not fit goes back or is freed. Only a pointer this code handed out (a 128-entry registry) is pooled at free, and
 * its size is read again then (malloc_usable_size), so a stale entry cannot pool a wrong block. malloc has to be libc's (checked by name), the words are
 * only written when both malloc and free were found in the library and every page could be made writable (else nothing is written, and what was written
 * is written back). MC7_HOST_POOL=0 leaves everything alone. */
#pragma once
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <dlfcn.h>
#include <elf.h>
#include <errno.h>
#include <link.h>
#include <malloc.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

#define MC7_HP_SLOTS 4u
#define MC7_HP_REG 128u
#define MC7_HP_MIN ((size_t)1 << 20)
#define MC7_HP_MAX ((size_t)24 << 20)
#define MC7_HP_CAP ((size_t)48 << 20)
#define MC7_HP_MAXC 48u   /* GOT words kept to patch (one library has a handful) */

static void *(*mc7_hp_real_malloc)(size_t);
static void (*mc7_hp_real_free)(void *);
static size_t (*mc7_hp_real_usable)(void *);
static atomic_uintptr_t mc7_hp_slot[MC7_HP_SLOTS];
static atomic_llong mc7_hp_last[MC7_HP_SLOTS];     /* CLOCK_MONOTONIC seconds the slot was filled */
static atomic_uintptr_t mc7_hp_reg[MC7_HP_REG];    /* the big blocks handed out through the pool functions */
static atomic_uint mc7_hp_live;                    /* entries in mc7_hp_reg */
/* P181: trim only the idle CPU staging pool under pressure. A reservation
 * belongs to the publishing thread until its slot becomes visible. */
static atomic_size_t mc7_hp_limit=MC7_HP_CAP;
static atomic_size_t mc7_hp_bytes;                 /* usable bytes waiting in the slots */
static atomic_ullong mc7_hp_n_big, mc7_hp_n_hit, mc7_hp_n_put, mc7_hp_n_drop, mc7_hp_n_trim;
static long long mc7_hp_idle_s = 8;                /* a block waiting this long is freed (tests change it) */
static bool mc7_hp_check_libc = true;              /* malloc must be libc's (a test under a sanitizer turns it off) */

static inline long long mc7_hp_now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec;
}
static inline unsigned mc7_hp_hash(uintptr_t p) { return (unsigned)((p >> 12) ^ (p >> 19)) & (MC7_HP_REG - 1); }
/* The registry: a block the pool functions handed out. add() first drops a stale entry of the same address. */
static inline void mc7_hp_reg_add(uintptr_t p) {
    unsigned h = mc7_hp_hash(p);
    for (unsigned k = 0; k < 4; k++) {   /* a stale one (the block was freed by a path that does not come here) */
        uintptr_t e = p;
        if (atomic_load_explicit(&mc7_hp_reg[(h + k) & (MC7_HP_REG - 1)], memory_order_relaxed) == p &&
            atomic_compare_exchange_strong(&mc7_hp_reg[(h + k) & (MC7_HP_REG - 1)], &e, 0))
            atomic_fetch_sub(&mc7_hp_live, 1);
    }
    for (unsigned k = 0; k < 4; k++) {
        uintptr_t z = 0;
        if (atomic_compare_exchange_strong(&mc7_hp_reg[(h + k) & (MC7_HP_REG - 1)], &z, p)) { atomic_fetch_add(&mc7_hp_live, 1); return; }
    }
}
static inline bool mc7_hp_reg_take(uintptr_t p) {
    if (!atomic_load_explicit(&mc7_hp_live, memory_order_relaxed)) return false;
    unsigned h = mc7_hp_hash(p);
    for (unsigned k = 0; k < 4; k++) {
        uintptr_t e = p;
        if (atomic_load_explicit(&mc7_hp_reg[(h + k) & (MC7_HP_REG - 1)], memory_order_relaxed) == p &&
            atomic_compare_exchange_strong(&mc7_hp_reg[(h + k) & (MC7_HP_REG - 1)], &e, 0)) {
            atomic_fetch_sub(&mc7_hp_live, 1);
            return true;
        }
    }
    return false;
}
/* A pooled block for a request of n bytes: its usable size is n or up to an eighth (and a page) more. NULL = none. */
static inline void *mc7_hp_pool_get(size_t n) {
    for (unsigned i = 0; i < MC7_HP_SLOTS; i++) {
        if (!atomic_load_explicit(&mc7_hp_slot[i], memory_order_relaxed)) continue;
        uintptr_t p = atomic_exchange(&mc7_hp_slot[i], 0);   /* ours now */
        if (!p) continue;
        size_t u = mc7_hp_real_usable((void *)p);
        if (u >= n && u - n <= (n >> 3) + 4096) {
            atomic_fetch_sub(&mc7_hp_bytes, u);
            atomic_fetch_add(&mc7_hp_n_hit, 1);
            return (void *)p;
        }
        uintptr_t z = 0;   /* not the one: back where it was, or freed if the slot was taken meanwhile */
        if (!atomic_compare_exchange_strong(&mc7_hp_slot[i], &z, p)) {
            atomic_fetch_sub(&mc7_hp_bytes, u);
            atomic_fetch_add(&mc7_hp_n_drop, 1);
            mc7_hp_real_free((void *)p);
        }
    }
    return NULL;
}
/* A block of the host's freed: kept when it is one of ours, in the size range, and there is room (the oldest waiting block makes room once). */
static inline void mc7_hp_trim(bool all);
static atomic_llong mc7_hp_lazy;
static inline bool mc7_hp_reserve(size_t u){
    size_t used=atomic_load(&mc7_hp_bytes);
    for(unsigned i=0;i<MC7_HP_SLOTS;i++){
        const size_t limit=atomic_load(&mc7_hp_limit);
        if(u>limit||used>limit-u)return false;
        if(atomic_compare_exchange_weak(&mc7_hp_bytes,&used,used+u))return true;
    }
    return false;
}
/* No live allocation can be here. Take at most one pass over the slots.
 * A racing release observes the new limit at its next reservation. */
static inline void mc7_hp_pressure(unsigned level){
    const size_t cap=level>=2?((size_t)24<<20):level?((size_t)32<<20):MC7_HP_CAP;
    atomic_store(&mc7_hp_limit,cap);
    for(unsigned n=0;n<MC7_HP_SLOTS&&atomic_load(&mc7_hp_bytes)>cap;n++){
        unsigned oldest=MC7_HP_SLOTS;long long when=0;
        for(unsigned i=0;i<MC7_HP_SLOTS;i++){
            if(!atomic_load(&mc7_hp_slot[i]))continue;
            const long long t=atomic_load(&mc7_hp_last[i]);
            if(oldest==MC7_HP_SLOTS||t<when){oldest=i;when=t;}
        }
        if(oldest==MC7_HP_SLOTS)break;
        uintptr_t p=atomic_exchange(&mc7_hp_slot[oldest],0);
        if(!p)continue;
        atomic_fetch_sub(&mc7_hp_bytes,mc7_hp_real_usable((void *)p));
        atomic_fetch_add(&mc7_hp_n_trim,1);
        mc7_hp_real_free((void *)p);
    }
}
static inline bool mc7_hp_pool_put(void *p) {
    long long t0 = mc7_hp_now();   /* no thread of its own: the idle blocks are looked at about once a second, here */
    if (atomic_exchange(&mc7_hp_lazy, t0) != t0) mc7_hp_trim(false);
    size_t u = mc7_hp_real_usable(p);
    if (u < MC7_HP_MIN || u > MC7_HP_MAX + 65536) return false;
    for (int round = 0; round < 2; round++) {
        if (u>atomic_load(&mc7_hp_limit)) return false;
        if (mc7_hp_reserve(u)) {
            long long now = mc7_hp_now();
            for (unsigned i = 0; i < MC7_HP_SLOTS; i++) {
                uintptr_t z = 0;
                if (atomic_load_explicit(&mc7_hp_slot[i], memory_order_relaxed)) continue;   /* the age of a waiting block is not touched */
                atomic_store(&mc7_hp_last[i], now);
                if (atomic_compare_exchange_strong(&mc7_hp_slot[i], &z, (uintptr_t)p)) {
                    atomic_fetch_add(&mc7_hp_n_put, 1);
                    return true;
                }
            }
            atomic_fetch_sub(&mc7_hp_bytes,u);
        }
        if (round) break;
        unsigned oldest = MC7_HP_SLOTS;
        long long ol = 0;
        for (unsigned i = 0; i < MC7_HP_SLOTS; i++) {
            if (!atomic_load(&mc7_hp_slot[i])) continue;
            long long l = atomic_load(&mc7_hp_last[i]);
            if (oldest==MC7_HP_SLOTS || l < ol) { ol = l; oldest = i; }
        }
        if(oldest==MC7_HP_SLOTS)break;
        uintptr_t old = atomic_exchange(&mc7_hp_slot[oldest], 0);
        if (!old) continue;
        atomic_fetch_sub(&mc7_hp_bytes, mc7_hp_real_usable((void *)old));
        atomic_fetch_add(&mc7_hp_n_drop, 1);
        mc7_hp_real_free((void *)old);
    }
    return false;
}
/* What the host's library calls in place of malloc and free. */
static inline void *mc7_hp_malloc(size_t n) {
    if (n >= MC7_HP_MIN && n <= MC7_HP_MAX) {
        atomic_fetch_add_explicit(&mc7_hp_n_big, 1, memory_order_relaxed);
        void *p = mc7_hp_pool_get(n);
        if (!p) p = mc7_hp_real_malloc(n);
        if (p) mc7_hp_reg_add((uintptr_t)p);
        return p;
    }
    return mc7_hp_real_malloc(n);
}
static inline void mc7_hp_free(void *p) {
    if (p && mc7_hp_reg_take((uintptr_t)p) && mc7_hp_pool_put(p)) return;
    mc7_hp_real_free(p);
}
/* Blocks that have waited longer than the idle time (all of them when `all`) go back to the allocator. Called every few seconds. */
static inline void mc7_hp_trim(bool all) {
    long long now = mc7_hp_now();
    for (unsigned i = 0; i < MC7_HP_SLOTS; i++) {
        if (!atomic_load_explicit(&mc7_hp_slot[i], memory_order_relaxed)) continue;
        if (!all && now - atomic_load(&mc7_hp_last[i]) < mc7_hp_idle_s) continue;
        uintptr_t p = atomic_exchange(&mc7_hp_slot[i], 0);
        if (!p) continue;
        atomic_fetch_sub(&mc7_hp_bytes, mc7_hp_real_usable((void *)p));
        atomic_fetch_add(&mc7_hp_n_trim, 1);
        mc7_hp_real_free((void *)p);
    }
}
/* "P78 host pool: 412 big mallocs in 5.0 s (400 from the pool), 410 blocks kept, 0 dropped, 1 trimmed; 9 MiB waiting" and the changes since `prev`. */
struct mc7_hp_stats { unsigned long long big, hit, put, drop, trim; };
static inline void mc7_hp_snapshot(struct mc7_hp_stats *s) {
    s->big = atomic_load(&mc7_hp_n_big); s->hit = atomic_load(&mc7_hp_n_hit); s->put = atomic_load(&mc7_hp_n_put);
    s->drop = atomic_load(&mc7_hp_n_drop); s->trim = atomic_load(&mc7_hp_n_trim);
}
static inline int mc7_hp_format(char *dst, size_t cap, const struct mc7_hp_stats *a, const struct mc7_hp_stats *b, double secs, size_t waiting) {
    if (!dst || cap < 64) return 0;
    int n = snprintf(dst, cap, "P78 host pool: %llu big mallocs in %.1f s (%llu from the pool), %llu blocks kept, %llu dropped, %llu trimmed; %zu MiB waiting; since the start %llu mallocs, %llu from the pool",
                     b->big - a->big, secs, b->hit - a->hit, b->put - a->put, b->drop - a->drop, b->trim - a->trim, waiting >> 20, b->big, b->hit);
    if (n < 0) return 0;
    return (size_t)n >= cap ? (int)(cap - 1) : n;
}

/* ---------- putting the functions in the library's GOT ---------- */
struct mc7_hp_cand { uintptr_t *w; uintptr_t was; uintptr_t to; uintptr_t page_lo, page_hi; bool relro; };
static struct mc7_hp_cand mc7_hp_cands[MC7_HP_MAXC];
static unsigned mc7_hp_ncands, mc7_hp_nm, mc7_hp_nf, mc7_hp_nlibs;
static bool mc7_hp_applied;
static const char *mc7_hp_prefix;
static inline const char *mc7_hp_base(const char *path) {
    const char *b = path ? strrchr(path, '/') : NULL;
    return b ? b + 1 : (path ? path : "");
}
/* Phase 1, for each library whose file name starts with the prefix: the words of its read-only-after-relocation region (the GOT is there on Android's
 * toolchain, -z now -z relro) that hold malloc's or free's address. Nothing is written here. */
static inline int mc7_hp_scan_cb(struct dl_phdr_info *info, size_t size, void *arg) {
    (void)size; (void)arg;
    const char *base = mc7_hp_base(info->dlpi_name);
    size_t pl = strlen(mc7_hp_prefix);
    if (strncmp(base, mc7_hp_prefix, pl)) return 0;
    long pg = sysconf(_SC_PAGESIZE);
    if (pg <= 0) return 0;
    mc7_hp_nlibs++;
    for (unsigned i = 0; i < info->dlpi_phnum; i++) {
        const ElfW(Phdr) *ph = &info->dlpi_phdr[i];
        if (ph->p_type != PT_GNU_RELRO || !ph->p_memsz) continue;
        uintptr_t lo = (uintptr_t)(info->dlpi_addr + ph->p_vaddr), hi = lo + ph->p_memsz;
        lo = (lo + sizeof(uintptr_t) - 1) & ~(uintptr_t)(sizeof(uintptr_t) - 1);
        for (uintptr_t a = lo; a + sizeof(uintptr_t) <= hi; a += sizeof(uintptr_t)) {
            uintptr_t v = *(const uintptr_t *)a;
            uintptr_t to = 0;
            if (v == (uintptr_t)mc7_hp_real_malloc) { to = (uintptr_t)mc7_hp_malloc; mc7_hp_nm++; }
            else if (v == (uintptr_t)mc7_hp_real_free) { to = (uintptr_t)mc7_hp_free; mc7_hp_nf++; }
            else continue;
            if (mc7_hp_ncands < MC7_HP_MAXC) {
                struct mc7_hp_cand *c = &mc7_hp_cands[mc7_hp_ncands++];
                c->w = (uintptr_t *)a; c->was = v; c->to = to; c->relro = true;
                c->page_lo = a & ~(uintptr_t)(pg - 1); c->page_hi = c->page_lo + (uintptr_t)pg;
            }
        }
    }
    return 0;
}
static inline void mc7_hp_store(struct mc7_hp_cand *c, uintptr_t v) { __atomic_store_n(c->w, v, __ATOMIC_RELAXED); }
/* Phase 2: each word's page made writable, the word stored, the page read-only again (a RELRO page is read-only after the linker's work). All or none. */
static inline bool mc7_hp_apply(bool undo) {
    unsigned done = 0;
    bool ok = true;
    for (unsigned i = 0; i < mc7_hp_ncands && ok; i++) {
        struct mc7_hp_cand *c = &mc7_hp_cands[i];
        if (mprotect((void *)c->page_lo, (size_t)(c->page_hi - c->page_lo), PROT_READ | PROT_WRITE)) { ok = false; break; }
        mc7_hp_store(c, undo ? c->was : c->to);
        if (mprotect((void *)c->page_lo, (size_t)(c->page_hi - c->page_lo), PROT_READ)) { ok = false; done++; break; }
        done++;
    }
    if (!ok && !undo) {   /* what was written is written back */
        for (unsigned i = 0; i < done; i++) {
            struct mc7_hp_cand *c = &mc7_hp_cands[i];
            if (!mprotect((void *)c->page_lo, (size_t)(c->page_hi - c->page_lo), PROT_READ | PROT_WRITE)) {
                mc7_hp_store(c, c->was);
                (void)mprotect((void *)c->page_lo, (size_t)(c->page_hi - c->page_lo), PROT_READ);
            }
        }
    }
    return ok;
}
/* Is malloc libc's (and not an interposed allocator whose sizes malloc_usable_size would not know)? */
static inline bool mc7_hp_malloc_is_libc(void) {
    Dl_info di;
    if (!dladdr((void *)mc7_hp_real_malloc, &di) || !di.dli_fname) return false;
    return !strncmp(mc7_hp_base(di.dli_fname), "libc.so", 7);
}
/* 0 = done, 1 = no library with that prefix, 2 = a library without both malloc and free, 3 = a page would not become writable, 4 = malloc is not libc's, 5 = already. */
static inline int mc7_hp_install(const char *prefix) {
    if (mc7_hp_applied) return 5;
    mc7_hp_real_malloc = (void *(*)(size_t))dlsym(RTLD_DEFAULT, "malloc");
    mc7_hp_real_free = (void (*)(void *))dlsym(RTLD_DEFAULT, "free");
    mc7_hp_real_usable = (size_t(*)(void *))dlsym(RTLD_DEFAULT, "malloc_usable_size");
    if (!mc7_hp_real_malloc || !mc7_hp_real_free || !mc7_hp_real_usable || (mc7_hp_check_libc && !mc7_hp_malloc_is_libc())) return 4;
    mc7_hp_prefix = prefix;
    mc7_hp_ncands = mc7_hp_nm = mc7_hp_nf = mc7_hp_nlibs = 0;
    dl_iterate_phdr(mc7_hp_scan_cb, NULL);
    if (!mc7_hp_nlibs) return 1;
    if (!mc7_hp_nm || !mc7_hp_nf || mc7_hp_nm + mc7_hp_nf != mc7_hp_ncands) return 2;   /* a missing word (the list was full) or one import only */
    if (!mc7_hp_apply(false)) return 3;
    mc7_hp_applied = true;
    return 0;
}
/* Back to the allocator: the words as they were, what waits in the pool freed. Calls in flight finish through the functions above, which stay valid. */
static inline void mc7_hp_uninstall(void) {
    if (!mc7_hp_applied) return;
    (void)mc7_hp_apply(true);
    mc7_hp_applied = false;
    mc7_hp_trim(true);
}
