/* SPDX-License-Identifier: GPL-3.0-or-later */
/* P78: the pool for the host's big blocks and the GOT patch that puts it in the host's library. The stand-in library (test_host_pool_lib.c) is built by the
 * CI step next to this test (-shared -fPIC -Wl,-z,relro,-z,now), as libnxhost_test.so; its directory is the first argument. */
#define _GNU_SOURCE
#include <assert.h>
#include <dlfcn.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include "mc7_host_pool.h"

static void *(*host_alloc)(size_t);
static void (*host_free)(void *);
static unsigned long minflt(void) {
    struct rusage r;
    getrusage(RUSAGE_THREAD, &r);
    return (unsigned long)r.ru_minflt;
}
static void touch(void *p, size_t n) {
    for (size_t i = 0; i < n; i += 4096) ((volatile unsigned char *)p)[i] = (unsigned char)(i >> 12);
}
#ifdef __SANITIZE_ADDRESS__
#define FAULT_ASSERTS 0
#else
#define FAULT_ASSERTS 1
#endif
static void cycles(unsigned n, size_t bytes) {
    for (unsigned i = 0; i < n; i++) {
        void *p = host_alloc(bytes);
        assert(p);
        touch(p, bytes);
        ((volatile unsigned char *)p)[bytes - 1] = 0x5a;   /* the whole requested size is usable */
        host_free(p);
    }
}
struct work { int id; unsigned iters; int bad; };
static void *worker(void *arg) {
    struct work *w = arg;
    unsigned seed = 12345u + (unsigned)w->id * 7919u;
    void *live[3] = {0};
    size_t sz[3] = {0};
    for (unsigned it = 0; it < w->iters; it++) {
        unsigned k = rand_r(&seed) % 3;
        if (live[k]) {
            unsigned char *b = live[k];   /* the canaries the block was given are still there */
            if (b[0] != (unsigned char)(w->id + 1) || b[sz[k] - 1] != (unsigned char)(w->id + 101)) w->bad++;
            host_free(live[k]);
            live[k] = NULL;
        }
        size_t n = ((size_t)1 << 20) + (size_t)(rand_r(&seed) % (19u << 20));
        if (!(rand_r(&seed) & 7)) n = 4096 + rand_r(&seed) % 65536;   /* some small ones go the plain way */
        unsigned char *b = host_alloc(n);
        assert(b);
        b[0] = (unsigned char)(w->id + 1);
        b[n - 1] = (unsigned char)(w->id + 101);
        live[k] = b;
        sz[k] = n;
    }
    for (unsigned k = 0; k < 3; k++) if (live[k]) host_free(live[k]);
    return NULL;
}
int main(int argc, char **argv) {
    assert(argc > 1);
    char path[512];
    snprintf(path, sizeof path, "%s/libnxhost_test.so", argv[1]);
    void *h = dlopen(path, RTLD_NOW);
    assert(h);
    host_alloc = (void *(*)(size_t))dlsym(h, "host_alloc");
    host_free = (void (*)(void *))dlsym(h, "host_free");
    assert(host_alloc && host_free);
#ifdef __SANITIZE_ADDRESS__
    mc7_hp_check_libc = false;
#endif
    mallopt(M_MMAP_THRESHOLD, 256 * 1024);   /* fixed: a big block is mapped and unmapped each time, as scudo does */
    /* nothing installed: every cycle faults in its pages */
    unsigned long f0 = minflt();
    cycles(6, 8u << 20);
    unsigned long base = minflt() - f0;
    if (FAULT_ASSERTS) assert(base >= 6 * 2000);
    /* no library of that name, one without free */
    assert(mc7_hp_install("libnoSuchLibrary") == 1 && !mc7_hp_applied);
    char path2[512];
    snprintf(path2, sizeof path2, "%s/libnxhost_test2.so", argv[1]);
    void *h2 = dlopen(path2, RTLD_NOW);
    assert(h2);
    assert(mc7_hp_install("libnxhost_test2") == 2 && !mc7_hp_applied);
    /* the real one */
    assert(mc7_hp_install("libnxhost_test") == 0 && mc7_hp_applied && mc7_hp_nm >= 1 && mc7_hp_nf >= 1);
    assert(mc7_hp_install("libnxhost_test") == 5);   /* once */
    f0 = minflt();
    cycles(6, 8u << 20);
    unsigned long after = minflt() - f0;
    if (FAULT_ASSERTS) assert(after < base / 4 + 64);   /* the first cycle faults, the other five reuse the block */
    assert(atomic_load(&mc7_hp_n_hit) == 5 && atomic_load(&mc7_hp_n_big) == 6 && atomic_load(&mc7_hp_n_put) == 6);
    printf("  faults of 6 cycles of 8 MiB: %lu without the pool, %lu with it\n", base, after);
    /* two live blocks of a size, both pooled, both come back; a smaller request does not take a bigger block */
    mc7_hp_trim(true);
    void *a = host_alloc(3u << 20), *b = host_alloc(3u << 20);
    assert(a && b && a != b);
    host_free(a);
    host_free(b);
    assert(atomic_load(&mc7_hp_bytes) >= (6u << 20));
    void *c = host_alloc(3u << 20), *d = host_alloc(3u << 20);
    assert((c == a || c == b) && (d == a || d == b) && c != d);
    host_free(c);
    host_free(d);
    unsigned long long hits = atomic_load(&mc7_hp_n_hit);
    void *e = host_alloc(((size_t)3 << 20) / 2);   /* 1.5 MiB: a 3 MiB block is twice too big */
    assert(e && atomic_load(&mc7_hp_n_hit) == hits);
    host_free(e);                                  /* and its own free is pooled too */
    mc7_hp_trim(true);
    assert(atomic_load(&mc7_hp_bytes) == 0 && atomic_load(&mc7_hp_slot[0]) == 0);
    /* sizes outside the range are the allocator's own: not counted, not pooled */
    unsigned long long big = atomic_load(&mc7_hp_n_big);
    void *s = host_alloc(64u << 10), *t = host_alloc(30u << 20);
    assert(s && t && atomic_load(&mc7_hp_n_big) == big);
    host_free(s);
    host_free(t);
    assert(atomic_load(&mc7_hp_bytes) == 0);
    /* more blocks than the pool holds: four slots, 48 MiB at the most, the rest freed */
    void *many[10];
    for (int i = 0; i < 10; i++) { many[i] = host_alloc(8u << 20); assert(many[i]); touch(many[i], 8u << 20); }
    for (int i = 0; i < 10; i++) host_free(many[i]);
    assert(atomic_load(&mc7_hp_bytes) <= MC7_HP_CAP && atomic_load(&mc7_hp_bytes) >= (24u << 20));
    unsigned filled = 0;
    for (unsigned i = 0; i < MC7_HP_SLOTS; i++) if (atomic_load(&mc7_hp_slot[i])) filled++;
    assert(filled == MC7_HP_SLOTS);
    /* a block that waited long enough goes back; a young one stays */
    mc7_hp_idle_s = 3600;
    mc7_hp_trim(false);
    assert(atomic_load(&mc7_hp_bytes) >= (24u << 20));
    mc7_hp_idle_s = 0;
    mc7_hp_trim(false);
    assert(atomic_load(&mc7_hp_bytes) == 0);
    mc7_hp_idle_s = 8;
    /* 240: pressure trims only freed blocks. Keep a caller-owned allocation alive. */
    unsigned char *live=host_alloc(3u<<20);
    assert(live);live[0]=17;live[(3u<<20)-1]=23;
    for(int i=0;i<4;i++){many[i]=host_alloc(9u<<20);assert(many[i]);}
    for(int i=0;i<4;i++)host_free(many[i]);
    assert(atomic_load(&mc7_hp_bytes)>32u<<20);
    for(unsigned level=1;level<=2;level++){
        mc7_hp_pressure(level);
        size_t cap=(size_t)(level==1?32:24)<<20;
        assert(atomic_load(&mc7_hp_limit)==cap&&atomic_load(&mc7_hp_bytes)<=cap);
        assert(!mc7_hp_reserve(cap+1));
        assert(live[0]==17&&live[(3u<<20)-1]==23);
    }
    mc7_hp_pressure(0);assert(atomic_load(&mc7_hp_limit)==MC7_HP_CAP);
    host_free(live);mc7_hp_trim(true);assert(!atomic_load(&mc7_hp_bytes));
    /* the statistics line */
    struct mc7_hp_stats s0, s1;
    memset(&s0, 0, sizeof s0);
    mc7_hp_snapshot(&s1);
    char line[400];
    int w = mc7_hp_format(line, sizeof line, &s0, &s1, 5.0, 9u << 20);
    assert(w > 0 && strstr(line, "P78 host pool:") && strstr(line, "9 MiB waiting") && strlen(line) == (size_t)w);
    assert(mc7_hp_format(line, 20, &s0, &s1, 5.0, 0) == 0);
    /* eight threads, random sizes, canaries in every block */
    pthread_t th[8];
    struct work wk[8];
    for (int i = 0; i < 8; i++) { wk[i] = (struct work){i, 1500, 0}; assert(!pthread_create(&th[i], NULL, worker, &wk[i])); }
    for (int i = 0; i < 8; i++) { pthread_join(th[i], NULL); assert(wk[i].bad == 0); }
    mc7_hp_trim(true);
    assert(atomic_load(&mc7_hp_live) == 0 && atomic_load(&mc7_hp_bytes) == 0);
    printf("  threads: %llu big mallocs, %llu from the pool, %llu kept, %llu dropped\n", (unsigned long long)atomic_load(&mc7_hp_n_big), (unsigned long long)atomic_load(&mc7_hp_n_hit),
           (unsigned long long)atomic_load(&mc7_hp_n_put), (unsigned long long)atomic_load(&mc7_hp_n_drop));
    /* back to the allocator: the library calls malloc again, the pool is not asked */
    mc7_hp_uninstall();
    assert(!mc7_hp_applied);
    big = atomic_load(&mc7_hp_n_big);
    void *u = host_alloc(8u << 20);
    assert(u && atomic_load(&mc7_hp_n_big) == big);
    host_free(u);
    assert(mc7_hp_install("libnxhost_test") == 0);   /* and it can be put in again */
    mc7_hp_uninstall();
    puts("P78: host big-block pool, GOT patch, refusal cases, trim, eight-thread stress passed");
    return 0;
}
