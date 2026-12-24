/* SPDX-License-Identifier: GPL-3.0-or-later */
/* P114 (118.40.194): the game's light threads may use the phone's other cores.
 *
 * In both 193 runs all ~110 threads of the game's process, Android's own among them, had the same four cores (mask f0). They used 2.0-2.8 of them and, all together,
 * stood ready to run without one for another 1.7-2.0: a wake-up of 'vk-enc' waited 85 us for a core, 60 times a frame. The other four (70 % of the best one's
 * capacity) had nothing of this process.
 *
 * Whether that can be changed depends on who set it. A mask of the threads themselves can be widened; the cpuset Android puts the process in cannot, not from inside.
 * So this asks first: the log's own thread takes every core and looks at what it got. Only if that is more than the game's threads have, every 30 s each thread that
 * used less than 20 % of a core gets the same cores; the scheduler goes on choosing among them. A thread that uses 28 % or more goes back to the cores it had, and
 * 'vk-replay' and 'vk-enc' are never touched: a slow core under them would cost more than the wait. MC7_FREE_CORES=0: only the line about it. */
#pragma once
#include "mc7_p113_cores.h"

enum { P114_LIGHT = 20, P114_BUSY = 28 };
static unsigned long long p114_mask(int tid) {   /* cores 0-63; 0: cannot be read */
    cpu_set_t s; unsigned long long m = 0; CPU_ZERO(&s);
    if (!sched_getaffinity(tid, sizeof s, &s)) for (unsigned c = 0; c < 64; c++) if (CPU_ISSET(c, &s)) m |= 1ull << c;
    return m;
}
static bool p114_set(int tid, unsigned long long m) {
    cpu_set_t s; CPU_ZERO(&s);
    for (unsigned c = 0; c < 64; c++) if (m >> c & 1) CPU_SET(c, &s);
    return m && !sched_setaffinity(tid, sizeof s, &s);
}
/* The mask a thread of the game gets: 0 = leave it. had: the cores the game's threads came with, all: what can be had. */
static unsigned long long p114_choice(const char *name, unsigned long long now, unsigned long long had, unsigned long long all, double pct) {
    if (!now || !had || (had & all) != had || had == all || !strcmp(name, "vk-replay") || !strcmp(name, "vk-enc")) return 0;
    if (pct < P114_LIGHT && now == had) return all;
    if (pct >= P114_BUSY && now == all) return had;
    return 0;   /* another mask is somebody's choice (the host's scan helpers, a thread the game pinned) */
}
static struct { unsigned long long had, all; bool on, asked; } p114;
/* Called on the log's thread: what it may use, and what the main thread has. */
static void p114_ask(void) {
    if (p114.asked) return;
    p114.asked = true;
    const int me = (int)gettid(); char set[96], s[400]; const char *e = getenv("MC7_FREE_CORES");
    const unsigned long long top = p114_mask(getpid()), mine = p114_mask(me);
    (void)p114_set(me, ~0ull); p114.all = p114_mask(me);
    p114.had = mine != p114.all ? mine : top;   /* 195: the cores this thread came with, as the game's threads did. 194 took the main thread's, which had them all, and stayed off */
    { const int f = open("/proc/self/cpuset", O_RDONLY | O_CLOEXEC); const ssize_t n = f < 0 ? -1 : read(f, set, sizeof set - 1);
      if (f >= 0) close(f);
      set[n > 0 ? n : 0] = 0; set[strcspn(set, "\r\n")] = 0; }
    const bool more = p114.had && p114.all != p114.had && (p114.all & p114.had) == p114.had;
    p114.on = more && !(e && !strcmp(e, "0"));
    snprintf(s, sizeof s, "P114 cores: the main thread has %llx, this one had %llx and got %llx when it asked for all; cpuset '%s': %s", top, mine, p114.all, set,
             p114.on ? "the light threads get the wider mask (MC7_FREE_CORES=0 off)" : more ? "MC7_FREE_CORES=0, left as they are" : "Android keeps the process there, nothing to change from inside");
    if (p113_say) p113_say(s);
}
/* t: each thread's use since the last call, ms long. Returns the threads changed. */
static unsigned p114_window(const struct p113_t *t, unsigned n, uint64_t ms) {
    unsigned wide = 0, back = 0, failed = 0; static unsigned lines;
    if (!p114.on || !ms) return 0;
    for (unsigned i = 0; i < n; i++) {
        char name[32]; p113_file(t[i].tid, "comm", name, sizeof name); name[strcspn(name, "\r\n")] = 0;
        const unsigned long long to = p114_choice(name, p114_mask(t[i].tid), p114.had, p114.all, (double)t[i].run / (double)ms / 1e4);
        if (!to) continue;
        if (!p114_set(t[i].tid, to)) failed++; else if (to == p114.all) wide++; else back++;
    }
    if ((wide || back || failed) && lines < 40 && p113_say) {
        char s[200]; lines++;
        snprintf(s, sizeof s, "P114 cores: %u light threads now on %llx, %u busy ones back on %llx, %u could not be changed", wide, p114.all, back, p114.had, failed);
        p113_say(s);
    }
    return wide + back;
}
