/* SPDX-License-Identifier: GPL-3.0-or-later
 * Test of mc7_p118_host_paths.h (118.40.196): the copies read nothing outside their range, the hash is the host's, the walk gives every record its own bytes and
 * sees what was written after a list's end, the kept answer is the one a search would give, reads of placed memory give the bytes and stop where the system's do,
 * and the finder takes a function only where every word fits. An argument: a libnxhost.so, in which each function has to be once.
 * The host's own code with these changes: test_p118_host_lib.c (ARM). */
#define _GNU_SOURCE
#include <assert.h>
#include <stdlib.h>
#include "mc7_p118_host_paths.h"
static uint64_t rs = 88172645463325252ull;
static uint64_t rnd(void) { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return rs; }
static uint64_t ft_hash(uintptr_t lo, uintptr_t hi) {   /* vka_tex.c */
    const uint8_t *p = (const uint8_t *)lo; size_t n = hi - lo, i = 0; uint64_t h = 0x9e3779b97f4a7c15ull ^ n, w;
    for (; i + 8 <= n; i += 8) { memcpy(&w, p + i, 8); h ^= w * 0x87c37b91114253d5ull; h = ((h << 31) | (h >> 33)) * 0x4cf5ad432745937full; }
    for (; i < n; i++) h = (h ^ p[i]) * 0x100000001b3ull;
    return h ^ (h >> 29);
}
static void say(const char *s) { printf("  %s\n", s); }
static uint8_t *walled(size_t room) {   /* room bytes between two pages nobody may touch */
    const size_t pg = 4096;
    uint8_t *m = mmap(NULL, room + 2 * pg, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    assert(m != MAP_FAILED && !mprotect(m, pg, PROT_NONE) && !mprotect(m + pg + room, pg, PROT_NONE));
    return m + pg;
}
/* the index of stores, as vka_tex.c keeps it */
static struct { uint64_t fence; bool tb; } gw[512]; static int ngw; static _Atomic int g_tb; static _Atomic uint64_t g_done;
static int search(uint64_t a, uint64_t n) { assert(!a && n == UINT64_MAX); for (int i = 0; i < ngw; i++) if (gw[i].tb && (!gw[i].fence || gw[i].fence > atomic_load(&g_done))) return 1; return 0; }
static int other(uint64_t a, uint64_t n) { if (!a && n == UINT64_MAX) return search(a, n); return (int)(a + n); }
static uint8_t *mali; static size_t nmali; static unsigned refused;
static ssize_t sys_readv(pid_t pid, const struct iovec *l, unsigned long ln, const struct iovec *r, unsigned long rn, unsigned long fl) {   /* the kernel, which cannot pin placed pages */
    const uint8_t *p = r->iov_base;
    if (rn == 1 && p + r->iov_len > mali && p < mali + nmali) { refused++; errno = EFAULT; return -1; }
    return process_vm_readv(pid, l, ln, r, rn, fl);
}
static ssize_t vm(mc7_hr_fn f, pid_t pid, void *d, const void *s, size_t n) { const struct iovec l = {d, n}, r = {(void *)(uintptr_t)s, n}; return f(pid, &l, 1, &r, 1, 0); }

static long sys(long n, long a, long b, long c, long d, long e, long f) { return syscall(n, a, b, c, d, e, f); }
static atomic_int closer_go;
static void *closer(void *p) {
    while (!atomic_load(&closer_go)) sched_yield();
    assert(mc7_hr_sys(__NR_mmap, (long)p, 4096, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0) == (long)p);
    return NULL;
}
int main(int argc, char **argv) {
    mc7_hs_say = say;
    const size_t room = 1 << 20; uint8_t *a = walled(room), *b = walled(room), *c = walled(room);
    for (size_t i = 0; i < room; i++) a[i] = (uint8_t)rnd();
    for (unsigned i = 0; i < 20000; i++) {
        const size_t n = i < 6000 ? i % 1500 : rnd() % 9000, sa = i & 1 ? room - n : rnd() % 64, da = i & 2 ? room - n : rnd() % 64;
        uint8_t *d = b + da; if (da) d[-1] = 7;
        if (da + n < room) d[n] = 9;
        mc7_hx_copy(d, a + sa, n);
        assert(!memcmp(d, a + sa, n) && (!da || d[-1] == 7) && (da + n == room || d[n] == 9));
        assert(ft_hash((uintptr_t)a + sa, (uintptr_t)a + sa + n) == mc7_hh_hash((uintptr_t)a + sa, (uintptr_t)a + sa + n));
    }

    /* the walk: lists of records of every command, up to the wall, jumps and calls into others */
    unsigned long recs = 0, copied = 0, ends = 0;
    for (unsigned round = 0; round < 400; round++) {
        uint8_t *p = c + (round & 1 ? 0 : (rnd() % 512) * 8), *q = p, *end = c + room; uint8_t *at[64]; unsigned n = 0;
        while (n < 64) {   /* a chain of lists */
            at[n++] = q;
            for (unsigned k = (unsigned)(rnd() % 200);; k--) {
                uint32_t op, size;
                if (!k || end - q < 4200) { op = (uint32_t)(rnd() % 4); size = 16; k = 0; }
                else { do op = (uint32_t)(rnd() % 58); while (MC7_HW_STOP(op) && rnd() % 8); size = 8 + 8 * (uint32_t)(rnd() % (rnd() % 60 ? 12 : 500)); }
                for (uint32_t i = 8; i < size; i += 8) { const uint64_t v = rnd(); memcpy(q + i, &v, 8); }
                memcpy(q, &op, 4); memcpy(q + 4, &size, 4); q += size;
                if (!k) break;
            }
            if (end - q < 5000) break;
        }
        if (round & 1) { const size_t used = (size_t)(q - p); memmove(end - used, p, used); for (unsigned i = 0; i < n; i++) at[i] += (end - used) - p; q = end; }   /* the last record against the wall */
        for (unsigned i = 0; i < n; i++) {
            const uint8_t *stop = i + 1 < n ? at[i + 1] : q;
            for (const uint8_t *r = at[i]; r < stop;) {
                const struct mc7_hw_ret x = mc7_hw_next(r); uint32_t op, size; memcpy(&op, r, 4); memcpy(&size, r + 4, 4);
                assert((uint32_t)x.head == op && x.head >> 32 == size && !memcmp(x.a, r + 8, size - 8));
                const bool here = x.a == r + 8, may = !MC7_HW_STOP(op) && (MC7_HW_READ >> op & 1) && size <= MC7_HW_RECORD;
                assert(here == !may); recs++; copied += !here;
                if (MC7_HW_STOP(op)) { ends++; if (r + size < stop) { uint64_t v = rnd(); if (size > 8) memcpy((uint8_t *)(uintptr_t)r + 8, &v, 8);   /* what comes after may be written now: seen */
                    uint32_t s2; memcpy(&s2, r + size + 4, 4); if (s2 > 8) memcpy((uint8_t *)(uintptr_t)r + size + 8, &v, 8); } }
                r += size;
            }
            /* a list that is recorded again at the same place: read again */
            uint32_t s2; memcpy(&s2, at[i] + 4, 4); if (s2 > 8) { uint64_t v = rnd(); memcpy(at[i] + 8, &v, 8); const struct mc7_hw_ret x = mc7_hw_next(at[i]); assert(!memcmp(x.a, at[i] + 8, s2 - 8)); }
            /* (a real walk goes to its end) */
            const uint64_t e = UINT64_C(8) << 32; memcpy(b, &e, 8); (void)mc7_hw_next(b);
        }
    }
    assert(recs > 100000 && copied > recs / 3 && ends > 1000);
    { const uint32_t bad[2] = {19, 0}; memcpy(b, bad, 8); const struct mc7_hw_ret x = mc7_hw_next(b); assert((uint32_t)x.head == 19 && x.a == b + 8 && !mc7_hw_mine()->next); }   /* a record of size 0: the host cuts the list */

    /* the kept answer against the search, over submissions, new stores and stores that are done and go */
    mc7_hp.stores = &g_tb; mc7_hp.done = &g_done; mc7_hp.orig = other;
    uint64_t fence = 0, gpu = 0; unsigned long q = 0, yes = 0;
    for (unsigned i = 0; i < 400000; i++) {
        const unsigned w = (unsigned)(rnd() % 100);
        if (w < 80) { const int r = mc7_hp_pending(0, UINT64_MAX); assert(r == search(0, UINT64_MAX)); q++; yes += (unsigned)r; }
        else if (w < 90) { if (ngw < 512) { gw[ngw].fence = 0; gw[ngw].tb = rnd() % 3 == 0; if (gw[ngw].tb) atomic_fetch_add(&g_tb, 1); ngw++; } }
        else if (w < 94) { fence++; for (int k = 0; k < ngw; k++) if (!gw[k].fence) gw[k].fence = fence; }
        else if (w < 97) { if (gpu < fence) gpu++; }
        else { atomic_store(&g_done, gpu); int k = 0; for (int j = 0; j < ngw; j++) { if (gw[j].fence && gw[j].fence <= gpu) { if (gw[j].tb) atomic_fetch_sub(&g_tb, 1); } else gw[k++] = gw[j]; } ngw = k; }
    }
    assert(mc7_hp_pending(3, 4) == 7 && yes > q / 4 && atomic_load(&mc7_hp_n[1]) < atomic_load(&mc7_hp_n[0]) / 5);
    printf("P118 question: %lu times, %llu answered from the last search, %llu searches\n", q, (unsigned long long)atomic_load(&mc7_hp_n[0]), (unsigned long long)atomic_load(&mc7_hp_n[1]));

    /* reads of memory the kernel cannot pin */
    nmali = 24u << 20; mali = walled(nmali); uint8_t *d = walled(nmali), *w = walled(nmali); const pid_t me = getpid();
    for (size_t i = 0; i < nmali; i += 8) { const uint64_t v = rnd(); memcpy(mali + i, &v, 8); }
    atomic_store(&mc7_hr_orig, sys_readv); atomic_store(&mc7_hr_sys_orig, sys);
    if (vm(process_vm_writev, me, d, a, 64) != 64) { puts("P118: this system does not let a process copy its own memory: the reads are not tested"); goto finder; }
    for (size_t i = 0; i < nmali; i += (size_t)8 << 20) mc7_hr_add(mali + i, (size_t)8 << 20);   /* three allocations side by side */
    memset(d, 0, 300000); assert(vm(mc7_hr_readv, me, d, mali, 300000) == 300000 && !memcmp(d, mali, 300000) && !atomic_load(&mc7_hr_n[0]));   /* no direct copy without the guards */
    mc7_hr_guarded = true;
    for (unsigned i = 0; i < 300; i++) {
        const size_t n = 1 + (i % 6 ? rnd() % 70000 : rnd() % (nmali - 1)), s = i & 1 ? nmali - n : rnd() % (nmali - n + 1), t = rnd() % (nmali - n + 1);
        memset(d + t, 0, n); assert(vm(mc7_hr_readv, me, d + t, mali + s, n) == (ssize_t)n && !memcmp(d + t, mali + s, n));
    }
    assert(!refused && atomic_load(&mc7_hr_n[0]) > 30 && atomic_load(&mc7_hr_n[1]) > 200);
    assert(vm(mc7_hr_readv, me, d, a, 5000) == 5000 && !memcmp(d, a, 5000) && !refused);   /* ordinary memory: the system's own answer */
    assert(vm(mc7_hr_readv, me + 1, d, a, 8) == vm(process_vm_readv, me + 1, w, a, 8));   /* another process: not ours */
    /* an allocation that goes: no direct copy over it any more, the kernel's answer for what is still there */
    mc7_hr_close_begin(); assert(!mprotect(mali + ((size_t)8 << 20), (size_t)8 << 20, PROT_NONE)); mc7_hr_close_end(mali + ((size_t)8 << 20), 1, true);
    assert(vm(mc7_hr_readv, me, d, mali + ((size_t)7 << 20), (size_t)4 << 20) == (ssize_t)((size_t)1 << 20) && !memcmp(d, mali + ((size_t)7 << 20), (size_t)1 << 20));
    assert(vm(mc7_hr_readv, me, d, mali + ((size_t)9 << 20), 100) == -1 && errno == EFAULT);
    mc7_hr_close_begin(); mc7_hr_close_end(mali, 1, false); assert(mc7_hr_end((uintptr_t)mali));
    /* the host closes a page while another thread copies: no fault, and from then on the kernel reads that allocation */
    uint8_t *top = mali + ((size_t)16 << 20), *hole = top + ((size_t)5 << 20); const size_t eight = (size_t)8 << 20;
    pthread_t th; atomic_store(&closer_go, 0); assert(!pthread_create(&th, NULL, closer, hole));
    for (unsigned i = 0; i < 400; i++) {
        if (i == 40) atomic_store(&closer_go, 1);
        const ssize_t x = vm(mc7_hr_readv, me, d, top, eight);
        assert(x == (ssize_t)eight || x == (ssize_t)(hole - top)); assert(!memcmp(d, top, hole - top));
        if (x != (ssize_t)eight && i > 60) break;
    }
    pthread_join(th, NULL); assert(!mc7_hr_end((uintptr_t)top) && atomic_load(&mc7_hr_closed) == 1 && vm(mc7_hr_readv, me, d, top, eight) == hole - top);
    mc7_hr_add(top, eight); assert(!mc7_hr_sys(__NR_mprotect, (long)hole, 4096, PROT_READ, 0, 0, 0) && mc7_hr_sys(__NR_getpid, 0, 0, 0, 0, 0, 0) == me && mc7_hr_end((uintptr_t)top)); assert(!mc7_hr_sys(__NR_mprotect, (long)hole, 4096, PROT_NONE, 0, 0, 0) && !mc7_hr_end((uintptr_t)top) && atomic_load(&mc7_hr_closed) == 2);
    /* pages that are not there, in ordinary memory: the same bytes and the same stop as the system call gives */
    unsigned part = 0, none = 0;
    for (unsigned i = 0; i < 3000; i++) {
        const size_t pg = 4096 * (1 + rnd() % 200), n = 1 + rnd() % 60000, s = rnd() % (room - n); struct iovec f = {a + s, n}, t = {d + s % 97, n};
        assert(!mprotect(a + pg, 4096, PROT_NONE));
        memset(d + s % 97, 0, n); memset(w, 0, n);
        const ssize_t x = vm(process_vm_readv, me, w, a + s, n); errno = 0;
        const uint8_t *keep = mali; const size_t kn = nmali; mali = a; nmali = room;   /* now the kernel refuses these */
        const ssize_t y = vm(mc7_hr_readv, me, d + s % 97, a + s, n); const int e = errno;
        mali = (uint8_t *)(uintptr_t)keep; nmali = kn; (void)f; (void)t;
        assert(x == y && (x >= 0 || e == EFAULT) && !memcmp(w, d + s % 97, x > 0 ? (size_t)x : 0));
        part += x > 0 && (size_t)x < n; none += x < 0;
        assert(!mprotect(a + pg, 4096, PROT_READ | PROT_WRITE));
    }
    assert(part > 20 && none > 2);
    { double t0 = (double)mc7_hs_now(); size_t n = (size_t)7 << 20; assert(vm(mc7_hr_readv, me, d, mali, n) == (ssize_t)n); double t1 = (double)mc7_hs_now(); assert(vm(mc7_hr_swap, me, d, mali, n) == (ssize_t)n);
      printf("P118 reads: 7 MiB %.2f ms here, %.2f ms by the kernel; %u of 3000 stopped at a missing page as the system's, %u at once\n", (t1 - t0) / 1e6, ((double)mc7_hs_now() - t1) / 1e6, part, none); }
finder:;
    static uint32_t code[8192]; struct mc7_hx_lib l; memset(&l, 0, sizeof l);
    for (size_t i = 0; i < 8192; i++) code[i] = i % 5 ? (uint32_t)rnd() : mc7_hx_sig[i % 4].w0;
    mc7_hx_find(&l, code, 8192); for (unsigned f = 0; f < MC7_HX_FNS; f++) assert(!l.hits[f]);
    assert(mc7_hx_mask(0x97f7e212u) == 0x94000000u && mc7_hx_mask(0xd0013708u) == 0x90000008u && mc7_hx_mask(0x17ffffafu) == 0x17ffffafu);
    { uint32_t t[3] = {0x94000001u, 0xb0000003u, 5}, u[3] = {0x97000001u, 0xf0123463u, 5}; assert(mc7_hx_code_hash(t, 3) == mc7_hx_code_hash(u, 3)); u[2] ^= 1; assert(mc7_hx_code_hash(t, 3) != mc7_hx_code_hash(u, 3)); }
    if (argc > 1) {
        FILE *fl = fopen(argv[1], "rb"); assert(fl && !fseek(fl, 0, SEEK_END)); const long sz = ftell(fl); rewind(fl);
        uint8_t *raw = malloc((size_t)sz); assert(raw && fread(raw, 1, (size_t)sz, fl) == (size_t)sz); fclose(fl);
        /* its segments at their places, as when it is loaded */
        const ElfW(Ehdr) *eh = (const void *)raw; const ElfW(Phdr) *ph = (const void *)(raw + eh->e_phoff); uint32_t *lib = mmap(NULL, 64u << 20, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0), *text = NULL; size_t words = 0;
        assert(lib != MAP_FAILED); memset(&l, 0, sizeof l); l.base = (uintptr_t)lib;
        for (unsigned i = 0; i < eh->e_phnum; i++) if (ph[i].p_type == PT_LOAD) {
            assert(ph[i].p_vaddr + ph[i].p_filesz < 64u << 20); uint8_t *to = (uint8_t *)lib + ph[i].p_vaddr; memcpy(to, raw + ph[i].p_offset, ph[i].p_filesz);
            if (ph[i].p_flags & PF_X) { text = (uint32_t *)to; words = ph[i].p_filesz / 4; } else if (!l.ro_hi) { l.ro_lo = (uintptr_t)to; l.ro_hi = l.ro_lo + ph[i].p_filesz; }
        }
        free(raw); assert(text);
        const uint64_t t0 = mc7_hs_now(); mc7_hx_find(&l, text, words);
        for (unsigned f = 0; f < MC7_HX_FNS; f++) { printf("P118: %s %u place(s), first at %#zx\n", mc7_hx_sig[f].name, l.hits[f], l.fn[f] ? (size_t)(l.fn[f] - lib) * 4 : 0); assert(l.hits[f] == 1); }
        printf("P118: looked through in %.1f ms\n", (double)(mc7_hs_now() - t0) / 1e6);
        /* exec in a build whose strings lie elsewhere in their pages (196's on the device): the same; with a register or its table another: not */
        { uint32_t *x = l.fn[MC7_HX_EXEC], at = 0, adds = 0; const size_t n = mc7_hx_sig[MC7_HX_EXEC].words; uint32_t *was = malloc(n * 4); memcpy(was, x, n * 4); struct mc7_hx_lib m;
          for (size_t i = 0; i + 1 < n; i++) if ((x[i] & 0x9f000000u) == 0x90000000u && (x[i + 1] & 0xffc00000u) == 0x91000000u && i != MC7_HX_TABLE && mc7_hx_adrp(x + i) < l.ro_hi) { x[i + 1] ^= 0x155u << 10; adds++; at = (uint32_t)i + 1; }
          assert(adds > 20 && mc7_hx_code_hash(x, n) != mc7_hx_code_hash(was, n));
#define AGAIN (memset(&m, 0, sizeof m), m.ro_lo = l.ro_lo, m.ro_hi = l.ro_hi, m.base = (uintptr_t)lib, mc7_hx_find(&m, x, n), m.hits[MC7_HX_EXEC])
          assert(AGAIN == 1); x[at] ^= 1; assert(!AGAIN && m.odd == x); mc7_hx_tell(&m, say); x[at] ^= 1; x[0xa8 / 4] ^= 1u << 12; assert(!AGAIN); x[0xa8 / 4] ^= 1u << 12;
          uint16_t *t = (uint16_t *)(mc7_hx_adrp(x + MC7_HX_TABLE) + ((x[MC7_HX_TABLE + 1] >> 10) & 0xfff)); t[20] ^= 1; assert(!AGAIN); t[20] ^= 1; assert(AGAIN == 1);
          memcpy(x, was, n * 4); free(was); printf("P118: exec found with %u addresses moved, not with a register or its table changed\n", adds); }
        for (unsigned f = 0; f < MC7_HX_FNS; f++) { uint32_t *x = l.fn[f] + mc7_hx_sig[f].words / 2; struct mc7_hx_lib m; memset(&m, 0, sizeof m); m.ro_lo = l.ro_lo; m.ro_hi = l.ro_hi; *x ^= 1u; mc7_hx_find(&m, text, words); assert(!m.hits[f]); *x ^= 1u; }
        munmap(lib, 64u << 20);
    }
    mc7_hx_install(15, say); char s[600]; assert(!mc7_hx_format(s, sizeof s)); mc7_hx_on = 1; assert(mc7_hx_format(s, sizeof s) > 0); puts(s);
    (void)mc7_tm_scan178; (void)mc7_tm_cached182; (void)mc7_hs_install; (void)mc7_hs_format;
    printf("P118 PASS: %lu records walked, %lu read from the copy, %lu ends\n", recs, copied, ends);
    return 0;
}
