/* SPDX-License-Identifier: GPL-3.0-or-later */
/* P118 (118.40.196): four paths of the host that cost the replay thread most on this Mali, by the samples of the 195 run (P115).
 *
 * (a) Reading placed memory through the kernel. The host reads guest memory that may vanish with process_vm_readv on its own process (hle_svc.c guest_copy,
 *     plat_android.c vm_copy). The kernel cannot pin the pages of a Mali allocation and answers EFAULT, for memory that is mapped and readable. The host takes that
 *     for "not mapped": it fills the page with ZEROS and goes on with the next one, looking at the rest of the range again each time. FC 27's crowd tables (12 MB,
 *     read again in every other frame) were uploaded as zeros and cost 28 % of its replay thread. process_vm_writev with the roles exchanged (from the Mali memory
 *     as the caller's own, to the destination as "the other process") reads with the kernel's fault-safe copy, which has no trouble with such pages; ranges of 256
 *     KiB or more that lie in placed allocations only are copied here directly, 64 bytes at a time, with the helper threads. A page that really is not mapped fails as before.
 *     Nothing can take the memory away under a direct copy: the driver's own unmapping and the host's (mmap, mprotect, munmap and mremap in its library all go
 *     through its import of syscall) wait for it, and an allocation of which the host has closed a part is read by the kernel from then on.
 * (b) vka_tex_gw_tbuf_pending(0, everything): "is any store of a texel buffer not done yet", asked twice for each draw and answered by a walk over all
 *     of the index: 24 % of Sparking! ZERO's replay thread. A "yes" holds until the count of done submissions it was made with (g_gw_done) moves: entries leave only
 *     when they are done by that count, and new ones are not done. It is kept until then. A "no" is asked again each time.
 * (c) The walk over the command records (vka_exec.c exec). Sparking! ZERO's records are in placed memory, which is not cached for the CPU: the next record's place is
 *     known only when the last one's size has come from the RAM, and the state binds read their fields one by one: 33 % of the thread. Here the records are read
 *     1 KiB at a time into cached memory (never past the 4 KiB page the record is in, only along one list, forgotten at every jump, call, wait and end), and the state
 *     binds, draws and dispatches read their fields there. Records are complete when a list is submitted; all else (copies, updates, events) reads the original.
 * (d) The hash of the edges of a texture's storage (ft_hash, and twice inside img_edges_take): the same value, the bytes read 64 at a time instead of 8:
 *     12 % of FC 27's thread.
 *
 * As P108: each function is found by its whole machine code (every word, only the addresses of calls and pages left open), changed only when exactly one place fits,
 * else left alone, and the log says which. 197: exec names 108 strings and tables, whose places in the page are different in the published build (it was left alone
 * in the 196 run): its hash leaves the numbers in instructions open, not the instructions, registers and branches, and its jump table is compared too.
 * 210: 0.2.3's exec is known as well (one command's code is another, OP_FENCE_SYNC; the commands, their numbers and records are the same, its jump table to the
 * number), and its vka_tex_gw_tbuf_pending answers "everything" by itself: nothing to do there. MC7_HOST_READ=0, MC7_HOST_PENDING=0, MC7_HOST_WALK=0, MC7_HOST_HASH=0 leave the one or the other as the host has it. */
#pragma once
#include <pthread.h>
#include <sys/syscall.h>
#include <sys/types.h>
#include <sys/uio.h>
#include "mc7_p108_host_scan.h"

/* ---------- Copies out of memory the CPU does not cache ---------- */
static void mc7_hx_copy(uint8_t *restrict d, const uint8_t *restrict s, size_t n) {
#if defined(__aarch64__)
    while (n && ((uintptr_t)s & 15)) { *d++ = *s++; n--; }
    for (; n >= 64; d += 64, s += 64, n -= 64)
        __asm__ volatile("ldp q0, q1, [%1]\n\tldp q2, q3, [%1, #32]\n\tstp q0, q1, [%0]\n\tstp q2, q3, [%0, #32]" : : "r"(d), "r"(s) : "v0", "v1", "v2", "v3", "memory");
#endif
    if (n) memcpy(d, s, n);
}

/* ---------- (a) ---------- */
enum { MC7_HR_MAX = 2048, MC7_HR_BIG = 256 * 1024 };
static struct { atomic_uintptr_t lo, hi; } mc7_hr_map[MC7_HR_MAX];   /* the placed allocations; hi 0 = free */
static atomic_uint mc7_hr_top, mc7_hr_lost;
static pthread_rwlock_t mc7_hr_lock = PTHREAD_RWLOCK_INITIALIZER;   /* write: an allocation goes; read: a direct copy is running */
static pthread_mutex_t mc7_hr_one = PTHREAD_MUTEX_INITIALIZER;
static struct { const uint8_t *s; uint8_t *d; } mc7_hr_job;
typedef ssize_t (*mc7_hr_fn)(pid_t, const struct iovec *, unsigned long, const struct iovec *, unsigned long, unsigned long);
static _Atomic(mc7_hr_fn) mc7_hr_orig;
static mc7_hr_fn mc7_hr_swap = process_vm_writev;   /* a test puts its own here */
static atomic_ullong mc7_hr_n[4], mc7_hr_bytes[2], mc7_hr_bounced, mc7_hr_ns;   /* n: direct, kernel, a part only, refused; bytes: direct, kernel (of these in two steps: bounced) */

static void mc7_hr_add(const void *p, size_t n) {
    if (!p || !n) return;
    pthread_rwlock_wrlock(&mc7_hr_lock);
    unsigned i = 0;
    while (i < MC7_HR_MAX && atomic_load_explicit(&mc7_hr_map[i].hi, memory_order_relaxed)) i++;
    if (i < MC7_HR_MAX) {
        atomic_store_explicit(&mc7_hr_map[i].lo, (uintptr_t)p, memory_order_relaxed);
        atomic_store_explicit(&mc7_hr_map[i].hi, (uintptr_t)p + n, memory_order_release);
        if (i >= atomic_load_explicit(&mc7_hr_top, memory_order_relaxed)) atomic_store_explicit(&mc7_hr_top, i + 1, memory_order_release);
    } else atomic_fetch_add_explicit(&mc7_hr_lost, 1, memory_order_relaxed);
    pthread_rwlock_unlock(&mc7_hr_lock);
}
/* Around whatever closes [p, p + n): begin, close, end with whether it was closed. The allocations it touches are not copied from directly any more. */
static bool mc7_hr_touch(uintptr_t p, size_t n, bool drop) {
    bool any = false;
    for (unsigned i = 0; i < atomic_load_explicit(&mc7_hr_top, memory_order_acquire); i++) {
        const uintptr_t hi = atomic_load_explicit(&mc7_hr_map[i].hi, memory_order_acquire);
        if (!hi || p >= hi || p + n <= atomic_load_explicit(&mc7_hr_map[i].lo, memory_order_relaxed)) continue;
        any = true;
        if (drop) atomic_store_explicit(&mc7_hr_map[i].hi, 0, memory_order_release);
    }
    return any;
}
static void mc7_hr_close_begin(void) { pthread_rwlock_wrlock(&mc7_hr_lock); }
static void mc7_hr_close_end(const void *p, size_t n, bool closed) {
    if (closed) mc7_hr_touch((uintptr_t)p, n, true);
    pthread_rwlock_unlock(&mc7_hr_lock);
}
/* The host's system calls (vka_mem.c has mmap, munmap, mprotect and mremap of its own, made of syscall): the ones that close pages of an allocation wait for the copy. */
typedef long (*mc7_hr_sys_fn)(long, long, long, long, long, long, long);
static _Atomic(mc7_hr_sys_fn) mc7_hr_sys_orig;
static bool mc7_hr_guarded;   /* it is in place: direct copies may be made */
static atomic_ullong mc7_hr_closed;
static long mc7_hr_sys(long nr, long a, long b, long c, long d, long e, long g) {
    const mc7_hr_sys_fn f = atomic_load_explicit(&mc7_hr_sys_orig, memory_order_acquire);
    if (!((nr == __NR_mprotect || (nr == __NR_mmap && (d & MAP_FIXED))) && !(c & PROT_READ)) && nr != __NR_munmap && nr != __NR_mremap) return f(nr, a, b, c, d, e, g);
    if (b <= 0 || !mc7_hr_touch((uintptr_t)a, (size_t)b, false)) return f(nr, a, b, c, d, e, g);
    mc7_hr_close_begin();
    const long r = f(nr, a, b, c, d, e, g); const int k = errno;
    mc7_hr_close_end((const void *)a, (size_t)b, true);   /* (one that fails may have closed a part) */
    atomic_fetch_add_explicit(&mc7_hr_closed, 1, memory_order_relaxed); errno = k;
    return r;
}
/* The end of the placed allocation a is in, 0 = in none. */
static uintptr_t mc7_hr_end(uintptr_t a) {
    const unsigned n = atomic_load_explicit(&mc7_hr_top, memory_order_acquire);
    for (unsigned i = 0; i < n; i++) {
        const uintptr_t hi = atomic_load_explicit(&mc7_hr_map[i].hi, memory_order_acquire);
        if (hi && a < hi && a >= atomic_load_explicit(&mc7_hr_map[i].lo, memory_order_relaxed)) return hi;
    }
    return 0;
}
static bool mc7_hr_block(const uint8_t *p, size_t n) { mc7_hx_copy(mc7_hr_job.d + (p - mc7_hr_job.s), p, n); return true; }
static bool mc7_hr_direct(uint8_t *d, uintptr_t s, size_t n) {
    bool ok = false;
    if (!mc7_hr_guarded) return false;
    pthread_rwlock_rdlock(&mc7_hr_lock);
    uintptr_t a = s;
    for (uintptr_t e; a < s + n && (e = mc7_hr_end(a)); ) a = e;
    if (a >= s + n) {
        const uint8_t *p = (const uint8_t *)s;
        size_t i = 0;
        if (!pthread_mutex_trylock(&mc7_hr_one)) {   /* (another thread is at it: this one alone) */
            mc7_hr_job.s = p; mc7_hr_job.d = d;
            struct mc7_ts_job j = {.lo = s, .n = n / MC7_HS_BLOCK, .step = MC7_HS_BLOCK, .zero = mc7_hr_block};
            mc7_ts_share(&j);
            i = j.n * MC7_HS_BLOCK;
            pthread_mutex_unlock(&mc7_hr_one);
        }
        mc7_hx_copy(d + i, p + i, n - i);
        ok = true;
    }
    pthread_rwlock_unlock(&mc7_hr_lock);
    return ok;
}
static ssize_t mc7_hr_readv(pid_t pid, const struct iovec *l, unsigned long ln, const struct iovec *r, unsigned long rn, unsigned long flags) {
    const mc7_hr_fn orig = atomic_load_explicit(&mc7_hr_orig, memory_order_acquire);
    if (ln != 1 || rn != 1 || flags || !l || !r || !l->iov_len || l->iov_len != r->iov_len || pid != getpid()) return orig(pid, l, ln, r, rn, flags);
    const size_t n = r->iov_len; const uintptr_t s = (uintptr_t)r->iov_base;
    if (s > UINTPTR_MAX - n) return orig(pid, l, ln, r, rn, flags);
    const uint64_t t0 = mc7_hs_now(); ssize_t got = -1; unsigned how = 1;
    if (n >= MC7_HR_BIG && mc7_hr_direct(l->iov_base, s, n)) { got = (ssize_t)n; how = 0; }
    else {
        if (!mc7_hr_end(s) && ((got = orig(pid, l, ln, r, rn, flags)) >= 0 || errno != EFAULT)) return got;
        /* the destination's address without the tag of the allocator: the kernel looks it up as another process's */
        const struct iovec from = *r, to = {(void *)((uintptr_t)l->iov_base & (((uintptr_t)1 << 56) - 1)), n};
        got = mc7_hr_swap(pid, &from, 1, &to, 1, 0);
        if (got < 0 && errno != EFAULT) got = orig(pid, l, ln, r, rn, flags);
        if (got < 0 && errno == EFAULT) got = 0;
        /* The rest by way of a buffer here: the destination may be the GPU's memory too (an upload buffer), which the kernel cannot pin either; and that copy may stop some
         * bytes before the page that is not there, where the callers count on all of them: then to the end of the page only. */
        for (uint8_t b[8192]; got >= 0 && (size_t)got < n; ) {
            const size_t at = (s + (size_t)got) & 4095, room = at ? 4096 - at : sizeof b, k = room < n - (size_t)got ? room : n - (size_t)got;
            const struct iovec f = {(uint8_t *)from.iov_base + got, k}, t = {(void *)((uintptr_t)b & (((uintptr_t)1 << 56) - 1)), k};
            const ssize_t more = mc7_hr_swap(pid, &f, 1, &t, 1, 0);
            if (more <= 0) break;
            memcpy((uint8_t *)l->iov_base + got, b, (size_t)more);
            atomic_fetch_add_explicit(&mc7_hr_bounced, (unsigned long long)more, memory_order_relaxed);
            got += more;
        }
        if (!got) { got = -1; errno = EFAULT; }
        how = got == (ssize_t)n ? 1 : got > 0 ? 2 : 3;
    }
    const int e = errno;
    atomic_fetch_add_explicit(&mc7_hr_n[how], 1, memory_order_relaxed);
    if (got > 0) atomic_fetch_add_explicit(&mc7_hr_bytes[how != 0], (unsigned long long)got, memory_order_relaxed);
    atomic_fetch_add_explicit(&mc7_hr_ns, mc7_hs_now() - t0, memory_order_relaxed);
    errno = e;
    return got;
}

/* ---------- (b) ---------- */
typedef int (*mc7_hp_fn)(uint64_t, uint64_t);
static struct { const _Atomic int *stores; const _Atomic uint64_t *done; mc7_hp_fn orig; } mc7_hp;
static _Atomic uint64_t mc7_hp_at = UINT64_MAX; static _Atomic int mc7_hp_least;   /* the "yes": made with this count of done submissions and that many stores */
static atomic_ullong mc7_hp_n[2];   /* answered here, asked */
__attribute__((used)) static int mc7_hp_pending(uint64_t a, uint64_t n) {
    if (a || n != UINT64_MAX) return mc7_hp.orig(a, n);
    const int k = atomic_load_explicit(mc7_hp.stores, memory_order_relaxed);
    if (!k) return 0;
    const uint64_t done = atomic_load_explicit(mc7_hp.done, memory_order_relaxed);
    if (atomic_load_explicit(&mc7_hp_at, memory_order_acquire) == done && k >= atomic_load_explicit(&mc7_hp_least, memory_order_relaxed)) {
        atomic_store_explicit(&mc7_hp_n[0], atomic_load_explicit(&mc7_hp_n[0], memory_order_relaxed) + 1, memory_order_relaxed);
        return 1;
    }
    atomic_fetch_add_explicit(&mc7_hp_n[1], 1, memory_order_relaxed);
    const int r = mc7_hp.orig(a, n);
    /* (the store that is not done stays in the count: with fewer stores than now it could be that one that went) */
    if (r && done != UINT64_MAX) { atomic_store_explicit(&mc7_hp_least, k, memory_order_relaxed); atomic_store_explicit(&mc7_hp_at, done, memory_order_release); }
    return r;
}

/* ---------- (c) ---------- */
enum { MC7_HW_SLOTS = 4, MC7_HW_WINDOW = 1024, MC7_HW_RECORD = 2048, MC7_HW_RING = 1 << 20, MC7_HW_SLACK = 8192 };
/* nvn_obj.h's commands whose content is read from the copy: SET_RT to DISPATCH (8 to 27: targets, clears, state binds, draws), SET_TEX_POOL and SET_SAMP_POOL (29, 30),
 * BLEND_COLOR (33), BIND_IMG (35), DEPTH_CLAMP (40), TF_BIND (43), RAST_DISCARD to BIND_VBUF1 (45 to 50: the short forms of the binds are here), ALPHA_REF, PUSH_CONST (52, 53) */
#define MC7_HW_READ ((UINT64_C(0xfffff) << 8) | (UINT64_C(3) << 29) | (UINT64_C(1) << 33) | (UINT64_C(1) << 35) | (UINT64_C(1) << 40) | (UINT64_C(1) << 43) | (UINT64_C(0x3f) << 45) | (UINT64_C(3) << 52))
/* END, JUMP, BEGIN, CALL, WAIT_EVENT, WAIT_SYNC: what comes next is not what follows, or not yet; other commands above 63 do not exist */
#define MC7_HW_STOP(op) ((op) < 4 || (op) == 54 || (op) == 55 || (op) > 63)
struct mc7_hw { atomic_uintptr_t owner; const uint8_t *lo, *hi, *next; uint8_t *at, *ring; size_t pos; atomic_ullong records, windows, bytes; };
static struct mc7_hw mc7_hw[MC7_HW_SLOTS];
struct mc7_hw_ret { uint64_t head; const uint8_t *a; };   /* in x0 and x1 */
static inline uintptr_t mc7_hw_self(void) {
#if defined(__aarch64__)
    uintptr_t t; __asm__("mrs %0, tpidr_el0" : "=r"(t)); return t;
#else
    static _Thread_local char me; return (uintptr_t)&me;
#endif
}
static struct mc7_hw *mc7_hw_mine(void) {
    const uintptr_t me = mc7_hw_self();
    for (unsigned i = 0; i < MC7_HW_SLOTS; i++) if (atomic_load_explicit(&mc7_hw[i].owner, memory_order_relaxed) == me) return mc7_hw[i].ring ? &mc7_hw[i] : NULL;
    for (unsigned i = 0; i < MC7_HW_SLOTS; i++) {
        uintptr_t none = 0;
        if (!atomic_compare_exchange_strong(&mc7_hw[i].owner, &none, me)) continue;
        void *r = mmap(NULL, MC7_HW_RING + MC7_HW_SLACK, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        mc7_hw[i].ring = r == MAP_FAILED ? NULL : r;
        return mc7_hw[i].ring ? &mc7_hw[i] : NULL;
    }
    return NULL;
}
/* A window that holds [p, p + need): from p's 64 bytes on, to the end of its 4 KiB page at most, or of the record. */
static void mc7_hw_fill(struct mc7_hw *w, const uint8_t *p, size_t need) {
    const uintptr_t a = (uintptr_t)p, lo = a & ~(uintptr_t)63, page = (a | 4095) + 1; uintptr_t hi = lo + MC7_HW_WINDOW;
    if (hi > page) hi = page;
    if (hi < a + need) hi = (a + need + 63) & ~(uintptr_t)63;   /* in the page of the record's last byte */
    const size_t n = hi - lo;
    if (w->pos + n > MC7_HW_RING) w->pos = 0;
    w->at = w->ring + w->pos; w->pos += n;
    mc7_hx_copy(w->at, (const uint8_t *)lo, n);
    w->lo = (const uint8_t *)lo; w->hi = (const uint8_t *)hi;
    atomic_store_explicit(&w->windows, atomic_load_explicit(&w->windows, memory_order_relaxed) + 1, memory_order_relaxed);
    atomic_store_explicit(&w->bytes, atomic_load_explicit(&w->bytes, memory_order_relaxed) + n, memory_order_relaxed);
}
/* The record at p: its header, and where its content is to be read. */
__attribute__((used)) static struct mc7_hw_ret mc7_hw_next(const uint8_t *p) {
    struct mc7_hw *w = mc7_hw_mine(); struct mc7_hw_ret r;
    if (!w || ((uintptr_t)p & 7)) { memcpy(&r.head, p, 8); r.a = p + 8; return r; }
    if (p != w->next || p < w->lo || p + 8 > w->hi) mc7_hw_fill(w, p, 8);
    memcpy(&r.head, w->at + (p - w->lo), 8);
    const uint32_t op = (uint32_t)r.head, size = (uint32_t)(r.head >> 32);
    atomic_store_explicit(&w->records, atomic_load_explicit(&w->records, memory_order_relaxed) + 1, memory_order_relaxed);
    r.a = p + 8;
    if (MC7_HW_STOP(op) || size < 8) { w->lo = w->hi = w->next = NULL; return r; }
    w->next = p + size;
    if (!(MC7_HW_READ >> op & 1) || size > MC7_HW_RECORD) return r;
    if (p + size > w->hi) mc7_hw_fill(w, p, size);
    r.a = w->at + (p + 8 - w->lo);
    return r;
}

/* ---------- (d) ---------- */
/* The host's ft_hash over the whole 8-byte words of [p, p + n), from h on. */
__attribute__((used)) static uint64_t mc7_hh_words(const uint8_t *p, uint64_t n, uint64_t h) {
    _Alignas(64) uint64_t b[64];
    for (n &= ~(uint64_t)7; n;) {
        const size_t k = n < sizeof b ? (size_t)n : sizeof b;
        mc7_hx_copy((uint8_t *)b, p, k);
        for (size_t i = 0; i < k / 8; i++) { h ^= b[i] * 0x87c37b91114253d5ull; h = ((h << 31) | (h >> 33)) * 0x4cf5ad432745937full; }
        p += k; n -= k;
    }
    return h;
}
__attribute__((used)) static uint64_t mc7_hh_hash(uintptr_t lo, uintptr_t hi) {
    const uint8_t *p = (const uint8_t *)lo; const uint64_t n = hi - lo;
    uint64_t h = mc7_hh_words(p, n, 0x9e3779b97f4a7c15ull ^ n);
    for (uint64_t i = n & ~(uint64_t)7; i < n; i++) h = (h ^ p[i]) * 0x100000001b3ull;
    return h ^ (h >> 29);
}

/* ---------- The functions in the host's library ---------- */
enum { MC7_HX_PENDING, MC7_HX_EXEC, MC7_HX_HASH, MC7_HX_EDGES, MC7_HX_FNS };
/* host 0.2.2.1 (b208b0cc8ca4), NDK r28c: words, the first two, and the hash of all with the calls' and the pages' addresses left out */
static const struct { const char *name; uint32_t words, w0, w1; uint64_t hash; } mc7_hx_sig[MC7_HX_FNS] = {
    {"vka_tex_gw_tbuf_pending", 130, 0xa9bd7bfd, 0xa90157f6, 0x91cb9ab802c9996bull}, {"exec", 4102, 0xfc190fe8, 0xa9017bfd, 0xe34d19b08315af9cull},
    {"ft_hash", 41, 0xd28f82a9, 0xcb000028, 0xeafdcf16fb602206ull}, {"img_edges_take", 126, 0xb4000080, 0xf940e008, 0x4f182fa717fc0787ull},
};
#define MC7_HX_EXEC_023 0xe8f55eb0e69dc522ull   /* host 0.2.3 (cd676cc6d68d), NDK r28c: as many words, the same places */
static uint32_t mc7_hx_mask(uint32_t w) { return (w & 0xfc000000u) == 0x94000000u ? 0x94000000u : (w & 0x9f000000u) == 0x90000000u ? w & 0x9f00001fu : w; }
/* 197, for exec: the numbers in add and sub, in loads and stores and in moves open as well */
static uint32_t mc7_hx_shape(uint32_t w) {
    if ((w & 0x1f800000u) == 0x11000000u || (w & 0x3b000000u) == 0x39000000u) return w & ~(0xfffu << 10);
    if ((w & 0x1f800000u) == 0x12800000u) return w & ~(0xffffu << 5);
    return mc7_hx_mask(w);
}
static uint64_t mc7_hx_shape_hash(const uint32_t *w, size_t n) {
    uint64_t h = 0xcbf29ce484222325ull;
    for (size_t i = 0; i < n; i++) { h = (h ^ mc7_hx_shape(w[i])) * 0x100000001b3ull; h ^= h >> 29; }
    return h;
}
static uintptr_t mc7_hx_adrp(const uint32_t *w) {   /* the page an adrp names */
    const int64_t imm = (int64_t)((uint64_t)(((*w >> 5) & 0x7ffff) << 2 | ((*w >> 29) & 3)) << 43) >> 31;
    return (uintptr_t)((int64_t)((uintptr_t)w & ~(uintptr_t)4095) + imm);
}
enum { MC7_HX_TABLE = 286, MC7_HX_OPS = 57 };   /* exec's adrp and add of its jump table; one 16-bit distance for each command from END on */
#define MC7_HX_TABLE_HASH 0x2306124699fafa7bull
/* The words that are changed in exec, one for one, and where its table leads. */
static bool mc7_hx_exec_same(const uint32_t *w, uintptr_t lo, uintptr_t hi) {
    static const uint32_t head[4] = {0xaa1a03f3u, 0xf8408679u, 0xd360ff35u, 0x51006734u};
    if (memcmp(w + 0xa4 / 4, head, sizeof head)) return false;
    const uintptr_t t = mc7_hx_adrp(w + MC7_HX_TABLE) + ((w[MC7_HX_TABLE + 1] >> 10) & 0xfff);
    if ((t & 1) || t < lo || t + 2 * MC7_HX_OPS > hi) return false;
    uint64_t h = 0xcbf29ce484222325ull;
    for (unsigned i = 0; i < MC7_HX_OPS; i++) { uint16_t v; memcpy(&v, (const void *)(t + 2 * i), 2); h = (h ^ v) * 0x100000001b3ull; h ^= h >> 29; }
    return h == MC7_HX_TABLE_HASH;
}
static uint64_t mc7_hx_code_hash(const uint32_t *w, size_t n) {
    uint64_t h = 0xcbf29ce484222325ull;
    for (size_t i = 0; i < n; i++) { h = (h ^ mc7_hx_mask(w[i])) * 0x100000001b3ull; h ^= h >> 29; }
    return h;
}
struct mc7_hx_lib { unsigned libs, hits[MC7_HX_FNS]; uint32_t *fn[MC7_HX_FNS]; uintptr_t base; _Atomic(void *) *slot[2]; unsigned slots[2]; uintptr_t relro_lo, relro_hi, ro_lo, ro_hi; const uint32_t *odd; };   /* ro: what of it can be read before the code; odd: an exec that is another one */
static void mc7_hx_find(struct mc7_hx_lib *l, uint32_t *w, size_t n) {
    const uint32_t a = mc7_hx_sig[0].w0, b = mc7_hx_sig[1].w0, c = mc7_hx_sig[2].w0, d = mc7_hx_sig[3].w0;
    for (size_t i = 0; i + 1 < n; i++) {
        const uint32_t x = w[i];
        if ((x != a) & (x != b) & (x != c) & (x != d)) continue;
        for (unsigned f = 0; f < MC7_HX_FNS; f++) {
            if (x != mc7_hx_sig[f].w0 || w[i + 1] != mc7_hx_sig[f].w1 || n - i < mc7_hx_sig[f].words) continue;
            const uint64_t h = f == MC7_HX_EXEC ? mc7_hx_shape_hash(w + i, mc7_hx_sig[f].words) : mc7_hx_code_hash(w + i, mc7_hx_sig[f].words);
            if ((h != mc7_hx_sig[f].hash && !(f == MC7_HX_EXEC && h == MC7_HX_EXEC_023)) || (f == MC7_HX_EXEC && !mc7_hx_exec_same(w + i, l->ro_lo, l->ro_hi))) { if (f == MC7_HX_EXEC) l->odd = w + i; continue; }
            if (!l->hits[f]++) l->fn[f] = w + i;
        }
    }
}
static int mc7_hx_lib_cb(struct dl_phdr_info *info, size_t size, void *arg) {
    (void)size;
    struct mc7_hx_lib *l = arg;
    const char *b = info->dlpi_name ? strrchr(info->dlpi_name, '/') : NULL;
    b = b ? b + 1 : info->dlpi_name ? info->dlpi_name : "";
    if (strncmp(b, "libnxhost", 9)) return 0;
    l->libs++; l->base = (uintptr_t)info->dlpi_addr;
    const ElfW(Dyn) *dyn = NULL;
    for (unsigned i = 0; i < info->dlpi_phnum; i++) {
        const ElfW(Phdr) *ph = &info->dlpi_phdr[i]; const uintptr_t a = l->base + ph->p_vaddr;
        if (ph->p_type == PT_DYNAMIC) dyn = (const ElfW(Dyn) *)a;
        if (ph->p_type == PT_GNU_RELRO) { l->relro_lo = a; l->relro_hi = a + ph->p_memsz; }
        if (ph->p_type == PT_LOAD && !(ph->p_flags & PF_W) && (ph->p_flags & PF_R) && !(ph->p_flags & PF_X) && !l->ro_hi) { l->ro_lo = a; l->ro_hi = a + ph->p_filesz; }   /* (comes first) */
        if (ph->p_type == PT_LOAD && (ph->p_flags & PF_X) && (ph->p_flags & PF_R) && !(a & 3)) mc7_hx_find(l, (uint32_t *)a, ph->p_filesz / 4);
    }
    uintptr_t rel = 0, sym = 0, str = 0; size_t rn = 0;
    for (; dyn && dyn->d_tag != DT_NULL; dyn++) {
        const uintptr_t v = (uintptr_t)dyn->d_un.d_ptr, a = v < l->base ? v + l->base : v;   /* glibc has relocated them, Android's linker has not */
        if (dyn->d_tag == DT_JMPREL) rel = a;
        else if (dyn->d_tag == DT_SYMTAB) sym = a;
        else if (dyn->d_tag == DT_STRTAB) str = a;
        else if (dyn->d_tag == DT_PLTRELSZ) rn = (size_t)dyn->d_un.d_val / sizeof(ElfW(Rela));
    }
#if defined(__aarch64__)
    for (size_t i = 0; rel && sym && str && i < rn; i++) {
        const ElfW(Rela) *r = (const ElfW(Rela) *)rel + i;
        static const char *const want[2] = {"process_vm_readv", "syscall"};
        if (ELF64_R_TYPE(r->r_info) != R_AARCH64_JUMP_SLOT) continue;
        const char *nm = (const char *)str + ((const ElfW(Sym) *)sym)[ELF64_R_SYM(r->r_info)].st_name;
        for (unsigned k = 0; k < 2; k++) if (!strcmp(nm, want[k]) && !l->slots[k]++) l->slot[k] = (_Atomic(void *) *)(l->base + r->r_offset);
    }
#else
    (void)rel; (void)sym; (void)str; (void)rn;
#endif
    return 0;
}
#if defined(__aarch64__)
static uintptr_t mc7_hx_back[4] __attribute__((used));   /* after the changed words of: pending, exec, img_edges_take's two loops */
__attribute__((naked, used)) static void mc7_hx_pending_orig(void) {   /* the four words the jump took, then the rest of the function */
    __asm__("stp x29, x30, [sp, #-0x30]!\n\tstp x22, x21, [sp, #0x10]\n\tstp x20, x19, [sp, #0x20]\n\tmov x29, sp\n\t"
            "adrp x16, mc7_hx_back\n\tldr x16, [x16, :lo12:mc7_hx_back]\n\tbr x16");
}
/* exec's loop head: x26 = the record. x19 = its content, x25 = its header, x21 = its size, w20 = the command - 25, as the four words did; no other register that a call
 * may change is read after them before it is set (checked over the whole function with its jump table). */
__attribute__((naked, used)) static void mc7_hx_exec(void) {
    __asm__("mov x0, x26\n\tbl mc7_hw_next\n\tmov x25, x0\n\tmov x19, x1\n\tlsr x21, x25, #32\n\tsub w20, w25, #0x19\n\t"
            "adrp x16, mc7_hx_back+8\n\tldr x16, [x16, :lo12:mc7_hx_back+8]\n\tbr x16");
}
/* img_edges_take's loops over the words: the first of [x1, x1 + x12) into x13, done bytes in x14; the second of [x9, x9 + x11) into x10, done bytes in x12.
 * What the function still reads after them, of the registers a call may change: x1, x2 and x8 to x12 after the first, x1, x2, x8, x9 and x11 after the second. */
__attribute__((naked, used)) static void mc7_hx_edge1(void) {
    __asm__("stp x8, x9, [sp, #-0x40]!\n\tstp x10, x11, [sp, #0x10]\n\tstp x1, x2, [sp, #0x20]\n\tstr x12, [sp, #0x30]\n\tmov x0, x1\n\tmov x1, x12\n\tmov x2, x13\n\tbl mc7_hh_words\n\tmov x13, x0\n\t"
            "ldr x12, [sp, #0x30]\n\tldp x1, x2, [sp, #0x20]\n\tldp x10, x11, [sp, #0x10]\n\tldp x8, x9, [sp], #0x40\n\tand x14, x12, #0xfffffffffffffff8\n\t"
            "adrp x16, mc7_hx_back+16\n\tldr x16, [x16, :lo12:mc7_hx_back+16]\n\tbr x16");
}
__attribute__((naked, used)) static void mc7_hx_edge2(void) {
    __asm__("stp x8, x9, [sp, #-0x30]!\n\tstp x1, x2, [sp, #0x10]\n\tstr x11, [sp, #0x20]\n\tmov x0, x9\n\tmov x1, x11\n\tmov x2, x10\n\tbl mc7_hh_words\n\tmov x10, x0\n\t"
            "ldr x11, [sp, #0x20]\n\tldp x1, x2, [sp, #0x10]\n\tldp x8, x9, [sp], #0x30\n\tand x12, x11, #0xfffffffffffffff8\n\t"
            "adrp x16, mc7_hx_back+24\n\tldr x16, [x16, :lo12:mc7_hx_back+24]\n\tbr x16");
}
static int mc7_hx_jump(uint32_t *at, void *to) {   /* 0 = done, else errno; as mc7_hs_patch */
    const uintptr_t pg = (uintptr_t)sysconf(_SC_PAGESIZE), a = (uintptr_t)at, lo = a & ~(pg - 1), hi = (a + 16 + pg - 1) & ~(pg - 1);
    struct { uint32_t c[2]; uint64_t to; } j = {{0x58000050u /* ldr x16, #8 */, 0xd61f0200u /* br x16 */}, (uint64_t)(uintptr_t)to};
    if (mprotect((void *)lo, hi - lo, PROT_READ | PROT_WRITE | PROT_EXEC)) return errno ? errno : EPERM;
    memcpy((void *)a, &j, 16);
    __builtin___clear_cache((char *)a, (char *)a + 16);
    (void)mprotect((void *)lo, hi - lo, PROT_READ | PROT_EXEC);
    return 0;
}
/* The words at the places that are changed, as they are in that build (the hash says so too). */
static int mc7_hx_set(struct mc7_hx_lib *l, unsigned f) {
    uint32_t *w = l->fn[f]; int e;
    switch (f) {
    case MC7_HX_PENDING:   /* ldr w8, [adrp, #0x84] at 4 and 5; ldr x22, [adrp, #0x390] at 0x50 and 0x5c */
        mc7_hp.stores = (const _Atomic int *)(mc7_hx_adrp(w + 4) + 0x84); mc7_hp.done = (const _Atomic uint64_t *)(mc7_hx_adrp(w + 0x50 / 4) + 0x390);
        mc7_hx_back[0] = (uintptr_t)(w + 4); mc7_hp.orig = (mc7_hp_fn)(uintptr_t)mc7_hx_pending_orig;
        return mc7_hx_jump(w, (void *)mc7_hp_pending);
    case MC7_HX_EXEC: mc7_hx_back[1] = (uintptr_t)(w + 0xb4 / 4); return mc7_hx_jump(w + 0xa4 / 4, (void *)mc7_hx_exec);
    case MC7_HX_HASH: return mc7_hx_jump(w, (void *)mc7_hh_hash);
    default:
        mc7_hx_back[2] = (uintptr_t)(w + 0x104 / 4); mc7_hx_back[3] = (uintptr_t)(w + 0x1a4 / 4);
        if ((e = mc7_hx_jump(w + 0xdc / 4, (void *)mc7_hx_edge1))) return e;
        return mc7_hx_jump(w + 0x17c / 4, (void *)mc7_hx_edge2);
    }
}
static int mc7_hx_slot(const struct mc7_hx_lib *l, unsigned k, void *to) {   /* the library's import k goes to `to` */
    const uintptr_t pg = (uintptr_t)sysconf(_SC_PAGESIZE), a = (uintptr_t)l->slot[k], lo = a & ~(pg - 1);
    const bool ro = a >= l->relro_lo && a < l->relro_hi;
    if (ro && mprotect((void *)lo, pg, PROT_READ | PROT_WRITE)) return errno ? errno : EPERM;
    atomic_store_explicit(l->slot[k], to, memory_order_release);
    if (ro) (void)mprotect((void *)lo, pg, PROT_READ);
    return 0;
}
static int mc7_hx_reads(const struct mc7_hx_lib *l) {
    int e;
    if (l->slots[1] == 1) {
        atomic_store_explicit(&mc7_hr_sys_orig, (mc7_hr_sys_fn)atomic_load(l->slot[1]), memory_order_release);
        mc7_hr_guarded = !mc7_hx_slot(l, 1, (void *)mc7_hr_sys);
    }
    atomic_store_explicit(&mc7_hr_orig, (mc7_hr_fn)atomic_load(l->slot[0]), memory_order_release);
    if ((e = mc7_hx_slot(l, 0, (void *)mc7_hr_readv))) return e;
    return 0;
}
#endif
enum { MC7_HX_WANT_READ = 1, MC7_HX_WANT_PENDING = 2, MC7_HX_WANT_WALK = 4, MC7_HX_WANT_HASH = 8 };
static unsigned mc7_hx_on;   /* what was installed */
/* An exec that is not the known one: which of its 64-word blocks are others (32 bits of their shape's hash), and the words of the first of them, for the log. */
__attribute__((unused)) static void mc7_hx_tell(const struct mc7_hx_lib *l, void (*say)(const char *)) {
    static const uint32_t was[65] = {
        0x2f1a426a, 0xc6a728c7, 0x719bd836, 0xd252939e, 0x27f78052, 0xb0ffb940, 0xcd1225dd, 0x96dfe18d, 0x2c953788, 0x86acc8a4, 0xb15b4312,
        0xc3fe695b, 0x7a63216f, 0x4fccaf28, 0xa6b83a62, 0xd416c883, 0xf781b11e, 0x1ef5c466, 0xb52f1e01, 0x0a22a8b3, 0xd6b5944d, 0xb04b60e2,
        0xe2b4a022, 0x117a81a8, 0x2a893a8d, 0x946ab3e8, 0x7e75b67d, 0xf7947e8c, 0x1382b6bd, 0xdabefc64, 0x02d7f586, 0x1de0ce87, 0xe540fe93,
        0x1746d41c, 0x1f11c101, 0xabdaa4ff, 0x009b0a37, 0xd24dba45, 0x862ecb3f, 0x668cf7d2, 0x89cf7642, 0x545ccd03, 0xa1bb4bd3, 0x4e9cde47,
        0x09555056, 0x18148fcc, 0xceeef464, 0xbb24e61e, 0xcebeed50, 0xaf7af030, 0x0e9656f8, 0xb7973da7, 0xb8933f30, 0xebad61e0, 0x7ceaf78c,
        0x31556184, 0xbb2140ad, 0x64fe6fce, 0xa43c2f2c, 0x0053022f, 0x5ed80d1c, 0x34dc7bd1, 0xb8a65995, 0xa0045135, 0xee4f2bca};
    const uint32_t *w = l->odd; char s[720]; unsigned o = 0, bad = 0, told = 0;
    o = (unsigned)snprintf(s, sizeof s, "P118 exec at %#llx is another one, blocks:", (unsigned long long)((uintptr_t)w - l->base));
    for (unsigned b = 0; b < 65; b++) {
        const size_t n = b < 64 ? 64 : mc7_hx_sig[MC7_HX_EXEC].words - 64 * 64;
        if ((uint32_t)mc7_hx_shape_hash(w + b * 64, n) == was[b]) continue;
        bad++; if (o < sizeof s - 8) o += (unsigned)snprintf(s + o, sizeof s - o, " %u", b);
    }
    snprintf(s + o, sizeof s - o, " (%u; none: its jump table)", bad); say(s);
    for (unsigned b = 0; b < 65 && told < 6; b++) {
        const size_t n = b < 64 ? 64 : mc7_hx_sig[MC7_HX_EXEC].words - 64 * 64;
        if ((uint32_t)mc7_hx_shape_hash(w + b * 64, n) == was[b]) continue;
        o = (unsigned)snprintf(s, sizeof s, "P118 exec block %u:", b);
        for (size_t i = 0; i < n; i++) o += (unsigned)snprintf(s + o, sizeof s - o, " %08x", w[b * 64 + i]);
        say(s); told++;
    }
}
static void mc7_hx_install(unsigned want, void (*say)(const char *)) {
    static const unsigned bit[MC7_HX_FNS] = {MC7_HX_WANT_PENDING, MC7_HX_WANT_WALK, MC7_HX_WANT_HASH, MC7_HX_WANT_HASH};
    struct mc7_hx_lib l; char s[240]; memset(&l, 0, sizeof l);
    dl_iterate_phdr(mc7_hx_lib_cb, &l);
    if (l.libs != 1) { snprintf(s, sizeof s, "P118 host paths: %u libraries named libnxhost*: left alone", l.libs); say(s); return; }
#if defined(__aarch64__)
    if (want & MC7_HX_WANT_READ) {
        const int e = l.slots[0] == 1 ? mc7_hx_reads(&l) : -1;
        if (!e) mc7_hx_on |= MC7_HX_WANT_READ;
        snprintf(s, sizeof s, "P118 reads of placed memory: %s (%u slots, errno %d; big ones %s; MC7_HOST_READ=0 off)", !e ? "through the driver" : "left alone", l.slots[0], e,
                 mc7_hr_guarded ? "copied directly" : "by the kernel too"); say(s);
    }
    for (unsigned f = 0; f < MC7_HX_FNS; f++) if (want & bit[f]) {
        const int e = l.hits[f] == 1 ? mc7_hx_set(&l, f) : -1;
        if (!e) mc7_hx_on |= bit[f];
        snprintf(s, sizeof s, "P118 %s: %s (%u places, at %#llx, errno %d)", mc7_hx_sig[f].name, !e ? "replaced" : l.hits[f] ? "left alone" : "not in the library as known: left alone",
                 l.hits[f], l.fn[f] ? (unsigned long long)((uintptr_t)l.fn[f] - l.base) : 0ull, e); say(s);
    }
    if ((want & MC7_HX_WANT_WALK) && !l.hits[MC7_HX_EXEC] && l.odd) mc7_hx_tell(&l, say);
#else
    (void)want; (void)bit;
#endif
}
/* The figures since the start; 0 = nothing installed. */
static int mc7_hx_format(char *d, size_t cap) {
    if (!mc7_hx_on) return 0;
    unsigned long long rec = 0, win = 0, by = 0;
    for (unsigned i = 0; i < MC7_HW_SLOTS; i++) { rec += atomic_load(&mc7_hw[i].records); win += atomic_load(&mc7_hw[i].windows); by += atomic_load(&mc7_hw[i].bytes); }
    return snprintf(d, cap, "P118: placed memory read %llu times directly (%.1f MiB) and %llu times by the kernel (%.1f MiB, %.1f in two steps), %llu in part, %llu not mapped, %.0f ms in all, %llu times closed by the host; "
                    "texel buffer question answered here %llu times, asked %llu; %llu command records from %llu reads (%.1f MiB)",
                    (unsigned long long)atomic_load(&mc7_hr_n[0]), (double)atomic_load(&mc7_hr_bytes[0]) / 1048576.0, (unsigned long long)atomic_load(&mc7_hr_n[1]),
                    (double)atomic_load(&mc7_hr_bytes[1]) / 1048576.0, (double)atomic_load(&mc7_hr_bounced) / 1048576.0, (unsigned long long)atomic_load(&mc7_hr_n[2]), (unsigned long long)atomic_load(&mc7_hr_n[3]),
                    (double)atomic_load(&mc7_hr_ns) / 1e6, (unsigned long long)atomic_load(&mc7_hr_closed), (unsigned long long)atomic_load(&mc7_hp_n[0]), (unsigned long long)atomic_load(&mc7_hp_n[1]), rec, win, (double)by / 1048576.0);
}
