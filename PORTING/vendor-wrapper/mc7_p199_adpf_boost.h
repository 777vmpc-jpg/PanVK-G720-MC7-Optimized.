/* SPDX-License-Identifier: GPL-3.0-or-later */
/* P199 (118.40.250): 120 Hz (8.33 ms) driver-owned plain ADPF hint session for Frostbite's
 * main, Job0..3, vk-replay and vk-enc threads on MediaTek / HyperOS 4.
 *
 * Why: on POCO X7 Pro (Dimensity 8400-Ultra, HyperOS 4 / SDK 37), Peanuts's ADPF session:
 *  1) requested ASessionCreationConfig_setGraphicsPipeline(true) even though the platform
 *     reports graphics_pipeline=0, leaving only 1 thread in the session;
 *  2) never enrolled Frostbite's main thread or Job0/Job1/Job2 workers (which never call
 *     vka_perf_thread under DM_VK_WORKER=1);
 *  3) compared vk-replay's 10-13 ms CPU time against a 16.67 ms target (69% < 100%), causing
 *     Android's PID controller to drop Cortex-A725 clocks to 1200-1400 MHz;
 *  4) called ANativeWindow_setFrameRate(60), capping SurfaceFlinger / FPSGO to a 60 fps budget.
 *
 * P199 creates a plain APerformanceHintSession at target=8,333,333 ns (120 Hz), refreshes the
 * process's key game/worker TIDs every 5 s on mc7-threads, polls AThermal status so thermal>=2
 * backs off cleanly, and reports frame work non-blockingly on every presented frame.
 * MC7_120HZ_BOOST=0 turns it off. */
#pragma once
#include <dirent.h>
#include <fcntl.h>
#include <dlfcn.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

enum {
    P199_MAX_TIDS = 12,
    P199_TARGET_NS = 8333333LL,      /* 120 Hz = 8.333 ms */
    P199_WARM_NS   = 12500000LL,     /* 1.5x target while holding 58-60 fps */
    P199_DROP_NS   = 17200000LL,     /* < ~58 fps: heavy cutscene / walkout / replay */
    P199_CAP_NS    = 50000000LL
};

struct p199_ops {
    void *(*get_mgr)(void);
    void *(*create)(void *mgr, const int32_t *tids, size_t n, int64_t target_ns);
    int   (*set_threads)(void *sess, const int32_t *tids, size_t n);
    int   (*report)(void *sess, int64_t actual_ns);
    void  (*close_sess)(void *sess);
    void *(*thermal_acq)(void);
    int   (*thermal_status)(void *tmgr);
};

static pthread_mutex_t p199_mu = PTHREAD_MUTEX_INITIALIZER;
static struct p199_ops p199_fn;
static void *p199_mgr, *p199_sess, *p199_tmgr;
static int32_t p199_tids[P199_MAX_TIDS];
static unsigned p199_ntids, p199_ticks;
static atomic_int p199_state;        /* 0 uninit, 1 active, -1 off/unavail */
static atomic_int p199_thermal;      /* AThermalStatus: 0 NONE, 1 LIGHT, >=2 MODERATE+ */
static atomic_ullong p199_reports, p199_boosts, p199_last_ns;

static inline bool p199_enabled(void) {
    const char *e = getenv("MC7_120HZ_BOOST");
    return !(e && !strcmp(e, "0"));
}

/* Priority rank for enrolling in the 12-TID ADPF session (1 = highest, 0 = skip). */
static inline int p199_rank_name(const char *name, int32_t tid, int32_t pid) {
    if (tid == pid) return 1;
    if (!name || !*name) return 0;
    if (!strcmp(name, "vk-replay") || !strcmp(name, "vk-enc")) return 2;
    if (strstr(name, "Job")) return 3;
    if (!strcmp(name, "vk-present") || !strcmp(name, "vk-complete")) return 4;
    if (!strcmp(name, "vk-upload") || !strncmp(name, "vk-pso", 6)) return 5;
    return 0;
}

static inline int64_t p199_choose_actual(int64_t dt_ns, int thermal) {
    if (thermal >= 2) return P199_TARGET_NS;
    if (dt_ns > P199_DROP_NS) {
        int64_t b = dt_ns + (dt_ns >> 1);   /* 1.5x measured slow frame */
        return b > P199_CAP_NS ? P199_CAP_NS : b;
    }
    return P199_WARM_NS;
}

static inline void p199_sort_tids(int32_t *a, unsigned n) {
    for (unsigned i = 1; i < n; i++) {
        int32_t v = a[i]; unsigned j = i;
        while (j > 0 && a[j - 1] > v) { a[j] = a[j - 1]; j--; }
        a[j] = v;
    }
}

static unsigned p199_scan_tids(int32_t out[P199_MAX_TIDS]) {
    const int32_t pid = (int32_t)getpid();
    int32_t cand[64]; int rank[64]; unsigned nc = 0;
    DIR *d = opendir("/proc/self/task");
    if (d) {
        struct dirent *de;
        while ((de = readdir(d)) && nc < 64) {
            char *end = NULL;
            long v = strtol(de->d_name, &end, 10);
            if (!end || *end || v <= 0) continue;
            char p[64], comm[32] = {0};
            snprintf(p, sizeof p, "/proc/self/task/%ld/comm", v);
            int fd = open(p, O_RDONLY | O_CLOEXEC);
            if (fd >= 0) {
                ssize_t nr = read(fd, comm, sizeof comm - 1);
                close(fd);
                if (nr > 0) { comm[nr] = 0; comm[strcspn(comm, "\r\n")] = 0; }
            }
            int r = p199_rank_name(comm, (int32_t)v, pid);
            if (r > 0) { cand[nc] = (int32_t)v; rank[nc] = r; nc++; }
        }
        closedir(d);
    }
    unsigned n = 0;
    for (int want = 1; want <= 5 && n < P199_MAX_TIDS; want++) {
        for (unsigned i = 0; i < nc && n < P199_MAX_TIDS; i++) {
            if (rank[i] == want) out[n++] = cand[i];
        }
    }
    if (!n) out[n++] = pid;
    p199_sort_tids(out, n);
    return n;
}

static void p199_load_android(void) {
    if (p199_fn.get_mgr) return;
    void *h = dlopen("libandroid.so", RTLD_NOW | RTLD_LOCAL);
    if (!h) return;
    p199_fn.get_mgr        = (void *(*)(void))dlsym(h, "APerformanceHint_getManager");
    p199_fn.create         = (void *(*)(void *, const int32_t *, size_t, int64_t))dlsym(h, "APerformanceHint_createSession");
    p199_fn.set_threads    = (int (*)(void *, const int32_t *, size_t))dlsym(h, "APerformanceHint_setThreads");
    p199_fn.report         = (int (*)(void *, int64_t))dlsym(h, "APerformanceHint_reportActualWorkDuration");
    p199_fn.close_sess     = (void (*)(void *))dlsym(h, "APerformanceHint_closeSession");
    p199_fn.thermal_acq    = (void *(*)(void))dlsym(h, "AThermal_acquireManager");
    p199_fn.thermal_status = (int (*)(void *))dlsym(h, "AThermal_getCurrentThermalStatus");
}

/* Called every 5 s on mc7-threads (off the render path). */
static inline void p199_tick(void (*say)(const char *)) {
    if (atomic_load_explicit(&p199_state, memory_order_relaxed) < 0) return;
    if (!p199_enabled()) { atomic_store_explicit(&p199_state, -1, memory_order_relaxed); return; }
    int32_t tids[P199_MAX_TIDS];
    const unsigned n = p199_scan_tids(tids);
    pthread_mutex_lock(&p199_mu);
    p199_load_android();
    if (!p199_fn.get_mgr || !p199_fn.create || !p199_fn.report) {
        atomic_store_explicit(&p199_state, -1, memory_order_relaxed);
        pthread_mutex_unlock(&p199_mu);
        return;
    }
    if (!p199_mgr) p199_mgr = p199_fn.get_mgr();
    if (!p199_mgr) {
        atomic_store_explicit(&p199_state, -1, memory_order_relaxed);
        pthread_mutex_unlock(&p199_mu);
        return;
    }
    if (!p199_tmgr && p199_fn.thermal_acq) p199_tmgr = p199_fn.thermal_acq();
    if (p199_tmgr && p199_fn.thermal_status) {
        int th = p199_fn.thermal_status(p199_tmgr);
        if (th >= 0) atomic_store_explicit(&p199_thermal, th, memory_order_relaxed);
    }
    const bool changed = n != p199_ntids || memcmp(tids, p199_tids, n * sizeof(int32_t)) != 0;
    if (!p199_sess || changed) {
        bool ok = false;
        if (p199_sess && p199_fn.set_threads && !p199_fn.set_threads(p199_sess, tids, n)) ok = true;
        if (!ok) {
            if (p199_sess && p199_fn.close_sess) p199_fn.close_sess(p199_sess);
            p199_sess = p199_fn.create(p199_mgr, tids, n, P199_TARGET_NS);
            ok = p199_sess != NULL;
        }
        if (ok) {
            memcpy(p199_tids, tids, n * sizeof(int32_t));
            p199_ntids = n;
            atomic_store_explicit(&p199_state, 1, memory_order_release);
        }
    }
    const unsigned tk = ++p199_ticks;
    const bool has_sess = p199_sess != NULL;
    const unsigned cur_n = p199_ntids;
    pthread_mutex_unlock(&p199_mu);
    if ((tk == 1 || !(tk % 6)) && say) {
        char msg[240];
        snprintf(msg, sizeof msg,
                 "P199 120Hz ADPF boost: session=%s tids=%u target=8.33ms reports=%llu heavy_boosts=%llu thermal=%d (MC7_120HZ_BOOST=0 off)",
                 has_sess ? "active" : "none", cur_n,
                 (unsigned long long)atomic_load_explicit(&p199_reports, memory_order_relaxed),
                 (unsigned long long)atomic_load_explicit(&p199_boosts, memory_order_relaxed),
                 atomic_load_explicit(&p199_thermal, memory_order_relaxed));
        say(msg);
    }
}

/* Non-blocking per-present report on vk-present. */
static inline void p199_present_now(uint64_t now_ns) {
    if (atomic_load_explicit(&p199_state, memory_order_acquire) <= 0) return;
    const uint64_t prev = atomic_exchange_explicit(&p199_last_ns, now_ns, memory_order_relaxed);
    if (!prev || now_ns <= prev) return;
    int64_t dt = (int64_t)(now_ns - prev);
    if (dt < 2000000LL || dt > 250000000LL) return;
    const int th = atomic_load_explicit(&p199_thermal, memory_order_relaxed);
    const int64_t actual = p199_choose_actual(dt, th);
    if (pthread_mutex_trylock(&p199_mu) != 0) return;
    if (p199_sess && p199_fn.report) {
        (void)p199_fn.report(p199_sess, actual);
        atomic_fetch_add_explicit(&p199_reports, 1, memory_order_relaxed);
        if (dt > P199_DROP_NS && th < 2)
            atomic_fetch_add_explicit(&p199_boosts, 1, memory_order_relaxed);
    }
    pthread_mutex_unlock(&p199_mu);
}

static inline void p199_present(void) {
    if (atomic_load_explicit(&p199_state, memory_order_relaxed) <= 0) return;
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) return;
    p199_present_now((uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec);
}
