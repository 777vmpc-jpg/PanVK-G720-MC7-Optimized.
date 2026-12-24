/* SPDX-License-Identifier: GPL-3.0-or-later */
/* P116 (118.40.194): switches of the host tried while a match or a fight is running, and one frame measured draw by draw.
 *
 * The host reads lines "env KEY=VALUE" from the file DM_CTL names, every 100 ms, and applies them at a frame's start. This writes to it, only while the replay thread
 * is busy:
 *  - once or twice a run, the GPU profile of one frame with a time for every draw (DM_VK_GPUPROF_SPLIT=1: a pass is ended after each draw). That frame takes much
 *    longer: a short hitch. It says which pixel shaders the scene's 10 ms go to, which no other figure does on this tiler;
 *  - in Sparking! ZERO, DM_VK_ENC_SPIN=1000 against the default 200 (how long the encoder thread looks for more work before it sleeps), in turns of 10 s, four each.
 *    The value with the shorter time between frames stays, 1000 only if it is 2 % shorter or more.
 * Nothing in the picture depends on either. A switch the player set is left alone. 205: only with MC7_TRY=1; the answers are in the logs of 194 to
 * 204, and the frame timed draw by draw is a hitch in a fight. */
#pragma once
#include "mc7_p113_cores.h"

/* The time between the frames shown (mc7_p117_present_queue.h counts them, at the present), for a trial's turns. */
static atomic_ullong p116_iv_n, p116_iv_us, p116_iv_from, p116_iv_last;
static void (*p116_on_frame)(void);                                     /* 204: told of every picture */
static uint64_t p116_us(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint64_t)t.tv_sec * 1000000u + (uint64_t)t.tv_nsec / 1000u; }
static void p116_frame(uint64_t now) {
    if (p116_on_frame) p116_on_frame();
    const uint64_t last = atomic_exchange_explicit(&p116_iv_last, now, memory_order_relaxed);
    if (!last || now <= last || now - last >= 100000u || last < atomic_load_explicit(&p116_iv_from, memory_order_relaxed)) return;   /* loadings and stops are no measure */
    atomic_fetch_add_explicit(&p116_iv_n, 1, memory_order_relaxed); atomic_fetch_add_explicit(&p116_iv_us, now - last, memory_order_relaxed);
}
/* Two ways in turns of 2 ticks of 5 s: B A A B A B B A, so that a drift of the load counts for both alike. A turn's first second does not count, and a turn the match
 * or the fight ends in is done again. */
enum { P116_TURNS = 8, P116_TICKS = 2 };
struct p116_trial { bool run, over; unsigned turn, tick; unsigned long long n[2], us[2]; };
static bool p116_way(unsigned turn) { return !((0x96u >> turn) & 1u); }   /* true: the new way (B) */
static void p116_turn(struct p116_trial *t, bool (*set)(bool)) {
    t->tick = 0; (void)set(p116_way(t->turn));
    atomic_store(&p116_iv_from, p116_us() + 1000000u); atomic_store(&p116_iv_n, 0); atomic_store(&p116_iv_us, 0);
}
/* Every 5 s while it is not over. usual: the way for the time outside a match. true: its turns have just been completed. */
static bool p116_step(struct p116_trial *t, bool busy, bool usual, bool (*set)(bool)) {
    if (!busy) { if (t->run) { t->run = false; (void)set(usual); } return false; }
    if (!t->run) { t->run = true; p116_turn(t, set); return false; }
    if (++t->tick < P116_TICKS) return false;
    const bool b = p116_way(t->turn);
    t->n[b] += atomic_load(&p116_iv_n); t->us[b] += atomic_load(&p116_iv_us);
    if (++t->turn < P116_TURNS) { p116_turn(t, set); return false; }
    t->run = false; t->over = true; return true;
}
static double p116_ms(const struct p116_trial *t, bool b) { return t->n[b] ? (double)t->us[b] / (double)t->n[b] / 1000 : 0; }

static bool p116_send(const char *lines) {
    const char *f = getenv("DM_CTL"); const size_t n = strlen(lines); if (!f || f[0] != '/') return false;
    const int fd = open(f, O_WRONLY | O_APPEND | O_CREAT | O_CLOEXEC, 0660); if (fd < 0) return false;
    const bool ok = write(fd, lines, n) == (ssize_t)n; close(fd); return ok;   /* one write: the host never sees half a line */
}
enum { P116_SPLIT_GAP = 12 };
static struct { unsigned busy, splits, wait; bool ready, off, spin; char every[16]; } p116;
static struct p116_trial p116_spin;
static void p116_note(const char *what) { char s[260]; snprintf(s, sizeof s, "P116 measurement: %s", what); if (p113_say) p113_say(s); }
static bool p116_set_spin(bool wide) { return p116_send(wide ? "env DM_VK_ENC_SPIN=1000\n" : "env DM_VK_ENC_SPIN=200\n"); }
/* Every 5 s. splits: how many draw-by-draw profiles this game gets; spin: try the encoder's wait. */
static void p116_tick(bool busy, unsigned splits, bool spin) {
    if (!p116.ready) {
        const char *e = getenv("MC7_TRY"), *n = getenv("DM_VK_GPUPROF");
        p116.ready = true; p116.off = (e && !strcmp(e, "0")) || !getenv("DM_CTL");
        p116.splits = getenv("DM_VK_GPUPROF_SPLIT") ? 0 : splits; p116.spin = spin && !getenv("DM_VK_ENC_SPIN");
        snprintf(p116.every, sizeof p116.every, "%d", n ? atoi(n) : 0);
        if (p116.off) p116_note("off");
    }
    if (p116.off) return;
    p116.busy = busy ? p116.busy + 1 : 0;
    if (p116.spin && !p116_spin.over && (p116_spin.run || (p116.busy >= 3 && !p116.wait))) {
        if (!p116_step(&p116_spin, busy, false, p116_set_spin)) return;
        const double was = p116_ms(&p116_spin, false), is = p116_ms(&p116_spin, true); const bool keep = was > 0 && is > 0 && is <= was * 0.98;
        (void)p116_set_spin(keep); p116.wait = 1;
        char s[220]; snprintf(s, sizeof s, "ms between frames %.2f with the encoder's wait of 200 us (%llu frames), %.2f with 1000 us (%llu frames): %s us stays",
            was, p116_spin.n[0], is, p116_spin.n[1], keep ? "1000" : "200");
        p116_note(s); return;
    }
    if (p116.busy < 3) return;
    if (p116.wait) { p116.wait--; return; }
    if (p116.splits) {
        char back[96]; snprintf(back, sizeof back, "env DM_VK_GPUPROF=%s\nenv DM_VK_GPUPROF_SPLIT=0\nenv DM_VK_GPUPROF_LIST=1\n", p116.every);
        if (!p116_send("env DM_VK_GPUPROF_LIST=0\nenv DM_VK_GPUPROF_SPLIT=1\nenv DM_VK_GPUPROF=1\n")) { p116_note("the host's control file cannot be written: off"); p116.off = true; return; }
        usleep(130000);
        while (!p116_send(back)) usleep(100000);
        p116.splits--; p116.wait = P116_SPLIT_GAP; p116_note("GPU time of every draw of one frame (a short hitch; MC7_TRY=0 off)");
    }
}
