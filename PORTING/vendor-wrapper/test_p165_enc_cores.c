/* P165: when vk-enc is measured on other cores, what wins, and the whole of it on real threads. */
#define _GNU_SOURCE
#include <assert.h>
#include "mc7_p114_free_cores.h"
enum { S5 = 5 };
#define NS (S5 * 1000000000ull)
static struct p165_use u(double run, double wait, double rec) { return (struct p165_use){(unsigned long long)(run * 1e9), (unsigned long long)(wait * 1e9), (unsigned long long)(rec * 1e9)}; }
/* a phone where, on the fast cores, the thread waits `wf` of its work and on all it works `ra` as long and waits `wa`; the scene's weight changes every tick */
static int trial(struct p165_t *s, double wf, double ra, double wa, int *ticks) {
    int on = 0, won = -1; *ticks = 0;
    for (int i = 0; won < 0 && i < 100; i++) { const double k = 1 + .5 * (i * 7 % 5) / 5, w = .9 * k; on = p165_step(s, on ? u(w * ra, w * wa, 2 * k) : u(w, w * wf, 2 * k), NS, &won); ++*ticks; }
    return won;
}
static atomic_bool stop;
static void *burn(void *a) { pthread_setname_np(pthread_self(), a); if (!strcmp(a, "vk-enc")) atomic_store(&p165_enc, (int)gettid()); if (!strcmp(a, "vk-replay")) atomic_store(&p165_rec, (int)gettid());
    const unsigned long long m = p114_mask((int)gettid()); (void)p114_set((int)gettid(), m & -m); while (!atomic_load(&stop)) { } return a; }
static char said[2000]; static void say(const char *l) { strncat(said, l, sizeof said - strlen(said) - 1); }
static unsigned sets; static bool refuse; static bool set(int t, unsigned long long m) { sets++; return !refuse && p114_set(t, m); }
int main(void) {
    struct p165_t s = {0}; int won, n;
    /* the cool phone (2.5 ms of waiting for 7 of work) and loading screens: never touched */
    for (int i = 0; i < 1000; i++) { assert(!p165_step(&s, u(1, .36, 2), NS, &won) && won < 0 && !s.trial); assert(!p165_step(&s, u(.1, .9, .2), NS, &won) && won < 0 && !s.trial); }
    /* one slow tick alone starts nothing */
    for (int i = 0; i < 100; i++) { assert(!p165_step(&s, u(1, 1.2, 2), NS, &won) && !s.trial); assert(!p165_step(&s, u(1, .3, 2), NS, &won) && !s.trial); }
    /* hot and full: all eight win when the work gets half as long again but the wait nearly goes; held three minutes, then the fast ones and the question again */
    memset(&s, 0, sizeof s); assert(trial(&s, 1.1, 1.5, .2, &n) == 1 && n == 2 + P165_TURNS && s.wide);
    for (int i = 1; i < P165_HOLD; i++) assert(p165_step(&s, u(1, .1, 2), NS, &won) == 1 && won < 0);
    assert(!p165_step(&s, u(1, .1, 2), NS, &won) && !s.wide && !s.trial);
    /* no gain, or one under a tenth, or slower: the fast ones stay, for three minutes without a new try */
    memset(&s, 0, sizeof s); assert(!trial(&s, 1.1, 1.8, .2, &n)); for (int i = 1; i < P165_HOLD; i++) assert(!p165_step(&s, u(1, 1.5, 2), NS, &won) && !s.trial);
    memset(&s, 0, sizeof s); assert(!trial(&s, 1.0, 3, 1, &n)); memset(&s, 0, sizeof s); assert(!trial(&s, 1.0, 1.8, .05, &n));
    /* a loading screen inside the measurement: thrown away, fast cores */
    memset(&s, 0, sizeof s); (void)p165_step(&s, u(1, 1.2, 2), NS, &won); (void)p165_step(&s, u(1, 1.2, 2), NS, &won); assert(s.trial);
    assert(p165_step(&s, u(1, 1.2, 2), NS, &won) == 1); assert(!p165_step(&s, u(.01, 0, .1), NS, &won) && won < 0 && !s.trial && !s.wide);
    assert(!p165_step(&s, u(1, 1, 1), 0, &won));
    const unsigned long long all = p114_mask((int)gettid());
    p165_tick(all, set, p114_mask, say); assert(!sets);                     /* neither thread there yet */
    if (all & (all - 1)) {   /* two threads that never rest on one core: each waits as long as it runs. The rest of the cores is free */
        const unsigned long long one = all & -all; pthread_t t[2]; assert(!pthread_create(&t[0], NULL, burn, "vk-enc") && !pthread_create(&t[1], NULL, burn, "vk-replay"));
        while (!atomic_load(&p165_enc) || !atomic_load(&p165_rec)) usleep(1000);
        usleep(20000); assert(p114_mask(atomic_load(&p165_enc)) == one);
        for (int i = 0; i < 1 + 2 + P165_TURNS; i++) { p165_tick(all, set, p114_mask, say); if (i < 2 + P165_TURNS) usleep(250000); }
        puts(said); assert(sets >= 5 && strstr(said, "P165 vk-enc waited"));
        const bool wide = strstr(said, "all of them"); assert(p114_mask(atomic_load(&p165_enc)) == (wide ? all : one) && p114_mask(atomic_load(&p165_rec)) == one);
        for (int i = 0; i < P165_HOLD; i++) { usleep(3000); p165_tick(all, set, p114_mask, say); }
        assert(p114_mask(atomic_load(&p165_enc)) == one);                    /* and back */
        refuse = true; for (int i = 0; i < 4; i++) { usleep(250000); p165_tick(all, set, p114_mask, say); }   /* the kernel says no: left alone from then on */
        const unsigned k = sets; refuse = false; for (int i = 0; i < 20; i++) { usleep(2000); p165_tick(all, set, p114_mask, say); } assert(sets == k && p114_mask(atomic_load(&p165_enc)) == one);
        atomic_store(&stop, true); pthread_join(t[0], NULL); pthread_join(t[1], NULL);
    } else puts("(one core here: only the choice)");
    puts("P165 ok"); return 0;
}
