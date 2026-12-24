/* P117: which queue each submission goes to and what is added to it, with recorded calls; then, on a real driver, 300 frames through it under the validation layer. */
#define _GNU_SOURCE
#include <assert.h>
#include <dirent.h>
#include <stdarg.h>
#include <sys/ioctl.h>
#include <sys/eventfd.h>
#include <vulkan/vulkan.h>
static int fake_ioctl(int fd, unsigned long req, ...);
#define ioctl fake_ioctl
#include "mc7_p117_present_queue.h"
#undef ioctl

static uint64_t stamp[4096];   /* what a fence's file says, us; 0: not a fence */
static int fake_ioctl(int fd, unsigned long req, ...) {
    va_list a; va_start(a, req); struct sync_file_info *i = va_arg(a, struct sync_file_info *); va_end(a);
    assert(req == SYNC_IOC_FILE_INFO && fd < 4096 && i->num_fences == 4); if (!stamp[fd]) { errno = ENOTTY; return -1; }
    struct sync_fence_info *f = (struct sync_fence_info *)(uintptr_t)i->sync_fence_info; f[0].timestamp_ns = 1; f[1].timestamp_ns = stamp[fd] * 1000; i->num_fences = 2; i->status = 1; return 0;
}
static unsigned fds(void) { unsigned n = 0; DIR *d = opendir("/proc/self/fd"); while (readdir(d)) n++; closedir(d); return n; }
static char said[1200]; static void say(const char *s) { snprintf(said, sizeof said, "%s", s); puts(s); }

/* ---- recorded calls ---- */
#define H(t, v) ((t)(uintptr_t)(v))
#define DEV H(VkDevice, 0x100)
#define GAME H(VkQueue, 0x200)
#define OWN H(VkQueue, 0x300)
#define TL H(VkSemaphore, 0x999)
static struct { VkQueue q; uint32_t n; const VkSubmitInfo *given; VkFence f; uint32_t nw, ns, ncb; VkSemaphore w[20], s[20]; uint64_t wv[20], sv[20]; VkPipelineStageFlags st[20]; const void *rest; } call;
static unsigned calls, waits, idles, sem2; static uint64_t waited_for; static VkQueue idled[2], released; static VkResult next_r[4]; static unsigned next_n; static int rel_fd = -1, got_fd = -1;
static VKAPI_ATTR VkResult VKAPI_CALL f_submit(VkQueue q, uint32_t n, const VkSubmitInfo *si, VkFence f) {
    memset(&call, 0, sizeof call); call.q = q; call.n = n; call.given = si; call.f = f; calls++;
    if (n) {
        call.nw = si->waitSemaphoreCount; call.ns = si->signalSemaphoreCount; call.ncb = si->commandBufferCount; const VkTimelineSemaphoreSubmitInfo *t = si->pNext;
        if (t && t->sType == VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO) { call.rest = t->pNext; assert(t->waitSemaphoreValueCount <= call.nw && t->signalSemaphoreValueCount <= call.ns);
            for (uint32_t i = 0; i < t->waitSemaphoreValueCount; i++) call.wv[i] = t->pWaitSemaphoreValues[i];
            for (uint32_t i = 0; i < t->signalSemaphoreValueCount; i++) call.sv[i] = t->pSignalSemaphoreValues[i]; }
        for (uint32_t i = 0; i < call.nw; i++) { call.w[i] = si->pWaitSemaphores[i]; call.st[i] = si->pWaitDstStageMask[i]; }
        for (uint32_t i = 0; i < call.ns; i++) call.s[i] = si->pSignalSemaphores[i];
    }
    return next_n ? next_r[--next_n] : VK_SUCCESS;
}
static VKAPI_ATTR VkResult VKAPI_CALL f_submit2(VkQueue q, uint32_t n, const VkSubmitInfo2 *si, VkFence f) { (void)q; (void)n; (void)si; (void)f; sem2++; return VK_SUCCESS; }
static VKAPI_ATTR VkResult VKAPI_CALL f_idle(VkQueue q) { idled[idles++ & 1] = q; return VK_SUCCESS; }
static VKAPI_ATTR VkResult VKAPI_CALL f_acquire(VkDevice d, VkImage i, int fd, VkSemaphore s, VkFence f) { (void)d; (void)i; (void)s; (void)f; got_fd = fd; if (fd >= 0) close(fd); return VK_SUCCESS; }
static VKAPI_ATTR VkResult VKAPI_CALL f_release(VkQueue q, uint32_t n, const VkSemaphore *w, VkImage i, int *fd) { (void)n; (void)w; (void)i; released = q; *fd = rel_fd; return VK_SUCCESS; }
static VKAPI_ATTR void VKAPI_CALL f_queue(VkDevice d, uint32_t fam, uint32_t i, VkQueue *q) { assert(d == DEV && fam == 1 && i == 1); *q = OWN; }
static VKAPI_ATTR VkResult VKAPI_CALL f_sem(VkDevice d, const VkSemaphoreCreateInfo *i, const VkAllocationCallbacks *a, VkSemaphore *o) { (void)a; assert(d == DEV && ((const VkSemaphoreTypeCreateInfo *)i->pNext)->semaphoreType == VK_SEMAPHORE_TYPE_TIMELINE); *o = TL; return VK_SUCCESS; }
static VKAPI_ATTR void VKAPI_CALL f_unsem(VkDevice d, VkSemaphore s, const VkAllocationCallbacks *a) { (void)a; assert(d == DEV && s == TL); sem2 += 100; }
static VKAPI_ATTR VkResult VKAPI_CALL f_wait(VkDevice d, const VkSemaphoreWaitInfo *i, uint64_t t) { assert(d == DEV && i->semaphoreCount == 1 && i->pSemaphores[0] == TL && t); waits++; waited_for = i->pValues[0]; return VK_SUCCESS; }
static PFN_vkVoidFunction f_proc(VkDevice d, const char *n) { assert(d == DEV);
    return !strcmp(n, "vkCreateSemaphore") ? (PFN_vkVoidFunction)f_sem : !strcmp(n, "vkDestroySemaphore") ? (PFN_vkVoidFunction)f_unsem : !strcmp(n, "vkWaitSemaphores") ? (PFN_vkVoidFunction)f_wait : NULL; }
/* the host's two kinds of submission */
static VkResult frame(uint32_t n, uint64_t v, const void *chain) {   /* n batches; the first waits for one timeline value and signals v */
    static VkSemaphore w, s; static uint64_t wv, sv; static VkPipelineStageFlags st = VK_PIPELINE_STAGE_TRANSFER_BIT; w = H(VkSemaphore, 0x501); s = H(VkSemaphore, 0x500); wv = 7; sv = v;
    static VkTimelineSemaphoreSubmitInfo t; t = (VkTimelineSemaphoreSubmitInfo){VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO, chain, 1, &wv, 1, &sv};
    static VkSubmitInfo si[12]; memset(si, 0, sizeof si); static VkCommandBuffer cb; for (uint32_t i = 0; i < n; i++) si[i] = (VkSubmitInfo){.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &cb};
    si[0].pNext = &t; si[0].waitSemaphoreCount = 1; si[0].pWaitSemaphores = &w; si[0].pWaitDstStageMask = &st; si[0].signalSemaphoreCount = 1; si[0].pSignalSemaphores = &s;
    return p117_submit(GAME, n, si, H(VkFence, 0x600));
}
static VkResult copy(unsigned k, bool timed) {
    const VkSemaphore acq = H(VkSemaphore, 0x700 + k), done = H(VkSemaphore, 0x800 + k), w[2] = {acq, H(VkSemaphore, 0x500)}; const uint64_t wv[2] = {0, 41}; const VkPipelineStageFlags st[2] = {VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT};
    const int e = timed ? eventfd(1, EFD_CLOEXEC) : -1; assert(p117_acquire(DEV, H(VkImage, 0x900), e, acq, VK_NULL_HANDLE) == VK_SUCCESS && got_fd == e);
    if (timed) stamp[p117.pend] = p116_us() + 3000;   /* the display gives it back 3 ms after the submission */
    const VkTimelineSemaphoreSubmitInfo t = {VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO, NULL, 2, wv, 1, wv}; const VkCommandBuffer cb = H(VkCommandBuffer, 0xa00);
    const VkSubmitInfo si = {VK_STRUCTURE_TYPE_SUBMIT_INFO, &t, 2, w, st, 1, &cb, 1, &done}; const VkResult r = p117_submit(GAME, 1, &si, H(VkFence, 0x601)); if (r) return r;
    rel_fd = timed ? eventfd(1, EFD_CLOEXEC) : -1; int fd = -2; const unsigned at = p117.nring; assert(p117_release(GAME, 1, &done, H(VkImage, 0x900), &fd) == VK_SUCCESS && fd == rel_fd);
    if (timed) { assert(p117.nring == at + 1); stamp[p117.ring[at].rel] = p117.ring[at].sub + 5000; close(fd); }
    return r;
}
static void recorded(void) {
    /* the device */
    float hi = 0.5f, pr[2]; VkDeviceQueueCreateInfo q = {.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueFamilyIndex = 1, .queueCount = 1, .pQueuePriorities = &hi}, o; VkDeviceCreateInfo ci = {.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, .queueCreateInfoCount = 1, .pQueueCreateInfos = &q};
    VkQueueFamilyProperties fam[2] = {{.queueCount = 4}, {.queueCount = 2}};
    assert(p117_two(&ci, fam, 2, &o, pr) && o.queueCount == 2 && o.queueFamilyIndex == 1 && o.pQueuePriorities == pr && pr[0] == 0.5f && pr[1] == 1.0f && q.queueCount == 1);
    fam[1].queueCount = 1; assert(!p117_two(&ci, fam, 2, &o, pr)); fam[1].queueCount = 2; assert(!p117_two(&ci, fam, 1, &o, pr) && !p117_two(&ci, fam, 0, &o, pr));
    q.flags = 1; assert(!p117_two(&ci, fam, 2, &o, pr)); q.flags = 0; q.queueCount = 2; assert(!p117_two(&ci, fam, 2, &o, pr)); q.queueCount = 1; ci.queueCreateInfoCount = 2; assert(!p117_two(&ci, fam, 2, &o, pr));
    /* the routes: only this device's */
    p117_proc = f_proc; assert(p117_route(DEV, "vkQueueSubmit", (PFN_vkVoidFunction)f_submit) == (PFN_vkVoidFunction)f_submit);
    p117_device(DEV, 1, true); p117_queue(DEV, 0, GAME, f_queue); assert(!p117.game); p117_queue(DEV, 1, GAME, f_queue); assert(p117.game == GAME && p117.own == OWN);
    assert(p117_route(DEV, "vkQueueSubmit", (PFN_vkVoidFunction)f_submit) == (PFN_vkVoidFunction)p117_submit && p117_route(DEV, "vkQueueSubmit", (PFN_vkVoidFunction)f_submit) == (PFN_vkVoidFunction)p117_submit);
    assert(p117_route(DEV, "vkQueueSubmit2KHR", (PFN_vkVoidFunction)f_submit2) == (PFN_vkVoidFunction)p117_submit2 && p117_route(DEV, "vkQueueWaitIdle", (PFN_vkVoidFunction)f_idle) == (PFN_vkVoidFunction)p117_idle);
    assert(p117_route(DEV, "vkAcquireImageANDROID", (PFN_vkVoidFunction)f_acquire) == (PFN_vkVoidFunction)p117_acquire && p117_route(DEV, "vkQueueSignalReleaseImageANDROID", (PFN_vkVoidFunction)f_release) == (PFN_vkVoidFunction)p117_release);
    assert(p117_route(DEV, "vkCmdDraw", (PFN_vkVoidFunction)f_idle) == (PFN_vkVoidFunction)f_idle && p117_route(H(VkDevice, 1), "vkQueueWaitIdle", (PFN_vkVoidFunction)f_idle) == (PFN_vkVoidFunction)f_idle && !p117_route(DEV, "vkQueueWaitIdle", NULL));
    /* a frame: as the host gave it */
    const unsigned open0 = fds(); assert(!frame(1, 41, NULL) && call.q == GAME && call.nw == 1 && call.ns == 1 && call.wv[0] == 7); assert(p117_idle(GAME) == VK_SUCCESS && idles == 1);
    /* its copy: the other queue, one signal more, everything else the same */
    assert(!copy(0, false) && call.q == OWN && call.n == 1 && call.f == H(VkFence, 0x601) && call.nw == 2 && call.w[0] == H(VkSemaphore, 0x700) && call.w[1] == H(VkSemaphore, 0x500) && call.wv[1] == 41 && call.ncb == 1);
    assert(call.ns == 2 && call.s[0] == H(VkSemaphore, 0x800) && call.s[1] == TL && call.sv[1] == 1 && call.st[1] == VK_PIPELINE_STAGE_ALL_COMMANDS_BIT && released == OWN);
    /* the first submission after it waits for it, the second need not */
    const VkBaseInStructure other = {.sType = VK_STRUCTURE_TYPE_PROTECTED_SUBMIT_INFO};
    assert(!frame(3, 42, &other) && call.q == GAME && call.n == 3 && call.nw == 2 && call.w[0] == H(VkSemaphore, 0x501) && call.wv[0] == 7 && call.st[0] == VK_PIPELINE_STAGE_TRANSFER_BIT && call.w[1] == TL && call.wv[1] == 1 &&
           call.st[1] == VK_PIPELINE_STAGE_ALL_COMMANDS_BIT && call.ns == 1 && call.sv[0] == 42 && call.rest == &other && call.f == H(VkFence, 0x600));
    assert(!frame(1, 43, NULL) && call.nw == 1); idles = 0; assert(!p117_idle(GAME) && idles == 2 && idled[0] == GAME && idled[1] == OWN);
    assert(!p117_submit(GAME, 0, NULL, VK_NULL_HANDLE) && !call.n); { VkSubmitInfo none = {.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO}; assert(!p117_submit(H(VkQueue, 5), 1, &none, 0) && call.given == &none); }
    /* two copies with nothing in between: one wait, for the later one; a batch that failed does not count as having waited */
    assert(!copy(1, false) && !copy(2, false) && call.sv[1] == 3); next_n = 1; next_r[0] = VK_ERROR_OUT_OF_HOST_MEMORY; assert(frame(1, 44, NULL) == VK_ERROR_OUT_OF_HOST_MEMORY && call.wv[1] == 3); assert(!frame(1, 44, NULL) && call.nw == 2 && call.wv[1] == 3 && !frame(1, 45, NULL) && call.nw == 1);
    /* a submission that takes no more semaphores: waited for on the processor, once */
    const VkBaseInStructure group = {.sType = VK_STRUCTURE_TYPE_DEVICE_GROUP_SUBMIT_INFO};
    assert(!copy(3, false) && !frame(1, 46, &group) && waits == 1 && waited_for == 4 && call.nw == 1 && !frame(1, 46, &group) && waits == 1); assert(!copy(0, false) && !frame(9, 47, NULL) && waits == 2 && call.n == 9 && !frame(9, 47, NULL) && waits == 2);
    assert(!copy(1, false) && !p117_submit2(GAME, 0, NULL, 0) && waits == 3 && sem2 == 1 && !p117_submit2(GAME, 0, NULL, 0) && waits == 3 && !frame(1, 48, NULL) && call.nw == 1);
    /* back on the host's queue in the middle: the copy itself waits for the one before it, and its image is released there */
    assert(!copy(2, false)); p117_set(false); assert(!copy(3, false) && call.q == GAME && call.nw == 3 && call.w[2] == TL && call.wv[2] == 7 && call.ns == 1 && released == GAME && !frame(1, 49, NULL) && call.nw == 1);
    assert(!copy(0, false) && call.q == GAME && call.nw == 2); p117_set(true);
    /* refused by the second queue: on the host's, and after three times not asked again; a lost device is passed on */
    unsigned c = calls; next_n = 1; next_r[0] = VK_ERROR_DEVICE_LOST; assert(copy(1, false) == VK_ERROR_DEVICE_LOST && calls == c + 1); p117.failed = 0; assert(!copy(2, false) && call.q == OWN && !frame(1, 50, NULL));
    for (unsigned i = 0; i < 3; i++) { c = calls; next_n = 1; next_r[0] = VK_ERROR_OUT_OF_DEVICE_MEMORY; assert(!copy(3, false) && calls == c + 2 && call.q == GAME && call.ns == 1 && call.nw == 2 && released == GAME); }
    c = calls; assert(!copy(3, false) && calls == c + 1 && call.q == GAME); p117.failed = 0;
    /* more semaphores acquired than copies made: no overrun, the last ones are known */
    for (unsigned i = 0; i < 20; i++) assert(!p117_acquire(DEV, 0, -1, H(VkSemaphore, 0x700 + i), 0)); assert(p117.nacq == P117_ACQ && !copy(19, false) && call.q == OWN && p117.nacq == P117_ACQ - 1);
    /* the times */
    memset(p117.sum, 0, sizeof p117.sum); assert(fds() == open0); for (unsigned i = 0; i < 30; i++) assert(!copy(i & 3, true)); assert(!p117_acquire(DEV, 0, -1, H(VkSemaphore, 0x700), 0) && !p117.nring && fds() == open0);
    p117_log(); assert(strstr(said, "30 on their own queue: done 5.00 ms after they were handed over (longest 5.0), the display still had the image of 30 (3.0") || strstr(said, "of 30 (2.9")); said[0] = 0; p117_log(); assert(!said[0]);
    memset(stamp, 0, sizeof stamp); for (unsigned i = 0; i < 30; i++) { assert(!copy(i & 3, true)); memset(stamp, 0, sizeof stamp); assert(p117.nring < P117_RING); }   /* files that never say when: closed all the same */
    assert(atomic_load(&p117_total) > 60); p117_forget(H(VkDevice, 2)); assert(p117.game); p117_forget(DEV); assert(!p117.game && sem2 == 102 && fds() == open0); p117_forget(DEV); assert(sem2 == 102);
}
/* P123: the wait before the lock */
static void *later(void *p) { usleep(20000); const uint64_t one = 1; assert(write(*(int *)p, &one, 8) == 8); return NULL; }
static void early(void) {
    p117_device(DEV, 1, false); p117_queue(DEV, 1, GAME, f_queue); p117.off = true; assert(p117.game == GAME && !p117.own); const unsigned open0 = fds(); memset(stamp, 0, sizeof stamp);
    const VkSemaphore acq = H(VkSemaphore, 0x700); int a = eventfd(0, EFD_CLOEXEC), b = eventfd(0, EFD_CLOEXEC); pthread_t th;
#define RING(fd) do { p117.ring[p117.nring++] = (struct p117_frame){.sub = p116_us(), .acq = -1, .rel = fcntl(fd, F_DUPFD_CLOEXEC, 0)}; } while (0)
    uint64_t t = p116_us(); RING(a); assert(!p117_acquire(DEV, 0, -1, acq, 0) && p116_us() - t < 45000 && !atomic_load(&p117_early_n));   /* off: not a wait */
    (void)p117_set(true); assert(atomic_load(&p117_early)); RING(b); t = p116_us(); assert(!pthread_create(&th, NULL, later, &b));
    assert(!p117_acquire(DEV, 0, -1, acq, 0)); t = p116_us() - t; assert(t >= 19000 && t < 200000 && atomic_load(&p117_early_n) == 1); pthread_join(th, NULL);   /* for the last one, though the one before is not done */
    t = p116_us(); assert(!p117_acquire(DEV, 0, -1, acq, 0) && p116_us() - t < 45000);   /* done: at once */
    int c = eventfd(0, EFD_CLOEXEC); RING(c); t = p116_us(); assert(!p117_acquire(DEV, 0, -1, acq, 0)); t = p116_us() - t; assert(t >= 59000 && t < 200000);   /* never: not for ever */
    said[0] = 0; p117_log(); assert(strstr(said, "P123 waited") && !atomic_load(&p117_early_n));
    (void)p117_set(false); assert(!atomic_load(&p117_early)); close(a); close(b); close(c); p117_forget(DEV); assert(fds() == open0 - 0); p117.off = false;
}
static void trial(void) {
    char d[] = "/tmp/p117-XXXXXX", f[64], s[400]; assert(mkdtemp(d)); snprintf(f, sizeof f, "%s/ctl", d); setenv("DM_CTL", f, 1); const int dir = open(d, O_RDONLY | O_DIRECTORY); assert(dir >= 0);
    assert(p117_mark(-1) && p117_mark(dir) && p117_mark(dir) && !p117_mark(dir) && p117_mark(dir) && !faccessat(dir, P117_MARK, F_OK, 0));   /* two runs that ended early, one without, then again */
    assert(p117_tick(true));   /* no queue yet */
    for (unsigned way = 0; way < 4; way++) {   /* its own queue: slower, as fast; one queue only: a little faster, much faster */
        const bool own = way < 2, keep = way & 1; p117.game = GAME; p117.own = own ? OWN : VK_NULL_HANDLE; p117.off = false; p117_try = (typeof(p117_try)){.dir = way ? -1 : dir}; atomic_store(&p117_use, 1); unlink(f); uint64_t t = 1000000;
        const unsigned us[2] = {20000, way == 0 ? 20600 : way == 1 ? 20100 : way == 2 ? 19800 : 18000}; unsigned ticks = 0;
        for (; !p117_try.t.over && ticks < 60; ticks++) {
            if (p117_tick(true)) assert(p117_try.t.over); else { const bool b = p116_way(p117_try.t.turn); if (own) assert(atomic_load(&p117_use) == b);
                if (!p117_try.t.tick) { atomic_store(&p116_iv_from, 0); t += 900000; p116_frame(t); for (unsigned i = 0; i < 50; i++) p116_frame(t += us[b]); } }
            if (ticks == 6) { assert(p117_tick(false) && atomic_load(&p117_use) == 1); assert(way || p117_try.dir == dir); atomic_store(&p117_total, 600); }   /* the match pauses: the turn again */
        }
        assert(p117_try.t.over && p117_tick(true) && p117_try.t.n[0] == 200 && p117_try.t.n[1] == 200 && strstr(said, keep ? "the second stays" : "the first stays")); if (own) assert(atomic_load(&p117_use) == keep);
        const int h = open(f, O_RDONLY); assert((h < 0) == own);   /* the host's control file is only for the switch of its own */
        if (!own) { const char *last = keep ? "env DM_VK_PRESENT_PREWAIT=0\n" : "env DM_VK_PRESENT_PREWAIT=1\n"; const size_t l = strlen(last); assert(lseek(h, -(off_t)l, SEEK_END) > 0 && read(h, s, l) == (ssize_t)l && !memcmp(s, last, l)); close(h); }
        if (!way) assert(p117_try.dir == -1 && faccessat(AT_FDCWD, f, F_OK, 0));   /* 600 copies made it: the mark is gone */
    }
    /* P123: faster: kept; hardly faster: not; much slower: dropped after its first turn; the player's choice */
    p117.game = GAME; p117.own = VK_NULL_HANDLE; p117.off = true;
    for (unsigned way = 0; way < 3; way++) {
        p117_try = (typeof(p117_try)){.dir = -1}; atomic_store(&p117_early, 0); uint64_t t = 1000000; const unsigned us[2] = {20000, way == 0 ? 18500 : way == 1 ? 19800 : 23000}; unsigned ticks = 0;
        for (; !p117_try.t.over && ticks < 60; ticks++) if (!p117_tick(true) && !p117_try.t.over && !p117_try.t.tick) {
            const bool b = p116_way(p117_try.t.turn); assert(atomic_load(&p117_early) == b); atomic_store(&p116_iv_from, 0); t += 900000; p116_frame(t); for (unsigned i = 0; i < 50; i++) p116_frame(t += us[b]); }
        assert(p117_try.t.over && atomic_load(&p117_early) == !way && strstr(said, "P123") && strstr(said, way ? "the first stays" : "the second stays") && p117_try.t.n[1] == (way < 2 ? 200u : 50u)); assert(p117_tick(true));
    }
    /* 199: asked and answered for this game: no trial, off */
    p117.asked = true; p117_try = (typeof(p117_try)){.dir = -1}; atomic_store(&p117_early, 0); for (unsigned i = 0; i < 30; i++) assert(p117_tick(true) && !atomic_load(&p117_early)); assert(p117_try.off && !p117_try.t.n[1]);
    for (unsigned k = 0; k < 2; k++) { setenv("MC7_PRESENT_EARLY", k ? "1" : "0", 1); atomic_store(&p117_early, !k); p117_try = (typeof(p117_try)){.dir = -1}; assert(p117_tick(true) && p117_try.off && atomic_load(&p117_early) == (int)k); }
    unsetenv("MC7_PRESENT_EARLY"); atomic_store(&p117_early, 0); p117.off = p117.asked = false;
    setenv("DM_VK_PRESENT_PREWAIT", "1", 1); p117.own = VK_NULL_HANDLE; p117_try = (typeof(p117_try)){.dir = -1}; assert(p117_tick(true) && p117_try.off);   /* the player's own choice */
    unsetenv("DM_VK_PRESENT_PREWAIT"); p117.own = OWN; setenv("MC7_PRESENT_TRY", "0", 1); p117_try = (typeof(p117_try)){.dir = -1}; assert(p117_tick(true) && p117_try.off); unsetenv("MC7_PRESENT_TRY");
    unlink(f); rmdir(d); p117.game = p117.own = VK_NULL_HANDLE;
}

/* ---- a real driver ---- */
#define CK(x) do { const VkResult r_ = (x); if (r_) { printf("%s: %d\n", #x, r_); abort(); } } while (0)
static unsigned errors;
static VKAPI_ATTR VkBool32 VKAPI_CALL told(VkDebugUtilsMessageSeverityFlagBitsEXT s, VkDebugUtilsMessageTypeFlagsEXT t, const VkDebugUtilsMessengerCallbackDataEXT *d, void *u) { (void)s; (void)t; (void)u; if (errors++ < 5) printf("validation: %s\n", d->pMessage); return VK_FALSE; }
static VkQueue rq; static VkDevice rd;
static VKAPI_ATTR VkResult VKAPI_CALL r_acquire(VkDevice d, VkImage i, int fd, VkSemaphore s, VkFence f) { (void)d; (void)i; (void)fd; const VkSubmitInfo si = {.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO, .signalSemaphoreCount = 1, .pSignalSemaphores = &s}; return vkQueueSubmit(rq, 1, &si, f); }
static VKAPI_ATTR VkResult VKAPI_CALL r_release(VkQueue q, uint32_t n, const VkSemaphore *w, VkImage i, int *fd) { (void)i; *fd = -1; const VkPipelineStageFlags st = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT; const VkSubmitInfo si = {.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO, .waitSemaphoreCount = n, .pWaitSemaphores = w, .pWaitDstStageMask = &st}; return vkQueueSubmit(q, 1, &si, VK_NULL_HANDLE); }
static PFN_vkVoidFunction r_proc(VkDevice d, const char *n) { return vkGetDeviceProcAddr(d, n); }
static int real(void) {
    uint32_t nl = 0; vkEnumerateInstanceLayerProperties(&nl, NULL); VkLayerProperties *lp = calloc(nl + 1, sizeof *lp); vkEnumerateInstanceLayerProperties(&nl, lp); bool layer = false; for (uint32_t i = 0; i < nl; i++) layer |= !strcmp(lp[i].layerName, "VK_LAYER_KHRONOS_validation"); free(lp);
    const char *ln = "VK_LAYER_KHRONOS_validation", *en = "VK_EXT_debug_utils"; const VkApplicationInfo ai = {.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO, .apiVersion = VK_API_VERSION_1_2}; VkInstance in;
    const VkInstanceCreateInfo ii = {.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &ai, .enabledLayerCount = layer, .ppEnabledLayerNames = &ln, .enabledExtensionCount = layer, .ppEnabledExtensionNames = &en};
    if (vkCreateInstance(&ii, NULL, &in)) { puts("(no Vulkan driver: only the recorded calls)"); return 0; }
    if (layer) { const PFN_vkCreateDebugUtilsMessengerEXT c = (PFN_vkCreateDebugUtilsMessengerEXT)vkGetInstanceProcAddr(in, "vkCreateDebugUtilsMessengerEXT"); VkDebugUtilsMessengerEXT m;
        const VkDebugUtilsMessengerCreateInfoEXT mi = {.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT, .messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT, .messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT, .pfnUserCallback = told}; assert(c); CK(c(in, &mi, NULL, &m)); }
    uint32_t one = 1; VkPhysicalDevice pd; const VkResult er = vkEnumeratePhysicalDevices(in, &one, &pd); if (er < 0 || !one) { puts("(no device: only the recorded calls)"); return 0; }
    float pr = 1; const VkDeviceQueueCreateInfo qi = {.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueCount = 1, .pQueuePriorities = &pr}; const VkPhysicalDeviceTimelineSemaphoreFeatures tf = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_TIMELINE_SEMAPHORE_FEATURES, .timelineSemaphore = VK_TRUE};
    const VkDeviceCreateInfo di = {.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, .pNext = &tf, .queueCreateInfoCount = 1, .pQueueCreateInfos = &qi}; CK(vkCreateDevice(pd, &di, NULL, &rd)); vkGetDeviceQueue(rd, 0, 0, &rq);
    enum { FR = 3, WORDS = 1 << 16, FRAMES = 300 }; VkBuffer win[FR], out; VkDeviceMemory mem; uint32_t *map;
    const VkBufferCreateInfo bi = {.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = WORDS * 4, .usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT}, bo = {.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = FRAMES * 4, .usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT};
    VkMemoryRequirements mr; for (unsigned i = 0; i < FR; i++) CK(vkCreateBuffer(rd, &bi, NULL, &win[i])); CK(vkCreateBuffer(rd, &bo, NULL, &out)); vkGetBufferMemoryRequirements(rd, win[0], &mr); const VkDeviceSize step = (mr.size + mr.alignment - 1) / mr.alignment * mr.alignment;
    VkPhysicalDeviceMemoryProperties mp; vkGetPhysicalDeviceMemoryProperties(pd, &mp); uint32_t mt = 0; while (!(mr.memoryTypeBits >> mt & 1) || (mp.memoryTypes[mt].propertyFlags & 6) != 6) assert(++mt < mp.memoryTypeCount);
    const VkMemoryAllocateInfo ma = {.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = step * (FR + 1), .memoryTypeIndex = mt}; CK(vkAllocateMemory(rd, &ma, NULL, &mem)); for (unsigned i = 0; i < FR; i++) CK(vkBindBufferMemory(rd, win[i], mem, step * i)); vkGetBufferMemoryRequirements(rd, out, &mr); CK(vkBindBufferMemory(rd, out, mem, step * FR)); CK(vkMapMemory(rd, mem, step * FR, FRAMES * 4, 0, (void **)&map));
    VkCommandPool cp; const VkCommandPoolCreateInfo pi = {.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT}; CK(vkCreateCommandPool(rd, &pi, NULL, &cp)); VkCommandBuffer cb[2 * FR]; const VkCommandBufferAllocateInfo ca = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = cp, .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY, .commandBufferCount = 2 * FR}; CK(vkAllocateCommandBuffers(rd, &ca, cb));
    VkSemaphore acq[FR], done[FR], tl; VkFence fe[FR]; const VkSemaphoreCreateInfo sb = {.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO}; const VkSemaphoreTypeCreateInfo st = {.sType = VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO, .semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE}; const VkSemaphoreCreateInfo sc = {.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO, .pNext = &st}; const VkFenceCreateInfo fi = {.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, .flags = VK_FENCE_CREATE_SIGNALED_BIT};
    for (unsigned i = 0; i < FR; i++) { CK(vkCreateSemaphore(rd, &sb, NULL, &acq[i])); CK(vkCreateSemaphore(rd, &sb, NULL, &done[i])); CK(vkCreateFence(rd, &fi, NULL, &fe[i])); } CK(vkCreateSemaphore(rd, &sc, NULL, &tl));
    memset(&p117, 0, sizeof p117); pthread_mutex_init(&p117.mu, NULL); p117.pend = -1; p117_proc = r_proc; atomic_store(&p117_n_submit, vkQueueSubmit); atomic_store(&p117_n_idle, vkQueueWaitIdle); atomic_store(&p117_n_acquire, r_acquire); atomic_store(&p117_n_release, r_release);
    p117_device(rd, 0, false); p117_queue(rd, 0, rq, NULL); p117.own = rq;   /* one queue here: both names for it, everything else as on the phone */
    const VkMemoryBarrier all = {.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT, .dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT}; const VkPipelineStageFlags ac = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
    for (unsigned k = 0; k < FRAMES; k++) {
        const unsigned i = k % FR; CK(vkWaitForFences(rd, 1, &fe[i], VK_TRUE, UINT64_MAX)); CK(vkResetFences(rd, 1, &fe[i])); const VkCommandBufferBeginInfo b = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT}; if (k == 150) p117_set(false); if (k == 200) p117_set(true);
        CK(vkBeginCommandBuffer(cb[i], &b)); vkCmdPipelineBarrier(cb[i], ac, ac, 0, 1, &all, 0, NULL, 0, NULL); vkCmdFillBuffer(cb[i], win[i], 0, VK_WHOLE_SIZE, k * 3 + 1); vkCmdPipelineBarrier(cb[i], ac, ac, 0, 1, &all, 0, NULL, 0, NULL); CK(vkEndCommandBuffer(cb[i]));
        const uint64_t v = k + 1, wv[2] = {0, v}; const VkTimelineSemaphoreSubmitInfo t1 = {.sType = VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO, .signalSemaphoreValueCount = 1, .pSignalSemaphoreValues = &v}, t2 = {.sType = VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO, .waitSemaphoreValueCount = 2, .pWaitSemaphoreValues = wv, .signalSemaphoreValueCount = 1, .pSignalSemaphoreValues = wv};
        const VkSubmitInfo s1 = {.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO, .pNext = &t1, .commandBufferCount = 1, .pCommandBuffers = &cb[i], .signalSemaphoreCount = 1, .pSignalSemaphores = &tl}; CK(p117_submit(rq, 1, &s1, VK_NULL_HANDLE));
        CK(p117_acquire(rd, VK_NULL_HANDLE, -1, acq[i], VK_NULL_HANDLE)); const VkCommandBuffer c = cb[FR + i]; CK(vkBeginCommandBuffer(c, &b)); const VkBufferCopy rg = {.srcOffset = (VkDeviceSize)(k * 977 % WORDS) * 4, .dstOffset = k * 4, .size = 4}; vkCmdPipelineBarrier(c, ac, ac, 0, 1, &all, 0, NULL, 0, NULL); vkCmdCopyBuffer(c, win[i], out, 1, &rg); CK(vkEndCommandBuffer(c));
        const VkSemaphore w[2] = {acq[i], tl}; const VkPipelineStageFlags ws[2] = {ac, ac}; const VkSubmitInfo s2 = {.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO, .pNext = &t2, .waitSemaphoreCount = 2, .pWaitSemaphores = w, .pWaitDstStageMask = ws, .commandBufferCount = 1, .pCommandBuffers = &c, .signalSemaphoreCount = 1, .pSignalSemaphores = &done[i]};
        CK(p117_submit(rq, 1, &s2, fe[i])); int fd; CK(p117_release(rq, 1, &done[i], VK_NULL_HANDLE, &fd));
    }
    CK(p117_idle(rq)); for (unsigned k = 0; k < FRAMES; k++) assert(map[k] == k * 3 + 1); assert(p117.copies == FRAMES - 50); uint64_t at = 0; CK(vkGetSemaphoreCounterValue(rd, p117.tl, &at)); assert(at == p117.copies);
    CK(vkDeviceWaitIdle(rd)); p117_forget(rd); for (unsigned i = 0; i < FR; i++) { vkDestroySemaphore(rd, acq[i], NULL); vkDestroySemaphore(rd, done[i], NULL); vkDestroyFence(rd, fe[i], NULL); vkDestroyBuffer(rd, win[i], NULL); }
    vkDestroySemaphore(rd, tl, NULL); vkDestroyBuffer(rd, out, NULL); vkFreeMemory(rd, mem, NULL); vkDestroyCommandPool(rd, cp, NULL); vkDestroyDevice(rd, NULL);
    printf("%d frames on a real driver, validation layer %s, %u errors\n", FRAMES, layer ? "on" : "not installed", errors); return errors != 0;
}
int main(void) { setvbuf(stdout, NULL, _IONBF, 0); p113_say = say; recorded(); early(); trial(); if (real()) return 1; puts("P117 ok"); return 0; }
