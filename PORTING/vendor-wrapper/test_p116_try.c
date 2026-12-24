/* P116: the turns of a trial, what goes to the host's control file and what is kept. */
#define _GNU_SOURCE
#include <assert.h>
#include "mc7_p116_try.h"
static char said[2000], f[] = "/tmp/p116-ctl-XXXXXX";
static void say(const char *s) { snprintf(said, sizeof said, "%s", s); puts(s); }
static size_t file(char *d, size_t cap) { const int h = open(f, O_RDWR); assert(h >= 0); const ssize_t n = read(h, d, cap - 1); assert(n >= 0); d[n] = 0; assert(!ftruncate(h, 0)); close(h); return (size_t)n; }
static int now_on = -1; static bool set(bool on) { now_on = on; return true; }
static void frames(unsigned n, unsigned us) { static uint64_t t = 1000; atomic_store(&p116_iv_from, 0); t += 500000; p116_frame(t); for (unsigned i = 0; i < n; i++) p116_frame(t += us); }   /* a stop before them, which does not count */
/* One whole trial of the encoder's wait: wide us a frame with 1000, narrow with 200. */
static void spin(unsigned narrow, unsigned wide) {
    char d[400]; memset(&p116_spin, 0, sizeof p116_spin);
    for (unsigned k = 0; k < 40 && !p116_spin.over; k++) {
        p116_tick(true, 0, true);
        if (file(d, sizeof d) && !p116_spin.over) assert(!strcmp(d, p116_way(p116_spin.turn) ? "env DM_VK_ENC_SPIN=1000\n" : "env DM_VK_ENC_SPIN=200\n"));
        if (p116_spin.over) assert(!strcmp(d, wide * 100 <= narrow * 98 ? "env DM_VK_ENC_SPIN=1000\n" : "env DM_VK_ENC_SPIN=200\n"));
        if (p116_spin.run && !p116_spin.tick) frames(100, p116_way(p116_spin.turn) ? wide : narrow);
    }
    assert(p116_spin.over && p116_spin.n[0] == 400 && p116_spin.n[1] == 400);
}
int main(void) { setvbuf(stdout, NULL, _IONBF, 0);
    char d[400]; unsigned b = 0; for (unsigned t = 0; t < P116_TURNS; t++) b += p116_way(t);
    assert(b == P116_TURNS / 2 && p116_way(0) && !p116_way(1) && !p116_way(2) && p116_way(3) && !p116_way(4) && p116_way(5) && p116_way(6) && !p116_way(7));
    struct p116_trial t = {0};   /* a turn that is cut off is done again, and the usual way is back meanwhile */
    assert(!p116_step(&t, false, true, set) && now_on == -1); assert(!p116_step(&t, true, true, set) && now_on == 1 && t.run);
    assert(!p116_step(&t, true, true, set)); assert(!p116_step(&t, true, true, set) && t.turn == 1 && now_on == 0);
    assert(!p116_step(&t, false, true, set) && now_on == 1 && !t.run && t.turn == 1); assert(!p116_step(&t, true, true, set) && now_on == 0 && t.turn == 1 && !t.tick);
    const uint64_t at = p116_us(); assert(atomic_load(&p116_iv_from) > at);   /* the first second */
    p116_frame(at); p116_frame(at + 20000); assert(!atomic_load(&p116_iv_n)); p116_frame(at + 1100000); p116_frame(at + 1116000); assert(atomic_load(&p116_iv_n) == 1 && atomic_load(&p116_iv_us) == 16000);
    const int h = mkstemp(f); assert(h >= 0); close(h); setenv("DM_CTL", f, 1); setenv("DM_VK_GPUPROF", "600", 1); p113_say = say;
    for (unsigned i = 0; i < 6; i++) { p116_tick(false, 1, false); p116_tick(true, 1, false); p116_tick(true, 1, false); } assert(!file(d, sizeof d));   /* never busy long enough */
    p116_tick(true, 1, false); file(d, sizeof d);
    assert(!strcmp(d, "env DM_VK_GPUPROF_LIST=0\nenv DM_VK_GPUPROF_SPLIT=1\nenv DM_VK_GPUPROF=1\nenv DM_VK_GPUPROF=600\nenv DM_VK_GPUPROF_SPLIT=0\nenv DM_VK_GPUPROF_LIST=1\n"));
    for (unsigned i = 0; i < 30; i++) p116_tick(true, 1, false);
    assert(!file(d, sizeof d));   /* once */
    p116.spin = true; spin(25000, 24000); assert(strstr(said, "1000 us stays")); spin(25000, 24800); assert(strstr(said, ": 200 us stays")); spin(24000, 26000); assert(strstr(said, ": 200 us stays"));
    memset(&p116, 0, sizeof p116); setenv("MC7_TRY", "0", 1); for (unsigned i = 0; i < 9; i++) p116_tick(true, 1, true);
    assert(!file(d, sizeof d) && p116.off);
    unlink(f); puts("P116 ok"); return 0;
}
