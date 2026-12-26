/* SPDX-License-Identifier: GPL-3.0-or-later */
/* P172 (118.40.232): 'vk-replay' may leave the fast cores while they are full.
 *
 * P113 keeps the thread that records every frame on the four fast cores. In the 231 run of FC 27 that is right in play (0.5 ms a frame of standing ready without a
 * core, for 8 of work) and wrong while a match loads: 6 to 8 ms of work and 10 of waiting, the slides at 31 pictures a second with the GPU done after 13 ms. In a long
 * run of 221, on a hot phone, some replays had 20 to 30 ms of work and 25 to 65 of waiting. P165 is for 'vk-enc', looks every 5 s and leaves loading screens out.
 *
 * Here the thread's own times are read four times a second. Two readings in a row with a fifth of the time spent waiting, and four fifths as much waiting as work, and
 * it may use every core the process has. Whether that is better is measured, not assumed: the time from ready to done for one picture, in the second after it against the
 * half second before. Less than a twentieth gained: the fast cores again, and no new try for 10 s, twice as long after each further one like it (160 s at most).
 * Gained: it stays for 4 s, then the fast cores again and the same question, so play never keeps a slow core for long. FC 27 only (the pictures counted are its own).
 * MC7_REPLAY_CORES=0: always the fast ones. */
#pragma once
#include "mc7_p113_cores.h"
#include <stdatomic.h>
#include <stdbool.h>

enum { P172_MS = 250, P172_ASK = 2, P172_LOOK = 4, P172_STAY = 16, P172_HOLD = 40, P172_LOST = 4, P172_LINES = 12 };   /* ms a reading; the rest in readings */
struct p172_use { unsigned long long run, wait; unsigned pics; };           /* ns on a core, ns ready without one, pictures shown */
struct p172_t { unsigned slow, on, hold, lost; bool wide; double before, after, use; unsigned pics; };
/* One reading. Returns the cores until the next (0 fast, 1 all); *said: 1 a try was won, 0 lost, -1 nothing to tell (s->before and s->after hold the two times). */
static int p172_step(struct p172_t *s, struct p172_use u, unsigned long long ns, int *said) {
    *said = -1;
    if (!ns) return s->wide;
    if (!s->wide) {
        if (s->hold) { s->hold--; return 0; }
        if (!u.pics || u.wait * 5 < ns || u.wait * 10 < u.run * 8) { s->slow = 0; s->use = 0; s->pics = 0; return 0; }
        s->use += (double)(u.run + u.wait); s->pics += u.pics;
        if (++s->slow < P172_ASK) return 0;
        s->before = s->use / s->pics; s->wide = true; s->slow = s->on = 0; s->use = 0; s->pics = 0;
        return 1;
    }
    s->on++;
    if (s->on <= P172_LOOK) {
        s->use += (double)(u.run + u.wait); s->pics += u.pics;
        if (s->on < P172_LOOK) return 1;
        s->after = s->pics ? s->use / s->pics : s->before; s->use = 0; s->pics = 0;
        if (s->after <= s->before * 0.95) { s->lost = 0; *said = 1; return 1; }
        *said = 0; s->wide = false; s->hold = P172_HOLD << s->lost; if (s->lost < P172_LOST) s->lost++;
        return 0;
    }
    if (s->on >= P172_STAY) s->wide = false;
    return s->wide;
}

static atomic_int p172_rec;        /* the thread, once it runs with the fast cores (0: not yet, or not to be touched) */
static atomic_uint p172_pics;      /* pictures shown */
static atomic_bool p172_was_wide;  /* since P165 looked last */
static atomic_bool p172_wide, p172_moved;   /* now; since P174 looked last */
static void p172_tick(unsigned long long all, bool (*set)(int, unsigned long long), unsigned long long (*mask)(int), void (*say)(const char *)) {
    static struct p172_t s; static struct p172_use was; static uint64_t t0; static unsigned long long fast; static int now, lines, told; static bool off;
    const int rec = atomic_load(&p172_rec); char b[96]; struct p172_use is;
    if (off || !rec || !all || !p113_file(rec, "schedstat", b, sizeof b) || sscanf(b, "%llu %llu", &is.run, &is.wait) != 2) return;
    const uint64_t t = p113_now(); is.pics = atomic_load_explicit(&p172_pics, memory_order_relaxed);
    if (!fast) {
        fast = mask(rec);
        if (!fast || (fast & all) != fast) { off = true; return; }
        was = is; t0 = t; return;
    }
    const struct p172_use u = {is.run - was.run, is.wait - was.wait, is.pics - was.pics}; const unsigned long long ns = (t - t0) * 1000000ull;
    was = is; t0 = t;
    int said; const int next = p172_step(&s, u, ns, &said);
    if (next || now) { atomic_store(&p172_was_wide, true); atomic_store(&p172_moved, true); }
    if (next && !now) {   /* 233: back to the cores it has at this moment: the app's "Use fast cores" and P174 move it meanwhile */
        const unsigned long long m = mask(rec);
        if (!m || m == all || (m & all) != m) { memset(&s, 0, sizeof s); return; }   /* nothing to choose from */
        fast = m;
    }
    if (next != now) { if (set(rec, next ? all : fast)) now = next; else { off = true; atomic_store(&p172_wide, false); if (now) (void)set(rec, fast); return; } }
    atomic_store(&p172_wide, now != 0);
    if (said >= 0 && said + 1 != told && lines < P172_LINES && say) {   /* told when the answer changes */
        char l[220]; lines++; told = said + 1;
        snprintf(l, sizeof l, "P172 vk-replay without a core: %.1f ms a picture from ready to done on the fast cores, %.1f on all: %s (MC7_REPLAY_CORES=0 off)",
                 s.before / 1e6, s.after / 1e6, said ? "all of them while it lasts" : "the fast ones stay");
        say(l);
    }
}
