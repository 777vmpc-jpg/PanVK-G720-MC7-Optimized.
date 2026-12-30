/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include "mc7_p199_adpf_boost.h"

static int g_created, g_set_threads, g_reports, g_closed, g_th;
static int64_t g_last_target, g_last_actual;
static size_t g_last_ntids;

static void *fake_get_mgr(void) { return (void *)(uintptr_t)0x1111; }
static void *fake_create(void *mgr, const int32_t *tids, size_t n, int64_t target_ns) {
    assert(mgr == (void *)(uintptr_t)0x1111 && tids && n > 0 && n <= P199_MAX_TIDS);
    g_created++; g_last_ntids = n; g_last_target = target_ns;
    return (void *)(uintptr_t)0x2222;
}
static int fake_set_threads(void *sess, const int32_t *tids, size_t n) {
    assert(sess == (void *)(uintptr_t)0x2222 && tids && n > 0);
    g_set_threads++; g_last_ntids = n;
    return 0;
}
static int fake_report(void *sess, int64_t actual_ns) {
    assert(sess == (void *)(uintptr_t)0x2222);
    g_reports++; g_last_actual = actual_ns;
    return 0;
}
static void fake_close(void *sess) { assert(sess == (void *)(uintptr_t)0x2222); g_closed++; }
static void *fake_th_acq(void) { return (void *)(uintptr_t)0x3333; }
static int fake_th_status(void *tmgr) { assert(tmgr == (void *)(uintptr_t)0x3333); return g_th; }

int main(void) {
    unsetenv("MC7_120HZ_BOOST");
    assert(p199_enabled());
    assert(p199_rank_name("anything", 100, 100) == 1);
    assert(p199_rank_name("vk-replay", 101, 100) == 2);
    assert(p199_rank_name("vk-enc", 102, 100) == 2);
    assert(p199_rank_name("Job0", 103, 100) == 3);
    assert(p199_rank_name("FB Job2", 104, 100) == 3);
    assert(p199_rank_name("vk-upload", 105, 100) == 5);
    assert(p199_rank_name("audio-idle", 106, 100) == 0);

    assert(p199_choose_actual(16666667LL, 0) == P199_WARM_NS);
    assert(p199_choose_actual(25000000LL, 0) == 37500000LL);
    assert(p199_choose_actual(45000000LL, 1) == P199_CAP_NS);
    assert(p199_choose_actual(30000000LL, 2) == P199_TARGET_NS);

    p199_fn = (struct p199_ops){
        .get_mgr = fake_get_mgr,
        .create = fake_create,
        .set_threads = fake_set_threads,
        .report = fake_report,
        .close_sess = fake_close,
        .thermal_acq = fake_th_acq,
        .thermal_status = fake_th_status,
    };

    p199_tick(NULL);
    assert(g_created == 1 && g_last_target == P199_TARGET_NS && g_last_ntids >= 1);
    assert(atomic_load(&p199_state) == 1);

    /* Normal 60 fps frame -> warm 12.5 ms against 8.33 ms target */
    p199_present_now(1000000000ULL);
    p199_present_now(1016666667ULL);
    assert(g_reports == 1 && g_last_actual == P199_WARM_NS && atomic_load(&p199_boosts) == 0);

    /* Heavy 33 ms cutscene frame -> overdrive 49.5 ms against 8.33 ms target */
    p199_present_now(1049666667ULL);
    assert(g_reports == 2 && g_last_actual == 49500000LL && atomic_load(&p199_boosts) == 1);

    /* Thermal >= 2 (MODERATE) -> neutral target backoff */
    g_th = 2;
    p199_tick(NULL);
    p199_present_now(1082666667ULL);
    assert(g_reports == 3 && g_last_actual == P199_TARGET_NS && atomic_load(&p199_boosts) == 1);

    puts("P199 120Hz ADPF boost PASS");
    return 0;
}
