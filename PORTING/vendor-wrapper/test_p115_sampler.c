/* P115: samples of a busy thread land in the function it is in, with its callers. */
#define _GNU_SOURCE
#include <assert.h>
#include "mc7_p115_sampler.h"
static atomic_bool stop; static atomic_int who[2]; static unsigned lines, outs; static uint32_t *got; static size_t gotn; static char libs[900];
static void say(const char *s) { lines++; if (!strncmp(s, "P115 batch", 10)) snprintf(libs, sizeof libs, "%s", s); puts(s); }
static void out(uint64_t key, const uint32_t *w, size_t n) { assert(key == outs); outs++; free(got); got = malloc(n * 4); assert(got); memcpy(got, w, n * 4); gotn = n; }
#define KEEP __attribute__((noinline, noclone, optimize("no-optimize-sibling-calls")))
static volatile unsigned sink;
KEEP static void work(unsigned n) { for (unsigned i = 0; i < n; i++) sink += i * i; }
KEEP static void middle(unsigned n) { work(n); sink++; }
KEEP static void outer(unsigned n) { middle(n); sink++; }
KEEP static void after(void) { sink++; }
static void *busy(void *a) { const int i = a != NULL; pthread_setname_np(pthread_self(), i ? "vk-enc" : "vk-replay"); atomic_store(&who[i], (int)gettid()); while (!atomic_load(&stop)) outer(20000); return a; }
int main(void) { setvbuf(stdout, NULL, _IONBF, 0);
    p113_say = say; p115_out = out; p115_th[0].batches = 1; p115_th[1].batches = 1;
    pthread_t t[2]; assert(!pthread_create(&t[0], NULL, busy, NULL) && !pthread_create(&t[1], NULL, busy, (void *)1)); while (!atomic_load(&who[0]) || !atomic_load(&who[1])) usleep(1000);
    int tids[2] = {atomic_load(&who[0]), 0};
    p115_tick(tids, false); assert(!p115_th[0].made);                              /* not in a menu */
    p115_tick(tids, true); assert(p115_th[0].made && !p115_th[1].made && p115_sig > 0);
    usleep(60000); p115_tick(tids, true); assert(atomic_load(&p115_th[0].hi) > atomic_load(&p115_th[0].lo));   /* the stack is known: started again with callers */
    usleep(1200000); assert(p115_th[0].made && atomic_load(&p115_th[0].n) > 60);
    tids[1] = tids[0]; tids[0] = 0;                                              /* the thread ended (as far as this knows): what there is goes out */
    p115_tick(tids, false); assert(!p115_th[0].made && outs == 1 && !p115_th[0].at);
    const size_t n = gotn / P115_DEEP; assert(n > 60 && gotn == n * P115_DEEP && strstr(libs, "samples of 'vk-replay'"));
    struct p115_mod m[64]; struct p115_mods s = {m, 0, 64}; dl_iterate_phdr(p115_phdr, &s); uintptr_t base = 0;
    for (unsigned i = 0; i < s.n; i++) if ((uintptr_t)work >= m[i].lo && (uintptr_t)work < m[i].hi) base = m[i].lo;
    assert(base);
    /* the functions follow each other in the file: [work, middle), [middle, outer), [outer, after) */
    const uint32_t w0 = (uint32_t)((uintptr_t)work - base), w1 = (uint32_t)((uintptr_t)middle - base), w2 = (uint32_t)((uintptr_t)outer - base), w3 = (uint32_t)((uintptr_t)after - base);
    assert(w0 < w1 && w1 < w2 && w2 < w3);
    unsigned in = 0, top = 0, order = 0;   /* the loop is a leaf without a frame of its own: its caller is in the link register (none on x86), the chain starts one above */
    for (size_t i = 0; i < n; i++) {
        const uint32_t a = got[i] & 0xfffffff; unsigned at = 0;
        if (a < w0 || a >= w1) continue;
        in++;
        for (unsigned k = 1; k < 4 && !at; k++) { const uint32_t c = got[k * n + i] & 0xfffffff; if (c >= w2 && c < w3) at = k; }
        if (!at) continue;
        top++; order += got[(at + 1) * n + i] != 0;   /* and the thread's own function above it */
    }
    printf("%zu samples, %u in the loop, %u of them with the outermost function, %u with what called that\n", n, in, top, order);
    assert(in * 10 >= n * 9 && top * 10 >= in * 9 && order * 10 >= in * 9);
    after(); tids[0] = 0; tids[1] = 0; p115_tick(tids, true); assert(outs == 1);
    p115_th[1].batches = 1; tids[1] = 999999999; p115_tick(tids, true); assert(p115_th[1].batches == 0 && !p115_th[1].made);   /* no such thread: said once, given up */
    const unsigned l = lines; p115_tick(tids, true); assert(lines == l);
    atomic_store(&stop, true); pthread_join(t[0], NULL); pthread_join(t[1], NULL); free(got); puts("P115 ok"); return 0;
}
