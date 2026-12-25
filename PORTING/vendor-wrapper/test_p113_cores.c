/* P113: the choice of cores, and what each thread used. */
#define _GNU_SOURCE
#include <assert.h>
#include <stdbool.h>
#include <pthread.h>
#include <stdatomic.h>
#include "mc7_p113_cores.h"
static unsigned long long mask(const unsigned *c, unsigned n) { cpu_set_t s; unsigned long long m = 0; if (!p113_pick(c, n, &s)) return 0; for (unsigned i = 0; i < n; i++) if (CPU_ISSET(i, &s)) m |= 1ull << i; return m; }
static atomic_bool stop;
static void *spin(void *a) { pthread_setname_np(pthread_self(), "busy (one) x"); volatile unsigned x = 0; while (!atomic_load(&stop)) x++; return a; }
int main(void) {
    const unsigned phone[8] = {697, 697, 697, 697, 940, 940, 940, 1024}, same[8] = {1024, 1024, 1024, 1024, 1024, 1024, 1024, 1024},
        one[8] = {400, 400, 400, 400, 700, 700, 700, 1024}, two[4] = {300, 300, 1024, 1024}, none[4] = {0}, hole[8] = {500, 500, 0, 0, 1000, 1000, 0, 0};
    assert(mask(phone, 8) == 0xf0); assert(mask(same, 8) == 0); assert(mask(one, 8) == 0); assert(mask(two, 4) == 0xc); assert(mask(none, 4) == 0); assert(mask(hole, 8) == 0x30);
    static struct p113_t a[P113_MAX], b[P113_MAX]; pthread_t t; assert(!pthread_create(&t, NULL, spin, NULL));
    usleep(20000);
    const unsigned na = p113_take(a, P113_MAX); const uint64_t t0 = p113_now(); usleep(400000);
    const unsigned nb = p113_take(b, P113_MAX); const double ms = (double)(p113_now() - t0); assert(na == 2 && nb == 2);
    const unsigned long long whole = b[0].run + b[1].run; p113_since(a, na, b, nb);
    unsigned busy = 0;
    for (unsigned i = 0; i < nb; i++) { char n[32]; assert(p113_file(b[i].tid, "comm", n, sizeof n)); const double pct = (double)b[i].run / ms / 1e4;
        if (!strncmp(n, "busy (one) x", 12)) { busy++; assert(pct > 50 && pct < 130); } else assert(pct < 20); }
    assert(busy == 1 && b[0].run + b[1].run < whole);
    struct p113_t old[1] = {{7, 50}}, is[2] = {{7, 80}, {9, 5}}; p113_since(old, 1, is, 2); assert(is[0].run == 30 && is[1].run == 5);          /* started since then: from its start */
    is[0] = (struct p113_t){7, 20}; p113_since(old, 1, is, 1); assert(is[0].run == 20);                                                      /* the number belongs to a new thread */
    p113_since(old, 0, is, 1); assert(is[0].run == 20);
    atomic_store(&stop, true); pthread_join(t, NULL);
    puts("P113 ok"); return 0;
}
