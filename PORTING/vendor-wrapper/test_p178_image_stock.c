/* SPDX-License-Identifier: GPL-3.0-or-later */
/* P178 over a made-up driver: an image given ahead must be of exactly the description asked for, given once, and nothing may be left on the device or freed twice; the file carries what a game asks for
 * from one run to the next, and a file that is damaged, cut, of another version or full of nonsense is worth nothing. */
#define _GNU_SOURCE
#include <assert.h>
#include <pthread.h>
#include <stdatomic.h>
#include <vulkan/vulkan.h>
static atomic_uint logged;
#define P178_LOG(...) ((void)atomic_fetch_add(&logged, 1), (void)snprintf(NULL, 0, __VA_ARGS__))
static unsigned tries = 1u << 30;   /* patient where the numbers are looked at, as in the driver for the crowd */
#define P178_TRIES tries
#include "mc7_p178_image_stock.h"
#define MOST 200000u
static struct { atomic_int state; struct p178_key key; VkDevice dev; } im[MOST];   /* 1 there, 2 gone */
static atomic_uint made, gone; static atomic_int refuse; static atomic_uint mib = 4000; static _Thread_local bool host;
static atomic_uint by_host;
static VKAPI_ATTR VkResult VKAPI_CALL n_create(VkDevice d, const VkImageCreateInfo *ci, const VkAllocationCallbacks *a, VkImage *o) {
    assert(!a && ci->sType == VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO);
    if (host) atomic_fetch_add(&by_host, 1);
    if (ci->format == (VkFormat)atomic_load(&refuse)) return VK_ERROR_FORMAT_NOT_SUPPORTED;
    const unsigned n = atomic_fetch_add(&made, 1) + 1; assert(n < MOST); (void)p178_read(ci, &im[n].key); im[n].dev = d; atomic_store(&im[n].state, 1); *o = (VkImage)(uintptr_t)(n * 16ull); return VK_SUCCESS;
}
static VKAPI_ATTR void VKAPI_CALL n_drop(VkDevice d, VkImage i, const VkAllocationCallbacks *a) { (void)a; const unsigned n = (unsigned)((uintptr_t)i / 16); assert(im[n].dev == d && atomic_exchange(&im[n].state, 2) == 1); atomic_fetch_add(&gone, 1); }
static unsigned n_room(void) { return atomic_load(&mib); }
static const struct p178_calls C = { n_create, n_drop, n_room };
static int box; static int folder(void) { return dup(box); }
static VkDevice D1 = (VkDevice)(uintptr_t)0x1000, D2 = (VkDevice)(uintptr_t)0x2000;
static VkImage ask(VkDevice d, uint32_t w, VkFormat f, unsigned lists, int squeeze) {
    const VkFormat v[P178_LIST + 1] = { f, VK_FORMAT_R8G8B8A8_SRGB, VK_FORMAT_R32_UINT };
    VkImageCompressionControlEXT c = { .sType = VK_STRUCTURE_TYPE_IMAGE_COMPRESSION_CONTROL_EXT, .flags = squeeze == 2 ? VK_IMAGE_COMPRESSION_DISABLED_EXT : VK_IMAGE_COMPRESSION_DEFAULT_EXT };
    VkImageFormatListCreateInfo l = { .sType = VK_STRUCTURE_TYPE_IMAGE_FORMAT_LIST_CREATE_INFO, .pNext = squeeze ? &c : NULL, .viewFormatCount = lists, .pViewFormats = v };
    VkImageCreateInfo ci = { .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .pNext = lists ? (void *)&l : squeeze ? (void *)&c : NULL, .flags = lists ? VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT : 0, .imageType = VK_IMAGE_TYPE_2D,
        .format = f, .extent = { w, w / 2, 1 }, .mipLevels = 3, .arrayLayers = 1, .samples = 1, .usage = 6 };
    VkImage o = VK_NULL_HANDLE; struct p178_key want; assert(p178_read(&ci, &want)); host = true; assert(p178_create(n_create, d, &ci, NULL, &o) == VK_SUCCESS); host = false;
    const unsigned n = (unsigned)((uintptr_t)o / 16); assert(atomic_load(&im[n].state) == 1 && im[n].dev == d && !memcmp(&want, &im[n].key, sizeof want));
    return o;
}
static unsigned held(void) { pthread_mutex_lock(&p178.mu); const unsigned h = p178.held; pthread_mutex_unlock(&p178.mu); return h; }
static void until(unsigned n) { for (int i = 0; i < 4000 && held() != n; i++) usleep(1000); assert(held() == n); }
static void all_gone(void) { assert(!p178.dev && !p178.held && !p178.kind && !p178.running); }
static void *crowd(void *x) {
    const unsigned t = (unsigned)(uintptr_t)x; VkImage mine[64] = { 0 };
    for (unsigned i = 0; i < 6000; i++) { VkImage *m = &mine[(i * 7 + t) % 64]; if (*m) n_drop(D1, *m, NULL); *m = ask(D1, 16u + (i * 13 + t) % 40u * 4u, i & 1 ? VK_FORMAT_R8G8B8A8_UNORM : VK_FORMAT_BC1_RGB_UNORM_BLOCK, i % 3, (int)(i % 3)); if (i % 500 == 0) usleep(1000); }
    for (unsigned i = 0; i < 64; i++) if (mine[i]) n_drop(D1, mine[i], NULL);
    return NULL;
}
static void spoil(const uint8_t *b, size_t n) { const int f = openat(box, P178_FILE, O_WRONLY | O_CREAT | O_TRUNC, 0600); assert(f >= 0 && write(f, b, n) == (ssize_t)n); close(f); }
int main(void) {
    char t[] = "/tmp/p178-XXXXXX"; assert(mkdtemp(t)); box = open(t, O_RDONLY | O_DIRECTORY); assert(box >= 0); const VkFormat F = VK_FORMAT_R8G8B8A8_UNORM;
    assert(p178_most(NULL) == 0 && p178_most("0") == 0 && p178_most("9x") == 0 && p178_most("-1") == 0 && p178_most("1024") == 1024 && p178_most("99999") == 4096 && p178_most("5") == 5);
    /* off, and before a device: the old way */
    setenv("MC7_IMAGE_STOCK", "0", 1); p178_begin(D1, &C, folder()); assert(!p178.dev); n_drop(D1, ask(D1, 64, F, 0, 0), NULL);
    unsetenv("MC7_IMAGE_STOCK"); p178_begin(D1, &C, folder()); assert(!p178.dev); n_drop(D1, ask(D1, 64, F, 0, 0), NULL);   /* not set: off */
    setenv("MC7_IMAGE_STOCK", "1024", 1);
    /* learned in this run: once is not enough, then as many as came together, and given */
    p178_begin(D1, &C, folder()); assert(p178.dev == D1);
    VkImage a[40]; a[0] = ask(D1, 64, F, 2, 0); usleep(20000); assert(!held()); for (int i = 1; i < 5; i++) a[i] = ask(D1, 64, F, 2, 0); until(5);
    unsigned b = atomic_load(&by_host); for (int i = 5; i < 10; i++) a[i] = ask(D1, 64, F, 2, 0); assert(atomic_load(&by_host) <= b + 5); until(10);
    b = atomic_load(&by_host); for (int i = 10; i < 20; i++) a[i] = ask(D1, 64, F, 2, 0); assert(atomic_load(&by_host) == b); until(20);
    /* another list, another compression, another size: not these */
    VkImage o1 = ask(D1, 64, F, 1, 0), o2 = ask(D1, 64, F, 2, 2), o3 = ask(D1, 68, F, 2, 0), o4 = ask(D1, 64, F, 2, 1); assert(atomic_load(&by_host) == b + 4);
    n_drop(D1, o1, NULL); n_drop(D1, o2, NULL); n_drop(D1, o3, NULL); n_drop(D1, o4, NULL); for (int i = 0; i < 20; i++) n_drop(D1, a[i], NULL);
    /* what it cannot repeat goes through untouched */
    { struct p178_key k; VkExternalMemoryImageCreateInfo x = { .sType = VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO }; VkImageCreateInfo ci = { .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .format = F, .extent = { 4, 4, 1 }, .mipLevels = 1, .arrayLayers = 1, .samples = 1, .usage = 4 };
      assert(p178_read(&ci, &k)); ci.pNext = &x; assert(!p178_read(&ci, &k)); ci.pNext = NULL; ci.tiling = VK_IMAGE_TILING_LINEAR; assert(!p178_read(&ci, &k)); ci.tiling = 0; ci.flags = VK_IMAGE_CREATE_SPARSE_BINDING_BIT; assert(!p178_read(&ci, &k));
      ci.flags = 0; ci.initialLayout = VK_IMAGE_LAYOUT_PREINITIALIZED; assert(!p178_read(&ci, &k)); ci.initialLayout = 0; ci.sharingMode = VK_SHARING_MODE_CONCURRENT; assert(!p178_read(&ci, &k)); }
    p178_end(D1); all_gone(); assert(atomic_load(&made) == atomic_load(&gone));
    /* the next run: ready before the first request, the once-only ones too, and those not made again */
    p178_begin(D2, &C, folder()); assert(p178.known == 5); until(24); b = atomic_load(&by_host); o1 = ask(D2, 64, F, 1, 0); o2 = ask(D2, 64, F, 2, 0); assert(atomic_load(&by_host) == b); usleep(20000); assert(held() == 22);
    n_drop(D2, o1, NULL); n_drop(D2, o2, NULL);
    p178_end(D2); all_gone();
    /* asked for less: half as many each run; not at all: gone after eight runs */
    p178_begin(D1, &C, folder()); until(1 + 10 + 3); p178_end(D1);
    for (int i = 0; i < 8; i++) { p178_begin(D1, &C, folder()); assert(p178.known); p178_end(D1); }
    p178_begin(D1, &C, folder()); assert(!p178.known); p178_end(D1); all_gone();
    /* a device that never asked makes way for the game's */
    p178_begin(D1, &C, folder()); p178_begin(D2, &C, folder()); assert(p178.dev == D2); n_drop(D2, ask(D2, 32, F, 0, 0), NULL); p178_begin(D1, &C, folder()); assert(p178.dev == D2); p178_end(D1); assert(p178.dev == D2); p178_end(D2); all_gone();
    /* no memory: none made; a format the driver refuses is not tried again and again */
    atomic_store(&mib, 100); p178_begin(D1, &C, -1); usleep(20000); for (int i = 0; i < 6; i++) a[i] = ask(D1, 64, F, 0, 0); usleep(50000); assert(!held()); for (int i = 0; i < 6; i++) n_drop(D1, a[i], NULL); p178_end(D1); atomic_store(&mib, 4000);
    p178_begin(D1, &C, -1); for (int i = 0; i < 3; i++) a[i] = ask(D1, 64, F, 0, 0); atomic_store(&refuse, F); usleep(50000); pthread_mutex_lock(&p178.mu); while (p178.have[0]) { n_drop(D1, p178.kind[0].ready[--p178.have[0]], NULL); p178.held--; } pthread_cond_signal(&p178.work); pthread_mutex_unlock(&p178.mu);
    usleep(50000); assert(p178.kind[0].bad && !p178.want[0]); atomic_store(&refuse, 0); for (int i = 0; i < 3; i++) n_drop(D1, a[i], NULL); p178_end(D1); all_gone();
    /* never more than allowed, however much is asked for; more kinds than there is room for */
    setenv("MC7_IMAGE_STOCK", "50", 1); p178_begin(D1, &C, folder()); for (unsigned i = 0; i < 1000; i++) { n_drop(D1, ask(D1, 8 + i * 2, F, 0, 0), NULL); n_drop(D1, ask(D1, 8 + i * 2, F, 0, 0), NULL); assert(held() <= 50); } until(50); assert(p178.n == P178_KINDS); p178_end(D1); all_gone(); setenv("MC7_IMAGE_STOCK", "1024", 1);
    /* damaged files */
    { uint8_t *w = malloc(1u << 20); int f = openat(box, P178_FILE, O_RDONLY); const ssize_t n = read(f, w, 1u << 20); close(f); assert(n > 1000); uint32_t k; struct p178_kept *q = p178_load(box, &k); assert(q && k == P178_KINDS); free(q);
      for (size_t i = 0; i < (size_t)n; i += i < 64 ? 1 : 997) { w[i] ^= 0x41; spoil(w, (size_t)n); q = p178_load(box, &k); assert(!q && !k); w[i] ^= 0x41; }
      for (size_t i = 0; i < (size_t)n; i += 1777) { spoil(w, i); assert(!p178_load(box, &k)); } spoil(w, (size_t)n); f = openat(box, P178_FILE, O_WRONLY | O_APPEND); assert(write(f, "x", 1) == 1); close(f); assert(!p178_load(box, &k)); free(w);
      struct p178_kept bad[3] = { { { .w = 0, .h = 4, .d = 1, .mips = 1, .layers = 1, .format = 37, .usage = 4, .samples = 1 }, 5, 0 }, { { .w = 4, .h = 4, .d = 1, .mips = 1, .layers = 1, .format = 37, .usage = 4, .samples = 3 }, 5, 0 }, { { .w = 4, .h = 4, .d = 1, .mips = 1, .layers = 1, .format = 37, .usage = 4, .samples = 1, .listed = 12 }, 5, 0 } };
      assert(p178_save(box, bad, 3)); p178_begin(D1, &C, folder()); assert(!p178.known); p178_end(D1); all_gone(); }
    /* full of kinds from the run before that nobody asks for, and one that is asked for again and again: the thread gives a place up once and is done (236 destroyed and made the same image forever) */
    { unlinkat(box, P178_FILE, 0); struct p178_kept q[10]; memset(q, 0, sizeof q); for (unsigned i = 0; i < 10; i++) q[i] = (struct p178_kept){ { .type = 1, .format = F, .w = 500 + i, .h = 4, .d = 1, .mips = 1, .layers = 1, .samples = 1, .usage = 6 }, 1, 0 };
      assert(p178_save(box, q, 10)); setenv("MC7_IMAGE_STOCK", "10", 1); p178_begin(D1, &C, folder()); until(10); const unsigned m0 = atomic_load(&made);
      for (int i = 0; i < 3; i++) a[i] = ask(D1, 64, F, 0, 0);
      usleep(200000); assert(atomic_load(&made) - m0 <= 3 + 4 && held() == 10);
      for (int i = 0; i < 3; i++) n_drop(D1, a[i], NULL);
      for (int r = 0; r < 20; r++) { for (int i = 0; i < 3; i++) a[i] = ask(D1, 64, F, 0, 0); usleep(3000); for (int i = 0; i < 3; i++) n_drop(D1, a[i], NULL); }
      usleep(100000); assert(atomic_load(&made) - m0 <= 10 + 2 * 63); p178_end(D1); all_gone(); setenv("MC7_IMAGE_STOCK", "1024", 1); unlinkat(box, P178_FILE, 0); }
    /* many at once, and the device taken away with the thread at work */
    tries = 64; unlinkat(box, P178_FILE, 0); p178_begin(D1, &C, folder()); pthread_t th[4]; for (uintptr_t i = 0; i < 4; i++) assert(!pthread_create(&th[i], NULL, crowd, (void *)i)); for (int i = 0; i < 4; i++) pthread_join(th[i], NULL);
    const unsigned g = atomic_load(&p178.given), m = atomic_load(&p178.missed); assert(g > 0 && g + m <= 24000);   /* how many the thread keeps up with is the machine's business */ p178_end(D1); all_gone(); { uint32_t k; struct p178_kept *q = p178_load(box, &k); assert(q && k >= 80); free(q); }
    for (int i = 0; i < 40; i++) { p178_begin(D1, &C, folder()); usleep((unsigned)i * 50); p178_end(D1); all_gone(); }
    assert(atomic_load(&made) == atomic_load(&gone) && atomic_load(&logged) > 5);
    { uint32_t k; assert(!p178_load(box, &k)); } close(box);   /* forty runs without a request */ assert(!rmdir(t));
    printf("P178 PASS (%u given at once and %u made when asked for with four threads; %u images made and all gone)\n", g, m, atomic_load(&made)); return 0;
}
