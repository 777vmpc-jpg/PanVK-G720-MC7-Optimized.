/* P174: when the core is kept free, what each thread gets, and the whole of it on real threads. */
#define _GNU_SOURCE
#include <assert.h>
#include "mc7_p114_free_cores.h"
#define NS 5000000000ull
static char said[8000]; static void say(const char *l) { strncat(said, l, sizeof said - strlen(said) - 2); strcat(said, "\n"); }
static unsigned cap_phone(unsigned c) { return c == 7 ? 1024 : c > 3 ? 909 : 697; }
static unsigned cap_two(unsigned c) { return c > 5 ? 1024 : 800; }
static unsigned cap_none(unsigned c) { return c == 5 ? 0 : 800; }
/* a trial with these two waits (share of the time); returns the answer, *n: readings until the next trial opens */
static int trial(struct p174_t *s, double without, double with, unsigned *n) {
    int w; bool on = s->on; unsigned k = 0, offs = 0, ons = 0; *n = 0;
    while (s->hold) { on = p174_step(s, NS / 2, 0, NS, &w); assert(w < 0 && on == s->keep); ++*n; }
    on = p174_step(s, NS / 2, NS / 2, NS, &w); assert(!on && w < 0);        /* opens: its own wait does not count */
    for (;; k++) { on ? ons++ : offs++; on = p174_step(s, NS / 2, (unsigned long long)((on ? with : without) * NS), NS, &w); if (w >= 0) break; }
    assert(k == 3 && offs == 2 && ons == 2 && on == (w == 1)); return w;
}
static atomic_bool stop; static atomic_int light;
static void *burn(void *a) { pthread_setname_np(pthread_self(), a); if (!strcmp(a, "vk-replay")) atomic_store(&p165_rec, (int)gettid()); if (!strcmp(a, "vk-enc")) atomic_store(&p165_enc, (int)gettid());
    if (!strcmp(a, "light")) atomic_store(&light, (int)gettid());
    while (!atomic_load(&stop)) { if (!strcmp(a, "light")) usleep(3000); }
    return a; }
static unsigned long long fake[8]; static int tids[8]; static unsigned nt;   /* masks of the phone, on a machine that may have fewer cores */
static unsigned long long *slot(int t) { for (unsigned i = 0; i < nt; i++) if (tids[i] == t) return &fake[i]; assert(nt < 8); tids[nt] = t; fake[nt] = 0xf0; return &fake[nt++]; }
static unsigned sets; static bool set(int t, unsigned long long m) { sets++; *slot(t) = m; return true; }
static unsigned long long mask(int t) { return *slot(t); }
int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0); struct p174_t s = {0}; unsigned n; int w;
    assert(trial(&s, .30, .17, &n) == 1 && n == 0 && s.hold == P174_HOLD);  /* it helps: stays; asked after 60, 120, 240, 240 s */
    assert(trial(&s, .30, .17, &n) == 1 && n == 12); assert(trial(&s, .30, .17, &n) == 1 && n == 24); assert(trial(&s, .30, .17, &n) == 1 && n == 48); assert(trial(&s, .30, .29, &n) == 0 && n == 48);
    assert(trial(&s, .30, .40, &n) == 0 && n == 12 && !s.on); assert(trial(&s, .0, .0, &n) == 1 && n == 24);
    /* loading, a stopped game, P172 at work: no measure, the trial starts again and the last answer holds */
    memset(&s, 0, sizeof s); for (int i = 0; i < 50; i++) assert(!p174_step(&s, NS / 20, NS, NS, &w) && !p174_step(&s, NS, NS, 0, &w) && w < 0 && !s.turn);
    assert(!p174_step(&s, NS / 2, 0, NS, &w) && p174_step(&s, NS / 2, NS / 3, NS, &w) == false + true); assert(!p174_step(&s, 0, 0, NS, &w) && !s.turn && !s.w[0] && !s.asked); assert(trial(&s, .30, .17, &n) == 1);
    /* the phone's cores; two best ones, an unknown one, nothing wider: off */
    p174_ask(0xf0, 0xff, say); assert(!p174.top && !said[0]); p174_cap = cap_two; p174_ask(0xf0, 0xff, say); assert(!p174.top); p174_cap = cap_none; p174_ask(0xf0, 0xff, say); assert(!p174.top);
    p174_cap = cap_phone; p174_ask(0xf0, 0xf0, say); assert(!p174.top && p174_now(0xf0) == 0xf0 && p174_with(0x70) == 0x70);
    p174_ask(0xf0, 0xff, say); assert(p174.top == 0x80 && p174.rest == 0x70 && p174.light == 0x7f && p174_now(0xf0) == 0xf0 && p174_now(0xff) == 0xff && p174_now(0x70) == 0xf0);
    p174.on = true; assert(p174_now(0xf0) == 0x70 && p174_now(0xff) == 0x7f && p174_now(0x30) == 0x30 && p174_now(0x80) == 0x80 && p174_now(0x0f) == 0x0f); p174.on = false;
    /* threads of its own, with the phone's masks */
    pthread_t t[4]; static const char *const names[] = {"vk-replay", "vk-enc", "0x1001 Main", "light"};
    for (int i = 0; i < 4; i++) assert(!pthread_create(&t[i], NULL, burn, (void *)names[i]));
    while (!atomic_load(&p165_rec) || !atomic_load(&p165_enc) || !atomic_load(&light)) usleep(1000);
    const int rec = atomic_load(&p165_rec), enc = atomic_load(&p165_enc), lt = atomic_load(&light); *slot(lt) = 0xff; said[0] = 0;
    #define TICK (usleep(60000), p174_tick(set, mask, say))
    TICK; assert(!p174.on && !sets); TICK; assert(!p174.on); TICK;          /* the first reading, the opening one, 5 s without */
    assert(p174.on && mask(rec) == 0xf0 && mask(enc) == 0x70 && mask(lt) == 0x7f && mask(getpid()) == 0x70);
    *slot(enc) = 0xf0; TICK; assert(p174.on && mask(enc) == 0x70);          /* a thread that came since */
    TICK; assert(!p174.on && mask(rec) == 0xf0 && mask(enc) == 0xf0 && mask(lt) == 0xff && mask(getpid()) == 0xf0); assert(!said[0]);
    TICK; assert(strstr(said, "P174 vk-replay, vk-enc and the game's busiest thread") && p174.on == (strstr(said, "it stays free") != NULL));
    /* the app's undoing: the two back from every core; not while P172 or P165 has them there */
    *slot(rec) = 0xff; *slot(enc) = 0xff; TICK; assert(mask(rec) == 0xf0 && mask(enc) == p174_now(0xf0));
    atomic_store(&p172_wide, true); atomic_store(&p172_moved, true); *slot(rec) = 0xff; TICK; assert(mask(rec) == 0xff); atomic_store(&p172_wide, false); TICK; assert(mask(rec) == 0xf0);
    /* the app's switch: everything it set is undone, with the core kept free and without; said once, then ever more rarely */
    #define UNLOCK p174_unlock(set, mask, say)
    said[0] = 0; const unsigned k = sets; UNLOCK; assert(sets == k && !said[0]);
    for (int on = 0; on < 2; on++) { p174.on = on; *slot(rec) = 0x80; *slot(enc) = 0x70; *slot(getpid()) = 0x70; *slot(lt) = on ? 0x7f : 0xff; UNLOCK;
        assert(p174.on == on && mask(rec) == 0xf0 && mask(enc) == (on ? 0x70u : 0xf0u) && mask(getpid()) == (on ? 0x70u : 0xf0u) && mask(lt) == (on ? 0x7fu : 0xffu)); }
    assert(strstr(said, "Use fast cores")); said[0] = 0; for (int i = 0; i < 1000; i++) { *slot(rec) = 0x80; UNLOCK; assert(mask(rec) == 0xf0); }
    atomic_store(&p172_wide, true); *slot(rec) = 0x80; UNLOCK; assert(mask(rec) == 0xff); atomic_store(&p172_wide, false); *slot(rec) = 0xf0;   /* P172 had it on all of them */
    unsigned lines = 0; for (const char *q = said; (q = strstr(q, "undone")); q++) lines++;
    assert(lines == 8);
    atomic_store(&stop, true); for (int i = 0; i < 4; i++) pthread_join(t[i], NULL);
    puts("P174 ok"); return 0;
}
