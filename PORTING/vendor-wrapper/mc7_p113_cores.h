/* SPDX-License-Identifier: GPL-3.0-or-later */
/* P113 (118.40.193): the two threads every frame goes through may run on any fast core.
 *
 * The host records a frame on 'vk-replay' and 'vk-enc' hands it to the driver. P24 kept the first on two cores and the second on two others, so that neither lands
 * on a slow one. On this phone (4 slow, 3 fast, 1 fastest core) that is cores 6-7 and 4-5, next to the game's own threads, which nothing keeps away: in the 192 run
 * of Sparking! ZERO they waited 4-5 and 5-6 ms a frame for one of their two cores. Here both get every core with 80 % of the best one's capacity: the kernel hands a
 * waiting thread to the first of them that is free, and still never to a slow one. MC7_CORES=0: two cores each, as before.
 *
 * 206: the line of every 30 s with the busiest threads is gone; each thread's time is still read then, for P114. */
#pragma once
#include <dirent.h>
#include <fcntl.h>
#include <sched.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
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

enum { P113_MAX = 384 };
struct p113_t { int tid; unsigned long long run; };   /* ns on a core */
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
        if (tid > 0 && p113_file(tid, "schedstat", s, sizeof s) && sscanf(s, "%llu", &t[n].run) == 1) t[n++].tid = tid;
    }
    closedir(d); return n;
}
/* b: now, a: before. b becomes what each used in between; a thread started since then counts from its start. */
static void p113_since(const struct p113_t *a, unsigned na, struct p113_t *b, unsigned nb) {
    for (unsigned i = 0; i < nb; i++)
        for (unsigned k = 0; k < na; k++) {
            const struct p113_t *o = &a[(i + k) % na];
            if (o->tid == b[i].tid && o->run <= b[i].run) { b[i].run -= o->run; break; }
        }
}
static uint64_t p113_now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint64_t)t.tv_sec * 1000u + (uint64_t)t.tv_nsec / 1000000u; }
