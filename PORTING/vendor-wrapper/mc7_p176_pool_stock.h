/* SPDX-License-Identifier: GPL-3.0-or-later */
/* P176 (118.40.235): memory for the game's pools made before it is asked for.
 *
 * When a game opens a menu, a loading screen or a new scene it makes texture pools, and the host turns each into memory the GPU shares: a buffer and memory of its size that Android can share, one after
 * the other on the thread that draws. The 234 run of Dragon Ball: 1024 of them, 1.9 ms each for the memory alone (asked of another process, and cleared by the kernel), up to 94 in one picture. The
 * same few sizes come again and again (4, 2, 1.5 and 0.5 MiB; FC 27: 4 and 8).
 *
 * A thread of the driver keeps some pairs of buffer and memory of those sizes ready, made by the very calls the host's own request leads to, with the same numbers. A request that is the same in all
 * of them gets a pair; anything else goes the old way. What a pair holds does not matter: the host writes the whole range, zeros included, before it is mapped.
 *
 * Sizes are learned: kept from the third request on, more of what is asked for more. At most 48 MiB, none while less than 1200 MiB are free, given back below 900.
 * MC7_POOL_STOCK=<MiB, 0 to 128>, off unless set (239: with it on, or with P131, Sparking! ZERO showed stripes in one arena). 48 is what 235 to 238 used. */
#ifndef MC7_P176_POOL_STOCK_H
#define MC7_P176_POOL_STOCK_H
#include <vulkan/vulkan.h>
#include <errno.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <time.h>
#ifndef P176_LOG
#define P176_LOG LOGI
#endif
enum { P176_KINDS = 8, P176_DEEP = 10, P176_ROOM = 1200, P176_SHORT = 900, P176_LEARN = 3, P176_BIGGEST = 16 };
struct p176_kind { VkDeviceSize size, bytes; VkBufferUsageFlags usage; uint32_t type; bool address; float asked; unsigned have; struct { VkBuffer buffer; VkDeviceMemory memory; } ready[P176_DEEP]; };
struct p176_calls {   /* the driver's own; make: a pair as the host's request would get it, false when there is none */
    bool (*make)(VkDevice dev, const struct p176_kind *k, VkBuffer *b, VkDeviceMemory *m);
    void (*drop)(VkDevice dev, VkBuffer b, VkDeviceMemory m);
    unsigned (*room)(void);   /* MiB free */
};
static struct { pthread_mutex_t mu; pthread_cond_t work, idle; VkDevice dev; struct p176_calls c; struct p176_kind kind[P176_KINDS]; uint64_t held, most, looked, rest;
    unsigned taken, missed; bool on, running, busy, low; } p176 = { .mu = PTHREAD_MUTEX_INITIALIZER, .work = PTHREAD_COND_INITIALIZER, .idle = PTHREAD_COND_INITIALIZER };
static inline uint64_t p176_ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint64_t)t.tv_sec * 1000u + (uint64_t)t.tv_nsec / 1000000u; }
static inline uint32_t p176_mib(const char *s) {
    if (!s || !*s) return 0;
    char *end; const long v = strtol(s, &end, 10);
    return *end || v < 0 ? 0u : v > 128 ? 128u : (uint32_t)v;
}
/* how many of a kind are wanted: its share of the room, by how much of the bytes asked for lately were its */
static unsigned p176_want(const struct p176_kind *k) {
    if (k->asked < P176_LEARN - .5f || !k->bytes) return 0;
    float all = 0; for (unsigned i = 0; i < P176_KINDS; i++) if (p176.kind[i].asked >= P176_LEARN - .5f) all += p176.kind[i].asked * (float)p176.kind[i].bytes;
    const float n = (float)p176.most * k->asked / all;
    return n >= P176_DEEP ? (unsigned)P176_DEEP : n < 1 ? (k->bytes * 2 <= p176.most ? 1u : 0u) : (unsigned)n;
}
/* one pair out of the stock to be dropped by the caller without the lock */
static bool p176_out(struct p176_kind *k, VkBuffer *b, VkDeviceMemory *m) {
    if (!k->have) return false;
    k->have--; *b = k->ready[k->have].buffer; *m = k->ready[k->have].memory; p176.held -= k->bytes; return true;
}
static void *p176_main(void *none) {
    (void)none;
#ifdef __linux__
    (void)pthread_setname_np(pthread_self(), "mc7-pools");
#endif
    pthread_mutex_lock(&p176.mu);
    while (p176.dev) {
        const uint64_t now = p176_ms(); const VkDevice dev = p176.dev; const struct p176_calls c = p176.c;
        if (now - p176.looked >= 250) {   /* the free memory, without the lock: it is a file */
            p176.looked = now; p176.busy = true; pthread_mutex_unlock(&p176.mu); const unsigned mib = c.room(); pthread_mutex_lock(&p176.mu); p176.busy = false; pthread_cond_broadcast(&p176.idle);
            if (!p176.dev) break;
            if (mib < P176_SHORT) p176.low = true; else if (mib >= P176_ROOM) p176.low = false;
        }
        struct p176_kind *less = NULL, *more = NULL; float worst = 1;
        for (unsigned i = 0; i < P176_KINDS; i++) {
            struct p176_kind *k = &p176.kind[i]; const unsigned want = p176.low ? 0 : p176_want(k);
            if (k->have > want) { if (!more) more = k; }
            else if (want && k->have < want && (float)k->have / (float)want < worst) { worst = (float)k->have / (float)want; less = k; }
        }
        VkBuffer b = VK_NULL_HANDLE; VkDeviceMemory m = VK_NULL_HANDLE;
        if (more && (p176.low || (less && p176.held + less->bytes > p176.most))) {
            p176_out(more, &b, &m); p176.busy = true; pthread_mutex_unlock(&p176.mu); c.drop(dev, b, m); pthread_mutex_lock(&p176.mu); p176.busy = false; pthread_cond_broadcast(&p176.idle); continue;
        }
        if (less && now >= p176.rest && p176.held + less->bytes <= p176.most) {
            const struct p176_kind k = *less; const size_t at = (size_t)(less - p176.kind);
            p176.busy = true; pthread_mutex_unlock(&p176.mu); const bool ok = c.make(dev, &k, &b, &m); pthread_mutex_lock(&p176.mu); p176.busy = false; pthread_cond_broadcast(&p176.idle);
            struct p176_kind *t = &p176.kind[at];
            if (ok && p176.dev == dev && t->size == k.size && t->usage == k.usage && t->type == k.type && t->address == k.address && t->have < P176_DEEP) { t->ready[t->have].buffer = b; t->ready[t->have++].memory = m; p176.held += t->bytes; }
            else if (ok) { p176.busy = true; pthread_mutex_unlock(&p176.mu); c.drop(dev, b, m); pthread_mutex_lock(&p176.mu); p176.busy = false; pthread_cond_broadcast(&p176.idle); }
            else p176.rest = p176_ms() + 10000;   /* no memory for it now */
            continue;
        }
        struct timespec until; clock_gettime(CLOCK_REALTIME, &until); until.tv_sec += p176.held ? 2 : 3600;
        pthread_cond_timedwait(&p176.work, &p176.mu, &until);
    }
    p176.running = false; pthread_cond_broadcast(&p176.idle); pthread_mutex_unlock(&p176.mu);
    return NULL;
}
/* a pair for this very buffer, or false */
static bool p176_take(VkDevice dev, VkDeviceSize size, VkBufferUsageFlags usage, VkBuffer *b, VkDeviceMemory *m, uint32_t *type, bool *address) {
    bool got = false;
    pthread_mutex_lock(&p176.mu);
    if (p176.dev == dev && dev) for (unsigned i = 0; i < P176_KINDS && !got; i++) {
        struct p176_kind *k = &p176.kind[i];
        if (k->size == size && k->usage == usage && k->have) { *type = k->type; *address = k->address; got = p176_out(k, b, m); }
    }
    pthread_mutex_unlock(&p176.mu);
    return got;
}
/* the host was given such a pair, from here or the old way: how the sizes are learned, and the thread's call to work */
static void p176_asked(VkDevice dev, const struct p176_calls *c, VkDeviceSize size, VkDeviceSize bytes, VkBufferUsageFlags usage, uint32_t type, bool address, bool from_stock) {
    if (!size || bytes != size || size > (VkDeviceSize)P176_BIGGEST << 20) return;
    pthread_mutex_lock(&p176.mu);
    static int on = -1;
    if (on < 0) { p176.most = (uint64_t)p176_mib(getenv("MC7_POOL_STOCK")) << 20; on = p176.most > 0; P176_LOG("P176 memory for the game's pools: %s (MC7_POOL_STOCK=<MiB> asks, 48 as before)", on ? "the sizes it asks for again and again are made ahead" : "made when asked for"); }
    if (on && !p176.dev && !p176.running) {
        p176.dev = dev; p176.c = *c; p176.running = true; pthread_t t; pthread_attr_t a; pthread_attr_init(&a); pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED);
        if (pthread_create(&t, &a, p176_main, NULL)) { p176.dev = VK_NULL_HANDLE; p176.running = false; on = 0; }
        pthread_attr_destroy(&a);
    }
    if (p176.dev == dev && dev) {
        struct p176_kind *k = NULL, *least = NULL;
        for (unsigned i = 0; i < P176_KINDS; i++) {
            struct p176_kind *q = &p176.kind[i]; q->asked *= .985f;
            if (q->size == size && q->usage == usage && q->type == type && q->address == address) k = q;
            else if (!q->have && (!least || q->asked < least->asked)) least = q;
        }
        if (!k && least) { *least = (struct p176_kind){ .size = size, .bytes = bytes, .usage = usage, .type = type, .address = address }; k = least; }
        if (k) k->asked += 1;
        const unsigned n = from_stock ? ++p176.taken : p176.taken; if (!from_stock) p176.missed++;
        if (from_stock && (n == 1 || !(n & 127u))) P176_LOG("P176 pools: %u given at once, %u made when asked for; %llu MiB ready", n, p176.missed, (unsigned long long)(p176.held >> 20));
        pthread_cond_signal(&p176.work);
    }
    pthread_mutex_unlock(&p176.mu);
}
/* before the device goes: nothing of ours is left on it */
static void p176_end(VkDevice dev) {
    pthread_mutex_lock(&p176.mu);
    if (p176.dev == dev && dev) {
        const struct p176_calls c = p176.c; p176.dev = VK_NULL_HANDLE; pthread_cond_broadcast(&p176.work);
        while (p176.running) pthread_cond_wait(&p176.idle, &p176.mu);
        for (unsigned i = 0; i < P176_KINDS; i++) { VkBuffer b; VkDeviceMemory m; while (p176_out(&p176.kind[i], &b, &m)) c.drop(dev, b, m); }
        memset(p176.kind, 0, sizeof p176.kind); p176.held = p176.looked = p176.rest = 0; p176.low = false;
    }
    pthread_mutex_unlock(&p176.mu);
}
#endif
