/* SPDX-License-Identifier: GPL-3.0-or-later */
/* P72 / P73 / P74: the stat parser, the census, the core table, the read-speed probe, the heat policy's state machine and switches, and the memory census
 * (meminfo, vmstat, smaps groups, memory types, the allocator tune). */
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
static void test_touch(void) {
    unsigned long f = p74_touch_block(4u << 20);               /* a fresh 4 MiB block: a page, a fault (the first block of the process is mapped, not recycled) */
    assert(f > 500);
    (void)p74_touch_block(0);                                  /* an empty block: nothing to touch, no crash */
}
static const char *const mem_text =
    "MemTotal:        7500000 kB\nMemFree:          100000 kB\nMemAvailable:     512000 kB\nBuffers:           10000 kB\nCached:          1100000 kB\n"
    "Active:          2000000 kB\nInactive:        3000000 kB\nActive(anon):    1000000 kB\nInactive(anon):  2000000 kB\nActive(file):    1000000 kB\n"
    "Inactive(file):  1000000 kB\nUnevictable:       50000 kB\nSwapTotal:       4000000 kB\nSwapFree:        3000000 kB\nMapped:           900000 kB\n"
    "Shmem:            400000 kB\nSlab:             300000 kB\nKernelStack:       40000 kB\nPageTables:        60000 kB\nPercpu:             8000 kB\nAnonPages:       2500000 kB\n";
static const char *const status_text = "Name:\tgame\nVmRSS:\t 1234567 kB\nRssAnon:\t  900000 kB\nRssFile:\t  300000 kB\nRssShmem:\t   34567 kB\nVmSwap:\t  200000 kB\n";
static void test_mem(void) {
    assert(p74_kv_kb(mem_text, "MemAvailable") == 512000);
    assert(p74_kv_kb(mem_text, "Active") == 2000000);          /* not Active(anon) */
    assert(p74_kv_kb(mem_text, "Active(file)") == 1000000);
    assert(p74_kv_kb(mem_text, "Nope") == -1 && p74_kv_kb(NULL, "x") == -1 && p74_kv_kb("", "x") == -1);
    assert(p74_kv_kb(status_text, "VmRSS") == 1234567 && p74_kv_kb(status_text, "VmSwap") == 200000);   /* a tab after the colon */
    assert(p74_other_kb(mem_text) == 1942000);                 /* 7500000 less free, the LRU lists, unevictable, slab, stacks, page tables, per-cpu */
    assert(p74_other_kb("MemTotal: 1 kB\n") == -1);            /* a counter missing */
    const char *pm = "some avg10=3.50 avg60=1.30 avg300=0.50 total=12345\nfull avg10=1.00 avg60=0.50 avg300=0.20 total=1000\n";
    double a, b;
    assert(p74_psi(pm, "some", &a, &b) && a > 3.49 && a < 3.51 && b > 1.29 && b < 1.31);
    assert(p74_psi(pm, "full", &a, &b) && a > 0.99 && a < 1.01);
    assert(!p74_psi("", "some", &a, &b) && !p74_psi(NULL, "some", &a, &b) && !p74_psi("some avg10=1\n", "some", &a, &b));
    size_t v[10] = {0};
    v[4] = (size_t)6 << 20; v[7] = (size_t)700 << 20; v[8] = (size_t)40 << 20;
    char line[760];
    int w = p74_format_mem(line, sizeof line, mem_text, status_text, pm, "some avg10=0.00 avg60=0.00 avg300=0.00 total=0\n", "", v);
    assert(w > 0 && (size_t)w < sizeof line && strlen(line) == (size_t)w);
    assert(strstr(line, "avail 500M free 97M of 7324M") && strstr(line, "slab 292M other 1896M") && strstr(line, "swap used 976M of 3906M"));
    assert(strstr(line, "proc rss 1205M anon 878M file 292M shmem 33M swapped 195M"));
    assert(strstr(line, "psi mem some 3.5/1.3 full 1.0/0.5 cpu 0.0/0.0 io -1.0/-1.0"));
    assert(strstr(line, "malloc in use 700M free 40M mapped 6M"));
    /* nothing readable: -1 everywhere, no crash */
    w = p74_format_mem(line, sizeof line, "", "", "", "", "", NULL);
    assert(w > 0 && strstr(line, "avail -1M") && strstr(line, "other -1M") && strstr(line, "swap used -1M") && !strstr(line, "malloc"));
    assert(p74_format_mem(line, 16, mem_text, status_text, pm, pm, pm, v) == 0);   /* too small for anything */
    /* a short buffer is cut, not overrun; the allocator's tail comes whole or not at all */
    int full = p74_format_mem(line, sizeof line, mem_text, status_text, pm, pm, pm, NULL);
    char tight[100];
    char *big = malloc((size_t)full + 100);
    assert(big);
    w = p74_format_mem(big, (size_t)full + 10, mem_text, status_text, pm, pm, pm, v);
    assert(w == full && !strstr(big, "malloc") && strlen(big) == (size_t)w);
    w = p74_format_mem(big, (size_t)full + 60, mem_text, status_text, pm, pm, pm, v);
    assert(w > full && strstr(big, "malloc in use 700M free 40M mapped 6M") && strlen(big) == (size_t)w);
    w = p74_format_mem(tight, sizeof tight, mem_text, status_text, pm, pm, pm, v);
    assert(w > 0 && w < (int)sizeof tight && strlen(tight) == (size_t)w);
    free(big);
}
static void test_vm(void) {
    const char *v1 = "nr_free_pages 100\npgpgin 5\npswpin 100\npswpout 50\npgmajfault 1000\npgscan_kswapd 2000\npgscan_direct 300\npgscan_direct_throttle 9\npgsteal_kswapd 1500\n"
                     "pgsteal_direct 200\nallocstall_normal 10\nallocstall_movable 5\nworkingset_refault_file 400\nworkingset_refault_anon 70\ncompact_stall 3\n";
    const char *v2 = "nr_free_pages 90\npgpgin 9\npswpin 24100\npswpout 4550\npgmajfault 28500\npgscan_kswapd 152000\npgscan_direct 6300\npgscan_direct_throttle 99\npgsteal_kswapd 14000\n"
                     "pgsteal_direct 650\nallocstall_normal 40\nallocstall_movable 25\nworkingset_refault_file 3400\nworkingset_refault_anon 23570\ncompact_stall 3";   /* no final newline */
    long long a[P74_VMN], b[P74_VMN];
    p74_vm_parse(v1, a);
    p74_vm_parse(v2, b);
    assert(a[0] == 1000 && a[1] == 100 && a[6] == 300 && a[9] == 15 && b[9] == 65 && b[10] == 3);   /* allocstall_* added up; pgscan_direct_throttle is not pgscan_direct */
    char line[400];
    int w = p74_format_vm(line, sizeof line, a, b, 5.0);
    assert(w > 0 && strlen(line) == (size_t)w);
    assert(strstr(line, "P74 vm 5.0s (pages/s): majfault 5500 swapin 4800 swapout 900 refault file 600 anon 4700"));
    assert(strstr(line, "scan kswapd 30000 direct 1200 | steal kswapd 2500 direct 90 | direct-reclaim stalls 10.0 compaction stalls 0.0"));
    /* a kernel without a counter: -1; a counter that went back: -1; no time: nothing */
    p74_vm_parse("pgmajfault 5\n", a);
    assert(a[0] == 5 && a[1] == -1 && a[9] == -1);
    w = p74_format_vm(line, sizeof line, a, a, 5.0);
    assert(w > 0 && strstr(line, "majfault 0 swapin -1"));
    p74_vm_parse("pgmajfault 1000\n", b);
    long long z[P74_VMN];
    p74_vm_parse("pgmajfault 2000\n", z);
    assert(p74_format_vm(line, sizeof line, z, b, 5.0) > 0 && strstr(line, "majfault -1"));
    assert(p74_format_vm(line, sizeof line, a, a, 0.0) == 0);
    assert(p74_format_vm(line, 20, a, a, 5.0) == 0);           /* too small for anything */
    w = p74_format_vm(line, 70, a, a, 5.0);
    assert(w == 69 && strlen(line) == 69);                     /* cut at the buffer */
    p74_vm_parse("", a);
    p74_vm_parse(NULL, a);
    assert(a[0] == -1);
}
static void test_text(void) {
    char o[200];
    p74_squeeze(o, sizeof o, "\n  Filename\t\t\tType\tSize\n/dev/block/zram0                       partition\t4194300\t0\t-2\n\n");
    assert(!strcmp(o, "Filename Type Size | /dev/block/zram0 partition 4194300 0 -2"));
    p74_squeeze(o, sizeof o, "160\n");
    assert(!strcmp(o, "160"));
    p74_squeeze(o, sizeof o, NULL);
    assert(!strcmp(o, ""));
    char t[10];
    p74_squeeze(t, sizeof t, "aaaa bbbb cccc dddd\neeee");
    assert(strlen(t) < sizeof t);
    p74_squeeze(t, 1, "abc");
    assert(t[0] == 0);
    /* Vulkan memory flags and the line of memory types */
    p74_flag_words(o, sizeof o, 0);
    assert(!strcmp(o, "none"));
    p74_flag_words(o, sizeof o, 0x7);
    assert(!strcmp(o, "device-local+host-visible+host-coherent"));
    p74_flag_words(o, sizeof o, 0x41);
    assert(!strcmp(o, "device-local+0x40"));
    p74_flag_words(o, sizeof o, 0x80);
    assert(!strcmp(o, "0x80"));
    unsigned long long hs[2] = {7ull << 30, 1ull << 30};
    unsigned hf[2] = {1, 0}, tf[3] = {0x7, 0x1, 0xe}, th[3] = {0, 0, 1};
    char line[400];
    int w = p74_format_memtypes(line, sizeof line, 2, hs, hf, 3, tf, th);
    assert(w > 0 && strlen(line) == (size_t)w);
    assert(strstr(line, "P74 memory: 2 heaps, 3 types | heap0 7168M device-local | heap1 1024M | type0 heap0 0x7 device-local+host-visible+host-coherent"));
    assert(strstr(line, "type1 heap0 0x1 device-local | type2 heap1 0xe host-visible+host-coherent+host-cached"));
    w = p74_format_memtypes(line, 100, 2, hs, hf, 3, tf, th);
    assert(w > 0 && w < 100 && strlen(line) == (size_t)w && line[w - 1] != '|' && line[w - 1] != ' ');   /* whole items only */
    assert(p74_format_memtypes(line, 20, 2, hs, hf, 3, tf, th) == 0);
}
static void test_smaps(void) {
    const char *text =
        "7f0000000000-7f0000400000 rw-p 00000000 00:00 0                          [anon:scudo:primary]\nSize:            4194304 kB\nRss:             3000000 kB\nPss:             3000000 kB\nSwap:             500000 kB\n"
        "7f0000400000-7f0000800000 rw-p 00000000 00:00 0                          [anon:scudo:primary]\nRss:             1000000 kB\nPss:             1000000 kB\nSwap:                  0 kB\n"
        "7f1000000000-7f1000100000 r-xp 00000000 fd:01 1234                       /system/lib64/libvulkan.so\nRss:                 800 kB\nPss:                 400 kB\nSwap:                  0 kB\n"
        "7f2000000000-7f2000100000 rw-s 00000000 00:01 55                         /memfd:pool12 (deleted)\nRss:                 100 kB\nSwap:                 20 kB\n"
        "7f3000000000-7f3000100000 rw-p 00000000 00:00 0 \nRss:                  60 kB\n"
        "7ffc00000000-7ffc00100000 rw-p 00000000 00:00 0                          [stack]\nRss:                  10 kB\n";
    static struct p74_smaps s;
    memset(&s, 0, sizeof s);
    p74_smaps_text(&s, text);
    assert(s.vmas == 6 && s.ng == 5);
    char line[760];
    int w = p74_format_smaps(line, sizeof line, &s, 9);
    assert(w > 0 && strlen(line) == (size_t)w);
    assert(strstr(line, "P74 maps: 6 mappings in 5 groups | [anon:scudo:primary] rw- rss 3906M swap 488M n 2 | libvulkan.so r-x rss 0M swap 0M n 1"));
    assert(strstr(line, "memfd:pool# rw- rss 0M") && strstr(line, "[anon] rw- rss 0M") && strstr(line, "[stack] rw- rss 0M"));   /* digits of a pool's name folded */
    /* only the first group fits in 90 bytes: the others are dropped whole */
    memset(&s, 0, sizeof s);
    p74_smaps_text(&s, text);
    w = p74_format_smaps(line, 90, &s, 9);
    assert(w > 0 && w < 90 && strlen(line) == (size_t)w && strstr(line, "n 2") && !strstr(line, "libvulkan"));
    memset(&s, 0, sizeof s);
    p74_smaps_text(&s, text);
    w = p74_format_smaps(line, sizeof line, &s, 2);            /* the top two */
    assert(strstr(line, "libvulkan.so") && !strstr(line, "memfd"));
    /* more distinct names than the table holds: the last group takes the rest, nothing is lost or overrun */
    unsigned total = P74_MAXG + 200;
    char *many = malloc((size_t)total * 128 + 1), *p = many;
    assert(many);
    for (unsigned i = 0; i < total; i++) p += sprintf(p, "7f00%08x000-7f00%08x100 r--p 00000000 fd:01 1 /data/file_%c%c%c\nRss: 4 kB\n", i, i, 'a' + i % 26, 'a' + (i / 26) % 26, 'a' + i / 676);
    memset(&s, 0, sizeof s);
    p74_smaps_text(&s, many);
    assert(s.vmas == total && s.ng == P74_MAXG);
    unsigned long long rss = 0;
    for (unsigned i = 0; i < s.ng; i++) rss += s.g[i].rss;
    assert(rss == 4ull * total);
    assert(!strcmp(s.g[P74_MAXG - 1].name, "[others]") && s.g[P74_MAXG - 1].n == 201);   /* the 1023 names that fit, the rest under one name */
    free(many);
    /* a very long header line is cut, not overrun */
    char longl[2000];
    memset(longl, 'x', sizeof longl);
    memcpy(longl, "7f00-7f01 rw-p 0 0:0 0 /", 24);
    longl[sizeof longl - 2] = '\n';
    longl[sizeof longl - 1] = 0;
    memset(&s, 0, sizeof s);
    p74_smaps_text(&s, longl);
    assert(s.vmas == 1);
    /* the real one */
    memset(&s, 0, sizeof s);
    assert(p74_smaps_read(&s, "/proc/self/smaps") && s.vmas > 5 && s.ng > 2);
    unsigned long long tot = 0;
    for (unsigned i = 0; i < s.ng; i++) tot += s.g[i].rss;
    assert(tot > 100);
    assert(!p74_smaps_read(&s, "/nonexistent/smaps"));
}
static int g_touches;
static unsigned long fake_touch(size_t bytes) {                /* a quarantine of 32: the first 33 touches fault in every page, then a block comes back */
    (void)bytes;
    return g_touches++ < 33 ? 256 : 0;
}
static unsigned long fake_touch_now(size_t bytes) { (void)bytes; return g_touches++ == 0 ? 256 : 3; }   /* the next block comes back at once */
static unsigned long fake_touch_never(size_t bytes) { (void)bytes; return 256; }
static unsigned long fake_touch_none(size_t bytes) { (void)bytes; return 0; }
static void test_reuse(void) {
    assert(p74_kept(1280, 0) && p74_kept(1280, 127) && !p74_kept(1280, 128) && !p74_kept(1280, 1280));
    assert(!p74_kept(0, 0) && !p74_kept(10, 0));               /* nothing to compare when the first touch took no faults */
    unsigned long first = 99;
    g_touches = 0;
    assert(p74_reuse_after(fake_touch, 48, &first) == 33 && first == 256);   /* touch 33 (counting from 0) is the first to come back */
    g_touches = 0;
    assert(p74_reuse_after(fake_touch, 20, &first) == 0);      /* not within 20 */
    g_touches = 0;
    assert(p74_reuse_after(fake_touch_now, 48, &first) == 1 && first == 256);
    assert(p74_reuse_after(fake_touch_never, 48, &first) == 0 && first == 256);
    assert(p74_reuse_after(fake_touch_none, 48, &first) == 0 && first == 0);
    assert(p74_reuse_after(fake_touch_now, 0, NULL) == 0);
}
static void test_zram(void) {
    char line[200];
    assert(p74_zram_line(line, sizeof line, "2147483648 536870912 570425344 0 600000000 12 0 0\n"));
    assert(!strcmp(line, "P74 zram: swap holds 2048M, compressed to 512M, taking 544M of RAM"));
    assert(!p74_zram_line(line, sizeof line, "") && !p74_zram_line(line, sizeof line, "12 34\n") && !p74_zram_line(line, sizeof line, NULL));
    assert(!p74_zram_line(line, 20, "1 2 3"));
}
static void test_malloc(void) {
    test_zram();
    test_reuse();
    int before = g_logs;
    setenv("MC7_MALLOC_CACHE", "0", 1);
    atomic_store(&p74_malloc_state, -1);
    p74_malloc_tune();
    assert(atomic_load(&p74_malloc_state) == 0 && g_logs == before + 1);
    p74_malloc_tune();                                         /* decided: once */
    assert(g_logs == before + 1);
    unsetenv("MC7_MALLOC_CACHE");
    atomic_store(&p74_malloc_state, -1);
    p74_malloc_tune();                                         /* the measurement runs and says what it saw (one line) */
    assert(atomic_load(&p74_malloc_state) == 1 && g_logs == before + 2);
    p74_malloc_tune();
    assert(g_logs == before + 2);
    size_t v[10];
    bool have = p74_mallinfo(v);
#ifndef __SANITIZE_ADDRESS__                                   /* the sanitizer's allocator has no mallinfo2 numbers */
    assert(!have || v[7] > 0 || v[4] > 0);
#else
    (void)have;
#endif
}
static void test_p74_tick(void) {
    static struct p72_state st;
    st.hz = 100;
    setenv("MC7_MALLOC_PURGE", "999999999", 1);                /* always short of memory ... */
    setenv("MC7_MALLOC_PURGE_FREE", "999999", 1);              /* ... but the allocator never holds that much unused: no purge */
    atomic_store(&p74_malloc_state, 1);
    int before = g_logs;
    p74_tick(&st, 0.0);
    assert(g_logs - before >= 2 && st.ticks == 1 && st.last_purge == 0 && st.sys_done);   /* the system line and the memory line */
    setenv("MC7_MALLOC_PURGE_FREE", "0", 1);                   /* any amount is enough: the purge runs, then not again for 30 s */
    before = g_logs;
    p74_tick(&st, 5.0);
    size_t mv[10];
    if (p74_mallinfo(mv)) assert(st.last_purge != 0 && g_logs - before >= 3);   /* memory, vmstat, purge */
    else assert(st.last_purge == 0);                           /* no allocator numbers: no purge */
    long lp = st.last_purge;
    before = g_logs;
    p74_tick(&st, 5.0);
    assert(g_logs - before >= 2 && st.last_purge == lp);       /* memory, vmstat: no second purge within 30 s */
    before = g_logs;
    p74_tick(&st, 5.0);                                        /* the fourth sample reads smaps */
    assert(g_logs - before >= 3 && st.ticks == 4);
    /* switched off, or the allocator left alone: no purge */
    static struct p72_state st2;
    setenv("MC7_MALLOC_PURGE", "0", 1);
    p74_tick(&st2, 5.0);
    assert(st2.last_purge == 0);
    setenv("MC7_MALLOC_PURGE", "999999999", 1);
    atomic_store(&p74_malloc_state, 0);
    p74_tick(&st2, 5.0);
    assert(st2.last_purge == 0);
    unsetenv("MC7_MALLOC_PURGE");
    atomic_store(&p74_malloc_state, 1);
    p74_tick(&st2, 5.0);                                       /* the default limit is far under this machine's free memory (or the purge is harmless) */
    /* the copy speed */
    void *h = NULL, *d = NULL;
    assert(!posix_memalign(&h, 64, 1u << 20) && !posix_memalign(&d, 64, 1u << 20));
    memset(h, 5, 1u << 20);
    assert(p72_copy_mbps(d, h, 1u << 20) > 50.0 && ((unsigned char *)d)[777] == 5);
    free(h);
    free(d);
}
static void test_tick(void) {
    static struct p72_state st;
    st.hz = sysconf(_SC_CLK_TCK);
    int before = g_logs;
    p72_tick(&st);                                             /* the first sample only keeps the thread and core counters (the memory lines come every time) */
    int first = g_logs - before;
    assert(st.have && st.np >= 1 && first >= 2);
    volatile unsigned long long x = 0;
    for (unsigned long long i = 0; i < 40000000ull; i++) x += i;
    usleep(120000);
    p72_tick(&st);
    assert(g_logs - before > first + 1);                       /* a threads line (and a cores line where /proc/stat can be read), the memory lines */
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
    test_touch();
    test_parse();
    test_census();
    test_cpus();
    test_live();
    test_mem();
    test_vm();
    test_text();
    test_smaps();
    test_malloc();
    test_p74_tick();
    test_tick();
    test_policy();
    test_gate();
    puts("P72/P73/P74: stat parser, thread census, core table, read-speed probe, heat policy, memory census, vmstat, smaps groups and allocator tune passed");
    return 0;
}
