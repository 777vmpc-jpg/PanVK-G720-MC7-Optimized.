/* SPDX-License-Identifier: GPL-3.0-or-later
 * Test of mc7_p118_host_paths.h (118.40.196) with the host's own code, on ARM or qemu-aarch64: a libnxhost.so with its symbol table (the first argument; none is
 * kept here) is loaded by hand, its functions run on made-up input, the changes are installed by the driver's own installer, and the same input has to leave the
 * whole of the library's memory as it was left before: the command walk over random lists, the texel buffer question, the edge hashes, the guarded read.
 * 210: with 0.2.3's library too, whose texel buffer question is its own (left alone) and whose look for data is a function (P108: replaced as a whole). */
#define _GNU_SOURCE
#include <assert.h>
#include <signal.h>
#include <ucontext.h>
#include <stdarg.h>
#include <stdlib.h>
#include "mc7_p118_host_paths.h"
static uint64_t rs = 88172645463325252ull;
static uint64_t rnd(void) { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return rs; }
static uint8_t *base; static size_t span; static ElfW(Phdr) phs[16]; static unsigned nph; static const ElfW(Sym) *st; static size_t nst; static const char *ss;
static void *sym(const char *n) { void *r = NULL; for (size_t i = 0; i < nst; i++) if (st[i].st_shndx && !strcmp(ss + st[i].st_name, n)) { assert(!r); r = base + st[i].st_value; } if (!r) { printf("no %s\n", n); exit(1); } return r; }
/* what the library imports */
static uint8_t *mali; static size_t nmali;
static ssize_t im_readv(pid_t pid, const struct iovec *l, unsigned long ln, const struct iovec *r, unsigned long rn, unsigned long fl) {
    (void)pid; (void)ln; (void)rn; (void)fl; const uint8_t *p = r->iov_base;
    if (p + r->iov_len > mali && p < mali + nmali) { errno = EFAULT; return -1; }
    memcpy(l->iov_base, p, r->iov_len); return (ssize_t)r->iov_len;
}
static ssize_t im_writev(pid_t pid, const struct iovec *l, unsigned long ln, const struct iovec *r, unsigned long rn, unsigned long fl) {
    (void)pid; (void)ln; (void)rn; (void)fl; const uint8_t *p = r->iov_base;
    if (p + r->iov_len > mali && p < mali + nmali) { errno = EFAULT; return -1; }   /* nor can it write there from outside */
    memcpy(r->iov_base, l->iov_base, r->iov_len); return (ssize_t)r->iov_len; }
static int *im_errno(void) { return &errno; }
static int im_fprintf(void *f, const char *fmt, ...) { (void)f; (void)fmt; return 0; }
static void im_none(void) { printf("an import that was not expected, called from %#zx\n", (size_t)((uint8_t *)__builtin_return_address(0) - base)); abort(); }
static int im_zero(void) { return 0; }
static int im_page(void) { return 4096; }
static long im_sys(long n, ...) { va_list a; va_start(a, n); long v[6]; for (int i = 0; i < 6; i++) v[i] = va_arg(a, long); va_end(a); return syscall(n, v[0], v[1], v[2], v[3], v[4], v[5]); }
static void *im_memcpy(void *d, const void *a, size_t n, size_t room) { assert(n <= room); return memcpy(d, a, n); }
static size_t im_fwrite(const void *p, size_t a, size_t n, void *f) { (void)p; (void)f; return a ? n : 0; }
static char *im_getenv(const char *n) { (void)n; return NULL; }
static const struct { const char *n; void *f; } imp[] = {{"pthread_mutex_lock", im_zero}, {"pthread_mutex_unlock", im_zero}, {"pthread_mutex_trylock", im_zero}, {"pthread_rwlock_rdlock", im_zero},   /* one thread here */
    {"pthread_rwlock_tryrdlock", im_zero}, {"pthread_rwlock_wrlock", im_zero}, {"pthread_rwlock_unlock", im_zero}, {"pthread_self", pthread_self}, {"gettid", gettid}, {"qsort", qsort},
    {"malloc", malloc}, {"calloc", calloc}, {"realloc", realloc}, {"free", free}, {"memcpy", memcpy}, {"memmove", memmove}, {"memset", memset}, {"memcmp", memcmp}, {"strcmp", strcmp}, {"strlen", strlen},
    {"getpid", getpid}, {"getpagesize", im_page}, {"process_vm_readv", im_readv}, {"process_vm_writev", im_writev}, {"__errno", im_errno}, {"fprintf", im_fprintf}, {"syscall", im_sys},
    {"__memcpy_chk", im_memcpy}, {"fwrite", im_fwrite}, {"clock_gettime", clock_gettime}, {"getenv", im_getenv}, {"strtod", strtod}, {"atoi", atoi}};
__attribute__((naked)) static void tls_get(void) { __asm__("ldr x0, [x0, #8]\n\tret"); }
static uint8_t *tls;
static void load(const char *path) {
    FILE *f = fopen(path, "rb"); assert(f && !fseek(f, 0, SEEK_END)); const size_t sz = (size_t)ftell(f); rewind(f); uint8_t *d = malloc(sz); assert(d && fread(d, 1, sz, f) == sz); fclose(f);
    const ElfW(Ehdr) *eh = (const void *)d; const ElfW(Phdr) *ph = (const void *)(d + eh->e_phoff); const ElfW(Shdr) *sh = (const void *)(d + eh->e_shoff); const ElfW(Dyn) *dyn = NULL;
    for (unsigned i = 0; i < eh->e_phnum; i++) { phs[nph++] = ph[i]; if (ph[i].p_type == PT_LOAD && ph[i].p_vaddr + ph[i].p_memsz > span) span = ph[i].p_vaddr + ph[i].p_memsz; }
    span = (span + 0xffff) & ~(size_t)0xffff;
    base = mmap(NULL, span, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0); assert(base != MAP_FAILED);
    for (unsigned i = 0; i < nph; i++) if (phs[i].p_type == PT_LOAD) memcpy(base + phs[i].p_vaddr, d + phs[i].p_offset, phs[i].p_filesz);
    for (unsigned i = 0; i < eh->e_shnum; i++) if (sh[i].sh_type == SHT_SYMTAB) { st = (const void *)(d + sh[i].sh_offset); nst = sh[i].sh_size / sizeof *st; ss = (const char *)d + sh[sh[i].sh_link].sh_offset; }
    assert(st);
    uintptr_t t[40] = {0};
    for (unsigned i = 0; i < nph; i++) {
        if (phs[i].p_type == PT_DYNAMIC) for (dyn = (const void *)(base + phs[i].p_vaddr); dyn->d_tag; dyn++) if (dyn->d_tag < 40) t[dyn->d_tag] = dyn->d_un.d_val;
        if (phs[i].p_type == PT_TLS) { tls = aligned_alloc(4096, (phs[i].p_memsz + 8191) & ~(size_t)4095); memset(tls, 0, phs[i].p_memsz); memcpy(tls, base + phs[i].p_vaddr, phs[i].p_filesz); }
    }
    const ElfW(Sym) *ds = (const void *)(base + t[DT_SYMTAB]); const char *dn = (const char *)base + t[DT_STRTAB]; uintptr_t tp; __asm__("mrs %0, tpidr_el0" : "=r"(tp));
    for (unsigned part = 0; part < 2; part++) {
        const ElfW(Rela) *r = (const void *)(base + t[part ? DT_JMPREL : DT_RELA]); const size_t n = t[part ? DT_PLTRELSZ : DT_RELASZ] / sizeof *r;
        for (size_t i = 0; i < n; i++) {
            uint64_t *at = (uint64_t *)(base + r[i].r_offset); const ElfW(Sym) *y = &ds[ELF64_R_SYM(r[i].r_info)]; const char *nm = dn + y->st_name;
            switch (ELF64_R_TYPE(r[i].r_info)) {
            case R_AARCH64_RELATIVE: *at = (uint64_t)(uintptr_t)base + (uint64_t)r[i].r_addend; break;
            case R_AARCH64_TLSDESC: at[0] = (uint64_t)(uintptr_t)tls_get; at[1] = (uint64_t)((uintptr_t)tls + y->st_value + (uint64_t)r[i].r_addend - tp); break;
            default: {
                uint64_t v = y->st_shndx ? (uint64_t)(uintptr_t)(base + y->st_value) + (uint64_t)r[i].r_addend : 0;
                if (!v && part) { v = (uint64_t)(uintptr_t)im_none; for (size_t k = 0; k < sizeof imp / sizeof *imp; k++) if (!strcmp(imp[k].n, nm)) v = (uint64_t)(uintptr_t)imp[k].f; }
                *at = v; }
            }
        }
    }
    __builtin___clear_cache((char *)base, (char *)base + span);
    for (unsigned i = 0; i < nph; i++) if (phs[i].p_type == PT_LOAD && (phs[i].p_flags & PF_X)) { const uintptr_t a = (uintptr_t)(base + phs[i].p_vaddr) & ~(uintptr_t)4095, e = ((uintptr_t)(base + phs[i].p_vaddr) + phs[i].p_memsz + 4095) & ~(uintptr_t)4095; assert(!mprotect((void *)a, e - a, PROT_READ | PROT_EXEC)); }
}
/* the library's writable memory: kept, put back, compared */
static uint8_t *ram; static size_t nram, tlsn;
static void ram_find(void) { for (unsigned i = 0; i < nph; i++) if (phs[i].p_type == PT_LOAD && (phs[i].p_flags & PF_W)) { if (!ram) ram = base + phs[i].p_vaddr; nram = (size_t)(base + phs[i].p_vaddr + phs[i].p_memsz - ram); } for (unsigned i = 0; i < nph; i++) if (phs[i].p_type == PT_TLS) tlsn = phs[i].p_memsz; }
static uint8_t *keep(void) { uint8_t *k = malloc(nram + tlsn); assert(k); memcpy(k, ram, nram); memcpy(k + nram, tls, tlsn); return k; }
static void put(const uint8_t *k) { memcpy(ram, k, nram); memcpy(tls, k + nram, tlsn); }
static void same(const uint8_t *k, const char *what) {
    uintptr_t skip[2] = {0, 0}; unsigned ns = 0; extern void *ram_slots[2]; for (; ns < 2; ns++) skip[ns] = (uintptr_t)ram_slots[ns];
    for (size_t i = 0; i < nram; i += 8) if (memcmp(ram + i, k + i, 8) && (uintptr_t)(ram + i) != skip[0] && (uintptr_t)(ram + i) != skip[1]) { printf("%s: differs at %#zx\n", what, (size_t)(ram + i - base)); exit(1); }
    for (size_t i = 0; i < tlsn; i++) if (tls[i] != k[nram + i]) { uint64_t x, y; memcpy(&x, tls + (i & ~(size_t)7), 8); memcpy(&y, k + nram + (i & ~(size_t)7), 8); printf("%s: the thread's own memory differs at %#zx: %#llx, was %#llx\n", what, i, (unsigned long long)x, (unsigned long long)y); exit(1); }
}
void *ram_slots[2];
static void say(const char *s) { printf("  %s\n", s); }
static uint8_t *walled(size_t room) { uint8_t *m = mmap(NULL, room + 8192, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); assert(m != MAP_FAILED && !mprotect(m, 4096, PROT_NONE) && !mprotect(m + 4096 + room, 4096, PROT_NONE)); return m + 4096; }
static int lib_cb(struct mc7_hx_lib *l) { struct dl_phdr_info i = {.dlpi_addr = (ElfW(Addr))(uintptr_t)base, .dlpi_name = "/x/libnxhost.so", .dlpi_phdr = phs, .dlpi_phnum = (ElfW(Half))nph}; return mc7_hx_lib_cb(&i, sizeof i, l); }
static void put64(uint8_t *p, uint64_t v) { memcpy(p, &v, 8); }
/* One record at q, its content as the host would write it (nvn_obj.h) where a wrong value could lead out of its arrays; its size. */
static uint32_t record(uint8_t *q, uint32_t op, uint8_t *mem) {
    uint32_t size = 16; int32_t v[70]; for (unsigned i = 0; i < 70; i++) v[i] = (int32_t)(rnd() & 0x3fffffff);
    switch (op) {
    case 8: size = 8 + 4 + 4 + 64 + 8 * 24 + 8 + 8 + 24 + 8; memset(v, 0, sizeof v); break;   /* SET_RT without targets */
    case 11: v[0] = (int)(rnd() % 8); v[1] = (int)(rnd() % 9); size = 16 + 24 * 8; break;
    case 12: case 24: case 33: size = 24; break;
    case 13: case 40: case 45: case 52: size = 16; break;
    case 15: v[0] = (int)(rnd() % 6); v[1] = (int)(rnd() % 8); size = 40; break;   /* (kind 0: the target is the first word of what follows) */
    case 16: v[0] = (int)(rnd() % 16); v[1] = (int)(rnd() % (17 - (unsigned)v[0])); size = 16 + 64; break;
    case 17: v[0] = (int)(rnd() % 16); v[1] = (int)(rnd() % (17 - (unsigned)v[0])); size = 16 + 128; break;
    case 18: v[0] = (int)(rnd() % 16); v[1] = (int)(rnd() % (17 - (unsigned)v[0])); size = 16 + 256; break;
    case 19: case 20: v[0] = (int)(rnd() % 6); v[1] = (int)(rnd() % 16); size = 32; break;
    case 21: case 22: case 35: v[0] = (int)(rnd() % 6); v[1] = (int)(rnd() % 8); v[2] = (int)(rnd() % 9); v[3] = op == 21 && rnd() % 2; { const uint64_t a = (uint64_t)(uintptr_t)(mem + (rnd() % 1000) * 4); memcpy(v + 4, &a, 8); } size = 8 + 24 + 256; break;
    case 23: v[0] = (int)(rnd() % 4); v[1] = (int)(rnd() % 3); size = 32; break;
    case 25: case 26: size = 8 + 8 * (3 + (uint32_t)(rnd() % 12)); break;   /* draws: no command buffer is open, they are walked over */
    case 43: v[0] = (int)(rnd() % 4); size = 40; break;
    case 46: v[0] = (int)(rnd() % 8); v[1] = (int)(rnd() % 9); size = 16 + 64; break;
    case 47: v[0] = (int)(rnd() % 6) | 0x100; v[1] = (int)(rnd() % 40); size = 24; break;
    case 48: size = 16; break;
    case 49: { const uint32_t s = (uint32_t)(rnd() % 6) | (uint32_t)(rnd() % 16) << 16; memcpy(v, &s, 4); size = 24; break; }
    case 50: v[0] = (int)(rnd() % 16); size = 24; break;
    case 53: { const uint32_t n = 4 * (uint32_t)(rnd() % 32); v[0] = (int)(rnd() % 2) | (int)(4 * (rnd() % 32)) << 16; v[1] = (int)n; size = 16 + ((n + 7) & ~7u); break; }
    case 7: { const uint64_t n = 8 * (rnd() % 30); memcpy(v + 2, &n, 8); size = 24 + (uint32_t)n; break; }   /* UPDATE_UB: read where it is */
    default: break;
    }
    memcpy(q, &op, 4); memcpy(q + 4, &size, 4); memcpy(q + 8, v, size - 8 < sizeof v ? size - 8 : sizeof v);
    return size;
}
static void fault(int sig, siginfo_t *i, void *u) {
    const ucontext_t *c = u; const uintptr_t pc = c->uc_mcontext.pc, lr = c->uc_mcontext.regs[30], b = (uintptr_t)base;
    printf("signal %d at address %p: pc %#zx lr %#zx (in the library: %#zx, %#zx)\n", sig, i->si_addr, (size_t)pc, (size_t)lr, (size_t)(pc - b), (size_t)(lr - b)); _exit(1);
}
int main(int argc, char **argv) {
    if (argc < 2) { puts("P118 lib: no library given, nothing tested"); return 0; }
    setvbuf(stdout, NULL, _IONBF, 0); { struct sigaction a = {.sa_sigaction = fault, .sa_flags = SA_SIGINFO}; sigaction(SIGSEGV, &a, NULL); sigaction(SIGBUS, &a, NULL); } mc7_hs_say = say; load(argv[1]); ram_find();
    struct mc7_hx_lib l; memset(&l, 0, sizeof l); lib_cb(&l);
    assert(l.libs == 1 && l.slots[0] == 1 && l.slots[1] == 1); const bool pend = l.hits[MC7_HX_PENDING]; for (unsigned f = 0; f < MC7_HX_FNS; f++) assert(l.hits[f] == 1 || (f == MC7_HX_PENDING && !pend));
    assert((void *)l.fn[MC7_HX_EXEC] == sym("exec") && (!pend || (void *)l.fn[MC7_HX_PENDING] == sym("vka_tex_gw_tbuf_pending")));
    ram_slots[0] = (void *)l.slot[0]; ram_slots[1] = (void *)l.slot[1];
    int (*walk)(const uint8_t *, int) = (int (*)(const uint8_t *, int))(uintptr_t)sym("exec"); int (*ask)(uint64_t, uint64_t) = (int (*)(uint64_t, uint64_t))(uintptr_t)sym("vka_tex_gw_tbuf_pending");
    void (*tb)(uint64_t, uint64_t) = (void (*)(uint64_t, uint64_t))(uintptr_t)sym("vka_tex_gw_tbuf"), (*op)(uint64_t, uint64_t) = (void (*)(uint64_t, uint64_t))(uintptr_t)sym("vka_tex_gw_opaque");
    void (*commit)(uint64_t) = (void (*)(uint64_t))(uintptr_t)sym("vka_tex_gw_commit"); uint64_t (*hash)(uintptr_t, uintptr_t) = (uint64_t (*)(uintptr_t, uintptr_t))(uintptr_t)sym("ft_hash");
    void (*edges)(uint8_t *) = (void (*)(uint8_t *))(uintptr_t)sym("img_edges_take"); uint64_t (*gread)(void *, uintptr_t, size_t) = (uint64_t (*)(void *, uintptr_t, size_t))(uintptr_t)sym("dm_guest_read_mapped");
    uint64_t *done = sym("g_gw_done"); int *stores = sym("g_gw_tb");
    nmali = 14u << 20; mali = walled(nmali); for (size_t i = 0; i < nmali; i += 8) put64(mali + i, rnd());

    /* lists for the walk, each against a wall */
    uint8_t *heap = walled(8192); for (size_t i = 0; i < 8192; i += 8) put64(heap + i, rnd());   /* (texture handles that are read when the list runs) */
    enum { LISTS = 60 }; uint8_t *cmds = walled((size_t)LISTS << 16), *first[LISTS]; unsigned long recs = 0;
    static const uint8_t ops[] = {8, 11, 12, 13, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 33, 35, 40, 43, 45, 46, 47, 48, 49, 50, 52, 53, 7, 19, 49, 49, 49, 47, 47, 50, 26};
    for (unsigned i = 0; i < LISTS; i++) {
        uint8_t *q = cmds + ((size_t)i << 16), *p = q, *lim = q + 60000;
        while (q < lim - 600) {
            if (i > 2 && rnd() % 90 == 0) { const uint32_t h[2] = {3, 16}; memcpy(q, h, 8); put64(q + 8, (uint64_t)(uintptr_t)first[rnd() % 3]); q += 16; }        /* CALL one of the first three */
            else if (rnd() % 120 == 0) { uint8_t *to = q + 16 + 8 * (rnd() % 60); const uint32_t h[2] = {1, 16}; memcpy(q, h, 8); put64(q + 8, (uint64_t)(uintptr_t)to); q = to; }   /* JUMP ahead */
            else q += record(q, ops[rnd() % sizeof ops], heap);
            recs++;
            if (rnd() % 1500 == 0) break;
        }
        const uint32_t h[2] = {0, 8}; memcpy(q, h, 8); q += 8;
        /* moved up to the end of its 64 KiB: the last one's end lies against the wall. Its jumps move with it */
        const size_t used = (size_t)(q - p); uint8_t *np = p + 65536 - used; const uint64_t by = (uint64_t)(np - p);
        for (uint8_t *r = p; r < q;) { uint32_t o, s; memcpy(&o, r, 4); memcpy(&s, r + 4, 4); if (o == 1) { uint64_t t; memcpy(&t, r + 8, 8); put64(r + 8, t + by); r = (uint8_t *)(uintptr_t)t; } else r += s; }
        memmove(np, p, used); first[i] = np;
    }
    { int (*addr)(uint64_t, uint64_t, void *, void *, void *) = (int (*)(uint64_t, uint64_t, void *, void *, void *))(uintptr_t)sym("vka_addr"); assert(!addr(4096, 1, NULL, NULL, NULL)); }   /* (its cache is allocated at the first question: once, before the copy) */
    uint8_t *clean = keep();
    for (unsigned i = 0; i < LISTS; i++) assert(!walk(first[i], 0));
    uint8_t *after = keep(); put(clean); assert(memcmp(clean, after, nram));
    size_t moved = 0; for (size_t i = 0; i < nram; i += 8) moved += memcmp(clean + i, after + i, 8) != 0;

    /* hashes, edges: an image of the host as far as img_edges_take reads it */
    enum { TRIES = 400 }; static uint64_t want[TRIES], e0[TRIES], e1[TRIES]; static uint32_t ed[TRIES]; uint8_t im[0x200]; static uint64_t none[16]; const uint64_t seed = rs;
    for (unsigned pass = 0; pass < 2; pass++) {
        rs = seed;
        for (unsigned i = 0; i < TRIES; i++) {
            const size_t n = i < 80 ? i : rnd() % 40000, a = i & 1 ? nmali - n : rnd() % 60000;
            const uint64_t h = hash((uintptr_t)mali + a, (uintptr_t)mali + a + n);
            memset(im, 0, sizeof im); put64(im + 8, (uint64_t)(uintptr_t)mali + a); put64(im + 0x38, n); put64(im + 0x150, rnd() >> 1); put64(im + 0x158, (uint64_t)(uintptr_t)none); if (n) edges(im);
            if (!pass) { want[i] = h; memcpy(&e0[i], im + 0x178, 8); memcpy(&e1[i], im + 0x180, 8); memcpy(&ed[i], im + 0x188, 4); }
            else assert(h == want[i] && !memcmp(im + 0x178, &e0[i], 8) && !memcmp(im + 0x180, &e1[i], 8) && !memcmp(im + 0x188, &ed[i], 4));
        }
        if (pass) break;
        put(clean);
        uint8_t *got = malloc(nmali); assert(got); memset(got, 1, nmali);
        assert(gread(got, (uintptr_t)mali + 5, 30000) == 8);   /* as on the phone: eight pages "not mapped", zeros */
        for (unsigned i = 0; i < 30000; i++) assert(!got[i]);
        put(clean);
        /* the driver's installer */
        mc7_hr_swap = im_writev; for (size_t i = 0; i < nmali; i += (size_t)2 << 20) mc7_hr_add(mali + i, (size_t)2 << 20);
        assert(!mc7_hx_reads(&l) && mc7_hr_guarded); assert(!mprotect((void *)((uintptr_t)ram & ~(uintptr_t)4095), ((uintptr_t)ram & 4095) + nram, PROT_READ | PROT_WRITE));   /* (the slots' pages were closed again: put() writes there) */
        for (unsigned f = 0; f < MC7_HX_FNS; f++) assert((f == MC7_HX_PENDING && !pend) || !mc7_hx_set(&l, f));
        assert(!pend || (mc7_hp.stores == (void *)stores && mc7_hp.done == (void *)done));
        assert(gread(got, (uintptr_t)mali + 5, 30000) == 0 && !memcmp(got, mali + 5, 30000));
        assert(gread(got, (uintptr_t)mali, nmali) == 0 && !memcmp(got, mali, nmali) && atomic_load(&mc7_hr_n[0]) == 1 && atomic_load(&mc7_hr_n[1]) == 1);
        uint8_t *up = mali + (8u << 20); memset(up, 0, 300000);   /* an upload buffer in the GPU's memory */
        assert(gread(up, (uintptr_t)mali + 77, 100000) == 0 && !memcmp(up, mali + 77, 100000) && atomic_load(&mc7_hr_bounced) == 100000);
        free(got); same(clean, "read");
    }
    put(clean); for (unsigned k = 0; k < 2; k++) *l.slot[k] = k ? (void *)mc7_hr_sys : (void *)mc7_hr_readv;
    for (unsigned i = 0; i < LISTS; i++) assert(!walk(first[i], 0));
    same(after, "walk");
    unsigned long long r2 = 0, w2 = 0; for (unsigned i = 0; i < MC7_HW_SLOTS; i++) { r2 += atomic_load(&mc7_hw[i].records); w2 += atomic_load(&mc7_hw[i].windows); }
    assert(r2 > recs && w2 < r2 / 3);

    /* the look for data (P108), before and after: inside mem_any_mapped, or a function of its own */
    {
        struct mc7_hs_lib q; memset(&q, 0, sizeof q); struct dl_phdr_info i = {.dlpi_addr = (ElfW(Addr))(uintptr_t)base, .dlpi_name = "/x/libnxhost.so", .dlpi_phdr = phs, .dlpi_phnum = (ElfW(Half))nph}; mc7_hs_lib_cb(&i, sizeof i, &q);
        assert(q.hits + q.any_hits == 1); const bool whole = q.any_hits; assert(q.hits ? (void *)q.fn == sym("mem_any_mapped") : (void *)q.any == sym("mem_any"));
        int (*look)(const uint8_t *, const void *) = (int (*)(const uint8_t *, const void *))(uintptr_t)sym("mem_any_mapped"); uint8_t *z = walled(1u << 20); memset(z, 0, 1u << 20);
        for (unsigned pass = 0; pass < 2; pass++) {
            for (unsigned k = 0; k < 900; k++) {
                const size_t len = k < 400 ? k : k % 30 ? rnd() % 9000 : rnd() % (1u << 20); uint8_t *p = z + (1u << 20) - len; const bool data = len && k % 3; uint64_t t[12] = {0}; t[6] = len; t[11] = k & 1 ? (uint64_t)(uintptr_t)p : 1;
                uint8_t *at = data ? p + rnd() % len : NULL; if (at) *at = 5;
                assert(look(p, t) == data); if (whole) assert(((int (*)(const uint8_t *, uint64_t))(uintptr_t)q.any)(p, len) == data); if (at) *at = 0;
            }
            const unsigned long long c = atomic_load(&mc7_hs_calls); assert(pass ? c > 100 : !c); if (!pass) assert(!mc7_hs_patch(whole ? q.any : q.fn, whole));
        }
        printf("P118 lib: the look for data %s: the same answers\n", whole ? "is a function of its own" : "is inside mem_any_mapped");
    }

    /* handles in placed memory: the host reads the ones that are there now, where the system refused and it kept the recorded ones */
    { int (*mem_read)(uint64_t, void *, size_t) = (int (*)(uint64_t, void *, size_t))(uintptr_t)sym("plat_mem_read"); uint32_t h[32]; assert(!mem_read((uint64_t)(uintptr_t)mali + 400, h, sizeof h) && !memcmp(h, mali + 400, sizeof h)); }

    /* the question: the host's own index, asked through the change and straight */
    put(clean); for (unsigned k = 0; k < 2; k++) *l.slot[k] = k ? (void *)mc7_hr_sys : (void *)mc7_hr_readv;
    uint64_t fence = 0; unsigned yes = 0, n = 0; atomic_store(&mc7_hp_at, UINT64_MAX);
    if (!pend) puts("P118 lib: this host answers the texel buffer question by itself");
    for (unsigned i = 0; pend && i < 60000; i++) {
        const unsigned w = (unsigned)(rnd() % 100);
        if (w < 80) { const int a = ask(0, UINT64_MAX), b = mc7_hp.orig(0, UINT64_MAX); assert(a == b); yes += (unsigned)a; n++; const uint64_t at = rnd() % 60 << 14; assert(ask(at, 4096) == mc7_hp.orig(at, 4096)); }
        else if (w < 86 && i < 50000) { if (rnd() % 3) op(rnd() % 60 << 14, 1 + rnd() % 60000); else tb(rnd() % 60 << 14, 1 + rnd() % 60000); }
        else if (w < 95) commit(++fence);
        else if (*done < fence) *done = rnd() % 4 ? *done + 1 : fence;
    }
    assert(!pend || (yes > n / 10 && yes < n && *stores > 100));
    const unsigned long long kept = atomic_load(&mc7_hp_n[0]);
    printf("P118 lib PASS: %lu records of the host's walk (%zu words of its memory changed the same way), %llu read in %llu windows; %u questions, %u yes, %llu answered without a search; %u edges\n", recs, moved, r2, w2, n, yes, kept, (unsigned)TRIES);
    (void)mc7_tm_scan178; (void)mc7_tm_cached182; (void)mc7_hs_install; (void)mc7_hs_format; (void)mc7_hx_install; (void)mc7_hx_format;
    return 0;
}
