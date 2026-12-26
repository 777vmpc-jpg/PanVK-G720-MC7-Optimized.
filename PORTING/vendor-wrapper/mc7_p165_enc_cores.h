/* SPDX-License-Identifier: GPL-3.0-or-later */
/* P165 (118.40.223): 'vk-enc' may leave the fast cores while they are taken.
 *
 * P113 keeps the thread that hands a frame's commands to the driver on the four fast cores. In the 221 run of Sparking! ZERO, on a phone that was hot from the start,
 * those ran at 1.0 to 1.5 GHz and were full: the thread worked 6 to 7 ms a frame and stood ready without a core for another 7 to 8 (2.5 on the cool phone, the day before,
 * and 1.2 late in the same run), and the recording waited 5 to 7 ms a frame for it. The other four cores ran at 0.6 to 0.9 GHz meanwhile.
 *
 * Whether the thread is better off with all eight then cannot be known from here, so it is measured. Nothing happens while it gets its cores. When it waits nine tenths of
 * what it works or more for 10 s, it has the fast cores and all of them in turns of 5 s, three times each. Compared is the time from ready to done, work and wait, for the
 * same amount of recording ('vk-replay's own work, so that a heavier scene in one turn does not count). All eight stay only if that is a tenth less, and for three
 * minutes; then the fast cores again, and the same question. Neither the game's picture nor its order of work depends on it. MC7_ENC_CORES=0: always the fast ones. */
#pragma once
#include "mc7_p113_cores.h"
#include "mc7_p172_replay_cores.h"

enum { P165_TICK = 5, P165_TURNS = 6, P165_HOLD = 36, P165_LINES = 8 };   /* seconds; turns; ticks */
struct p165_use { unsigned long long run, wait, rec; };                    /* ns: vk-enc on a core and ready without one, vk-replay on a core */
struct p165_t { unsigned slow, turn, hold; bool trial, wide; double part[2], rec[2]; };
/* One tick. u: what was used since the last, ns: how long that was. Returns the cores for the next one (0 fast, 1 all); *won: -1 no result, else the choice. */
static int p165_step(struct p165_t *s, struct p165_use u, unsigned long long ns, int *won) {
    const bool play = ns && u.rec >= ns / 10 && u.run >= ns / 33;   /* recording a third of a second and more every few seconds: not a loading screen */
    *won = -1;
    if (s->hold) { if (!--s->hold) s->wide = false; return s->wide; }
    if (!s->trial) {
        s->slow = play && u.wait * 10 >= u.run * 9 ? s->slow + 1 : 0;
        if (s->slow < 2) return 0;
        *s = (struct p165_t){.trial = true};
        return 0;
    }
    if (!play) { *s = (struct p165_t){0}; return 0; }
    s->part[s->turn & 1] += (double)(u.run + u.wait); s->rec[s->turn & 1] += (double)u.rec;
    if (++s->turn < P165_TURNS) return s->turn & 1;
    const double fast = s->part[0] / s->rec[0], all = s->part[1] / s->rec[1];
    s->trial = false; s->slow = 0; s->turn = 0; s->hold = P165_HOLD; s->wide = all <= fast * 0.9; *won = s->wide;
    return s->wide;
}

static atomic_bool p165_wide;            /* vk-enc has all cores now */
static atomic_int p165_enc, p165_rec;   /* the two threads, once they run (0: not yet, or not to be touched) */
static bool p165_stat(int tid, unsigned long long *run, unsigned long long *wait) {
    char b[96]; return p113_file(tid, "schedstat", b, sizeof b) && sscanf(b, "%llu %llu", run, wait) == 2;
}
/* Every P165_TICK seconds on the driver's own thread. fast: 0 = the cores it has are the fast ones; all: every core the process may have. */
static void p165_tick(unsigned long long all, bool (*set)(int, unsigned long long), unsigned long long (*mask)(int), void (*say)(const char *)) {
    static struct p165_t s; static struct p165_use was; static uint64_t t0; static unsigned long long fast; static int now, lines; static bool off;
    const int enc = atomic_load(&p165_enc), rec = atomic_load(&p165_rec); unsigned long long skip;
    struct p165_use is;
    if (off || !enc || !rec || !all || !p165_stat(enc, &is.run, &is.wait) || !p165_stat(rec, &is.rec, &skip)) return;
    const uint64_t t = p113_now();
    if (!fast) {
        fast = mask(enc);
        if (!fast || fast == all || (fast & all) != fast) { off = true; return; }   /* nothing to choose from */
        was = is; t0 = t; return;
    }
    struct p165_use u = {is.run - was.run, is.wait - was.wait, is.rec - was.rec};
    if (atomic_exchange(&p172_was_wide, false)) u.rec = 0;   /* 232: P172 moved the thread the work is measured by: these 5 s are no measure */
    const unsigned long long ns = (t - t0) * 1000000ull;
    was = is; t0 = t;
    const double f0 = s.part[0], r0 = s.rec[0], f1 = s.part[1], r1 = s.rec[1]; const bool last_all = now == 1;
    int won; const int next = p165_step(&s, u, ns, &won);
    if (next && !now) {   /* 233: as P172, back to the cores it has at this moment */
        const unsigned long long m = mask(enc);
        if (!m || m == all || (m & all) != m) { s = (struct p165_t){0}; return; }
        fast = m;
    }
    if (next != now) { if (set(enc, next ? all : fast)) now = next; else { off = true; atomic_store(&p165_wide, false); if (now) (void)set(enc, fast); return; } }
    atomic_store(&p165_wide, now != 0);
    if (won >= 0 && lines < P165_LINES && say) {
        const double a = f0 / r0, b = (f1 + (last_all ? (double)(u.run + u.wait) : 0)) / (r1 + (last_all ? (double)u.rec : 0)); char l[260]; lines++;
        snprintf(l, sizeof l, "P165 vk-enc waited for a core as long as it worked: from ready to done %.2f of the recording's time on the fast cores, %.2f on all: %s for %d s (MC7_ENC_CORES=0 off)",
                 a, b, won ? "all of them" : "the fast ones stay", P165_HOLD * P165_TICK);
        say(l);
    }
}
