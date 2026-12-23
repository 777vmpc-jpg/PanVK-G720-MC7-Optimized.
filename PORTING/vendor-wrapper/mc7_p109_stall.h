/* SPDX-License-Identifier: GPL-3.0-or-later */
/* P109 (118.40.191): who holds the game when nothing reaches the GPU for a while.
 *
 * The 190 logs have stalls of 150 to 670 ms (one of 4 s) in both games in which neither the processor nor the GPU works and no wait the host counts explains
 * them. A thread here looks every 25 ms whether work was handed to the GPU; after 90 ms without any it reads what each thread of the process is doing (state,
 * processor time, pages read back from storage, the kernel function it sleeps in), twice 50 ms apart, and writes one line. Nothing is changed and no other
 * thread is stopped. Between stalls it costs one sleep of 25 ms after another; at most 80 lines a run, one a second. MC7_STALL_LOG=0 off. */
#pragma once
#include <dirent.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

enum { MC7_SW_MAX = 256, MC7_SW_GAP = 90, MC7_SW_IDLE = 8000, MC7_SW_LINES = 80 };
struct mc7_sw_thread { int tid; char name[17], state; unsigned long long cpu, flt; };   /* cpu: clock ticks, flt: major faults */
static atomic_ullong mc7_sw_last;      /* ms of the last hand-over to the GPU */
static atomic_uint mc7_sw_n;
static void (*mc7_sw_say)(const char *);
static uint64_t mc7_sw_now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint64_t)t.tv_sec * 1000u + (uint64_t)t.tv_nsec / 1000000u; }

static size_t mc7_sw_file(const char *path, char *d, size_t cap) {
    const int f = open(path, O_RDONLY | O_CLOEXEC); if (f < 0) { d[0] = 0; return 0; }
    const ssize_t n = read(f, d, cap - 1); close(f);
    d[n > 0 ? n : 0] = 0; return n > 0 ? (size_t)n : 0;
}
/* A line of /proc/<pid>/task/<tid>/stat: the name is between the first '(' and the last ')'. */
static bool mc7_sw_parse(const char *s, struct mc7_sw_thread *t) {
    const char *a = strchr(s, '('), *b = strrchr(s, ')');
    if (!a || !b || b <= a || !b[1]) return false;
    size_t n = (size_t)(b - a - 1); if (n > 16) n = 16;
    memcpy(t->name, a + 1, n); t->name[n] = 0;
    unsigned long long maj, ut, st;
    if (sscanf(b + 1, " %c %*d %*d %*d %*d %*d %*u %*u %*u %llu %*u %llu %llu", &t->state, &maj, &ut, &st) != 4) return false;
    t->tid = atoi(s); t->cpu = ut + st; t->flt = maj; return true;
}
static unsigned mc7_sw_take(struct mc7_sw_thread *t, unsigned cap) {
    DIR *d = opendir("/proc/self/task"); if (!d) return 0;
    unsigned n = 0;
    for (struct dirent *e; n < cap && (e = readdir(d));) {
        if (e->d_name[0] < '0' || e->d_name[0] > '9') continue;
        char p[300], s[512]; snprintf(p, sizeof p, "/proc/self/task/%s/stat", e->d_name);
        if (mc7_sw_file(p, s, sizeof s) && mc7_sw_parse(s, &t[n])) n++;
    }
    closedir(d); return n;
}
static bool mc7_sw_key(const char *n) { return strstr(n, "vk-") || strstr(n, "GameThre") || strstr(n, "RenderTh") || strstr(n, "RHI") || strstr(n, "Render") || strstr(n, "render"); }
/* The line: threads that ran, wait for the storage or the kernel (D), read pages back, and always the replay's and the game's main ones, with where they sleep. */
static unsigned mc7_sw_line(char *d, size_t cap, uint64_t gap, unsigned ms, const struct mc7_sw_thread *a, unsigned na, const struct mc7_sw_thread *b, unsigned nb) {
    static const char *const kinds[] = {"", "  | ran: ", "  | held in the kernel: "};
    const unsigned hz = (unsigned)sysconf(_SC_CLK_TCK) ? (unsigned)sysconf(_SC_CLK_TCK) : 100u;
    unsigned shown = 0; size_t n = 0; unsigned long long flt = 0, cpu = 0;
    const struct mc7_sw_thread *was[MC7_SW_MAX];
    for (unsigned i = 0; i < nb; i++) {
        was[i] = NULL;
        for (unsigned k = 0; k < na && !was[i]; k++) if (a[(i + k) % na].tid == b[i].tid) was[i] = &a[(i + k) % na];
        if (was[i]) { flt += b[i].flt - was[i]->flt; cpu += b[i].cpu - was[i]->cpu; }
    }
    int w = snprintf(d, cap, "P109 nothing for the GPU for %llu ms; in %u ms of it %u threads used %llu ms and read %llu pages back", (unsigned long long)gap, ms, nb, cpu * 1000u / hz, flt);
    n = w > 0 && (size_t)w < cap ? (size_t)w : 0;
    for (unsigned kind = 0; kind < 3; kind++) {
        bool first = true;
        for (unsigned i = 0; i < nb && n + 90 < cap && shown < 24; i++) {
            const unsigned long long c = was[i] ? b[i].cpu - was[i]->cpu : 0, f = was[i] ? b[i].flt - was[i]->flt : 0;
            const bool key = mc7_sw_key(b[i].name), dd = b[i].state == 'D' || (was[i] && was[i]->state == 'D') || f, ran = c || b[i].state == 'R';
            if (kind == 0 ? !key : key || (kind == 1 ? !ran || dd : !dd)) continue;
            char at[64] = "", p[64];
            if (b[i].state != 'R') { snprintf(p, sizeof p, "/proc/self/task/%d/wchan", b[i].tid); if (!mc7_sw_file(p, at, 40) || !strcmp(at, "0")) at[0] = 0; at[strcspn(at, "\r\n")] = 0; }
            w = snprintf(d + n, cap - n, "%s'%s' %c%s%s %llu ms", first ? kind ? kinds[kind] : ": " : ", ", b[i].name, b[i].state, at[0] ? " " : "", at, c * 1000u / hz);
            if (w < 0 || (size_t)w >= cap - n) { d[n] = 0; return shown; }
            n += (size_t)w; first = false; shown++;
            if (f) { w = snprintf(d + n, cap - n, " %llu pages", f); if (w < 0 || (size_t)w >= cap - n) { d[n] = 0; return shown; } n += (size_t)w; }
        }
    }
    return shown;
}
static void *mc7_sw_main(void *arg) {
    (void)arg;
#ifdef CPU_SETSIZE
    (void)pthread_setname_np(pthread_self(), "mc7-stall");
#endif
    struct mc7_sw_thread *t = malloc(2 * MC7_SW_MAX * sizeof *t); if (!t) return NULL;
    unsigned lines = 0; uint64_t said = 0, held = 0, since = 0;   /* since: the hand-over before the stall being followed; held: its last hand-over seen */
    while (lines < MC7_SW_LINES || since) {
        const uint64_t last = atomic_load_explicit(&mc7_sw_last, memory_order_relaxed), now = mc7_sw_now();
        if (since && last != held) {
            char s[96]; snprintf(s, sizeof s, "P109 the GPU has work again after %llu ms", (unsigned long long)(last - since)); mc7_sw_say(s);
            since = 0;
        }
        if (!since && now > last + MC7_SW_GAP && now - last < MC7_SW_IDLE && now - said >= 1000 && lines < MC7_SW_LINES) {
            const unsigned na = mc7_sw_take(t, MC7_SW_MAX); const uint64_t t0 = mc7_sw_now();
            usleep(50000);
            const unsigned nb = mc7_sw_take(t + MC7_SW_MAX, MC7_SW_MAX);
            char s[960];
            if (na && nb) {
                const uint64_t t1 = mc7_sw_now();
                mc7_sw_line(s, sizeof s, t1 - last, (unsigned)(t1 - t0), t, na, t + MC7_SW_MAX, nb); mc7_sw_say(s);
                lines++; said = t1; since = held = last;
            } else { mc7_sw_say("P109 the threads of the process cannot be read: off"); break; }
            continue;
        }
        usleep(25000);
    }
    free(t); return NULL;
}
/* Work was handed to the GPU. The first call starts the thread. */
static void mc7_sw_beat(void) {
    atomic_store_explicit(&mc7_sw_last, mc7_sw_now(), memory_order_relaxed);
    if (atomic_load_explicit(&mc7_sw_n, memory_order_relaxed) || atomic_exchange(&mc7_sw_n, 1)) return;
    const char *e = getenv("MC7_STALL_LOG"); pthread_attr_t at; pthread_t th;
    if ((e && !strcmp(e, "0")) || !mc7_sw_say || pthread_attr_init(&at)) return;
    pthread_attr_setdetachstate(&at, PTHREAD_CREATE_DETACHED);
    const int r = pthread_create(&th, &at, mc7_sw_main, NULL); pthread_attr_destroy(&at);
    char s[128]; snprintf(s, sizeof s, "P109 stall log: %s (90 ms without work for the GPU; MC7_STALL_LOG=0 off)", r ? "no thread" : "on"); mc7_sw_say(s);
}
