/* P113: the choice of cores, and the line about the threads. */
#define _GNU_SOURCE
#include <assert.h>
#include "mc7_p113_cores.h"
static unsigned long long mask(const unsigned *c, unsigned n) { cpu_set_t s; unsigned long long m = 0; if (!p113_pick(c, n, &s)) return 0; for (unsigned i = 0; i < n; i++) if (CPU_ISSET(i, &s)) m |= 1ull << i; return m; }
static atomic_bool stop;
static void *spin(void *a) { pthread_setname_np(pthread_self(), "busy (one) x"); volatile unsigned x = 0; while (!atomic_load(&stop)) x++; return a; }
int main(void) {
    const unsigned phone[8] = {697, 697, 697, 697, 940, 940, 940, 1024}, same[8] = {1024, 1024, 1024, 1024, 1024, 1024, 1024, 1024},
        one[8] = {400, 400, 400, 400, 700, 700, 700, 1024}, two[4] = {300, 300, 1024, 1024}, none[4] = {0}, hole[8] = {500, 500, 0, 0, 1000, 1000, 0, 0};
    assert(mask(phone, 8) == 0xf0); assert(mask(same, 8) == 0); assert(mask(one, 8) == 0); assert(mask(two, 4) == 0xc); assert(mask(none, 4) == 0); assert(mask(hole, 8) == 0x30);
    assert(p113_core("12 (a b) c) S 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20 21 22 23 24 25 26 27 28 29 30 31 32 33 34 35 5 0") == 5);
    assert(p113_core("12 (a) S 1 2") == -1); assert(p113_core("") == -1);
    static struct p113_t a[P113_MAX], b[P113_MAX]; char s[1000], cut[230]; pthread_t t; assert(!pthread_create(&t, NULL, spin, NULL));
    usleep(20000);
    const unsigned na = p113_take(a, P113_MAX); const uint64_t t0 = p113_now(); usleep(400000);
    const unsigned nb = p113_take(b, P113_MAX); const uint64_t ms = p113_now() - t0;
    static struct p113_t c[P113_MAX]; memcpy(c, b, sizeof c);
    assert(na == 2 && nb == 2 && p113_line(s, sizeof s, a, na, b, nb, ms) >= 1); puts(s);
    const char *p = strstr(s, "'busy (one) x' "); assert(p); int run = -1, wait = -1, on = -1; unsigned long long m = 0;
    assert(sscanf(p + 15, "%d+%d on %d of %llx", &run, &wait, &on, &m) == 4 && run + wait > 60 && run + wait < 130 && on >= 0 && m);
    p113_line(cut, sizeof cut, a, na, c, nb, ms); assert(strlen(cut) < sizeof cut);   /* a short buffer is not run over */
    assert(!p113_line(s, sizeof s, a, na, c, nb, 0));
    atomic_store(&stop, true); pthread_join(t, NULL);
    puts("P113 ok"); return 0;
}
