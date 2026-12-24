/* SPDX-License-Identifier: GPL-3.0-or-later */
/* P136 (118.40.205): a floor under the clock of the two threads that record the frame.
 *
 * In the 204 run's fights 'vk-replay' took 20.2 ms of a 25 ms frame and the GPU had nothing to do for 12 to 14 % of the time, waiting for it, while the cores were
 * read at 1.1 to 2.0 GHz of more than 3: a thread that sleeps a third of the time looks light to the clock's governor. A thread may say how much of a core it wants at least
 * (sched_setattr, util_min of 1024; Android lets apps make the call, and the kernel or the process's group may allow less). 'vk-replay' and 'vk-enc' ask for P136_FLOOR.
 *
 * Whether that is worth anything is measured on the device (P121, turns of 16 frames, in the first fight or match): it stays only if the time between pictures is at
 * least 1.5 % shorter with it. It is never on while the phone reports itself hot (status 2, "moderate", or more), and what the threads had is given back.
 * MC7_SCHED_FLOOR=0: never, 1: always (but when hot). */
#pragma once
#include "mc7_p113_cores.h"
#include <errno.h>
#include <sys/syscall.h>

enum { P136_FLOOR = 768, P136_HOT = 2 };
struct p136_attr { uint32_t size, policy; uint64_t flags; int32_t nice; uint32_t prio; uint64_t runtime, deadline, period; uint32_t umin, umax; };   /* the kernel's sched_attr, version 1 */
static long p136_sys_get(int tid, struct p136_attr *a) { memset(a, 0, sizeof *a); return syscall(SYS_sched_getattr, tid, a, (unsigned)sizeof *a, 0u); }
static long p136_sys_set(int tid, struct p136_attr *a) { return syscall(SYS_sched_setattr, tid, a, 0u); }
static long (*p136_get)(int, struct p136_attr *) = p136_sys_get;
static long (*p136_put)(int, struct p136_attr *) = p136_sys_set;
static struct { pthread_mutex_t mu; int tid[2]; uint32_t was[2]; bool raised[2], want, hot, asked, can; int err; } p136 = {.mu = PTHREAD_MUTEX_INITIALIZER};

static bool p136_min(int tid, uint32_t v) {   /* only this one value of the thread changes */
    struct p136_attr a = {.size = sizeof a, .flags = 0x08 | 0x10 | 0x20, .umin = v};   /* keep the policy, keep the parameters, a new util_min */
    if (!p136_put(tid, &a)) return true;
    p136.err = errno; return false;
}
static void p136_apply(void) {   /* mu held */
    for (int i = 0; i < 2; i++) {
        const int t = p136.tid[i]; if (!t) { p136.raised[i] = false; continue; }
        struct p136_attr a;
        if (p136.want && !p136.hot) {
            if (p136_get(t, &a) || a.size < sizeof a || a.umin >= P136_FLOOR) continue;   /* (somebody asked for as much already) */
            if (!p136.raised[i] || a.umin) p136.was[i] = a.umin;                          /* what the system's own hints had put there */
            if (p136_min(t, P136_FLOOR)) p136.raised[i] = true;
        } else if (p136.raised[i]) {
            if (p136_get(t, &a) || a.umin == P136_FLOOR) (void)p136_min(t, p136.was[i]);     /* (another value is newer than ours) */
            p136.raised[i] = false;
        }
    }
}
static void p136_set(bool on) { pthread_mutex_lock(&p136.mu); if (p136.can && p136.want != on) { p136.want = on; p136_apply(); } pthread_mutex_unlock(&p136.mu); }
/* Every 5 s: the threads by number (0: not there), the phone's thermal status. true: it can be done here. */
static bool p136_tick(int replay, int enc, int hot) {
    const int now[2] = {replay, enc}; bool can;
    pthread_mutex_lock(&p136.mu);
    for (int i = 0; i < 2; i++) if (p136.tid[i] != now[i]) { p136.tid[i] = now[i]; p136.raised[i] = false; p136.was[i] = 0; }
    p136.hot = hot >= P136_HOT;
    if (!p136.asked && replay) {   /* tried on this thread first */
        struct p136_attr a, b, r; char s[320]; const int me = (int)syscall(SYS_gettid); const char *e = getenv("MC7_SCHED_FLOOR");
        p136.asked = true; memset(&r, 0, sizeof r);
        const bool got = !p136_get(me, &a) && a.size >= sizeof a;
        const bool set = got && p136_min(me, P136_FLOOR), back = set && !p136_get(me, &b) && b.umin == P136_FLOOR;
        if (set) (void)p136_min(me, a.umin);
        (void)p136_get(replay, &r);
        p136.can = back && !(e && !strcmp(e, "0"));
        if (back) snprintf(s, sizeof s, "P136 clock floor of 'vk-replay' and 'vk-enc': can be asked for (%u of 1024; the system's own is %u, limit %u)%s", (unsigned)P136_FLOOR, r.umin, r.umax,
            !p136.can ? "; MC7_SCHED_FLOOR=0" : e && !strcmp(e, "1") ? "; always on (MC7_SCHED_FLOOR=1)" : "; on only if it proves faster");
        else snprintf(s, sizeof s, "P136 clock floor of 'vk-replay' and 'vk-enc': the kernel does not take it (%s, errno %d)", !got ? "no such value" : set ? "kept another" : "refused", p136.err);
        if (p113_say) p113_say(s);
        if (p136.can && e && !strcmp(e, "1")) p136.want = true;
    }
    can = p136.can; p136_apply();   /* what the system's hints set since goes up again */
    pthread_mutex_unlock(&p136.mu);
    return can;
}
