/* SPDX-License-Identifier: GPL-3.0-or-later */
/* P178 (118.40.236): images made before they are asked for.
 *
 * ARM's vkCreateImage takes 0.17 to 0.40 ms (P57's times in more than fifty runs of FC 27 and Sparking! ZERO, 4500 to 9800 calls each; a view takes 0.02). A game that opens a menu, a loading screen or
 * a scene asks for 100 to 460 of them in one picture, on the thread that draws: up to 0.1 s of the 0.2 to 0.3 s such a picture spends on new images.
 *
 * An image without memory is only its description. A thread of the driver keeps some ready of the descriptions the game asks for, made by the very call the host's request leads to; a request that is
 * the same in every field gets one, anything else goes the old way. Which descriptions: those seen twice in this run, as many as were asked for within two seconds; and those of the runs before, kept
 * in a small file for each game, so that the first menu finds its images too.
 *
 * Off unless asked (238): on the phone, from 236 on, Sparking! ZERO showed a rectangle of small black shapes in the fight, never before. Why is not known.
 * MC7_IMAGE_STOCK=<images, 1 to 4096> turns it on (1024 was 236's and 237's). */
#ifndef MC7_P178_IMAGE_STOCK_H
#define MC7_P178_IMAGE_STOCK_H
#include <vulkan/vulkan.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <sched.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#ifndef P178_LOG
#define P178_LOG LOGI
#endif
#ifndef P178_TRIES
#define P178_TRIES 64u
#endif
#define P178_FILE "mc7-images"
#define P178_MAGIC UINT64_C(0x3130383731504d37)   /* another value whenever struct p178_kept changes */
enum { P178_KINDS = 768, P178_SLOTS = 2048, P178_DEEP = 128, P178_ALL = 1024, P178_LIST = 8, P178_WINDOW = 2000, P178_ROOM = 600, P178_IDLE_RUNS = 8 };
/* every field of a request; no holes, compared as bytes */
struct p178_key { uint32_t flags, type, format, w, h, d, mips, layers, samples, usage, listed, squeeze, list[P178_LIST]; };
struct p178_kept { struct p178_key key; uint32_t most, idle; };
struct p178_head { uint64_t magic, sum; uint32_t n, size; };
struct p178_kind { struct p178_key key; uint32_t most, filed, idle, asked, now; uint64_t since, last; bool bad; VkImage ready[P178_DEEP]; };
struct p178_calls { PFN_vkCreateImage create; PFN_vkDestroyImage drop; unsigned (*room)(void); /* MiB free */ };
static struct { pthread_mutex_t mu; pthread_cond_t work, idle; VkDevice dev; struct p178_calls c; int dir; struct p178_kind *kind; uint16_t slot[P178_SLOTS], have[P178_KINDS], want[P178_KINDS]; unsigned n, known, most, held;
    atomic_uint given, missed, ahead; atomic_uint_fast64_t missed_us, ahead_us; uint64_t looked, saved; bool running, low, dirty; } p178 = { .mu = PTHREAD_MUTEX_INITIALIZER, .work = PTHREAD_COND_INITIALIZER, .idle = PTHREAD_COND_INITIALIZER, .dir = -1 };
static inline uint64_t p178_us(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint64_t)t.tv_sec * 1000000u + (uint64_t)t.tv_nsec / 1000u; }
static inline uint32_t p178_most(const char *s) {
    if (!s || !*s) return 0;
    char *end; const long v = strtol(s, &end, 10);
    return *end || v < 0 ? 0u : v > 4096 ? 4096u : (uint32_t)v;
}
static uint64_t p178_hash(const void *p, size_t n, uint64_t h) { for (const uint8_t *b = p; n--; b++) { h ^= *b; h *= UINT64_C(0x100000001b3); } return h; }
#define P178_SEED UINT64_C(0xcbf29ce484222325)

/* false: a request this knows no way to repeat */
static bool p178_read(const VkImageCreateInfo *ci, struct p178_key *k) {
    if (ci->sharingMode != VK_SHARING_MODE_EXCLUSIVE || ci->tiling != VK_IMAGE_TILING_OPTIMAL || ci->initialLayout != VK_IMAGE_LAYOUT_UNDEFINED ||
        (ci->flags & (VK_IMAGE_CREATE_SPARSE_BINDING_BIT | VK_IMAGE_CREATE_SPARSE_RESIDENCY_BIT | VK_IMAGE_CREATE_SPARSE_ALIASED_BIT | VK_IMAGE_CREATE_PROTECTED_BIT))) return false;
    memset(k, 0, sizeof *k);
    k->flags = ci->flags; k->type = (uint32_t)ci->imageType; k->format = (uint32_t)ci->format; k->w = ci->extent.width; k->h = ci->extent.height; k->d = ci->extent.depth;
    k->mips = ci->mipLevels; k->layers = ci->arrayLayers; k->samples = (uint32_t)ci->samples; k->usage = ci->usage;
    for (const VkBaseInStructure *p = ci->pNext; p; p = p->pNext) {
        if (p->sType == VK_STRUCTURE_TYPE_IMAGE_FORMAT_LIST_CREATE_INFO && !k->listed) {
            const VkImageFormatListCreateInfo *l = (const VkImageFormatListCreateInfo *)p;
            if (l->viewFormatCount > P178_LIST || (l->viewFormatCount && !l->pViewFormats)) return false;
            k->listed = l->viewFormatCount + 1u;
            for (uint32_t i = 0; i < l->viewFormatCount; i++) k->list[i] = (uint32_t)l->pViewFormats[i];
        } else if (p->sType == VK_STRUCTURE_TYPE_IMAGE_COMPRESSION_CONTROL_EXT && !k->squeeze) {
            const VkImageCompressionControlEXT *c = (const VkImageCompressionControlEXT *)p;
            if ((c->flags != VK_IMAGE_COMPRESSION_DEFAULT_EXT && c->flags != VK_IMAGE_COMPRESSION_DISABLED_EXT) || c->compressionControlPlaneCount || c->pFixedRateFlags) return false;
            k->squeeze = c->flags == VK_IMAGE_COMPRESSION_DISABLED_EXT ? 2u : 1u;
        } else return false;
    }
    return true;
}
static VkResult p178_make(VkDevice dev, PFN_vkCreateImage create, const struct p178_key *k, VkImage *out) {
    VkImageCompressionControlEXT c = { .sType = VK_STRUCTURE_TYPE_IMAGE_COMPRESSION_CONTROL_EXT, .flags = k->squeeze == 2u ? VK_IMAGE_COMPRESSION_DISABLED_EXT : VK_IMAGE_COMPRESSION_DEFAULT_EXT };
    VkFormat f[P178_LIST]; for (unsigned i = 0; i < P178_LIST; i++) f[i] = (VkFormat)k->list[i];
    VkImageFormatListCreateInfo l = { .sType = VK_STRUCTURE_TYPE_IMAGE_FORMAT_LIST_CREATE_INFO, .pNext = k->squeeze ? &c : NULL, .viewFormatCount = k->listed ? k->listed - 1u : 0, .pViewFormats = f };
    const VkImageCreateInfo ci = { .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .pNext = k->listed ? (const void *)&l : k->squeeze ? (const void *)&c : NULL, .flags = k->flags, .imageType = (VkImageType)k->type,
        .format = (VkFormat)k->format, .extent = { k->w, k->h, k->d }, .mipLevels = k->mips, .arrayLayers = k->layers, .samples = (VkSampleCountFlagBits)k->samples, .tiling = VK_IMAGE_TILING_OPTIMAL,
        .usage = k->usage, .sharingMode = VK_SHARING_MODE_EXCLUSIVE, .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED };
    return create(dev, &ci, NULL, out);
}
/* the kind of a key; a new one when add is set and there is room */
static struct p178_kind *p178_find(const struct p178_key *key, bool add) {
    unsigned s = (unsigned)(p178_hash(key, sizeof *key, P178_SEED) >> 17) % P178_SLOTS;
    for (; p178.slot[s]; s = (s + 1u) % P178_SLOTS) if (!memcmp(&p178.kind[p178.slot[s] - 1u].key, key, sizeof *key)) return &p178.kind[p178.slot[s] - 1u];
    if (!add || p178.n >= P178_KINDS) return NULL;
    p178.slot[s] = (uint16_t)++p178.n; struct p178_kind *k = &p178.kind[p178.n - 1u]; k->key = *key; return k;
}
/* have and want are kept apart from the kinds: the thread goes through all of them with the lock held */
static void p178_wants(const struct p178_kind *k) {
    const unsigned n = k->bad ? 0 : k->asked ? (k->asked > 1u ? k->most : 0) : k->filed;   /* once in a run: a picture's own targets, made for good */
    p178.want[k - p178.kind] = (uint16_t)(n > P178_DEEP ? (unsigned)P178_DEEP : n);
}

/* ---- the file ---- read only whole and when all of it agrees; written beside and renamed */
static bool p178_all(int fd, void *p, size_t n, bool put) {
    for (uint8_t *b = p; n;) { const ssize_t k = put ? write(fd, b, n) : read(fd, b, n); if (k < 0 && errno == EINTR) continue; if (k <= 0) return false; b += k; n -= (size_t)k; }
    return true;
}
static bool p178_sane(const struct p178_key *k) {
    return k->w && k->h && k->d && k->w <= 16384 && k->h <= 16384 && k->d <= 2048 && k->mips && k->mips <= 15 && k->layers && k->layers <= 2048 && k->type <= 2 && k->format && k->usage && k->samples &&
           !(k->samples & (k->samples - 1u)) && k->samples <= 16 && k->listed <= P178_LIST + 1u && k->squeeze <= 2;
}
static struct p178_kept *p178_load(int dir, uint32_t *n) {
    *n = 0; const int fd = dir < 0 ? -1 : openat(dir, P178_FILE, O_RDONLY | O_NOFOLLOW | O_CLOEXEC); if (fd < 0) return NULL;
    struct p178_head h; struct stat st; struct p178_kept *k = NULL;
    if (!fstat(fd, &st) && S_ISREG(st.st_mode) && p178_all(fd, &h, sizeof h, false) && h.magic == P178_MAGIC && h.size == sizeof *k && h.n && h.n <= P178_KINDS && st.st_size == (off_t)(sizeof h + h.n * sizeof *k) &&
        (k = malloc(h.n * sizeof *k))) {
        if (p178_all(fd, k, h.n * sizeof *k, false) && p178_hash(k, h.n * sizeof *k, P178_SEED) == h.sum) *n = h.n; else { free(k); k = NULL; }
    }
    close(fd); return k;
}
static bool p178_save(int dir, struct p178_kept *k, uint32_t n) {
    if (dir < 0 || !k) return false;
    if (!n) return !unlinkat(dir, P178_FILE, 0);   /* nothing left worth keeping */
    struct p178_head h = { P178_MAGIC, p178_hash(k, n * sizeof *k, P178_SEED), n, sizeof *k }; char part[40]; snprintf(part, sizeof part, P178_FILE "-%ld", (long)getpid());
    const int fd = openat(dir, part, O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW | O_CLOEXEC, 0600); if (fd < 0) return false;
    bool ok = p178_all(fd, &h, sizeof h, true) && p178_all(fd, k, n * sizeof *k, true); if (close(fd)) ok = false;
    if (!ok || renameat(dir, part, dir, P178_FILE)) { unlinkat(dir, part, 0); return false; }
    return true;
}
/* what the file is to say, with the lock held */
static struct p178_kept *p178_note(uint32_t *n) {
    struct p178_kept *o = p178.n ? malloc(p178.n * sizeof *o) : NULL; *n = 0; if (!o) return NULL;
    for (unsigned i = 0; i < p178.n; i++) {
        const struct p178_kind *k = &p178.kind[i]; if (k->bad) continue;
        const uint32_t most = !k->asked ? k->filed : k->most > k->filed / 2u ? k->most : k->filed / 2u, idle = k->asked ? 0 : k->idle + 1u;
        if (most && idle <= P178_IDLE_RUNS) o[(*n)++] = (struct p178_kept){ k->key, most, idle };
    }
    return o;
}

static void *p178_main(void *none) {
    (void)none;
#ifdef __linux__
    (void)pthread_setname_np(pthread_self(), "mc7-images");
#endif
    pthread_mutex_lock(&p178.mu);
    while (p178.dev) {
        const uint64_t now = p178_us(); const VkDevice dev = p178.dev; const struct p178_calls c = p178.c;
        if (now - p178.looked >= 250000u) {   /* the free memory, without the lock: it is a file */
            p178.looked = now; pthread_mutex_unlock(&p178.mu); const bool low = c.room() < P178_ROOM; pthread_mutex_lock(&p178.mu); p178.low = low; if (!p178.dev) break;
        }
        struct p178_kind *less = NULL; unsigned lh = 1, lw = 1;
        /* never more than the stock and two for each request: should a way to go round be left, it ends there */
        const bool spent = atomic_load(&p178.ahead) >= p178.most + 2u * (atomic_load(&p178.given) + atomic_load(&p178.missed));
        if (!p178.low && !spent) for (unsigned i = 0; i < p178.n; i++) {
            const unsigned h = p178.have[i], w = p178.want[i];
            if (h < w && h * lw < lh * w) { lh = h; lw = w; less = &p178.kind[i]; }   /* the one with the least of what it wants, the first of these */
        }
        if (less && p178.held >= p178.most) {   /* full: one that nobody has asked for in 30 s goes for one that was asked for just now */
            struct p178_kind *old = NULL;
            if (less->last && now - less->last < 5000000u) for (unsigned i = 0; i < p178.n; i++) if (p178.have[i] && &p178.kind[i] != less && (!old || p178.kind[i].last < old->last)) old = &p178.kind[i];
            if (old && now - old->last > 30000000u) {
                p178.want[old - p178.kind] = 0;   /* a place given up is given up, until it is asked for again: without this it was made again at once (236) */
                const VkImage i = old->ready[--p178.have[old - p178.kind]]; p178.held--; pthread_mutex_unlock(&p178.mu); c.drop(dev, i, NULL); pthread_mutex_lock(&p178.mu); continue;
            }
            less = NULL;
        }
        if (less) {
            const struct p178_key key = less->key; const size_t at = (size_t)(less - p178.kind); VkImage i = VK_NULL_HANDLE;
            pthread_mutex_unlock(&p178.mu); const uint64_t t = p178_us(); const VkResult r = p178_make(dev, c.create, &key, &i); const uint64_t took = p178_us() - t; pthread_mutex_lock(&p178.mu);
            struct p178_kind *k = &p178.kind[at];   /* kinds are never moved while this thread runs */
            if (r != VK_SUCCESS) { k->bad = true; p178_wants(k); }
            else if (p178.have[at] < P178_DEEP && p178.dev) { k->ready[p178.have[at]++] = i; p178.held++; atomic_fetch_add(&p178.ahead, 1); atomic_fetch_add(&p178.ahead_us, took); }
            else { pthread_mutex_unlock(&p178.mu); c.drop(dev, i, NULL); pthread_mutex_lock(&p178.mu); }
            continue;
        }
        if (p178.dirty && now - p178.saved >= 20000000u) {
            uint32_t n; struct p178_kept *k = p178_note(&n); const int dir = p178.dir; p178.saved = now; p178.dirty = false;
            pthread_mutex_unlock(&p178.mu); (void)p178_save(dir, k, n); free(k); pthread_mutex_lock(&p178.mu); continue;
        }
        struct timespec until; clock_gettime(CLOCK_REALTIME, &until); until.tv_sec += p178.dirty || p178.low ? 2 : 3600;
        pthread_cond_timedwait(&p178.work, &p178.mu, &until);
    }
    p178.running = false; pthread_cond_broadcast(&p178.idle); pthread_mutex_unlock(&p178.mu);
    return NULL;
}
static void p178_end(VkDevice dev);
/* for a device just made; dir: where the game's file is, ours from here on */
static void p178_begin(VkDevice dev, const struct p178_calls *c, int dir) {
    const unsigned most = p178_most(getenv("MC7_IMAGE_STOCK"));
    /* the host makes one device to look at the phone and another for the game: one that never asked for an image makes way */
    pthread_mutex_lock(&p178.mu); const VkDevice other = p178.dev; pthread_mutex_unlock(&p178.mu);
    if (other && other != dev && !atomic_load(&p178.given) && !atomic_load(&p178.missed)) p178_end(other);
    pthread_mutex_lock(&p178.mu);
    if (!dev || !most || p178.dev || p178.running || !c->create || !c->drop || !c->room || !(p178.kind = calloc(P178_KINDS, sizeof *p178.kind))) { pthread_mutex_unlock(&p178.mu); if (dir >= 0) close(dir); return; }
    p178.dev = dev; p178.c = *c; p178.dir = dir; p178.most = most; p178.saved = p178_us();
    uint32_t n; struct p178_kept *k = p178_load(dir, &n);
    for (uint32_t i = 0; i < n; i++) if (p178_sane(&k[i].key) && k[i].most) { struct p178_kind *q = p178_find(&k[i].key, true); if (q) { q->filed = k[i].most; q->idle = k[i].idle; p178_wants(q); } }
    free(k); p178.known = p178.n; p178.dirty = p178.n > 0;   /* so that a run counts for those it does not ask for */
    pthread_t t; pthread_attr_t a; pthread_attr_init(&a); pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED);
    p178.running = !pthread_create(&t, &a, p178_main, NULL); pthread_attr_destroy(&a);
    const unsigned known = p178.known; const bool ok = p178.running;
    if (!ok) { free(p178.kind); p178.kind = NULL; p178.dev = VK_NULL_HANDLE; p178.dir = -1; p178.n = p178.known = 0; memset(p178.slot, 0, sizeof p178.slot); memset(p178.want, 0, sizeof p178.want); if (dir >= 0) close(dir); }
    pthread_mutex_unlock(&p178.mu);
    if (ok) P178_LOG("P178 images made before they are asked for: up to %u, %u kinds known from before (MC7_IMAGE_STOCK)", most, known);
}
/* the host's request, as it would go to ARM's driver */
static VkResult p178_create(PFN_vkCreateImage create, VkDevice dev, const VkImageCreateInfo *ci, const VkAllocationCallbacks *a, VkImage *out) {
    struct p178_key key; const bool ours = !a && p178_read(ci, &key);
    if (!ours) return create(dev, ci, a, out);
    /* The thread holds the lock for microseconds; should the system take its core away meanwhile, this request goes the old way rather than wait */
    bool held = !pthread_mutex_trylock(&p178.mu);
    for (unsigned i = 0; !held && i < P178_TRIES; i++) { sched_yield(); held = !pthread_mutex_trylock(&p178.mu); }
    if (!held) return create(dev, ci, a, out);
    const bool on = p178.dev == dev && dev; bool got = false;
    struct p178_kind *k = on ? p178_find(&key, true) : NULL;
    if (k) {
        const uint64_t now = p178_us(); uint16_t *have = &p178.have[k - p178.kind];
        if (!k->asked) p178.dirty = true;
        if (!k->asked || now - k->since > P178_WINDOW * 1000u) { k->since = now; k->now = 0; }
        k->asked++; k->now++; k->last = now; if (k->now > k->most) { k->most = k->now; if (k->most > k->filed) p178.dirty = true; }
        p178_wants(k);
        if (*have) { *out = k->ready[--*have]; p178.held--; got = true; }
        if (*have < p178.want[k - p178.kind] || p178.dirty) pthread_cond_signal(&p178.work);
    }
    const unsigned ready = p178.held, kinds = p178.n;
    pthread_mutex_unlock(&p178.mu);
    if (!on) return create(dev, ci, a, out);
    VkResult r = VK_SUCCESS;
    if (got) atomic_fetch_add(&p178.given, 1);
    else { const uint64_t t = p178_us(); r = create(dev, ci, a, out); atomic_fetch_add(&p178.missed_us, p178_us() - t); atomic_fetch_add(&p178.missed, 1); }
    const unsigned g = atomic_load(&p178.given), m = atomic_load(&p178.missed), h = atomic_load(&p178.ahead);
    if (!((g + m) & 1023u)) P178_LOG("P178 images: %u given at once, %u made when asked for (%u us each); %u made ahead (%u us each), %u ready, %u kinds", g, m,
        m ? (unsigned)(atomic_load(&p178.missed_us) / m) : 0u, h, h ? (unsigned)(atomic_load(&p178.ahead_us) / h) : 0u, ready, kinds);
    return r;
}
/* before the device goes: nothing of ours is left on it */
static void p178_end(VkDevice dev) {
    pthread_mutex_lock(&p178.mu);
    if (p178.dev == dev && dev) {
        const struct p178_calls c = p178.c; p178.dev = VK_NULL_HANDLE; pthread_cond_broadcast(&p178.work);
        while (p178.running) pthread_cond_wait(&p178.idle, &p178.mu);
        for (unsigned i = 0; i < p178.n; i++) while (p178.have[i]) c.drop(dev, p178.kind[i].ready[--p178.have[i]], NULL);
        if (p178.dirty) { uint32_t n; struct p178_kept *k = p178_note(&n); (void)p178_save(p178.dir, k, n); free(k); }
        if (p178.dir >= 0) close(p178.dir);
        free(p178.kind); p178.kind = NULL; p178.dir = -1; memset(p178.slot, 0, sizeof p178.slot);
        memset(p178.want, 0, sizeof p178.want); p178.n = p178.known = p178.held = 0; atomic_store(&p178.given, 0); atomic_store(&p178.missed, 0); atomic_store(&p178.ahead, 0); atomic_store(&p178.missed_us, 0);
        atomic_store(&p178.ahead_us, 0); p178.looked = p178.saved = 0; p178.low = p178.dirty = false;
    }
    pthread_mutex_unlock(&p178.mu);
}
#endif
