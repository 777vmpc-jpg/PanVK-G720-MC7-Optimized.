/* SPDX-License-Identifier: GPL-3.0-or-later
 * Test of mc7_p109_stall.h (118.40.191): one line for a stall, with the thread that ran and the one that waited; none while work comes. */
#define _GNU_SOURCE
#include <assert.h>
#include "mc7_p109_stall.h"
static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
static char got[16][1000]; static unsigned ngot;
static void say(const char *s) { pthread_mutex_lock(&mu); assert(ngot < 16); snprintf(got[ngot++], sizeof got[0], "%s", s); pthread_mutex_unlock(&mu); }
static unsigned count(void) { pthread_mutex_lock(&mu); const unsigned n = ngot; pthread_mutex_unlock(&mu); return n; }
static atomic_int stop;
static void *spin(void *a) { (void)a; pthread_setname_np(pthread_self(), "0x1005 Fore) (1"); while (!atomic_load(&stop)) {} return NULL; }
static void *wait1(void *a) { (void)a; pthread_setname_np(pthread_self(), "vk-replay"); while (!atomic_load(&stop)) usleep(20000); return NULL; }
int main(void) {
    struct mc7_sw_thread t;
    assert(mc7_sw_parse("812 (a) b) D 1 2 3 4 5 6 7 8 99 10 21 12 0 0 20\n", &t) && t.tid == 812 && !strcmp(t.name, "a) b") && t.state == 'D' && t.flt == 99 && t.cpu == 33);
    assert(!mc7_sw_parse("812 nothing", &t) && !mc7_sw_parse("", &t) && !mc7_sw_parse("1 (x)", &t) && !mc7_sw_parse("1 (x) S 3", &t));
    /* a full table and a short line: cut between two threads, never past the end */
    static struct mc7_sw_thread a[MC7_SW_MAX], b[MC7_SW_MAX];
    for (unsigned i = 0; i < MC7_SW_MAX; i++) { a[i] = (struct mc7_sw_thread){.tid = (int)(1u << 30) + (int)i, .state = 'D', .cpu = i}; snprintf(a[i].name, 17, i % 3 ? "thread %u" : "vk-%u", i); b[i] = a[i]; b[i].cpu += 7; b[i].flt = 3; }
    for (size_t cap = 200; cap < 960; cap += 7) { char s[1000]; memset(s, 'Z', sizeof s); mc7_sw_line(s, cap, 150, 50, a, MC7_SW_MAX, b, MC7_SW_MAX); assert(strlen(s) < cap && s[cap] == 'Z'); }
    mc7_sw_say = say;
    pthread_t p, q; assert(!pthread_create(&p, NULL, spin, NULL) && !pthread_create(&q, NULL, wait1, NULL));
    for (unsigned i = 0; i < 40; i++) { mc7_sw_beat(); usleep(10000); }
    assert(count() == 1 && strstr(got[0], "stall log: on"));
    usleep(400000);                     /* the stall */
    assert(count() == 2);
    puts(got[1]);
    assert(strstr(got[1], "P109 nothing for the GPU for ") && strstr(got[1], "'vk-replay' S") && strstr(got[1], "| ran: ") && strstr(got[1], "'0x1005 Fore) (1' R"));
    for (unsigned i = 0; i < 20; i++) { mc7_sw_beat(); usleep(10000); }
    assert(count() == 3 && strstr(got[2], "work again after 4"));
    puts(got[2]);
    usleep(300000); assert(count() == 3);   /* within a second of the last line: none */
    atomic_store(&stop, 1); pthread_join(p, NULL); pthread_join(q, NULL);
    puts("P109 PASS");
    return 0;
}
