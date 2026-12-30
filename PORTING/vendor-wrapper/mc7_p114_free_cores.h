/* SPDX-License-Identifier: GPL-3.0-or-later */
/* P114 (118.40.194): the game's light threads may use the phone's other cores.
 *
 * In both 193 runs all ~110 threads of the game's process, Android's own among them, had the same four cores (mask f0). They used 2.0-2.8 of them and, all together,
 * stood ready to run without one for another 1.7-2.0: a wake-up of 'vk-enc' waited 85 us for a core, 60 times a frame. The other four (70 % of the best one's
 * capacity) had nothing of this process.
 *
 * Whether that can be changed depends on who set it. A mask of the threads themselves can be widened; the cpuset Android puts the process in cannot, not from inside.
 * So this asks first: a thread of the driver's own takes every core and looks at what it got. Only if that is more than the game's threads have, every 30 s each thread that
 * used less than 20 % of a core gets the same cores; the scheduler goes on choosing among them. A thread that uses 28 % or more goes back to the cores it had, and
 * 'vk-replay' and 'vk-enc' are never touched here: a slow core under them would cost more than the wait (while their wait is long, P172 and P165 measure that). MC7_FREE_CORES=0: only the line about it. */
#pragma once
#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <sys/resource.h>
#include "mc7_p165_enc_cores.h"
#include "mc7_p174_own_core.h"

enum { P114_LIGHT = 20, P114_BUSY = 28, P114_EVERY = 30 };
static void (*p114_say)(const char *);
static void (*p114_every)(void), (*p114_tick5)(void);                                             /* told every 30 s */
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
/* P191 (118.40.242): Frostbite's Job0/Job1/Job2 and background upload/PSO helpers may use all 8 Cortex-A725 cores so they never stall main on a condvar while 4 cores sit idle. */
static bool p114_worker(const char *name) {
    static int on = -1;
    if (on < 0) { const char *e = getenv("MC7_JOB_CORES"); on = !(e && !strcmp(e, "0")); }
    if (!on || !name) return false;
    return strstr(name, " Job") || !strcmp(name, "vk-upload") || !strncmp(name, "vk-pso", 6) || !strcmp(name, "vk-prewarm")
        || !strcmp(name, "vk-cslane") || !strcmp(name, "vk-cswarm") || !strcmp(name, "vk-pcache") || !strcmp(name, "dm-giveback");
}
/* The mask a thread of the game gets: 0 = leave it. had: the cores the game's threads came with, all: what can be had. */
static unsigned long long p114_choice(const char *name, unsigned long long now, unsigned long long had, unsigned long long all, double pct) {
    if (!now || !had || (had & all) != had || had == all || !strcmp(name, "vk-replay") || !strcmp(name, "vk-enc")) return 0;
    if (p114_worker(name)) return now == had ? all : 0;
    if (pct < P114_LIGHT && now == had) return all;
    if (pct >= P114_BUSY && now == all) return had;
    return 0;   /* another mask is somebody's choice (the host's scan helpers, a thread the game pinned) */
}
static struct { unsigned long long had, all; bool on, asked; } p114;
/* Called on the driver's thread: what it may use, and what the main thread has. */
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
    if (p114_say) p114_say(s);
}
/* t: each thread's use since the last call, ms long. Returns the threads changed. */
static unsigned p114_window(const struct p113_t *t, unsigned n, uint64_t ms) {
    unsigned wide = 0, back = 0, failed = 0; static unsigned lines;
    if (!p114.on || !ms) return 0;
    for (unsigned i = 0; i < n; i++) {
        char name[32]; p113_file(t[i].tid, "comm", name, sizeof name); name[strcspn(name, "\r\n")] = 0;
        const unsigned long long now = p114_mask(t[i].tid), to = p114_choice(name, p174.on ? p174_with(now) : now, p114.had, p114.all, (double)t[i].run / (double)ms / 1e4);
        if (!to) continue;
        if (!p114_set(t[i].tid, p174_now(to))) failed++; else if (to == p114.all) wide++; else back++;   /* P174: the same without the core it keeps free */
    }
    if ((wide || back || failed) && lines < 6 && p114_say) {
        char s[200]; lines++;
        snprintf(s, sizeof s, "P114 cores: %u light threads now on %llx, %u busy ones back on %llx, %u could not be changed", wide, p174_now(p114.all), back, p174_now(p114.had), failed);
        p114_say(s);
    }
    return wide + back;
}
static void *p114_main(void *arg) {
    (void)arg;
    (void)pthread_setname_np(pthread_self(), "mc7-threads");
    (void)setpriority(PRIO_PROCESS, 0, 10);
    p114_ask();
    struct p113_t *t = p114.on ? malloc(2 * P113_MAX * sizeof *t) : NULL, *was = t, *is = t ? t + P113_MAX : NULL;
    unsigned na = t ? p113_take(was, P113_MAX) : 0;
    if (p114.on) p174_ask(p114.had, p114.all, p114_say);
    if (p114_tick5) p114_tick5();
    for (uint64_t t0 = p113_now(); t || p114_every || p114_tick5;) {
        for (unsigned i = 0; i < P114_EVERY / P165_TICK; i++) {
            for (unsigned k = 0; k < P165_TICK * 1000 / P172_MS; k++) { usleep(P172_MS * 1000); if (p114.on) { p174_unlock(p114_set, p114_mask, p114_say); p172_tick(p114.all, p114_set, p114_mask, p114_say); } }   /* P174, P172 */
            if (p114.on) p165_tick(p114.all, p114_set, p114_mask, p114_say);   /* P165 */
            if (p114.on && p174_trial) p174_tick(p114_set, p114_mask, p114_say);   /* P174 */
            if (p114_tick5) p114_tick5();   /* P199 */
        }
        if (t) {
            const uint64_t now = p113_now(); const unsigned nb = p113_take(is, P113_MAX);
            p113_since(was, na, is, nb); (void)p114_window(is, nb, now - t0);
            t0 = p113_now(); na = p113_take(was, P113_MAX);
        }
        if (p114_every) p114_every();
    }
    free(t); return NULL;
}
static __attribute__((unused)) void p114_start(void) {
    static atomic_uint once; pthread_attr_t at; pthread_t th;
    if (atomic_exchange(&once, 1) || pthread_attr_init(&at)) return;
    pthread_attr_setdetachstate(&at, PTHREAD_CREATE_DETACHED);
    (void)pthread_create(&th, &at, p114_main, NULL); pthread_attr_destroy(&at);
}
