/* SPDX-License-Identifier: GPL-3.0-or-later */
/* P174 (118.40.233): the fastest core is kept free for 'vk-replay', if that shortens the waiting.
 *
 * 'vk-replay' records every frame. In 15 runs of FC 27 and 10 of Sparking! ZERO (host log, windows of 5 s, each run compared with itself), one ms more a frame of standing
 * ready without a core goes with 0.9 ms more a frame in which the GPU has nothing to do: 0.90 (0.73 to 1.07) in FC's scenes, 1.07 (0.64 to 1.47) in Sparking! ZERO's heavy
 * fights. P113 gave it the four fast cores, and the game's threads have the same four.
 *
 * The app's "Use fast cores" locks the thread to the one fastest core and puts the game's own threads on the other fast ones. The rest of the process may still go there,
 * and then the thread cannot leave: in the 231 run, with the switch on, it waited 10 ms a frame for 7 of work on the slides before a match (1.5 without the switch, the
 * middle of 98 such windows) and 5.5 in scenes (1.5). In Sparking! ZERO, at the same GPU time and the same clock of the cores, it cost 4 to 9 pictures a second (185 windows of two runs against
 * 299 without). 234: its masks are undone within a quarter of a second, so the switch may stay as it is.
 *
 * Here the best core (cpu 7 on this phone) is taken from every other thread of the process, and 'vk-replay' keeps all four. The game's threads then share three, so this
 * can lose too: it is measured. 5 s without, 10 s with, 5 s without; what counts is how long 'vk-replay', 'vk-enc' and the busiest thread of the game stood ready without a core.
 * A twelfth less: it stays. Asked again after 60 s, then 120, then 240 while the answer is the same. Windows in which P172 moved the thread, or it hardly worked, do not
 * count. Every game P165 looks at. MC7_OWN_CORE=0: as in 232. */
#pragma once
#include "mc7_p165_enc_cores.h"

enum { P174_TURNS = 4, P174_HOLD = 12, P174_LINES = 8 };   /* readings of 5 s */
struct p174_t { unsigned turn, hold, same; bool on, keep, asked; double w[2]; };
/* One reading: ns 'vk-replay' worked, ns the two stood ready, ns it lasted (0: no measure). Returns whether the core is kept free until the next; *said: 1 it stays so, 0 not, -1 nothing new. */
static bool p174_step(struct p174_t *s, unsigned long long run, unsigned long long wait, unsigned long long ns, int *said) {
    *said = -1;
    const bool good = ns && run * 10 >= ns;
    if (s->hold) { s->hold--; return s->on = s->keep; }
    if (!good) { s->turn = 0; s->w[0] = s->w[1] = 0; return s->on = s->keep; }
    /* turn 0: this reading only opens the trial */
    if (s->turn) s->w[s->on] += (double)wait / (double)ns;
    if (s->turn < P174_TURNS) { s->turn++; return s->on = s->turn == 2 || s->turn == 3; }
    const bool was = s->keep, first = !s->asked;
    s->keep = s->w[1] <= s->w[0] * (11.0 / 12); s->asked = true;
    s->same = first || s->keep != was ? 0 : s->same < 2 ? s->same + 1 : 2;
    s->turn = 0; s->w[0] = s->w[1] = 0; s->hold = P174_HOLD << s->same; *said = s->keep;
    return s->on = s->keep;
}

static unsigned (*p174_cap)(unsigned);                                       /* a core's capacity; NULL: not wanted */
static bool p174_trial = true;                                               /* P191: 3-core trial (off on FC 27 unless MC7_OWN_CORE=1; p174_unlock stays on) */
static struct { unsigned long long had, all, top, rest, light; bool on; } p174;   /* top 0: off */
static unsigned p174_count(unsigned long long m) { return (unsigned)__builtin_popcountll(m); }
static void p174_ask(unsigned long long had, unsigned long long all, void (*say)(const char *)) {
    unsigned best = 0; unsigned long long top = 0; char l[260];
    if (!p174_cap) return;
    for (unsigned c = 0; c < 64; c++) if (had >> c & 1) { const unsigned v = p174_cap(c); if (!v) { top = 0; break; } if (v > best) { best = v; top = 0; } if (v == best) top |= 1ull << c; }
    const bool ok = p174_count(top) == 1 && p174_count(had & ~top) >= 3 && (all & had) == had && all != had;
    if (ok) { p174.had = had; p174.all = all; p174.rest = had & ~top; p174.light = all & ~top; p174.top = top; }
    if (ok) snprintf(l, sizeof l, "P174 the fastest core (%llx) can be kept free for vk-replay, the others on %llx and %llx: measured in play (MC7_OWN_CORE=0 off)", top, p174.rest, p174.light);
    else snprintf(l, sizeof l, "P174: no core to keep free here (fast cores %llx, the best of them %llx): as before", had, top);
    if (say) say(l);
}
/* The same choice with and without the core. A mask that is neither is somebody else's. */
static unsigned long long p174_without(unsigned long long m) { return !p174.top ? m : m == p174.had ? p174.rest : m == p174.all ? p174.light : m; }
static unsigned long long p174_with(unsigned long long m) { return !p174.top ? m : m == p174.rest ? p174.had : m == p174.light ? p174.all : m; }
static unsigned long long p174_now(unsigned long long m) { return p174.on ? p174_without(m) : p174_with(m); }

struct p174_use { int tid; unsigned long long run, wait; };
/* Every thread but 'vk-replay' gets the masks of the moment, and its times are read. */
static unsigned p174_pass(int rec, struct p174_use *u, unsigned cap, bool (*set)(int, unsigned long long), unsigned long long (*mask)(int)) {
    DIR *d = opendir("/proc/self/task"); unsigned n = 0; if (!d) return 0;
    for (struct dirent *e; (e = readdir(d));) {
        const int tid = atoi(e->d_name); if (tid <= 0) continue;
        if (tid != rec) { const unsigned long long m = mask(tid), to = p174_now(m); if (m && to != m) (void)set(tid, to); }
        if (n < cap && p165_stat(tid, &u[n].run, &u[n].wait)) u[n++].tid = tid;
    }
    closedir(d); return n;
}
/* Every P172_MS: the app's switch puts its masks back every 5 s (every second while another app's window is in front). All of them are undone here, so its lock lasts a quarter of a second. */
static void p174_unlock(bool (*set)(int, unsigned long long), unsigned long long (*mask)(int), void (*say)(const char *)) {
    static unsigned told; const int rec = atomic_load(&p165_rec);
    if (!p174.top || !rec || mask(rec) != p174.top) return;
    (void)set(rec, atomic_load(&p172_wide) ? p174.all : p174.had); const bool on = p174.on; p174.on = false; (void)p174_pass(rec, NULL, 0, set, mask);   /* its other mask is the one 'without' */
    if (on) { p174.on = true; (void)p174_pass(rec, NULL, 0, set, mask); }
    if (!(told & (told + 1)) && say) { char l[220]; snprintf(l, sizeof l, "P174 vk-replay was locked to one core by the app (Use fast cores): undone, %u times so far", told + 1); say(l); }
    told++;
}
/* Every P165_TICK seconds, after P165. */
static void p174_tick(bool (*set)(int, unsigned long long), unsigned long long (*mask)(int), void (*say)(const char *)) {
    static struct p174_t s; static struct p174_use a[2][P113_MAX]; static unsigned n[2], cur, lines; static uint64_t t0; static bool enc_wide;
    const int rec = atomic_load(&p165_rec), enc = atomic_load(&p165_enc);
    if (!p174.top || !rec) return;
    const bool moved = atomic_exchange(&p172_moved, false);
    unsigned long long m = mask(rec);
    /* The app gives the two every core when another app's window was in front for a moment: back to the fast ones, unless P172 or P165 has them there */
    if (m == p174.all && !atomic_load(&p172_wide) && !moved) (void)set(rec, p174.had);
    if (enc && !atomic_load(&p165_wide)) { m = mask(enc); if (m == p174.all || m == p174.light) (void)set(enc, p174_now(p174.had)); }
    struct p174_use *const was = a[cur], *const is = a[cur ^ 1]; const unsigned nw = n[cur];
    const uint64_t t = p113_now(); const unsigned ni = n[cur ^ 1] = p174_pass(rec, is, P113_MAX, set, mask);
    unsigned long long run = 0, wait = 0, top = 0, top_wait = 0, enc_wait = 0;
    for (unsigned i = 0; i < ni; i++) for (unsigned k = 0; k < nw; k++) {
        const struct p174_use *o = &was[(i + k) % nw];
        if (o->tid != is[i].tid) continue;
        const unsigned long long r = is[i].run - o->run, w = is[i].wait - o->wait;
        if (is[i].tid == rec) { run = r; wait = w; } else if (is[i].tid == enc) enc_wait = w; else if (r > top) { top = r; top_wait = w; }
        break;
    }
    const bool ew = atomic_load(&p165_wide), same = ew == enc_wide; enc_wide = ew;   /* P165 at a trial of its own */
    top_wait += enc_wait;
    const unsigned long long ns = nw && t0 && !moved && same ? (t - t0) * 1000000ull : 0;
    cur ^= 1; t0 = t;
    const double w0 = s.w[0], w1 = s.w[1]; const bool last = s.on; int said;
    const bool on = p174_step(&s, run, wait + top_wait, ns, &said);
    if (on != p174.on) { p174.on = on; n[cur] = p174_pass(rec, a[cur], P113_MAX, set, mask); t0 = p113_now(); }
    if (said >= 0 && lines < P174_LINES && say) {
        const double x = ns ? (double)(wait + top_wait) / (double)ns : 0; char l[260]; lines++;
        snprintf(l, sizeof l, "P174 vk-replay, vk-enc and the game's busiest thread stood ready without a core %.0f ms a second, with the fastest core kept free for vk-replay %.0f: %s (MC7_OWN_CORE=0 off)",
                 (w0 + (last ? 0 : x)) * 500, (w1 + (last ? x : 0)) * 500, said ? "it stays free" : "shared as before");
        say(l);
    }
}
