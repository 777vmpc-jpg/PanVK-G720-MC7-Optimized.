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
 *   P74  (118.40.126) memory. The 118.40.125 test showed what the frame rate pays for: the phone started the game with 1.8 GB available and fell to 0.5 GB,
 *        the game's threads took 3,000-6,000 major faults a second, and the replay thread took 30,000-57,000 minor faults a second, 17-20 % of its time in
 *        the kernel. The minor faults are the host's own malloc: with a GPU copy pending over a texture's storage the host reads the whole storage into a
 *        malloc'd block (vka_tex.c gw_content), 8.9 MB (2,176 pages) for the crowd's 16384x34 image, about 20 times a second. Scudo, Android's allocator,
 *        gives a block over 2 MiB straight back to the kernel at free, so each copy faults in 2,176 fresh pages (the same count in the PanVK log).
 *        1. (118.40.129) The allocator's cache cannot keep such a block (scudo's quarantine, see mc7_host_pool.h), so P78 puts the host's big blocks in a pool
 *           in the host's own library instead; the census thread starts it (MC7_HOST_POOL=0 off) and logs its use every 5 s.
 *        2. The census thread logs every 5 s the memory the phone has (MemAvailable, swap, pressure stall times, "other" = what the kernel's counters leave
 *           out: GPU pinned pages, dma-buf, zram), the process's anon / file / shmem / swapped sizes, and what the page faults were (/proc/vmstat where it
 *           can be read); once the swap and reclaim settings. The mappings' sizes (smaps) only with MC7_PROBE_SMAPS=1: reading it stopped the game for
 *           0.5 s in the 118.40.126 test.
 *        3. The placed-map probe also times memcpy out of the map (the host's copy), and the first device logs the memory types the driver offers.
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
#include <malloc.h>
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
#include "mc7_host_pool.h"

#define P72_MAXT 256u
#ifndef M_PURGE
#define M_PURGE (-101)
#endif
#ifndef M_CACHE_SIZE_MAX
#define M_CACHE_SIZE_MAX (-201)
#endif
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
/* The same in MB/s for memcpy (what the host's texture read does: it copies the storage into a malloc'd block); the copy is read back so it stays. */
static inline double p72_copy_mbps(void *dst, const void *src, size_t bytes) {
    struct timespec a, b;
    clock_gettime(CLOCK_MONOTONIC, &a);
    memcpy(dst, src, bytes);
    clock_gettime(CLOCK_MONOTONIC, &b);
    p72_sink = p72_sink + ((const volatile unsigned char *)dst)[bytes / 2];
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


/* ---------- P74: memory ---------- */
/* "Key:   1234 kB" lines of /proc/meminfo and /proc/self/status: the value in kB, -1 when the key is not there. */
static inline long long p74_kv_kb(const char *text, const char *key) {
    if (!text || !key) return -1;
    size_t kl = strlen(key);
    for (const char *p = text; *p;) {
        if (!strncmp(p, key, kl) && p[kl] == ':') return strtoll(p + kl + 1, NULL, 10);
        const char *nl = strchr(p, '\n');
        if (!nl) break;
        p = nl + 1;
    }
    return -1;
}
/* The /proc/pressure files: "some avg10=0.00 avg60=0.00 avg300=0.00 total=0" (and "full ..."): the share of the last 10 s and 60 s the tasks stalled. */
static inline bool p74_psi(const char *text, const char *kind, double *a10, double *a60) {
    if (!text || !kind) return false;
    size_t kl = strlen(kind);
    for (const char *p = text; *p;) {
        const char *nl = strchr(p, '\n');
        if (!strncmp(p, kind, kl) && p[kl] == ' ') {
            const char *q = strstr(p, "avg10="), *r = strstr(p, "avg60=");
            if (q && r && (!nl || (q < nl && r < nl))) { *a10 = atof(q + 6); *a60 = atof(r + 6); return true; }
        }
        if (!nl) break;
        p = nl + 1;
    }
    return false;
}
static inline size_t p74_read_file(const char *path, char *buf, size_t cap) {
    if (!cap) return 0;
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) { buf[0] = 0; return 0; }
    size_t n = 0;
    for (;;) {
        ssize_t k = read(fd, buf + n, cap - 1 - n);
        if (k < 0 && errno == EINTR) continue;
        if (k <= 0) break;
        n += (size_t)k;
        if (n >= cap - 1) break;
    }
    close(fd);
    buf[n] = 0;
    return n;
}
#define P74_MIB(kb) ((long long)(kb) < 0 ? -1LL : (long long)(kb) / 1024)
/* What the kernel's counters leave out of MemTotal: total less free memory, the four LRU lists, unevictable, slab, kernel stacks, page tables and per-cpu
 * memory (the GPU driver's pinned pages, the dma-buf heaps and the compressed swap are in it). In kB, -1 when a counter is not there. */
static inline long long p74_other_kb(const char *mi) {
    static const char *const used[] = {"MemFree", "Active(anon)", "Inactive(anon)", "Active(file)", "Inactive(file)", "Unevictable", "Slab", "KernelStack", "PageTables"};
    long long left = p74_kv_kb(mi, "MemTotal");
    if (left < 0) return -1;
    for (unsigned i = 0; i < sizeof used / sizeof used[0]; i++) {
        long long v = p74_kv_kb(mi, used[i]);
        if (v < 0) return -1;
        left -= v;
    }
    long long pcpu = p74_kv_kb(mi, "Percpu");   /* not in every kernel */
    if (pcpu > 0) left -= pcpu;
    return left;
}
static inline long long p74_sub_mib(long long a_kb, long long b_kb) { return a_kb < 0 || b_kb < 0 ? -1LL : (a_kb - b_kb) / 1024; }
/* "P74 mem: avail 497M free 38M of 7300M cached ..." from the texts of /proc/meminfo, /proc/self/status and the three pressure files (any may be empty),
 * and the allocator's mallinfo2 numbers (v[7] in use, v[8] free, v[4] mapped; NULL = not there). Sizes in MiB, -1 = not readable. */
static inline int p74_format_mem(char *dst, size_t cap, const char *mi, const char *st, const char *pm, const char *pc, const char *pio, const size_t *v) {
    if (!dst || cap < 64) return 0;
    double m10 = -1, m60 = -1, f10 = -1, f60 = -1, c10 = -1, c60 = -1, i10 = -1, i60 = -1;
    (void)p74_psi(pm, "some", &m10, &m60);
    (void)p74_psi(pm, "full", &f10, &f60);
    (void)p74_psi(pc, "some", &c10, &c60);
    (void)p74_psi(pio, "some", &i10, &i60);
    long long other = p74_other_kb(mi), swt = p74_kv_kb(mi, "SwapTotal"), swf = p74_kv_kb(mi, "SwapFree");
    int n = snprintf(dst, cap,
        "P74 mem: avail %lldM free %lldM of %lldM cached %lldM anon %lldM mapped %lldM shmem %lldM | lru file %lld/%lldM anon %lld/%lldM | slab %lldM other %lldM | "
        "swap used %lldM of %lldM | proc rss %lldM anon %lldM file %lldM shmem %lldM swapped %lldM | psi mem some %.1f/%.1f full %.1f/%.1f cpu %.1f/%.1f io %.1f/%.1f",
        P74_MIB(p74_kv_kb(mi, "MemAvailable")), P74_MIB(p74_kv_kb(mi, "MemFree")), P74_MIB(p74_kv_kb(mi, "MemTotal")), P74_MIB(p74_kv_kb(mi, "Cached")),
        P74_MIB(p74_kv_kb(mi, "AnonPages")), P74_MIB(p74_kv_kb(mi, "Mapped")), P74_MIB(p74_kv_kb(mi, "Shmem")),
        P74_MIB(p74_kv_kb(mi, "Active(file)")), P74_MIB(p74_kv_kb(mi, "Inactive(file)")), P74_MIB(p74_kv_kb(mi, "Active(anon)")), P74_MIB(p74_kv_kb(mi, "Inactive(anon)")),
        P74_MIB(p74_kv_kb(mi, "Slab")), P74_MIB(other), p74_sub_mib(swt, swf), P74_MIB(swt),
        P74_MIB(p74_kv_kb(st, "VmRSS")), P74_MIB(p74_kv_kb(st, "RssAnon")), P74_MIB(p74_kv_kb(st, "RssFile")), P74_MIB(p74_kv_kb(st, "RssShmem")),
        P74_MIB(p74_kv_kb(st, "VmSwap")), m10, m60, f10, f60, c10, c60, i10, i60);
    if (n < 0) return 0;
    if ((size_t)n >= cap) return (int)(cap - 1);
    if (v) {
        char tail[128];
        int w = snprintf(tail, sizeof tail, " | malloc in use %zuM free %zuM mapped %zuM", v[7] >> 20, v[8] >> 20, v[4] >> 20);
        if (w > 0 && (size_t)w < cap - (size_t)n) { memcpy(dst + n, tail, (size_t)w + 1); n += w; }   /* whole or not at all */
    }
    return n;
}
/* /proc/vmstat counters (pages) that say where the major faults and the stalls come from: faults served from swap (pswpin) or from file pages the kernel
 * had evicted (workingset_refault_*), and the reclaim the allocating threads did themselves (pgscan / pgsteal direct, allocstall*). A key the kernel
 * does not have reads -1. */
#define P74_VMN 11u
static const char *const p74_vm_keys[P74_VMN] = {"pgmajfault", "pswpin", "pswpout", "workingset_refault_file", "workingset_refault_anon", "pgscan_kswapd", "pgscan_direct",
                                                 "pgsteal_kswapd", "pgsteal_direct", "allocstall", "compact_stall"};
static inline void p74_vm_parse(const char *text, long long *v) {
    for (unsigned i = 0; i < P74_VMN; i++) v[i] = -1;
    for (const char *p = text; p && *p;) {
        const char *nl = strchr(p, '\n'), *sp = strchr(p, ' ');
        if (sp && (!nl || sp < nl)) {
            size_t kl = (size_t)(sp - p);
            long long val = strtoll(sp + 1, NULL, 10);
            for (unsigned i = 0; i < P74_VMN; i++) {
                size_t l = strlen(p74_vm_keys[i]);
                bool sum = !strcmp(p74_vm_keys[i], "allocstall");   /* allocstall_normal, allocstall_movable, ...: all of them */
                if (kl >= l && !strncmp(p, p74_vm_keys[i], l) && (kl == l || (sum && p[l] == '_'))) v[i] = (v[i] < 0 ? 0 : v[i]) + val;
            }
        }
        if (!nl) break;
        p = nl + 1;
    }
}
static inline double p74_rate(long long a, long long b, double secs) { return (a < 0 || b < a || secs <= 0) ? -1.0 : (double)(b - a) / secs; }
/* "P74 vm 5.0s (pages/s): majfault 5500 swapin 4800 swapout 900 refault file 600 anon 4700 | scan kswapd ... " from two samples; -1 = not there. */
static inline int p74_format_vm(char *dst, size_t cap, const long long *a, const long long *b, double secs) {
    if (!dst || cap < 64 || secs <= 0) return 0;
    double r[P74_VMN];
    for (unsigned i = 0; i < P74_VMN; i++) r[i] = p74_rate(a[i], b[i], secs);
    int n = snprintf(dst, cap, "P74 vm %.1fs (pages/s): majfault %.0f swapin %.0f swapout %.0f refault file %.0f anon %.0f | scan kswapd %.0f direct %.0f | steal kswapd %.0f direct %.0f | "
                     "direct-reclaim stalls %.1f compaction stalls %.1f", secs, r[0], r[1], r[2], r[3], r[4], r[5], r[6], r[7], r[8], r[9], r[10]);
    if (n < 0) return 0;
    return (size_t)n >= cap ? (int)(cap - 1) : n;
}
/* A text from /proc on one line: runs of white space become one space, a line end " | ", none at the ends. */
static inline void p74_squeeze(char *dst, size_t cap, const char *text) {
    if (!cap) return;
    size_t o = 0;
    bool sp = false, nl = false;
    for (const char *p = text ? text : ""; *p && o + 4 < cap; p++) {
        if (*p == '\n') { nl = true; continue; }
        if (*p == ' ' || *p == '\t' || *p == '\r') { sp = true; continue; }
        if (o) {
            if (nl) { memcpy(dst + o, " | ", 3); o += 3; }
            else if (sp) dst[o++] = ' ';
        }
        nl = sp = false;
        dst[o++] = *p;
    }
    dst[o] = 0;
}
/* /sys/block/zram0/mm_stat: "orig_data_size compr_data_size mem_used_total mem_limit mem_used_max same_pages pages_compacted ..." in bytes; the swap's size
 * before and after compression and the RAM it takes. Returns false when the text does not start with three numbers. */
static inline bool p74_zram_line(char *dst, size_t cap, const char *text) {
    unsigned long long orig = 0, compr = 0, used = 0;
    if (!dst || cap < 64 || !text || sscanf(text, "%llu %llu %llu", &orig, &compr, &used) != 3) return false;
    int n = snprintf(dst, cap, "P74 zram: swap holds %lluM, compressed to %lluM, taking %lluM of RAM", orig >> 20, compr >> 20, used >> 20);
    return n > 0 && (size_t)n < cap;
}
/* VkMemoryPropertyFlags as words: bit 0 device-local, 1 host-visible, 2 host-coherent, 3 host-cached, 4 lazily-allocated, 5 protected (the rest in hex). */
static inline void p74_flag_words(char *dst, size_t cap, unsigned f) {
    static const char *const names[6] = {"device-local", "host-visible", "host-coherent", "host-cached", "lazily-allocated", "protected"};
    if (!cap) return;
    size_t o = 0;
    dst[0] = 0;
    for (unsigned i = 0; i < 6; i++) {
        if (!(f & (1u << i))) continue;
        int w = snprintf(dst + o, cap - o, "%s%s", o ? "+" : "", names[i]);
        if (w < 0 || (size_t)w >= cap - o) return;
        o += (size_t)w;
    }
    if (f & ~63u) {
        int w = snprintf(dst + o, cap - o, "%s0x%x", o ? "+" : "", f & ~63u);
        if (w > 0 && (size_t)w < cap - o) o += (size_t)w;
    }
    if (!o) snprintf(dst, cap, "none");
}
/* "P74 memory: 1 heaps, 3 types | heap0 7160M device-local | type0 heap0 0x7 device-local+host-visible+host-coherent | ..." from the Vulkan numbers of the
 * physical device's memory properties: what kinds of memory the driver offers (a cached type would let the host read guest memory fast). */
static inline int p74_format_memtypes(char *dst, size_t cap, unsigned nheaps, const unsigned long long *hsize, const unsigned *hflags, unsigned ntypes,
                                      const unsigned *tflags, const unsigned *theap) {
    if (!dst || cap < 64) return 0;
    int n = snprintf(dst, cap, "P74 memory: %u heaps, %u types", nheaps, ntypes);
    if (n < 0) return 0;
    if ((size_t)n >= cap) return (int)(cap - 1);
    for (unsigned i = 0; i < nheaps; i++) {
        int w = snprintf(dst + n, cap - (size_t)n, " | heap%u %lluM%s", i, hsize[i] >> 20, (hflags[i] & 1u) ? " device-local" : "");
        if (w < 0 || (size_t)w >= cap - (size_t)n) { dst[n] = 0; return n; }
        n += w;
    }
    for (unsigned i = 0; i < ntypes; i++) {
        char words[96];
        p74_flag_words(words, sizeof words, tflags[i]);
        int w = snprintf(dst + n, cap - (size_t)n, " | type%u heap%u 0x%x %s", i, theap[i], tflags[i], words);
        if (w < 0 || (size_t)w >= cap - (size_t)n) { dst[n] = 0; return n; }
        n += w;
    }
    return n;
}
/* smaps, grouped by what a mapping is called, to say where the process's memory is (and which of it was swapped out). */
#define P74_MAXG 1024u   /* an Android process maps hundreds of libraries: a group per name and permissions */
struct p74_group { char name[48]; unsigned long long rss, pss, swap; unsigned n; };
struct p74_smaps { struct p74_group g[P74_MAXG]; unsigned ng; unsigned long long vmas; };
/* The label of one header line of smaps ("start-end perms offset dev inode   path"): "[anon:scudo:primary] rw-", "libnxhost.so r-x", "memfd:x rw-",
 * "[anon] rw-"; runs of digits in a file's name are folded to '#' so a numbered pool file counts as one group. */
static inline void p74_label(const char *line, char *out, size_t cap) {
    char perms[8] = "";
    int used = 0;
    if (sscanf(line, "%*s %7s %*s %*s %*s %n", perms, &used) < 1 || used <= 0) { snprintf(out, cap, "[?]"); return; }
    perms[3] = 0;
    const char *path = line + used;
    while (*path == ' ') path++;
    char name[96];
    size_t pl = strcspn(path, "\n");
    if (pl >= sizeof name) pl = sizeof name - 1;
    memcpy(name, path, pl);
    name[pl] = 0;
    char *del = strstr(name, " (deleted)");
    if (del) *del = 0;
    char lab[110];
    if (!name[0]) snprintf(lab, sizeof lab, "[anon] %s", perms);
    else if (!strncmp(name, "[stack", 6)) snprintf(lab, sizeof lab, "[stack] %s", perms);
    else if (name[0] == '[') snprintf(lab, sizeof lab, "%s %s", name, perms);
    else {
        const char *base = strrchr(name, '/');
        base = base ? base + 1 : name;
        snprintf(lab, sizeof lab, "%s %s", base, perms);
    }
    size_t o = 0;
    for (size_t i = 0; lab[i] && o + 1 < cap; i++) {
        if (lab[i] >= '0' && lab[i] <= '9' && lab[0] != '[') {
            if (o == 0 || out[o - 1] != '#') out[o++] = '#';
        } else out[o++] = lab[i];
    }
    out[o] = 0;
}
static inline struct p74_group *p74_group_of(struct p74_smaps *s, const char *label) {
    for (unsigned i = 0; i < s->ng; i++) if (!strncmp(s->g[i].name, label, sizeof s->g[i].name - 1)) return &s->g[i];
    if (s->ng >= P74_MAXG - 1) {   /* the last slot takes what does not fit, under its own name */
        if (s->ng == P74_MAXG - 1) {
            struct p74_group *o = &s->g[s->ng++];
            memset(o, 0, sizeof *o);
            snprintf(o->name, sizeof o->name, "[others]");
        }
        return &s->g[P74_MAXG - 1];
    }
    struct p74_group *g = &s->g[s->ng++];
    memset(g, 0, sizeof *g);
    snprintf(g->name, sizeof g->name, "%.*s", (int)(sizeof g->name - 1), label);   /* a longer label is cut (and compared cut) */
    return g;
}
/* One line of smaps at a time: a header starts the group the next Rss / Pss / Swap lines count into. */
static inline void p74_smaps_line(struct p74_smaps *s, struct p74_group **cur, const char *line) {
    if ((line[0] >= '0' && line[0] <= '9') || (line[0] >= 'a' && line[0] <= 'f')) {
        char lab[64];
        p74_label(line, lab, sizeof lab);
        *cur = p74_group_of(s, lab);
        (*cur)->n++;
        s->vmas++;
    } else if (*cur) {
        if (!strncmp(line, "Rss:", 4)) (*cur)->rss += strtoull(line + 4, NULL, 10);
        else if (!strncmp(line, "Pss:", 4)) (*cur)->pss += strtoull(line + 4, NULL, 10);
        else if (!strncmp(line, "Swap:", 5)) (*cur)->swap += strtoull(line + 5, NULL, 10);
    }
}
static inline void p74_smaps_text(struct p74_smaps *s, const char *text) {
    struct p74_group *cur = NULL;
    for (const char *p = text; *p;) {
        char line[512];
        size_t n = strcspn(p, "\n");
        size_t c = n >= sizeof line ? sizeof line - 1 : n;
        memcpy(line, p, c);
        line[c] = 0;
        p74_smaps_line(s, &cur, line);
        p += n;
        if (*p == '\n') p++;
    }
}
static inline bool p74_smaps_read(struct p74_smaps *s, const char *path) {
    FILE *f = fopen(path, "re");
    if (!f) return false;
    struct p74_group *cur = NULL;
    char line[4096];
    while (fgets(line, sizeof line, f)) p74_smaps_line(s, &cur, line);
    fclose(f);
    return true;
}
/* "P74 maps: 4684 mappings in 31 groups | libvulkan.mali r-x rss 40M swap 0M n 3 | ..." the `top` groups by resident + swapped size, whole groups only. */
static inline int p74_format_smaps(char *dst, size_t cap, struct p74_smaps *s, unsigned top) {
    if (!dst || cap < 64) return 0;
    for (unsigned i = 1; i < s->ng; i++) {
        struct p74_group t = s->g[i];
        unsigned j = i;
        while (j > 0 && s->g[j - 1].rss + s->g[j - 1].swap < t.rss + t.swap) { s->g[j] = s->g[j - 1]; j--; }
        s->g[j] = t;
    }
    int n = snprintf(dst, cap, "P74 maps: %llu mappings in %u groups", s->vmas, s->ng);
    if (n < 0) return 0;
    if ((size_t)n >= cap) return (int)(cap - 1);
    for (unsigned i = 0; i < s->ng && i < top; i++) {
        int w = snprintf(dst + n, cap - (size_t)n, " | %s rss %lluM swap %lluM n %u", s->g[i].name, s->g[i].rss >> 10, s->g[i].swap >> 10, s->g[i].n);
        if (w < 0 || (size_t)w >= cap - (size_t)n) { dst[n] = 0; break; }
        n += w;
    }
    return n;
}
/* The minor faults one touch of every page of a fresh malloc'd block takes (this thread); the block is freed. */
static inline unsigned long p74_touch_block(size_t bytes) {
    struct rusage a, b;
    if (getrusage(RUSAGE_THREAD, &a)) return 0;
    volatile unsigned char *blk = (volatile unsigned char *)malloc(bytes);
    if (!blk) return 0;
    for (size_t i = 0; i < bytes; i += 4096) blk[i] = 1;
    if (getrusage(RUSAGE_THREAD, &b)) { free((void *)blk); return 0; }
    free((void *)blk);
    return (unsigned long)(b.ru_minflt - a.ru_minflt);
}

/* A freed block touched again took a tenth of the faults or less: the allocator handed it back at once. */
static inline bool p74_kept(unsigned long first, unsigned long second) { return first >= 16 && second * 10 < first; }
typedef unsigned long (*p74_touch_fn)(size_t);
/* After how many frees the allocator hands a freed block back: 1 MiB blocks are made, touched and freed one after the other (up to `tries`); the result is the
 * number of the first touch that took a tenth of the faults of the first one or less (1 = the very next block: nothing holds freed blocks back; 33 = a
 * quarantine of 32), 0 when none did. *first = the faults of the first touch. */
static inline unsigned p74_reuse_after(p74_touch_fn touch, unsigned tries, unsigned long *first) {
    unsigned long f0 = 0;
    unsigned found = 0;
    for (unsigned i = 0; i < tries && !found; i++) {
        unsigned long f = touch(1u << 20);
        if (!i) f0 = f;
        else if (p74_kept(f0, f)) found = i;
    }
    if (first) *first = f0;
    return found;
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
    unsigned ticks;                 /* P74 */
    long long vm_prev[P74_VMN];
    bool vm_have, vm_note, sys_done, zram_note;
    long last_purge;                /* CLOCK_MONOTONIC seconds of the last purge, 0 = none yet */
};
/* ---- P74: the allocator and the memory census ---- */
/* P78 (118.40.129): the host's big temporary blocks wait in a pool instead of going back to the kernel (mc7_host_pool.h); started by the census thread. */
static atomic_int p78_state = -1;   /* -1 not tried, 0 off / not applied, 1 in the host's library */
static struct mc7_hp_stats p78_prev;
static void p78_start(void) {
    if (atomic_load(&p78_state) >= 0) return;
    const char *e = getenv("MC7_HOST_POOL");
    if ((e && !strcmp(e, "0")) || !P72_HOST_KNOWN()) {
        atomic_store(&p78_state, 0);
        LOGI("P78 host pool: left alone (%s)", e && !strcmp(e, "0") ? "MC7_HOST_POOL=0" : "host revision not known to the FC policies");
        return;
    }
    int rc = mc7_hp_install("libnxhost");
    static const char *const why[] = {"patched", "no library named libnxhost* is loaded", "the library does not import both malloc and free", "a page of its GOT would not become writable",
                                      "malloc is not libc's", "already patched"};
    LOGI("P78 host pool: %s (libnxhost* found %u, malloc words %u, free words %u); blocks of %u to %u MiB the host frees wait in a pool of %u slots, %u MiB at most, MC7_HOST_POOL=0 off",
         why[rc < 6 ? rc : 4], mc7_hp_nlibs, mc7_hp_nm, mc7_hp_nf, (unsigned)(MC7_HP_MIN >> 20), (unsigned)(MC7_HP_MAX >> 20), MC7_HP_SLOTS, (unsigned)(MC7_HP_CAP >> 20));
    atomic_store(&p78_state, rc == 0 ? 1 : 0);
}
static void p78_tick(double secs) {
    if (atomic_load(&p78_state) != 1) return;
    mc7_hp_trim(false);
    struct mc7_hp_stats cur;
    mc7_hp_snapshot(&cur);
    char line[300];
    if (secs > 0.05 && cur.big != p78_prev.big && mc7_hp_format(line, sizeof line, &p78_prev, &cur, secs, atomic_load(&mc7_hp_bytes)) > 0) LOGI("%s", line);
    p78_prev = cur;
}
/* struct mallinfo2 as the C library lays it out; v[4] mapped, v[7] in use, v[8] free. mallinfo2 is looked up (it is not in every library). */
struct p74_mallinfo2 { size_t f[10]; };
static bool p74_mallinfo(size_t v[10]) {
    static void *fn;
    static bool looked;
    if (!looked) { looked = true; fn = dlsym(RTLD_DEFAULT, "mallinfo2"); }
    if (!fn) return false;
    struct p74_mallinfo2 r = ((struct p74_mallinfo2 (*)(void))fn)();
    memcpy(v, r.f, sizeof r.f);
    return true;
}
/* Once: the swap and reclaim settings and how likely the kernel is to kill the process. */
static void p74_sys_once(void) {
    static const char *const files[] = {"/proc/swaps", "/proc/sys/vm/swappiness", "/proc/sys/vm/min_free_kbytes", "/proc/sys/vm/watermark_scale_factor", "/proc/sys/vm/page-cluster",
                                        "/proc/self/oom_score_adj", "/sys/kernel/mm/transparent_hugepage/enabled", "/sys/kernel/mm/lru_gen/enabled"};
    static const char *const names[] = {"swaps", "swappiness", "min_free_kbytes", "watermark_scale_factor", "page-cluster", "oom_score_adj", "thp", "lru_gen"};
    char line[760], raw[1024], one[400];
    int n = snprintf(line, sizeof line, "P74 system:");
    for (unsigned i = 0; i < sizeof files / sizeof files[0] && n > 0 && (size_t)n < sizeof line; i++) {
        size_t k = p74_read_file(files[i], raw, sizeof raw);
        p74_squeeze(one, sizeof one, k ? raw : "unreadable");
        int w = snprintf(line + n, sizeof line - (size_t)n, " %s [%s]", names[i], one);
        if (w < 0 || (size_t)w >= sizeof line - (size_t)n) break;
        n += w;
    }
    LOGI("%s", line);
}
/* Every sample: the phone's memory (meminfo, stall times, the process's own and the allocator's), what the page faults were (vmstat), the allocator's
 * unused memory handed back when the phone is short of it (MemAvailable under MC7_MALLOC_PURGE MiB, 600 by default, 0 = never, and the allocator holding
 * MC7_MALLOC_PURGE_FREE MiB or more unused, 64 by default; at most every 30 s), and
 * the sizes of the mappings (smaps is slow: at 20 s and then every 2 min). */
static void p74_tick(struct p72_state *s, double secs) {
    static char mi[6144], st[4096], pm[512], pc[512], pio[512], vm[16384];
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    s->ticks++;
    if (!s->sys_done) { s->sys_done = true; p74_sys_once(); }
    size_t kmi = p74_read_file("/proc/meminfo", mi, sizeof mi);
    (void)p74_read_file("/proc/self/status", st, sizeof st);
    (void)p74_read_file("/proc/pressure/memory", pm, sizeof pm);
    (void)p74_read_file("/proc/pressure/cpu", pc, sizeof pc);
    (void)p74_read_file("/proc/pressure/io", pio, sizeof pio);
    size_t v[10];
    bool have_v = p74_mallinfo(v);
    char line[760];
    if (kmi && p74_format_mem(line, sizeof line, mi, st, pm, pc, pio, have_v ? v : NULL) > 0) LOGI("%s", line);
    if (p74_read_file("/proc/vmstat", vm, sizeof vm)) {
        long long cur[P74_VMN];
        p74_vm_parse(vm, cur);
        if (s->vm_have && secs > 0.05 && p74_format_vm(line, sizeof line, s->vm_prev, cur, secs) > 0) LOGI("%s", line);
        memcpy(s->vm_prev, cur, sizeof cur);
        s->vm_have = true;
    } else if (!s->vm_note) {
        s->vm_note = true;
        LOGI("P74 vm: /proc/vmstat is not readable here");
    }
    char zr[256];
    if (!s->zram_note) {
        char zt[256];
        size_t zk = p74_read_file("/sys/block/zram0/mm_stat", zt, sizeof zt);
        if (zk && p74_zram_line(zr, sizeof zr, zt)) LOGI("%s", zr);
        else { s->zram_note = true; LOGI("P74 zram: /sys/block/zram0/mm_stat is not readable here"); }
    }
    p78_tick(secs);
    /* the mappings' sizes (smaps) walk every page table under the mmap lock and stopped the game for 0.5 s in the 118.40.126 test: only when asked */
    const char *sm_on = getenv("MC7_PROBE_SMAPS");
    if (sm_on && !strcmp(sm_on, "1") && s->ticks == 4) {
        static struct p74_smaps sm;
        memset(&sm, 0, sizeof sm);
        if (p74_smaps_read(&sm, "/proc/self/smaps") && p74_format_smaps(line, sizeof line, &sm, 9) > 0) LOGI("%s", line);
    }
}
static void p72_tick(struct p72_state *s) {
    struct timespec t1;
    clock_gettime(CLOCK_MONOTONIC, &t1);
    double secs = s->have ? (double)(t1.tv_sec - s->t0.tv_sec) + (double)(t1.tv_nsec - s->t0.tv_nsec) / 1e9 : 0.0;
    unsigned nc = p72_read_threads(s->cur, P72_MAXT), ncc = 0;
    char text[8192];
    int fd = open("/proc/stat", O_RDONLY | O_CLOEXEC);
    if (fd >= 0) {
        ssize_t k;
        do { k = read(fd, text, sizeof text - 1); } while (k < 0 && errno == EINTR);
        close(fd);
        if (k > 0) { text[k] = 0; ncc = p72_parse_cpus(text, s->cc, P72_MAXCPU); }
    }
    if (s->have && nc && secs > 0.05) {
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
    p74_tick(s, secs);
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
    p78_start();   /* first: the crowd's copies start within seconds of the title's first frames */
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
/* A placed map just made (bridge_map2): its read speed, twice (the first pass also makes the page table entries), a plain heap buffer's, and what memcpy
 * does out of each (the host copies a texture's storage with memcpy). The map is only read. */
static void p72_probe_map(const void *p, size_t len) {
    static atomic_uint n;
    if (!p || len < (1u << 20) || !p72_enabled() || atomic_fetch_add(&n, 1) >= 3) return;
    size_t sz = len > (4u << 20) ? (4u << 20) : len;
    sz &= ~(size_t)63;
    double first = p72_read_mbps(p, sz), second = p72_read_mbps(p, sz), heap = 0, cmap = 0, cheap = 0;
    void *h = NULL, *dst = NULL;
    if (!posix_memalign(&h, 64, sz)) {
        memset(h, 1, sz);
        (void)p72_read_mbps(h, sz);
        heap = p72_read_mbps(h, sz);
        if (!posix_memalign(&dst, 64, sz)) {
            memset(dst, 0, sz);
            cheap = p72_copy_mbps(dst, h, sz);
            (void)p72_copy_mbps(dst, p, sz);
            cmap = p72_copy_mbps(dst, p, sz);
            free(dst);
        }
        free(h);
    }
    LOGI("P72 guest memory read speed: placed map of %zu KiB, %zu KiB read: first pass %.0f MB/s, second %.0f MB/s; a plain heap buffer %.0f MB/s; memcpy out of the map %.0f MB/s, out of the heap buffer %.0f MB/s",
         len >> 10, sz >> 10, first, second, heap, cmap, cheap);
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
