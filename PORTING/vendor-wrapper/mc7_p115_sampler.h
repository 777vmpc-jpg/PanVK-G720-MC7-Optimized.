/* SPDX-License-Identifier: GPL-3.0-or-later */
/* P115 (118.40.194): where the time of the host's 'vk-replay' and 'vk-enc' threads goes, function by function.
 *
 * A Sparking! ZERO fight is limited by 'vk-replay' (24-30 ms a frame). The host's own figures end at "set writes 9 us a draw" and "other records 8 ms". This takes the
 * thread's place in the code every 4 ms of its processor time (a POSIX timer on its CPU clock, one signal to that thread) with its callers, by the frame pointers,
 * and puts batches of 3000 in the log, compressed. The library offsets are turned into names on a computer.
 *
 * It runs only while the thread is busy, for four batches of 'vk-replay' and one of 'vk-enc' (about 12 s of their time each), then the timers are deleted. The handler
 * writes to memory made before and reads the thread's own stack within its bounds; nothing else. 205: only with MC7_SAMPLE=1. */
#pragma once
#include <errno.h>
#include <link.h>
#include <signal.h>
#include <sys/syscall.h>
#include <ucontext.h>
#include "mc7_p113_cores.h"
#ifndef sigev_notify_thread_id
#define sigev_notify_thread_id _sigev_un._tid
#endif

enum { P115_DEEP = 8, P115_CAP = 3000, P115_MODS = 14 };   /* a sample: the place, the link register, six callers */
struct p115_t { const char *name; int tid, batches, id; bool made; atomic_uint n; atomic_uintptr_t sp, lo, hi; uintptr_t (*at)[P115_DEEP]; };
static struct p115_t p115_th[2] = {{.name = "vk-replay", .batches = 4}, {.name = "vk-enc", .batches = 1}};
static void (*p115_out)(uint64_t key, const uint32_t *w, size_t n);   /* the log, compressed */
static int p115_sig;

static void p115_on(int sig, siginfo_t *si, void *ctx) {
    (void)sig;
    struct p115_t *t = si->si_code == SI_TIMER ? si->si_value.sival_ptr : NULL; if (!t) return;
    const unsigned i = atomic_load_explicit(&t->n, memory_order_relaxed); if (i >= P115_CAP) return;
    const ucontext_t *u = ctx;
#if defined(__aarch64__)
    const uintptr_t pc = u->uc_mcontext.pc, lr = u->uc_mcontext.regs[30], sp = u->uc_mcontext.sp; uintptr_t fp = u->uc_mcontext.regs[29];
#elif defined(__x86_64__)
    const uintptr_t pc = (uintptr_t)u->uc_mcontext.gregs[REG_RIP], lr = 0, sp = (uintptr_t)u->uc_mcontext.gregs[REG_RSP]; uintptr_t fp = (uintptr_t)u->uc_mcontext.gregs[REG_RBP];
#else
    const uintptr_t pc = 0, lr = 0, sp = 0; uintptr_t fp = 0;
#endif
    uintptr_t *a = t->at[i]; const uintptr_t lo = atomic_load_explicit(&t->lo, memory_order_relaxed), hi = atomic_load_explicit(&t->hi, memory_order_relaxed);
    a[0] = pc; a[1] = lr;
    atomic_store_explicit(&t->sp, sp, memory_order_relaxed);
    unsigned k = 2;
    if (sp >= lo && sp < hi) for (uintptr_t low = sp; k < P115_DEEP && fp >= low && fp + 16 <= hi && !(fp & 7); k++) {   /* each frame lies above the last one */
        const uintptr_t *f = (const uintptr_t *)fp; a[k] = f[1]; low = fp + 16; fp = f[0];
    }
    for (; k < P115_DEEP; k++) a[k] = 0;
    atomic_store_explicit(&t->n, i + 1, memory_order_release);
}
static bool p115_handler(void) {   /* a real-time signal nobody took, from the top */
    if (p115_sig) return p115_sig > 0;
    for (int s = SIGRTMAX; s > SIGRTMAX - 8 && s > SIGRTMIN + 4; s--) {
        struct sigaction o, a; memset(&a, 0, sizeof a); a.sa_sigaction = p115_on; a.sa_flags = SA_SIGINFO | SA_RESTART; sigemptyset(&a.sa_mask);
        if (sigaction(s, NULL, &o) || (o.sa_flags & SA_SIGINFO) || o.sa_handler != SIG_DFL || sigaction(s, &a, NULL)) continue;
        p115_sig = s; return true;
    }
    p115_sig = -1; return false;
}
/* The mapping sp is in, from /proc/self/maps: the thread's stack. */
static bool p115_stack(uintptr_t sp, uintptr_t *lo, uintptr_t *hi) {
    FILE *f = fopen("/proc/self/maps", "re"); if (!f) return false;
    char l[512]; bool ok = false;
    while (!ok && fgets(l, sizeof l, f)) {
        unsigned long long a, b; char p[8] = "";
        if (sscanf(l, "%llx-%llx %7s", &a, &b, p) == 3 && sp >= a && sp < b && p[0] == 'r' && p[1] == 'w') { *lo = (uintptr_t)a; *hi = (uintptr_t)b; ok = true; }
    }
    fclose(f); return ok;
}
static bool p115_arm(struct p115_t *t, int tid) {
    if (!p115_handler()) return false;
    if (!t->at && !(t->at = calloc(P115_CAP, sizeof *t->at))) return false;
    struct sigevent ev; memset(&ev, 0, sizeof ev); ev.sigev_notify = SIGEV_THREAD_ID; ev.sigev_signo = p115_sig; ev.sigev_value.sival_ptr = t; ev.sigev_notify_thread_id = tid;
    const clockid_t clk = (clockid_t)((~(unsigned)tid << 3) | 6u);   /* that thread's CPU clock (the kernel's CPUCLOCK_PERTHREAD | CPUCLOCK_SCHED) */
    atomic_store(&t->n, 0); t->tid = tid;
    if (syscall(__NR_timer_create, clk, &ev, &t->id)) return false;
    const struct itimerspec it = {{0, 4000000}, {0, 4000000}};
    if (syscall(__NR_timer_settime, t->id, 0, &it, NULL)) { syscall(__NR_timer_delete, t->id); return false; }
    t->made = true; return true;
}
struct p115_mod { uintptr_t lo, hi; uint32_t at; char name[40]; };
struct p115_mods { struct p115_mod *m; unsigned n, cap; };
static int p115_phdr(struct dl_phdr_info *i, size_t size, void *arg) {
    struct p115_mods *s = arg; uintptr_t lo = UINTPTR_MAX, hi = 0; (void)size;
    for (unsigned k = 0; k < i->dlpi_phnum; k++) if (i->dlpi_phdr[k].p_type == PT_LOAD && (i->dlpi_phdr[k].p_flags & PF_X)) {
        const uintptr_t a = i->dlpi_addr + i->dlpi_phdr[k].p_vaddr, b = a + i->dlpi_phdr[k].p_memsz; if (a < lo) lo = a; if (b > hi) hi = b; }
    if (hi <= lo || s->n >= s->cap) return 0;
    struct p115_mod *m = &s->m[s->n++]; const char *n = i->dlpi_name ? strrchr(i->dlpi_name, '/') : NULL;
    m->lo = lo; m->hi = hi; m->at = UINT32_MAX; snprintf(m->name, sizeof m->name, "%s", n ? n + 1 : i->dlpi_name && *i->dlpi_name ? i->dlpi_name : "main");
    if (lo >= i->dlpi_addr && lo - i->dlpi_addr < (1u << 28)) m->lo = i->dlpi_addr;   /* offsets as in the file's addresses */
    return 0;
}
/* A batch: words[k * n + i] = library << 28 | offset (15: in none, the address's low bits), 0 = no more callers. The libraries' names go before it. */
static void p115_flush(struct p115_t *t) {
    static unsigned batch; const unsigned n = atomic_load_explicit(&t->n, memory_order_acquire);
    struct p115_mods s = {calloc(640, sizeof(struct p115_mod)), 0, 640}; uint32_t *w = malloc((size_t)n * P115_DEEP * 4); const char *names[P115_MODS]; unsigned nm = 0;
    if (s.m && w && n) {
        dl_iterate_phdr(p115_phdr, &s);
        for (unsigned i = 0; i < n; i++) for (unsigned k = 0; k < P115_DEEP; k++) {
            const uintptr_t a = t->at[i][k] & 0xffffffffffffull; uint32_t v = a ? 0xf0000000u | (uint32_t)(a & 0xfffffffu) : 0;   /* without a pointer signature's bits */
            for (unsigned m = 0; a && m < s.n; m++) if (a >= s.m[m].lo && a < s.m[m].hi) {
                if (s.m[m].at == UINT32_MAX && nm < P115_MODS) { names[nm] = s.m[m].name; s.m[m].at = nm++; }
                if (s.m[m].at != UINT32_MAX && a - s.m[m].lo < (1u << 28)) v = s.m[m].at << 28 | (uint32_t)(a - s.m[m].lo);
                break;
            }
            w[(size_t)k * n + i] = v;
        }
        char l[800]; int o = snprintf(l, sizeof l, "P115 batch %u: %u samples of '%s' (one every 4 ms of its processor time), %u deep; libraries:", batch, n, t->name, (unsigned)P115_DEEP);
        for (unsigned m = 0; m < nm && o > 0 && (size_t)o < sizeof l; m++) o += snprintf(l + o, sizeof l - (size_t)o, " %u %s", m, names[m]);
        if (p113_say) p113_say(l);
        if (p115_out) p115_out(batch, w, (size_t)n * P115_DEEP);
        batch++;
    }
    free(w); free(s.m);
}
/* Every 5 s on the log's thread. tids: the two threads', 0 = not there; busy: the replay thread has a heavy scene. */
static void p115_tick(const int tids[2], bool busy) {
    static signed char off = -1;
    if (off < 0) { const char *e = getenv("MC7_SAMPLE"); off = e && !strcmp(e, "0"); }
    if (off) return;
    for (unsigned i = 0; i < 2; i++) {
        struct p115_t *t = &p115_th[i];
        if (t->made) {
            const unsigned n = atomic_load(&t->n); uintptr_t lo, hi;
            if (n && !atomic_load(&t->hi) && p115_stack(atomic_load(&t->sp), &lo, &hi)) { atomic_store(&t->lo, lo); atomic_store(&t->hi, hi); atomic_store(&t->n, 0); }   /* again, now with callers */
            if (atomic_load(&t->n) >= P115_CAP || tids[i] != t->tid) {
                syscall(__NR_timer_delete, t->id); t->made = false; usleep(20000);   /* a signal on its way */
                p115_flush(t);
                if (--t->batches <= 0) { free(t->at); t->at = NULL; }
                if (tids[i] != t->tid) { atomic_store(&t->hi, 0); atomic_store(&t->lo, 0); }
            }
        } else if (t->batches > 0 && tids[i] && busy && !p115_arm(t, tids[i])) {
            char s[120]; snprintf(s, sizeof s, "P115 samples of '%s': no timer (errno %d)", t->name, errno); t->batches = 0;
            if (p113_say) p113_say(s);
        }
    }
}
