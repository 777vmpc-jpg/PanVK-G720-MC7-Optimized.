/* P114: which thread gets which cores, and the question to the kernel. */
#define _GNU_SOURCE
#include <assert.h>
#include "mc7_p114_free_cores.h"
static char said[4000];
static void say(const char *s) { strncat(said, s, sizeof said - strlen(said) - 2); strcat(said, "\n"); }
static atomic_bool stop;
static void *idle(void *a) { pthread_setname_np(pthread_self(), a); while (!atomic_load(&stop)) usleep(2000); return a; }
static void *ask(void *a) { p114_ask(); return a; }
int main(void) { setvbuf(stdout, NULL, _IONBF, 0);
    const unsigned long long f0 = 0xf0, ff = 0xff;
    assert(p114_choice("AudioTrack", f0, f0, ff, 3) == ff && p114_choice("AudioTrack", f0, f0, ff, 19.9) == ff);
    assert(!p114_choice("AudioTrack", f0, f0, ff, 20) && !p114_choice("AudioTrack", f0, f0, ff, 90));          /* busy: stays */
    assert(p114_choice("0x100a Pthread_", ff, f0, ff, 28) == f0 && !p114_choice("0x100a Pthread_", ff, f0, ff, 24) && !p114_choice("x", ff, f0, ff, 3));   /* back, and no flapping in between */
    assert(p114_choice("0x100a Job0", f0, f0, ff, 95) == ff && !p114_choice("0x100a Job0", ff, f0, ff, 95) && p114_choice("vk-upload", f0, f0, ff, 80) == ff && p114_choice("vk-psoasync", f0, f0, ff, 90) == ff);
    assert(!p114_choice("vk-replay", f0, f0, ff, 1) && !p114_choice("vk-enc", f0, f0, ff, 1) && p114_choice("vk-encx", f0, f0, ff, 1) == ff);
    assert(!p114_choice("a", 0x30, f0, ff, 1) && !p114_choice("a", 0, f0, ff, 1) && !p114_choice("a", f0, f0, f0, 1) && !p114_choice("a", f0, f0, 0x7f, 1) && !p114_choice("a", f0, f0, 0x0f, 1));
    p114_say = say; const unsigned long long me = p114_mask((int)gettid()); assert(me);
    if (me & (me - 1)) {   /* two cores or more: the case of the phone, the process on one of them, a light thread widened by the window */
        const unsigned long long one = me & -me; assert(p114_set((int)gettid(), one) && p114_mask((int)gettid()) == one);
        pthread_t t[2]; assert(!pthread_create(&t[0], NULL, idle, "light") && !pthread_create(&t[1], NULL, idle, "vk-replay")); usleep(30000);
        static struct p113_t a[P113_MAX], b[P113_MAX]; const unsigned na = p113_take(a, P113_MAX); usleep(200000); unsigned nb = p113_take(b, P113_MAX);
        p113_since(a, na, b, nb);
        p114_ask(); assert(p114.asked && p114.had == one && strstr(said, "P114 cores: the main thread has "));
        assert(p114.on && p114.had == one && (p114.all & one) && p114.all != one);   /* the main thread asked here, so it is wide already */
        said[0] = 0; assert(p114_window(b, nb, 200) == 1 && strstr(said, "1 light threads now on"));
        unsigned wide = 0; for (unsigned i = 0; i < nb; i++) { char n[32]; p113_file(b[i].tid, "comm", n, sizeof n);
            if (!strncmp(n, "light", 5)) { assert(p114_mask(b[i].tid) == p114.all); wide++; } else if (!strncmp(n, "vk-replay", 9)) { assert(p114_mask(b[i].tid) == one); wide++; } }
        assert(wide == 2 && !p114_window(b, nb, 200) && !p114_window(b, nb, 0));
        for (unsigned i = 0; i < nb; i++) b[i].run = 200ull * 1000000 / 2;            /* half a core each: back */
        assert(p114_window(b, nb, 200) >= 1);
        atomic_store(&stop, true); pthread_join(t[0], NULL); pthread_join(t[1], NULL);
    } else puts("(one core here: only the choice)");
    if (me & (me - 1)) {   /* 195: the phone's own case, the main thread wide and everyone else on some cores: the question comes from another thread */
        const unsigned long long one = me & -me; assert(p114_set((int)gettid(), me)); memset(&p114, 0, sizeof p114); said[0] = 0;
        pthread_t t; pthread_attr_t a; cpu_set_t c; CPU_ZERO(&c); for (unsigned i = 0; i < 64; i++) if (one >> i & 1) CPU_SET(i, &c);
        pthread_attr_init(&a); pthread_attr_setaffinity_np(&a, sizeof c, &c); assert(!pthread_create(&t, &a, ask, NULL)); pthread_join(t, NULL);
        assert(p114.on && p114.had == one && p114.all != one && strstr(said, "the light threads get the wider mask"));
        memset(&p114, 0, sizeof p114); p114_ask(); assert(!p114.on && p114.had == p114.all);   /* nobody held back: nothing to do */
    }
    puts(said); puts("P114 ok"); return 0;
}
