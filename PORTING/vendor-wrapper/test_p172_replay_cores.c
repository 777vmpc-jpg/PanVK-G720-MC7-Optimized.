/* P172: when vk-replay gets all cores, when it goes back, and the whole of it on real threads. */
#define _GNU_SOURCE
#include <assert.h>
#include "mc7_p114_free_cores.h"
#define NS (P172_MS * 1000000ull)
/* a reading of `ms` a picture, run and wait, over a quarter of a second */
static struct p172_use u(double ms, double run, double wait) { const unsigned n = (unsigned)(P172_MS / ms); return (struct p172_use){(unsigned long long)(run * n * 1e6), (unsigned long long)(wait * n * 1e6), n}; }
static atomic_bool stop;
static void *burn(void *a) { pthread_setname_np(pthread_self(), a); if (!strcmp(a, "vk-replay")) atomic_store(&p172_rec, (int)gettid());
    const unsigned long long m = p114_mask((int)gettid()); (void)p114_set((int)gettid(), m & -m);
    /* a picture for every ms of its own work */
    for (struct timespec t; !atomic_load(&stop);) if (!strcmp(a, "vk-replay")) { clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t); atomic_store(&p172_pics, (unsigned)(t.tv_sec * 1000 + t.tv_nsec / 1000000)); }
    return a; }
static char said[4000]; static void say(const char *l) { strncat(said, l, sizeof said - strlen(said) - 1); }
static unsigned sets; static bool refuse; static bool set(int t, unsigned long long m) { sets++; return !refuse && p114_set(t, m); }
int main(void) {
    struct p172_t s = {0}; int w, k;
    /* the 231 run, window by window: play, menus and scenes are left alone */
    static const double left[][3] = {{17.2, 8.0, .5}, {17.9, 1.6, 2.8}, {16.7, 1.6, 2.8}, {17.4, 1.9, 3.2}, {16.6, 1.8, 2.7}, {24.4, 13.5, 7.3}, {28.2, 11.3, 7.3}, {24, 9.2, 3.8}};
    for (unsigned i = 0; i < sizeof left / sizeof *left; i++) for (int n = 0; n < 200; n++) assert(!p172_step(&s, u(left[i][0], left[i][1], left[i][2]), NS, &w) && w < 0);
    /* one full reading alone, a standstill without pictures, no time passed: nothing */
    for (int n = 0; n < 100; n++) { assert(!p172_step(&s, u(32, 7, 10), NS, &w)); assert(!p172_step(&s, u(17, 8, .5), NS, &w)); }
    for (int n = 0; n < 100; n++) assert(!p172_step(&s, (struct p172_use){NS / 4, NS / 2, 0}, NS, &w) && !p172_step(&s, u(32, 7, 10), 0, &w));
    /* its loading screen: all cores after half a second; there, half as slow again without waiting is a gain. 4 s, the question again, and again all */
    memset(&s, 0, sizeof s); assert(!p172_step(&s, u(32, 7, 10), NS, &w) && p172_step(&s, u(32, 7, 10), NS, &w) == 1);
    for (int round = 0; round < 5; round++) {
        for (k = 1; k < P172_STAY; k++) { assert(p172_step(&s, u(20, 10.5, .5), NS, &w) == 1); assert(w == (k == P172_LOOK ? 1 : -1)); }
        assert(!p172_step(&s, u(20, 10.5, .5), NS, &w));
        assert(!p172_step(&s, u(32, 7, 10), NS, &w) && p172_step(&s, u(32, 7, 10), NS, &w) == 1);
    }
    /* loading is over while it has all of them: the fast ones within 4 s, and there it stays */
    for (k = 1; p172_step(&s, u(17, 12, .3), NS, &w); k++) assert(k < P172_STAY);
    for (int n = 0; n < 1000; n++) assert(!p172_step(&s, u(17, 8, .5), NS, &w));
    /* the hot replays of 221 */
    memset(&s, 0, sizeof s); (void)p172_step(&s, u(106, 26.6, 64.8), NS, &w); assert(p172_step(&s, u(106, 26.6, 64.8), NS, &w) == 1);
    /* no gain: back after a second, and each further try later: 10, 20, 40, 80, 160, 160 s */
    memset(&s, 0, sizeof s);
    for (int round = 0; round < 7; round++) {
        const int hold = P172_HOLD << (round < P172_LOST ? round : P172_LOST);
        for (k = 0; !p172_step(&s, u(32, 7, 10), NS, &w); k++) assert(w < 0);
        assert(k == (round ? (P172_HOLD << (round - 1 < P172_LOST ? round - 1 : P172_LOST)) : 0) + 1);
        for (k = 1; p172_step(&s, u(32, 16, 1), NS, &w); k++) assert(w < 0);
        assert(k == P172_LOOK && !w && s.hold == (unsigned)hold);
    }
    /* no picture at all in the second after: no gain */
    memset(&s, 0, sizeof s); (void)p172_step(&s, u(32, 7, 10), NS, &w); (void)p172_step(&s, u(32, 7, 10), NS, &w);
    for (k = 1; p172_step(&s, (struct p172_use){NS / 2, 0, 0}, NS, &w); k++) { }
    assert(k == P172_LOOK && !w);

    const unsigned long long all = p114_mask((int)gettid());
    p172_tick(all, set, p114_mask, say); assert(!sets);                     /* no thread yet */
    if (all & (all - 1)) {   /* two threads that never rest on one core; the others are free */
        const unsigned long long one = all & -all; pthread_t t[2]; assert(!pthread_create(&t[0], NULL, burn, "Job0") && !pthread_create(&t[1], NULL, burn, "vk-replay"));
        while (!atomic_load(&p172_rec)) usleep(1000);
        usleep(20000); const int rec = atomic_load(&p172_rec); assert(p114_mask(rec) == one);
        p172_tick(all, set, p114_mask, say);
        for (int i = 0; i < P172_ASK; i++) { usleep(P172_MS * 1000); p172_tick(all, set, p114_mask, say); }
        assert(sets == 1 && p114_mask(rec) == all && atomic_load(&p172_was_wide));
        for (int i = 0; i < P172_LOOK; i++) { usleep(P172_MS * 1000); p172_tick(all, set, p114_mask, say); }
        puts(said); const bool won = strstr(said, "all of them") != NULL; assert(won || strstr(said, "the fast ones stay")); assert(p114_mask(rec) == (won ? all : one));
        for (int i = P172_LOOK; won && i < P172_STAY; i++) { usleep(20000); p172_tick(all, set, p114_mask, say); }
        assert(p114_mask(rec) == one);                                      /* and back */
        if (won) {   /* the kernel says no: left alone from then on */
            refuse = true; for (int i = 0; i < P172_ASK; i++) { usleep(P172_MS * 1000); p172_tick(all, set, p114_mask, say); }
            const unsigned n = sets; refuse = false; assert(n == 3); for (int i = 0; i < 20; i++) { usleep(20000); p172_tick(all, set, p114_mask, say); } assert(sets == n && p114_mask(rec) == one);
        }
        atomic_store(&stop, true); pthread_join(t[0], NULL); pthread_join(t[1], NULL);
    } else puts("(one core here: only the choice)");
    puts("P172 ok"); return 0;
}
