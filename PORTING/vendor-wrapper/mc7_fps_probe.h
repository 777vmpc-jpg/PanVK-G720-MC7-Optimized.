/* SPDX-License-Identifier: GPL-3.0-or-later */
/* P72 / P73 (118.40.124): what limits FC 27's frame rate on this device, and a heat policy.
 *
 * The 12:15 run of 118.40.123 (host 0.2.2.1, 720p handheld) showed 52-58 fps at the start of the match and 30-40 fps five minutes on: the replay
 * thread's recording grew from 12 to 20-26 ms while the CPU clocks fell from 3000/3250 to 1700 MHz (thermal headroom 0.29 -> 0.59, status 0, so no
 * Android throttling signal), and the replay and encoder threads waited 4-6 ms a frame for a core. Texture prepare (the crowd's rows, the host's own
 * work) is 9-13 ms of the 12-26. The log did not say which threads share the four big cores, how busy each core is, or how fast the guest memory the host
 * reads is. This file adds, for FC 27 only, and without touching what is drawn:
 *   P72  every 5 s one line with the busiest threads of the process (CPU % and its user/system split, minor and major faults, the core it ran on, its
 *        affinity mask) and one with every core's busy % when /proc/stat can be read; at the first three placed maps of 1 MiB or more, the read speed of
 *        the placed memory (the memory the host's texture uploads read) against a plain heap buffer. MC7_FPS_PROBE=0 turns it off.
 *   P73  a heat policy on the thermal headroom the telemetry worker already samples every 30 s: from 0.45 up, the GPU clock floor and the ADPF span reports
 *        (DM_VK_GPU_FLOOR, DM_VK_GPU_FLOOR_ADPF, DM_VK_ADPF_SPAN, all live host switches the HAL set at startup) go off, as MC7_POWER_PROFILE=cool does;
 *        back on under 0.40. In the hot phase the frame is limited by the CPU (the GPU idles half of it), and a GPU held at its top clock spends the power the
 *        CPU clusters are being throttled for. 118.40.124 had it on and the 118.40.124 test came back with a bad frame rate (a phone that starts warm, headroom
 *        0.45 at launch, runs in the policy from the first minute, with no CPU boost from the ADPF span either): from 118.40.125 it is OFF unless MC7_SUSTAIN=1;
 *        MC7_SUSTAIN_ON / MC7_SUSTAIN_OFF set the two limits.
 * The HAL defines LOGI and P72_IS_FC() before including this file (the test defines stand-ins). */
#pragma once
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <ctype.h>
#include <dirent.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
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

#define P72_MAXT 256u
#define P72_MAXCPU 16u
#define P72_TOP 8u

struct p72_row { int tid; char name[16]; unsigned long long utime, stime, minflt, majflt; int cpu; };
struct p72_delta { int tid; char name[16]; unsigned long long user, sys, minflt, majflt, mask; int cpu; };
struct p72_cpu { unsigned long long busy, total; };

/* One /proc/<pid>/task/<tid>/stat line. A thread's name may hold spaces and parentheses ("0x1001 Pthread_"), so the fields are counted from the last ')':
 * field 3 is the state letter, 10 minflt, 12 majflt, 14 utime, 15 stime, 39 the core it last ran on. */
static inline bool p72_parse_stat(const char *s, struct p72_row *r) {
    if (!s || !r) return false;
    const char *lp = strchr(s, '('), *rp = strrchr(s, ')');
    if (!lp || !rp || rp < lp) return false;
    memset(r, 0, sizeof *r);
    r->tid = atoi(s);
    size_t n = (size_t)(rp - lp - 1);
    if (n > sizeof r->name - 1) n = sizeof r->name - 1;
    memcpy(r->name, lp + 1, n);
    r->name[n] = 0;
    unsigned long long f[42];
    memset(f, 0, sizeof f);
    const char *p = rp + 1;
    for (unsigned idx = 3; idx <= 41; idx++) {
        while (*p == ' ') p++;
        if (!*p || *p == '\n') break;
        if (idx == 3) { p++; continue; }
        char *e;
        f[idx] = strtoull(p, &e, 10);
        if (e == p) break;
        p = e;
    }
    r->minflt = f[10]; r->majflt = f[12]; r->utime = f[14]; r->stime = f[15]; r->cpu = (int)f[39];
    return r->tid > 0;
}
static inline unsigned p72_read_threads(struct p72_row *rows, unsigned cap) {
    DIR *d = opendir("/proc/self/task");
    if (!d) return 0;
    unsigned n = 0;
    struct dirent *e;
    while (n < cap && (e = readdir(d))) {
        if (e->d_name[0] < '0' || e->d_name[0] > '9') continue;
        char path[96], buf[1024];
        int w = snprintf(path, sizeof path, "/proc/self/task/%s/stat", e->d_name);
        if (w < 0 || (size_t)w >= sizeof path) continue;
        int fd = open(path, O_RDONLY | O_CLOEXEC);
        if (fd < 0) continue;
        ssize_t k;
        do { k = read(fd, buf, sizeof buf - 1); } while (k < 0 && errno == EINTR);
        close(fd);
        if (k <= 0) continue;
        buf[k] = 0;
        if (p72_parse_stat(buf, &rows[n])) n++;
    }
    closedir(d);
    return n;
}
/* What each thread used since the last sample (a thread that is new counts from its start), by thread id. */
static inline unsigned p72_deltas(const struct p72_row *prev, unsigned np, const struct p72_row *cur, unsigned nc, struct p72_delta *out, unsigned cap) {
    unsigned n = 0;
    for (unsigned i = 0; i < nc && n < cap; i++) {
        const struct p72_row *a = NULL;
        for (unsigned j = 0; j < np; j++) if (prev[j].tid == cur[i].tid) { a = &prev[j]; break; }
        struct p72_delta *d = &out[n++];
        memset(d, 0, sizeof *d);
        d->tid = cur[i].tid;
        memcpy(d->name, cur[i].name, sizeof d->name);
        d->cpu = cur[i].cpu;
        d->user = a ? (cur[i].utime >= a->utime ? cur[i].utime - a->utime : 0) : cur[i].utime;
        d->sys = a ? (cur[i].stime >= a->stime ? cur[i].stime - a->stime : 0) : cur[i].stime;
        d->minflt = a ? (cur[i].minflt >= a->minflt ? cur[i].minflt - a->minflt : 0) : cur[i].minflt;
        d->majflt = a ? (cur[i].majflt >= a->majflt ? cur[i].majflt - a->majflt : 0) : cur[i].majflt;
    }
    return n;
}
/* Busiest first (insertion sort: a few dozen threads, every 5 s). */
static inline void p72_sort(struct p72_delta *d, unsigned n) {
    for (unsigned i = 1; i < n; i++) {
        struct p72_delta t = d[i];
        unsigned j = i;
        while (j > 0 && d[j - 1].user + d[j - 1].sys < t.user + t.sys) { d[j] = d[j - 1]; j--; }
        d[j] = t;
    }
}
/* "P72 threads 5.0s: process 214% (user 150 sys 64), 41 threads | 0x1001 Pthread_(11700) 78% u60 s18 mn120 mj0 cpu6 m70 | ..." The % is of one core. */
static inline int p72_format(char *dst, size_t cap, const struct p72_delta *d, unsigned nd, unsigned top, double secs, long hz) {
    if (!dst || cap < 64 || secs <= 0 || hz <= 0) return 0;
    double scale = 100.0 / (secs * (double)hz);
    unsigned long long tu = 0, ts = 0;
    for (unsigned i = 0; i < nd; i++) { tu += d[i].user; ts += d[i].sys; }
    int n = snprintf(dst, cap, "P72 threads %.1fs: process %.0f%% (user %.0f sys %.0f), %u threads", secs, (double)(tu + ts) * scale, (double)tu * scale, (double)ts * scale, nd);
    if (n < 0) return 0;
    if ((size_t)n >= cap) return (int)(cap - 1);
    for (unsigned i = 0; i < nd && i < top; i++) {
        int w = snprintf(dst + n, cap - (size_t)n, " | %s(%d) %.0f%% u%.0f s%.0f mn%llu mj%llu cpu%d m%llx", d[i].name, d[i].tid, (double)(d[i].user + d[i].sys) * scale,
                         (double)d[i].user * scale, (double)d[i].sys * scale, d[i].minflt, d[i].majflt, d[i].cpu, d[i].mask);
        if (w < 0) break;
        if ((size_t)w >= cap - (size_t)n) return (int)(cap - 1);   /* cut where the buffer ends */
        n += w;
    }
    return n;
}
/* /proc/stat: "cpuN user nice system idle iowait irq softirq steal ..." per core; busy = everything but idle and iowait. Returns the highest core number + 1. */
static inline unsigned p72_parse_cpus(const char *text, struct p72_cpu *c, unsigned cap) {
    unsigned n = 0;
    for (const char *p = text; p && *p;) {
        if (!strncmp(p, "cpu", 3) && p[3] >= '0' && p[3] <= '9') {
            unsigned id = 0;
            unsigned long long v[8] = {0};
            int k = sscanf(p, "cpu%u %llu %llu %llu %llu %llu %llu %llu %llu", &id, &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6], &v[7]);
            if (k >= 5 && id < cap) {
                unsigned long long total = 0;
                for (unsigned i = 0; i < 8; i++) total += v[i];
                c[id].total = total;
                c[id].busy = total - v[3] - v[4];
                if (id + 1 > n) n = id + 1;
            }
        }
        const char *nl = strchr(p, '\n');
        if (!nl) break;
        p = nl + 1;
    }
    return n;
}
/* "P72 cpu busy%: 0 12 | 1 8 | ... " from two samples. */
static inline int p72_format_cpus(char *dst, size_t cap, const struct p72_cpu *a, const struct p72_cpu *b, unsigned n) {
    if (!dst || cap < 32) return 0;
    int w = snprintf(dst, cap, "P72 cpu busy%%:");
    if (w < 0) return 0;
    for (unsigned i = 0; i < n; i++) {
        unsigned long long dt = b[i].total >= a[i].total ? b[i].total - a[i].total : 0, db = b[i].busy >= a[i].busy ? b[i].busy - a[i].busy : 0;
        int k = snprintf(dst + w, cap - (size_t)w, " c%u %.0f", i, dt ? 100.0 * (double)db / (double)dt : 0.0);
        if (k < 0) break;
        if ((size_t)k >= cap - (size_t)w) return (int)(cap - 1);
        w += k;
    }
    return w;
}
/* Read speed of a block of memory in MB/s (bytes per microsecond): 8-byte loads over the whole block, four sums apart, nothing the compiler can drop. */
static volatile uint64_t p72_sink;
static inline double p72_read_mbps(const void *p, size_t bytes) {
    const uint64_t *w = (const uint64_t *)p;
    size_t n = bytes / sizeof *w;
    struct timespec a, b;
    clock_gettime(CLOCK_MONOTONIC, &a);
    uint64_t s0 = 0, s1 = 0, s2 = 0, s3 = 0;
    for (size_t i = 0; i + 4 <= n; i += 4) { s0 += w[i]; s1 += w[i + 1]; s2 += w[i + 2]; s3 += w[i + 3]; }
    p72_sink = s0 + s1 + s2 + s3;
    clock_gettime(CLOCK_MONOTONIC, &b);
    double us = (double)(b.tv_sec - a.tv_sec) * 1e6 + (double)(b.tv_nsec - a.tv_nsec) / 1e3;
    return us > 0 ? (double)bytes / us : 0.0;
}
/* The heat policy's state machine: hot from `on` up, cool again under `off`; a headroom that is not a number (the platform answers NaN when asked too
 * often, and the worker reads it every other sample) keeps the state. */
enum { P73_COOL = 0, P73_HOT = 1 };
static inline int p73_step(int state, double headroom, double on, double off) {
    if (!(headroom >= 0.0) || !isfinite(headroom)) return state;
    if (state == P73_COOL && headroom >= on) return P73_HOT;
    if (state == P73_HOT && headroom < off) return P73_COOL;
    return state;
}
static const char *const p73_names[3] = {"DM_VK_GPU_FLOOR", "DM_VK_GPU_FLOOR_ADPF", "DM_VK_ADPF_SPAN"};
/* Hot: the three host switches to 0, the values they had when it began kept to put back (taken again at each beginning, so a value changed meanwhile is the
 * one that returns). Only a variable that exists is written (setenv on a new name may move the environment block under a thread that is reading it; the HAL
 * has set all three at startup). */
static inline void p73_apply(bool hot) {
    static char saved[3][16];
    static bool in_hot;
    if (hot) {
        if (!in_hot) {
            for (unsigned i = 0; i < 3; i++) {
                const char *v = getenv(p73_names[i]);
                int w = snprintf(saved[i], sizeof saved[i], "%s", v ? v : "");
                if (w < 0 || (size_t)w >= sizeof saved[i]) saved[i][0] = 0;
            }
            in_hot = true;
        }
        for (unsigned i = 0; i < 3; i++) if (getenv(p73_names[i])) setenv(p73_names[i], "0", 1);
    } else if (in_hot) {
        for (unsigned i = 0; i < 3; i++) if (saved[i][0] && getenv(p73_names[i])) setenv(p73_names[i], saved[i], 1);
        in_hot = false;
    }
}

/* ---------- the HAL side ---------- */
static atomic_int p72_state = -1;   /* -1 not decided (the title's environment is not there yet), 0 off, 1 on */
static inline bool p72_enabled(void) {
    int o = atomic_load(&p72_state);
    if (o >= 0) return o == 1;
    const char *temp = getenv("DM_TEMP");
    if (!temp || temp[0] != '/') return false;   /* readiness is not gameplay */
    const char *e = getenv("MC7_FPS_PROBE");
    o = P72_IS_FC() && (!e || strcmp(e, "0")) ? 1 : 0;
    atomic_store(&p72_state, o);
    const char *host = getenv("DM_BUILD_COMMIT");
    LOGI("P72 FPS probe (threads, cores, guest memory read speed; P73 heat policy): %s (MC7_FPS_PROBE=0 off); host revision %s, known to the FC policies: %s", o ? "on" : "off",
         host && *host ? host : "-", P72_HOST_KNOWN() ? "yes" : "NO (native fallback: the FC environment is not applied)");
    return o == 1;
}
/* One sample: what the threads and the cores did since the one before (the first call only keeps the counters). */
struct p72_state {
    struct p72_row prev[P72_MAXT], cur[P72_MAXT];
    struct p72_delta dl[P72_MAXT];
    struct p72_cpu pc[P72_MAXCPU], cc[P72_MAXCPU];
    unsigned np, npc;
    bool have, cpu_note;
    struct timespec t0;
    long hz;
};
static void p72_tick(struct p72_state *s) {
    struct timespec t1;
    clock_gettime(CLOCK_MONOTONIC, &t1);
    unsigned nc = p72_read_threads(s->cur, P72_MAXT), ncc = 0;
    char text[8192];
    int fd = open("/proc/stat", O_RDONLY | O_CLOEXEC);
    if (fd >= 0) {
        ssize_t k;
        do { k = read(fd, text, sizeof text - 1); } while (k < 0 && errno == EINTR);
        close(fd);
        if (k > 0) { text[k] = 0; ncc = p72_parse_cpus(text, s->cc, P72_MAXCPU); }
    }
    if (s->have && nc) {
        double secs = (double)(t1.tv_sec - s->t0.tv_sec) + (double)(t1.tv_nsec - s->t0.tv_nsec) / 1e9;
        if (secs > 0.05) {
            unsigned nd = p72_deltas(s->prev, s->np, s->cur, nc, s->dl, P72_MAXT);
            p72_sort(s->dl, nd);
            for (unsigned i = 0; i < nd && i < P72_TOP; i++) {
                cpu_set_t cs;
                CPU_ZERO(&cs);
                if (sched_getaffinity(s->dl[i].tid, sizeof cs, &cs)) continue;
                for (unsigned c = 0; c < 64 && c < CPU_SETSIZE; c++) if (CPU_ISSET(c, &cs)) s->dl[i].mask |= 1ull << c;
            }
            char line[700];
            if (p72_format(line, sizeof line, s->dl, nd, P72_TOP, secs, s->hz) > 0) LOGI("%s", line);
            if (ncc && s->npc == ncc) { if (p72_format_cpus(line, sizeof line, s->pc, s->cc, ncc) > 0) LOGI("%s", line); }
            else if (!ncc && !s->cpu_note) { s->cpu_note = true; LOGI("P72 cpu busy%%: /proc/stat is not readable here"); }
        }
    }
    memcpy(s->prev, s->cur, nc * sizeof s->cur[0]);
    s->np = nc;
    memcpy(s->pc, s->cc, sizeof s->cc);
    s->npc = ncc;
    s->t0 = t1;
    s->have = true;
}
static void *p72_main(void *arg) {
    (void)arg;
    pthread_setname_np(pthread_self(), "mc7-probe");
    (void)setpriority(PRIO_PROCESS, 0, 10);
    static struct p72_state st;
    st.hz = sysconf(_SC_CLK_TCK);
    if (st.hz <= 0) st.hz = 100;
    for (;;) {
        struct timespec nap = {5, 0};
        nanosleep(&nap, NULL);
        p72_tick(&st);
    }
    return NULL;
}
static void p72_start(void) {
    static atomic_int started;
    if (!p72_enabled() || atomic_exchange(&started, 1)) return;
    Dl_info di;
    if (dladdr((void *)p72_main, &di) && di.dli_fname) (void)dlopen(di.dli_fname, RTLD_NOW | RTLD_NODELETE);   /* the thread outlives any unload of this library */
    pthread_t th;
    pthread_attr_t at;
    pthread_attr_init(&at);
    pthread_attr_setdetachstate(&at, PTHREAD_CREATE_DETACHED);
    int rc = pthread_create(&th, &at, p72_main, NULL);
    pthread_attr_destroy(&at);
    LOGI("P72 census thread: %s", rc ? "not started" : "started, one line of threads and one of cores every 5 s");
}
/* A placed map just made (bridge_map2): its read speed, twice (the first pass also makes the page table entries), and a plain heap buffer's. */
static void p72_probe_map(const void *p, size_t len) {
    static atomic_uint n;
    if (!p || len < (1u << 20) || !p72_enabled() || atomic_fetch_add(&n, 1) >= 3) return;
    size_t sz = len > (4u << 20) ? (4u << 20) : len;
    sz &= ~(size_t)63;
    double first = p72_read_mbps(p, sz), second = p72_read_mbps(p, sz), heap = 0;
    void *h = NULL;
    if (!posix_memalign(&h, 64, sz)) {
        memset(h, 1, sz);
        (void)p72_read_mbps(h, sz);
        heap = p72_read_mbps(h, sz);
        free(h);
    }
    LOGI("P72 guest memory read speed: placed map of %zu KiB, %zu KiB read: first pass %.0f MB/s, second %.0f MB/s; a plain heap buffer %.0f MB/s", len >> 10, sz >> 10, first, second, heap);
}
/* The telemetry worker's headroom sample (every 30 s). */
static atomic_int p73_state = P73_COOL;
static atomic_int p73_on_state = -1;
static bool p73_enabled(void) {
    int o = atomic_load(&p73_on_state);
    if (o >= 0) return o == 1;
    if (!p72_enabled()) return false;
    const char *e = getenv("MC7_SUSTAIN"), *power = getenv("MC7_POWER_PROFILE");
    bool cool = power && (!strcmp(power, "cool") || !strcmp(power, "battery"));   /* already off at startup */
    o = e && !strcmp(e, "1") && !cool ? 1 : 0;
    atomic_store(&p73_on_state, o);
    LOGI("P73 heat policy: %s (MC7_SUSTAIN=1 on: GPU clock floor and ADPF span off while the thermal headroom is at or over %.2f, on again under %.2f)", o ? "on" : "off",
         getenv("MC7_SUSTAIN_ON") ? atof(getenv("MC7_SUSTAIN_ON")) : 0.45, getenv("MC7_SUSTAIN_OFF") ? atof(getenv("MC7_SUSTAIN_OFF")) : 0.40);
    return o == 1;
}
static void p73_feed(float headroom) {
    if (!p73_enabled()) return;
    double on = getenv("MC7_SUSTAIN_ON") ? atof(getenv("MC7_SUSTAIN_ON")) : 0.45, off = getenv("MC7_SUSTAIN_OFF") ? atof(getenv("MC7_SUSTAIN_OFF")) : 0.40;
    int s = atomic_load(&p73_state), n = p73_step(s, (double)headroom, on, off);
    if (n == s) return;
    atomic_store(&p73_state, n);
    p73_apply(n == P73_HOT);
    LOGI("P73 heat policy: %s at thermal headroom %.3f (GPU clock floor %s, ADPF span %s)", n == P73_HOT ? "hot" : "cool again", (double)headroom,
         getenv("DM_VK_GPU_FLOOR") ? getenv("DM_VK_GPU_FLOOR") : "-", getenv("DM_VK_ADPF_SPAN") ? getenv("DM_VK_ADPF_SPAN") : "-");
}
