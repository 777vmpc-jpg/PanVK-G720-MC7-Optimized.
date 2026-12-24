/* SPDX-License-Identifier: GPL-3.0-or-later */
/* P113 (118.40.193): the two threads every frame goes through may run on any fast core.
 *
 * The host records a frame on 'vk-replay' and 'vk-enc' hands it to the driver. P24 kept the first on two cores and the second on two others, so that neither lands
 * on a slow one. On this phone (4 slow, 3 fast, 1 fastest core) that is cores 6-7 and 4-5, next to the game's own threads, which nothing keeps away: in the 192 run
 * of Sparking! ZERO they waited 4-5 and 5-6 ms a frame for one of their two cores. Here both get every core with 80 % of the best one's capacity: the kernel hands a
 * waiting thread to the first of them that is free, and still never to a slow one. MC7_CORES=0: two cores each, as before.
 *
 * And a line every 30 s with the threads that used the most processor time, how long they waited for a core, the cores they may use and the one they are on
 * (MC7_THREAD_LOG=0 off). */
#pragma once
#include <dirent.h>
#include <fcntl.h>
#include <pthread.h>
#include <sched.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <time.h>
#include <unistd.h>

/* The cores of 80 % of the best capacity or more. Returns how many; 0: fewer than two, or no slower core to keep away from. */
static unsigned p113_pick(const unsigned *caps, unsigned n, cpu_set_t *out) {
    unsigned max = 0, fast = 0, slow = 0;
    for (unsigned i = 0; i < n; i++) if (caps[i] > max) max = caps[i];
    CPU_ZERO(out);
    for (unsigned i = 0; i < n; i++) {
        if (!caps[i]) continue;
        if (caps[i] >= max * 80u / 100u) { CPU_SET(i, out); fast++; } else slow++;
    }
    return fast >= 2 && slow ? fast : 0;
}

enum { P113_MAX = 384, P113_TOP = 14, P113_EVERY = 30, P113_LINES = 240 };
struct p113_t { int tid; unsigned long long run, wait; };   /* ns on a core, ns ready to run without one */
static void (*p113_say)(const char *);
static size_t p113_file(int tid, const char *what, char *d, size_t cap) {
    char p[64]; snprintf(p, sizeof p, "/proc/self/task/%d/%s", tid, what);
    const int f = open(p, O_RDONLY | O_CLOEXEC); if (f < 0) { d[0] = 0; return 0; }
    const ssize_t n = read(f, d, cap - 1); close(f);
    d[n > 0 ? n : 0] = 0; return n > 0 ? (size_t)n : 0;
}
static unsigned p113_take(struct p113_t *t, unsigned cap) {
    DIR *d = opendir("/proc/self/task"); if (!d) return 0;
    unsigned n = 0;
    for (struct dirent *e; n < cap && (e = readdir(d));) {
        const int tid = atoi(e->d_name); char s[96];
        if (tid > 0 && p113_file(tid, "schedstat", s, sizeof s) && sscanf(s, "%llu %llu", &t[n].run, &t[n].wait) == 2) t[n++].tid = tid;
    }
    closedir(d); return n;
}
static int p113_core(const char *stat) {   /* field 39 of /proc/<pid>/task/<tid>/stat; the name (field 2) may hold spaces and parentheses */
    const char *p = strrchr(stat, ')'); if (!p) return -1;
    for (unsigned f = 2; f < 39; f++) { p = strchr(p + 1, ' '); if (!p) return -1; }
    return atoi(p + 1);
}
/* b: now, a: ms ago. Threads started since then count from their start. Returns the threads named. */
static unsigned p113_line(char *d, size_t cap, const struct p113_t *a, unsigned na, struct p113_t *b, unsigned nb, uint64_t ms) {
    unsigned long long run = 0, wait = 0; unsigned shown = 0;
    if (!ms || cap < 200) return 0;
    for (unsigned i = 0; i < nb; i++) {
        for (unsigned k = 0; k < na; k++) {
            const struct p113_t *o = &a[(i + k) % na];
            if (o->tid != b[i].tid || o->run > b[i].run || o->wait > b[i].wait) continue;
            b[i].run -= o->run; b[i].wait -= o->wait; break;
        }
        run += b[i].run; wait += b[i].wait;
    }
    const double per = 1e4 / (double)ms / 1e8;   /* ns -> % of one core */
    int w = snprintf(d, cap, "P113 threads, %% of one core in %.0f s: %u used %.0f, waited for a core %.0f", (double)ms / 1000, nb, (double)run * per, (double)wait * per);
    size_t n = w > 0 && (size_t)w < cap ? (size_t)w : 0;
    for (; shown < P113_TOP && shown < nb; shown++) {
        unsigned m = shown;
        for (unsigned i = shown + 1; i < nb; i++) if (b[i].run + b[i].wait > b[m].run + b[m].wait) m = i;
        const struct p113_t t = b[m]; b[m] = b[shown]; b[shown] = t;
        if ((double)(t.run + t.wait) * per < 0.5) break;
        char name[32], stat[512]; cpu_set_t set; unsigned long long mask = 0;
        p113_file(t.tid, "comm", name, sizeof name); name[strcspn(name, "\r\n")] = 0;
        p113_file(t.tid, "stat", stat, sizeof stat);
        if (!sched_getaffinity(t.tid, sizeof set, &set)) for (unsigned c = 0; c < 64; c++) if (CPU_ISSET(c, &set)) mask |= 1ull << c;
        w = snprintf(d + n, cap - n, "%s'%s' %.0f+%.0f on %d of %llx", shown ? ", " : ": ", name, (double)t.run * per, (double)t.wait * per, p113_core(stat), mask);
        if (w < 0 || (size_t)w >= cap - n) { d[n] = 0; break; }
        n += (size_t)w;
    }
    return shown;
}
static uint64_t p113_now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint64_t)t.tv_sec * 1000u + (uint64_t)t.tv_nsec / 1000000u; }
static void (*p113_tick)(void);                                              /* every 5 s */
static void (*p113_window)(const struct p113_t *, unsigned, uint64_t);       /* each thread's use, every 30 s */
static void *p113_main(void *arg) {
    (void)arg;
    (void)pthread_setname_np(pthread_self(), "mc7-threads");
    (void)setpriority(PRIO_PROCESS, 0, 10);
    struct p113_t *t = malloc(2 * P113_MAX * sizeof *t); if (!t) return NULL;
    struct p113_t *was = t, *is = t + P113_MAX;   /* p113_line changes its second list: a fresh one is taken after it */
    for (unsigned l = 0; l < P113_LINES; l++) {
        const uint64_t t0 = p113_now(); const unsigned na = p113_take(was, P113_MAX);
        for (unsigned k = 0; k < P113_EVERY / 5; k++) { sleep(5); if (p113_tick) p113_tick(); }
        const uint64_t ms = p113_now() - t0; const unsigned nb = p113_take(is, P113_MAX); char s[1000];
        if (!na || !nb) { p113_say("P113 the threads of the process cannot be read: off"); break; }
        if (p113_line(s, sizeof s, was, na, is, nb, ms)) p113_say(s);
        if (p113_window) p113_window(is, nb, ms);
    }
    free(t); return NULL;
}
static __attribute__((unused)) void p113_log_start(void) {
    static atomic_uint once; const char *e = getenv("MC7_THREAD_LOG"); pthread_attr_t at; pthread_t th;
    if ((e && !strcmp(e, "0")) || !p113_say || atomic_exchange(&once, 1) || pthread_attr_init(&at)) return;
    pthread_attr_setdetachstate(&at, PTHREAD_CREATE_DETACHED);
    (void)pthread_create(&th, &at, p113_main, NULL); pthread_attr_destroy(&at);
}
