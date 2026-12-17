/* SPDX-License-Identifier: GPL-3.0-or-later */
/* P72 / P73: the stat parser, the census, the core table, the read-speed probe and the heat policy's state machine and switches. */
#define _GNU_SOURCE
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/syscall.h>
static int g_logs;
static bool g_fc = true;
static bool g_host_known = true;
#define LOGI(...) do { g_logs++; printf("  log: "); printf(__VA_ARGS__); printf("\n"); } while (0)
#define P72_IS_FC() (g_fc)
#define P72_HOST_KNOWN() (g_host_known)
#include "mc7_fps_probe.h"

/* A stat line with every field in place: after the state letter 6 fields, minflt, cminflt, majflt, cmajflt, utime, stime, 10 more up to itrealvalue,
 * 16 up to cnswap, exit_signal, then the core. */
static void mkstat(char *dst, size_t n, int tid, const char *name, unsigned long long minf, unsigned long long majf, unsigned long long ut, unsigned long long st, int cpu) {
    snprintf(dst, n, "%d (%s) R 1 2 3 0 -1 0 %llu 0 %llu 0 %llu %llu 0 0 20 -8 41 0 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20 17 %d 0 0 0 0 0\n", tid, name, minf, majf, ut, st, cpu);
}
static void test_parse(void) {
    struct p72_row r;
    char line[400];
    /* a guest thread's name has a space */
    mkstat(line, sizeof line, 11700, "0x1001 Pthread_", 15, 7, 700, 200, 6);
    assert(p72_parse_stat(line, &r));
    assert(r.tid == 11700 && !strcmp(r.name, "0x1001 Pthread_"));
    assert(r.minflt == 15 && r.majflt == 7 && r.utime == 700 && r.stime == 200 && r.cpu == 6);
    /* a name with parentheses, cut to 15 characters */
    mkstat(line, sizeof line, 42, "a) b (c) is a long name", 9, 3, 10, 20, 3);
    assert(p72_parse_stat(line, &r));
    assert(r.tid == 42 && strlen(r.name) == 15 && r.minflt == 9 && r.majflt == 3 && r.utime == 10 && r.stime == 20 && r.cpu == 3);
    assert(!p72_parse_stat("garbage", &r));
    assert(!p72_parse_stat("0 (x) S 1 1\n", &r));   /* thread id 0 */
    assert(!p72_parse_stat(NULL, &r));
    /* a line cut short keeps what it has */
    assert(p72_parse_stat("7 (cut) S 1 2 3 0 -1 0 5 0 2 0 9 4\n", &r) && r.minflt == 5 && r.majflt == 2 && r.utime == 9 && r.stime == 4 && r.cpu == 0);
}
static void test_census(void) {
    struct p72_row a[3] = {{1, "main", 100, 20, 5, 1, 4}, {2, "vk-replay", 400, 100, 50, 0, 5}, {3, "gone", 10, 0, 0, 0, 0}};
    struct p72_row b[3] = {{1, "main", 130, 25, 9, 1, 4}, {2, "vk-replay", 700, 150, 450, 2, 7}, {4, "new", 30, 10, 1, 0, 2}};
    struct p72_delta d[8];
    unsigned n = p72_deltas(a, 3, b, 3, d, 8);
    assert(n == 3);
    p72_sort(d, n);
    assert(d[0].tid == 2 && d[0].user == 300 && d[0].sys == 50 && d[0].minflt == 400 && d[0].majflt == 2);
    assert(d[1].tid == 4 && d[1].user == 30 && d[1].sys == 10);   /* a thread that started inside the interval counts from its start */
    assert(d[2].tid == 1 && d[2].user == 30 && d[2].sys == 5);
    d[0].mask = 0xf0;
    char line[700];
    int w = p72_format(line, sizeof line, d, n, 2, 5.0, 100);
    assert(w > 0 && (size_t)w < sizeof line);
    /* 350 ticks over 5 s at 100 Hz = 70 % of a core */
    assert(strstr(line, "vk-replay(2) 70% u60 s10 mn400 mj2 cpu7 mf0"));
    assert(strstr(line, "process 85%") && strstr(line, "3 threads"));
    assert(strstr(line, "new(4) 8%") && !strstr(line, "main(1)"));   /* only the top 2 */
    /* a counter that went backwards (a recycled thread id) does not wrap */
    struct p72_row c[1] = {{1, "main", 50, 5, 1, 0, 4}};
    assert(p72_deltas(a, 3, c, 1, d, 8) == 1 && d[0].user == 0 && d[0].sys == 0 && d[0].minflt == 0);
    /* a short buffer is cut, not overrun */
    char tiny[80];
    n = p72_deltas(a, 3, b, 3, d, 8);
    w = p72_format(tiny, sizeof tiny, d, n, 8, 5.0, 100);
    assert(w > 0 && (size_t)w < sizeof tiny && strlen(tiny) == (size_t)w);
    assert(p72_format(tiny, sizeof tiny, d, n, 8, 0.0, 100) == 0);
}
static void test_cpus(void) {
    const char *t1 = "cpu  1000 0 500 8000 100 0 0 0 0 0\ncpu0 100 0 50 800 10 0 0 0 0 0\ncpu1 200 0 100 700 0 0 0 0 0 0\ncpu7 900 0 100 0 0 0 0 0 0 0\nintr 1 2 3\n";
    const char *t2 = "cpu  2000 0 900 8500 100 0 0 0 0 0\ncpu0 200 0 100 850 10 0 0 0 0 0\ncpu1 300 0 150 750 0 0 0 0 0 0\ncpu7 1800 0 200 0 0 0 0 0 0 0\nintr 1 2 3\n";
    struct p72_cpu a[P72_MAXCPU] = {{0, 0}}, b[P72_MAXCPU] = {{0, 0}};
    assert(p72_parse_cpus(t1, a, P72_MAXCPU) == 8);
    assert(p72_parse_cpus(t2, b, P72_MAXCPU) == 8);
    assert(a[0].busy == 150 && a[0].total == 960);
    char line[300];
    assert(p72_format_cpus(line, sizeof line, a, b, 8) > 0);
    assert(strstr(line, "c0 75") && strstr(line, "c1 ") && strstr(line, "c7 100"));   /* cpu0: 150 busy of 200 new ticks */
    assert(strstr(line, "c2 0"));                                                     /* a core that is not in the file reads 0 */
    assert(p72_parse_cpus("nothing here\n", a, P72_MAXCPU) == 0);
    assert(p72_parse_cpus("cpu99 1 2 3 4 5 6 7 8\n", a, P72_MAXCPU) == 0);   /* beyond the table */
}
static void test_live(void) {
    struct p72_row rows[P72_MAXT];
    unsigned n = p72_read_threads(rows, P72_MAXT);
    assert(n >= 1);
    int me = (int)syscall(SYS_gettid);
    bool found = false;
    for (unsigned i = 0; i < n; i++) if (rows[i].tid == me) found = true;
    assert(found);
    void *h = NULL;
    assert(!posix_memalign(&h, 64, 4u << 20));
    memset(h, 3, 4u << 20);
    double mb = p72_read_mbps(h, 4u << 20);
    assert(mb > 50.0);   /* any memory reads faster than 50 MB/s */
    free(h);
}
static void test_tick(void) {
    static struct p72_state st;
    st.hz = sysconf(_SC_CLK_TCK);
    int before = g_logs;
    p72_tick(&st);                                             /* the first sample only keeps the counters */
    assert(g_logs == before && st.have && st.np >= 1);
    volatile unsigned long long x = 0;
    for (unsigned long long i = 0; i < 40000000ull; i++) x += i;
    usleep(120000);
    p72_tick(&st);
    assert(g_logs > before);                                   /* a threads line (and a cores line where /proc/stat can be read) */
}
static void test_policy(void) {
    assert(p73_step(P73_COOL, 0.30, 0.45, 0.40) == P73_COOL);
    assert(p73_step(P73_COOL, 0.45, 0.45, 0.40) == P73_HOT);
    assert(p73_step(P73_HOT, 0.42, 0.45, 0.40) == P73_HOT);    /* between the limits: the state stays */
    assert(p73_step(P73_HOT, 0.399, 0.45, 0.40) == P73_COOL);
    assert(p73_step(P73_HOT, NAN, 0.45, 0.40) == P73_HOT);     /* NaN is no answer */
    assert(p73_step(P73_COOL, NAN, 0.45, 0.40) == P73_COOL);
    assert(p73_step(P73_COOL, -1.0, 0.45, 0.40) == P73_COOL);  /* the worker's "not read" */
    assert(p73_step(P73_COOL, INFINITY, 0.45, 0.40) == P73_COOL);
    setenv("DM_VK_GPU_FLOOR", "1", 1);
    setenv("DM_VK_GPU_FLOOR_ADPF", "1", 1);
    unsetenv("DM_VK_ADPF_SPAN");                               /* a name that does not exist is not created */
    p73_apply(true);
    assert(!strcmp(getenv("DM_VK_GPU_FLOOR"), "0") && !strcmp(getenv("DM_VK_GPU_FLOOR_ADPF"), "0") && !getenv("DM_VK_ADPF_SPAN"));
    p73_apply(true);
    p73_apply(false);
    assert(!strcmp(getenv("DM_VK_GPU_FLOOR"), "1") && !strcmp(getenv("DM_VK_GPU_FLOOR_ADPF"), "1") && !getenv("DM_VK_ADPF_SPAN"));
    p73_apply(false);                                          /* back twice: nothing more */
    assert(!strcmp(getenv("DM_VK_GPU_FLOOR"), "1"));
}
static void test_gate(void) {
    unsetenv("DM_TEMP");
    unsetenv("MC7_FPS_PROBE");
    assert(!p72_enabled());                                    /* no title environment yet: not decided */
    assert(atomic_load(&p72_state) == -1);
    p72_probe_map("x", 2u << 20);                              /* off: nothing is read */
    setenv("DM_TEMP", "/t/0100C49025D3E000", 1);
    assert(p72_enabled());
    assert(atomic_load(&p72_state) == 1);
    /* the heat policy is off unless MC7_SUSTAIN=1: a hot headroom changes nothing */
    setenv("DM_VK_GPU_FLOOR", "1", 1);
    setenv("DM_VK_GPU_FLOOR_ADPF", "1", 1);
    setenv("DM_VK_ADPF_SPAN", "100", 1);
    unsetenv("MC7_SUSTAIN");
    p73_feed(0.60f);
    assert(!strcmp(getenv("DM_VK_ADPF_SPAN"), "100") && !strcmp(getenv("DM_VK_GPU_FLOOR"), "1") && atomic_load(&p73_state) == P73_COOL);
    setenv("MC7_SUSTAIN", "0", 1);
    atomic_store(&p73_on_state, -1);
    p73_feed(0.60f);
    assert(!strcmp(getenv("DM_VK_ADPF_SPAN"), "100"));
    /* on with MC7_SUSTAIN=1, but not with the cool power profile (it is already off then) */
    setenv("MC7_SUSTAIN", "1", 1);
    setenv("MC7_POWER_PROFILE", "cool", 1);
    atomic_store(&p73_on_state, -1);
    p73_feed(0.60f);
    assert(!strcmp(getenv("DM_VK_ADPF_SPAN"), "100"));
    unsetenv("MC7_POWER_PROFILE");
    atomic_store(&p73_on_state, -1);
    /* the heat policy follows the headroom */
    p73_feed(0.30f);
    assert(!strcmp(getenv("DM_VK_ADPF_SPAN"), "100"));
    p73_feed(0.48f);
    assert(!strcmp(getenv("DM_VK_ADPF_SPAN"), "0") && !strcmp(getenv("DM_VK_GPU_FLOOR"), "0"));
    p73_feed(NAN);
    assert(!strcmp(getenv("DM_VK_ADPF_SPAN"), "0"));
    p73_feed(0.41f);
    assert(!strcmp(getenv("DM_VK_ADPF_SPAN"), "0"));
    p73_feed(0.39f);
    assert(!strcmp(getenv("DM_VK_ADPF_SPAN"), "100") && !strcmp(getenv("DM_VK_GPU_FLOOR"), "1") && !strcmp(getenv("DM_VK_GPU_FLOOR_ADPF"), "1"));
    /* the probe on a plain buffer (what bridge_map2 passes in) logs once per map, three times at most */
    void *h = NULL;
    assert(!posix_memalign(&h, 4096, 4u << 20));
    memset(h, 1, 4u << 20);
    int before = g_logs;
    for (int i = 0; i < 6; i++) p72_probe_map(h, 4u << 20);
    assert(g_logs - before == 3);
    p72_probe_map(h, 64u << 10);                               /* under 1 MiB: skipped */
    assert(g_logs - before == 3);
    free(h);
    p72_start();                                               /* the census thread starts (its first line comes after 5 s; the test is gone by then) */
}
int main(void) {
    test_parse();
    test_census();
    test_cpus();
    test_live();
    test_tick();
    test_policy();
    test_gate();
    puts("P72/P73: stat parser, thread census, core table, read-speed probe, heat policy and its switches passed");
    return 0;
}
