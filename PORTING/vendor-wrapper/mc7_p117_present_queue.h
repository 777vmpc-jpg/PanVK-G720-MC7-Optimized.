/* SPDX-License-Identifier: GPL-3.0-or-later */
/* P117 (118.40.194): the copy to the window gets a queue of its own.
 *
 * The host has one queue. Its present thread waits for a frame on the processor, then hands the queue a copy of the picture into the window's image and presents it. In
 * FC 27 the replay thread is more than a frame ahead by then, so that copy sits behind the next frame's work, and Android's queueBuffer waits for the copy of the frame
 * before (Surface throttles its producers at one unfinished buffer) while the present holds the host's queue lock: 6-8 ms a frame in the 193 run, in which no other
 * submission gets in. Whatever the copy itself waits for (the display giving the image back) also stops everything behind it on the only queue.
 *
 * Here the device is made with two queues of the host's family. The copy goes to the second one, at once: the frame it copies is done, nothing is in front of it, and by
 * the next present it is long finished. What the single queue's order gave is kept by a timeline semaphore: each copy signals a value and the first submission after it
 * on the host's queue waits for that value (a semaphore's wait covers everything later in submission order too), so nothing can write the picture before it was read.
 * The copy itself already waits for the frame's own timeline value. The image's release to Android follows the copy to its queue.
 *
 * During the first match or fight both ways are timed in turns of 10 s, and the faster one stays. Where the family has one queue only, the same trial is made with the
 * host's DM_VK_PRESENT_PREWAIT (0: the copy goes in right behind its frame, not after the wait), which stays only if it is faster.
 * MC7_PRESENT_QUEUE=0: as the host does it. MC7_PRESENT_TRY=0: no trial.
 *
 * P123 (118.40.198), without the second queue (which was slower, see p117_ask): the same wait, made before the host takes its lock. In the 197 run queueBuffer waited
 * 9.7 ms a frame for the copy before in FC 27 and 4.5 to 5 ms in Sparking! ZERO, always with the queue's lock held, and the next frame's submission stood behind it for
 * 2.4 to 2.9 and 3.7 to 4.1 ms, about what the GPU has nothing to do. vkAcquireImageANDROID is called on the same thread just before, without the lock: waiting there for
 * the fence of the copy before leaves queueBuffer nothing to wait for. The price: the copy goes to the queue later, perhaps behind more of the next frame. So which is
 * faster is asked on the device, in the first match or fight: turns of 10 s, and it stays only if a frame takes 2 % less; clearly worse after its first turn, it is
 * dropped at once. MC7_PRESENT_EARLY=1: always, 0: never (either way no trial).
 * 199: FC 27's answer from the 198 run, twice: 25.5 ms between frames with it beside 22.7 without, and 39.9 beside 30.7. There it is off and no longer tried
 * (which took a minute of every first match).
 * 205: nor in Sparking! ZERO by this trial: 27.18 ms beside 25.40 in the 203 run, 25.45 beside 25.59 in the 204 run, so turns of 10 s say little. There P121 asks,
 * in turns of 16 frames, and P123 goes on only if it is better. */
#pragma once
#include <errno.h>
#include <fcntl.h>
#include <linux/sync_file.h>
#include <poll.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>
#include "mc7_p116_try.h"

/* VK_ANDROID_native_buffer, between Android's loader and the driver: not in the public headers */
typedef VkResult (VKAPI_PTR *p117_acquire_fn)(VkDevice, VkImage, int, VkSemaphore, VkFence);
typedef VkResult (VKAPI_PTR *p117_release_fn)(VkQueue, uint32_t, const VkSemaphore *, VkImage, int *);

enum { P117_SEMS = 16, P117_BATCHES = 8, P117_RING = 8, P117_ACQ = 8 };
struct p117_frame { uint64_t sub; int acq, rel; bool own; };
struct p117_sum { unsigned long long n, done, done_max, held, held_n, call, call_max; };   /* us */
static struct {
    pthread_mutex_t mu;
    VkDevice dev; uint32_t family; bool two, off, asked;   /* asked: no trial here (FC 27: P123 is worse; Sparking! ZERO: P121 asks) */
    VkQueue game, own; VkSemaphore tl;
    uint64_t copies, waited;            /* the last value a copy signals, the last one the host's queue was told to wait for */
    VkSemaphore acq[P117_ACQ]; unsigned nacq;   /* what acquired window images signal, no submission has waited for yet */
    VkSemaphore done;                   /* what the copy handed to the own queue last signals */
    unsigned failed; int pend; uint64_t sub; bool sub_own;
    struct p117_frame ring[P117_RING]; unsigned nring;
    struct p117_sum sum[2];             /* [0] on the host's queue, [1] on the own one */
} p117 = { .mu = PTHREAD_MUTEX_INITIALIZER, .pend = -1 };
static atomic_int p117_use = 1;         /* copies go to the own queue */
static atomic_int p117_early;            /* P123: wait for the copy before while no lock is held */
static atomic_ullong p117_early_n, p117_early_us, p117_early_long;
enum { P123_MS = 60 };                  /* never longer: queueBuffer then waits for the rest, as without it */
static atomic_ullong p117_total;        /* window copies since the start */
static _Atomic(PFN_vkQueueSubmit) p117_n_submit;
static _Atomic(PFN_vkQueueSubmit2) p117_n_submit2;
static _Atomic(PFN_vkQueueWaitIdle) p117_n_idle;
static _Atomic(p117_acquire_fn) p117_n_acquire;
static _Atomic(p117_release_fn) p117_n_release;
static PFN_vkVoidFunction (*p117_proc)(VkDevice, const char *);

static void p117_note(const char *s) { if (p113_say) p113_say(s); }

/* ---- the device with two queues ---- */
/* A second queue asked for in q (the caller's copy, with its two priorities), if the host asks for one plain queue and its family has two. */
static bool p117_two(const VkDeviceCreateInfo *info, const VkQueueFamilyProperties *fam, uint32_t nfam, VkDeviceQueueCreateInfo *q, float prio[2]) {
    if (info->queueCreateInfoCount != 1 || !info->pQueueCreateInfos) return false;
    *q = info->pQueueCreateInfos[0];
    if (q->queueCount != 1 || q->flags || q->pNext || !q->pQueuePriorities || q->queueFamilyIndex >= nfam || fam[q->queueFamilyIndex].queueCount < 2) return false;
    prio[0] = q->pQueuePriorities[0]; prio[1] = 1.0f;
    q->queueCount = 2; q->pQueuePriorities = prio;
    return true;
}
static void p117_device(VkDevice dev, uint32_t family, bool two) {
    pthread_mutex_lock(&p117.mu);
    p117.dev = dev; p117.family = family; p117.two = two; p117.game = p117.own = VK_NULL_HANDLE; p117.tl = VK_NULL_HANDLE;
    p117.copies = p117.waited = 0; p117.nacq = 0; p117.done = VK_NULL_HANDLE; p117.failed = 0;
    pthread_mutex_unlock(&p117.mu);
}
/* The host's queue has just been got: the second one with the same call. */
static void p117_queue(VkDevice dev, uint32_t family, VkQueue q, PFN_vkGetDeviceQueue get) {
    pthread_mutex_lock(&p117.mu);
    if (dev == p117.dev && family == p117.family && q && !p117.game) {
        p117.game = q;
        if (p117.two) get(dev, family, 1, &p117.own);
        if (p117.own == q) p117.own = VK_NULL_HANDLE;
    }
    pthread_mutex_unlock(&p117.mu);
}
static void p117_forget(VkDevice dev) {   /* before the device goes: it is idle */
    pthread_mutex_lock(&p117.mu);
    if (dev == p117.dev && dev) {
        PFN_vkDestroySemaphore d = p117.tl && p117_proc ? (PFN_vkDestroySemaphore)p117_proc(dev, "vkDestroySemaphore") : NULL;
        if (d) d(dev, p117.tl, NULL);
        for (unsigned i = 0; i < p117.nring; i++) { if (p117.ring[i].acq >= 0) close(p117.ring[i].acq); if (p117.ring[i].rel >= 0) close(p117.ring[i].rel); }
        if (p117.pend >= 0) close(p117.pend);
        p117.nring = 0; p117.pend = -1; p117.dev = VK_NULL_HANDLE; p117.game = p117.own = VK_NULL_HANDLE; p117.tl = VK_NULL_HANDLE;
    }
    pthread_mutex_unlock(&p117.mu);
}
static bool p117_timeline(void) {   /* p117.mu held */
    if (p117.tl) return true;
    PFN_vkCreateSemaphore c = p117_proc ? (PFN_vkCreateSemaphore)p117_proc(p117.dev, "vkCreateSemaphore") : NULL;
    const VkSemaphoreTypeCreateInfo t = { .sType = VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO, .semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE };
    const VkSemaphoreCreateInfo i = { .sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO, .pNext = &t };
    if (c && c(p117.dev, &i, NULL, &p117.tl) == VK_SUCCESS) return true;
    p117.tl = VK_NULL_HANDLE; return false;
}

/* ---- one batch with a wait and / or a signal of the timeline more ---- */
struct p117_batch {
    VkSubmitInfo si; VkTimelineSemaphoreSubmitInfo t;
    VkSemaphore w[P117_SEMS], s[P117_SEMS]; uint64_t wv[P117_SEMS], sv[P117_SEMS]; VkPipelineStageFlags st[P117_SEMS];
};
static bool p117_extend(struct p117_batch *b, const VkSubmitInfo *si, VkSemaphore tl, uint64_t wait, uint64_t signal) {
    const VkTimelineSemaphoreSubmitInfo *old = NULL;
    for (const VkBaseInStructure *p = (const VkBaseInStructure *)si->pNext; p; p = p->pNext) {
        if (p->sType == VK_STRUCTURE_TYPE_DEVICE_GROUP_SUBMIT_INFO) return false;   /* counts of its own */
        if (p->sType != VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO) continue;
        if ((const void *)p != si->pNext) return false;                             /* only the head of the chain can be replaced */
        old = (const VkTimelineSemaphoreSubmitInfo *)p;
    }
    if (si->waitSemaphoreCount >= P117_SEMS || si->signalSemaphoreCount >= P117_SEMS) return false;
    b->si = *si;
    b->t = (VkTimelineSemaphoreSubmitInfo){ .sType = VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO, .pNext = old ? old->pNext : si->pNext };
    uint32_t nw = si->waitSemaphoreCount, ns = si->signalSemaphoreCount;
    for (uint32_t i = 0; i < nw; i++) {
        b->w[i] = si->pWaitSemaphores[i]; b->st[i] = si->pWaitDstStageMask[i];
        b->wv[i] = old && old->pWaitSemaphoreValues && i < old->waitSemaphoreValueCount ? old->pWaitSemaphoreValues[i] : 0;
    }
    for (uint32_t i = 0; i < ns; i++) {
        b->s[i] = si->pSignalSemaphores[i];
        b->sv[i] = old && old->pSignalSemaphoreValues && i < old->signalSemaphoreValueCount ? old->pSignalSemaphoreValues[i] : 0;
    }
    if (wait) { b->w[nw] = tl; b->wv[nw] = wait; b->st[nw++] = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT; }
    if (signal) { b->s[ns] = tl; b->sv[ns++] = signal; }
    b->t.waitSemaphoreValueCount = nw; b->t.pWaitSemaphoreValues = b->wv; b->t.signalSemaphoreValueCount = ns; b->t.pSignalSemaphoreValues = b->sv;
    b->si.pNext = &b->t; b->si.waitSemaphoreCount = nw; b->si.pWaitSemaphores = b->w; b->si.pWaitDstStageMask = b->st; b->si.signalSemaphoreCount = ns; b->si.pSignalSemaphores = b->s;
    return true;
}
/* The timeline's value reached, waited for on the processor: for a submission that cannot take one more semaphore (none of the host's). */
static VkResult p117_cpu_wait(VkDevice dev, VkSemaphore tl, uint64_t v) {
    PFN_vkWaitSemaphores w = p117_proc ? (PFN_vkWaitSemaphores)p117_proc(dev, "vkWaitSemaphores") : NULL;
    const VkSemaphoreWaitInfo i = { .sType = VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO, .semaphoreCount = 1, .pSemaphores = &tl, .pValues = &v };
    return w ? w(dev, &i, 5000000000ull) : VK_ERROR_INITIALIZATION_FAILED;
}

/* ---- what the frames' fences say ---- */
/* When the fence was signalled (CLOCK_MONOTONIC, us); 0: not yet, or not known. */
static uint64_t p117_when(int fd) {
    struct pollfd p = { .fd = fd, .events = POLLIN };
    if (poll(&p, 1, 0) != 1 || !(p.revents & POLLIN)) return 0;
    struct sync_fence_info f[4]; memset(f, 0, sizeof f);
    struct sync_file_info i; memset(&i, 0, sizeof i); i.num_fences = 4; i.sync_fence_info = (uint64_t)(uintptr_t)f;
    if (ioctl(fd, SYNC_IOC_FILE_INFO, &i) || i.status != 1) return 0;
    uint64_t t = 0; for (uint32_t k = 0; k < i.num_fences && k < 4; k++) if (f[k].timestamp_ns > t) t = f[k].timestamp_ns;
    return t / 1000u;
}
static void p117_harvest(void) {   /* the present thread, no lock of the host's held; p117.mu held */
    unsigned keep = 0;
    for (unsigned i = 0; i < p117.nring; i++) {
        struct p117_frame *f = &p117.ring[i]; const uint64_t done = p117_when(f->rel);
        if (!done && p117.nring - i < P117_RING - 1) { p117.ring[keep++] = *f; continue; }   /* the oldest go when the ring is nearly full */
        if (done) {
            struct p117_sum *s = &p117.sum[f->own]; const uint64_t held = f->acq >= 0 ? p117_when(f->acq) : 0, d = done > f->sub ? done - f->sub : 0;
            s->n++; s->done += d; if (d > s->done_max) s->done_max = d;
            if (held > f->sub) { s->held += held - f->sub; s->held_n++; }
        }
        if (f->acq >= 0) close(f->acq);
        close(f->rel);
    }
    p117.nring = keep;
}

/* ---- the entry points ---- */
static VKAPI_ATTR VkResult VKAPI_CALL p117_acquire(VkDevice dev, VkImage img, int fd, VkSemaphore sem, VkFence fence) {
    const p117_acquire_fn fn = atomic_load_explicit(&p117_n_acquire, memory_order_acquire);
    if (!fn) { if (fd >= 0) close(fd); return VK_ERROR_INITIALIZATION_FAILED; }
    const bool mine = dev == p117.dev && sem;
    const int copy = mine && fd >= 0 ? fcntl(fd, F_DUPFD_CLOEXEC, 0) : -1;   /* the driver takes fd over */
    const VkResult r = fn(dev, img, fd, sem, fence);
    if (!mine) return r;
    pthread_mutex_lock(&p117.mu);
    p117_harvest();
    if (p117.pend >= 0) close(p117.pend);
    p117.pend = copy;
    if (r == VK_SUCCESS) {
        unsigned i = 0; while (i < p117.nacq && p117.acq[i] != sem) i++;
        if (i == p117.nacq) { if (i == P117_ACQ) { memmove(p117.acq, p117.acq + 1, sizeof p117.acq - sizeof p117.acq[0]); i--; } p117.acq[i] = sem; p117.nacq = i + 1; }
    }
    int last = -1;
    if (r == VK_SUCCESS && atomic_load_explicit(&p117_early, memory_order_relaxed) && !p117.own && p117.nring) last = fcntl(p117.ring[p117.nring - 1].rel, F_DUPFD_CLOEXEC, 0);
    pthread_mutex_unlock(&p117.mu);
    if (last >= 0) {   /* P123: on this thread, with neither lock */
        struct pollfd pf = { .fd = last, .events = POLLIN }; const uint64_t t0 = p116_us(); int left = P123_MS;
        while (poll(&pf, 1, left) < 0 && errno == EINTR) { const uint64_t gone = (p116_us() - t0) / 1000; if (gone >= P123_MS) break; left = P123_MS - (int)gone; }
        close(last); const uint64_t us = p116_us() - t0;
        atomic_fetch_add_explicit(&p117_early_n, 1, memory_order_relaxed); atomic_fetch_add_explicit(&p117_early_us, us, memory_order_relaxed);
        if (us > atomic_load_explicit(&p117_early_long, memory_order_relaxed)) atomic_store_explicit(&p117_early_long, us, memory_order_relaxed);
    }
    return r;
}
static bool p117_is_copy(const VkSubmitInfo *si) {   /* p117.mu held: does it wait for an acquired window image? */
    for (uint32_t i = 0; i < si->waitSemaphoreCount; i++) for (unsigned k = 0; k < p117.nacq; k++) if (si->pWaitSemaphores[i] == p117.acq[k]) {
        memmove(p117.acq + k, p117.acq + k + 1, (p117.nacq - k - 1) * sizeof p117.acq[0]); p117.nacq--; return true;
    }
    return false;
}
/* The host calls these for its queue under a lock of its own, so submissions to it come one at a time and in order. */
static VKAPI_ATTR VkResult VKAPI_CALL p117_submit(VkQueue q, uint32_t n, const VkSubmitInfo *si, VkFence f) {
    const PFN_vkQueueSubmit fn = atomic_load_explicit(&p117_n_submit, memory_order_acquire);
    if (!fn) return VK_ERROR_INITIALIZATION_FAILED;
    if (!q || q != p117.game || !n || !si) return fn(q, n, si, f);
    pthread_mutex_lock(&p117.mu);
    const bool copy = n == 1 && p117.nacq && p117_is_copy(si);
    struct p117_batch b;
    if (copy) {
        const uint64_t now = p116_us();
        p116_frame(now);
        p117.sub = now; p117.sub_own = false; p117.done = VK_NULL_HANDLE;
        atomic_fetch_add_explicit(&p117_total, 1, memory_order_relaxed);
        if (p117.own && p117.failed < 3 && atomic_load_explicit(&p117_use, memory_order_relaxed) && si->signalSemaphoreCount == 1 && p117_timeline() &&
            p117_extend(&b, si, p117.tl, 0, p117.copies + 1)) {
            const VkResult r = fn(p117.own, 1, &b.si, f);
            if (r == VK_SUCCESS) { p117.copies++; p117.done = si->pSignalSemaphores[0]; p117.sub_own = true; }
            else p117.failed++;
            if (r == VK_SUCCESS || r == VK_ERROR_DEVICE_LOST) { pthread_mutex_unlock(&p117.mu); return r; }
        }   /* not taken: on the host's queue, as without this */
    }
    const uint64_t v = p117.copies; const bool wait = v > p117.waited; const VkSemaphore tl = p117.tl; const VkDevice dev = p117.dev;
    pthread_mutex_unlock(&p117.mu);
    if (!wait) return fn(q, n, si, f);
    VkSubmitInfo all[P117_BATCHES]; VkResult r;
    if (n <= P117_BATCHES && p117_extend(&b, &si[0], tl, v, 0)) {
        all[0] = b.si; for (uint32_t i = 1; i < n; i++) all[i] = si[i];
        r = fn(q, n, all, f);
    } else { r = p117_cpu_wait(dev, tl, v); if (r == VK_SUCCESS) r = fn(q, n, si, f); else if (r == VK_TIMEOUT) r = VK_ERROR_DEVICE_LOST; }
    if (r == VK_SUCCESS) { pthread_mutex_lock(&p117.mu); if (v > p117.waited) p117.waited = v; pthread_mutex_unlock(&p117.mu); }
    return r;
}
static VKAPI_ATTR VkResult VKAPI_CALL p117_submit2(VkQueue q, uint32_t n, const VkSubmitInfo2 *si, VkFence f) {   /* the host has no such call: kept in order the plain way */
    const PFN_vkQueueSubmit2 fn = atomic_load_explicit(&p117_n_submit2, memory_order_acquire);
    if (!fn) return VK_ERROR_INITIALIZATION_FAILED;
    if (q && q == p117.game) {
        pthread_mutex_lock(&p117.mu); const uint64_t v = p117.copies; const bool wait = v > p117.waited; const VkSemaphore tl = p117.tl; const VkDevice dev = p117.dev; pthread_mutex_unlock(&p117.mu);
        if (wait) {
            const VkResult r = p117_cpu_wait(dev, tl, v); if (r != VK_SUCCESS) return r == VK_TIMEOUT ? VK_ERROR_DEVICE_LOST : r;
            pthread_mutex_lock(&p117.mu); if (v > p117.waited) p117.waited = v; pthread_mutex_unlock(&p117.mu);
        }
    }
    return fn(q, n, si, f);
}
static VKAPI_ATTR VkResult VKAPI_CALL p117_idle(VkQueue q) {   /* the host's queue idle: its window copies too */
    const PFN_vkQueueWaitIdle fn = atomic_load_explicit(&p117_n_idle, memory_order_acquire);
    if (!fn) return VK_ERROR_INITIALIZATION_FAILED;
    const VkResult r = fn(q);
    return r == VK_SUCCESS && q && q == p117.game && p117.own && p117.copies ? fn(p117.own) : r;
}
static VKAPI_ATTR VkResult VKAPI_CALL p117_release(VkQueue q, uint32_t n, const VkSemaphore *w, VkImage img, int *fd) {
    const p117_release_fn fn = atomic_load_explicit(&p117_n_release, memory_order_acquire);
    if (!fn) return VK_ERROR_INITIALIZATION_FAILED;
    if (!q || q != p117.game) return fn(q, n, w, img, fd);
    pthread_mutex_lock(&p117.mu);
    const bool own = p117.sub_own && p117.done && n == 1 && w && w[0] == p117.done;
    if (own) p117.done = VK_NULL_HANDLE;
    const uint64_t t0 = p116_us();
    const VkResult r = fn(own ? p117.own : q, n, w, img, fd);
    const uint64_t dt = p116_us() - t0; struct p117_sum *s = &p117.sum[own];
    s->call += dt; if (dt > s->call_max) s->call_max = dt;
    if (r == VK_SUCCESS && fd && *fd >= 0 && p117.sub && p117.nring < P117_RING) {
        const int rel = fcntl(*fd, F_DUPFD_CLOEXEC, 0);
        if (rel >= 0) { p117.ring[p117.nring++] = (struct p117_frame){ .sub = p117.sub, .acq = p117.pend, .rel = rel, .own = own }; p117.pend = -1; }
    }
    p117.sub = 0;
    pthread_mutex_unlock(&p117.mu);
    return r;
}
#define P117_ROUTE(slot, type, wrapper) do { type f_ = NULL, t_ = (type)next; \
    if (atomic_compare_exchange_strong(&(slot), &f_, t_) || f_ == t_) return (PFN_vkVoidFunction)(wrapper); return next; } while (0)
static PFN_vkVoidFunction p117_route(VkDevice dev, const char *name, PFN_vkVoidFunction next) {
    if (!name || !next || !dev || dev != p117.dev) return next;
    if (!strcmp(name, "vkQueueSubmit")) P117_ROUTE(p117_n_submit, PFN_vkQueueSubmit, p117_submit);
    if (!strcmp(name, "vkQueueSubmit2") || !strcmp(name, "vkQueueSubmit2KHR")) P117_ROUTE(p117_n_submit2, PFN_vkQueueSubmit2, p117_submit2);
    if (!strcmp(name, "vkQueueWaitIdle")) P117_ROUTE(p117_n_idle, PFN_vkQueueWaitIdle, p117_idle);
    if (!strcmp(name, "vkAcquireImageANDROID")) P117_ROUTE(p117_n_acquire, p117_acquire_fn, p117_acquire);
    if (!strcmp(name, "vkQueueSignalReleaseImageANDROID")) P117_ROUTE(p117_n_release, p117_release_fn, p117_release);
    return next;
}

/* ---- a run that dies with the second queue ---- */
/* A file counts the starts that never got to 600 frames with it; after two the next run does without (once), then it is tried again. true: use it. */
#define P117_MARK "mc7-own-queue-194"
static bool p117_mark(int dir) {
    if (dir < 0) return true;
    char c = '0'; int fd = openat(dir, P117_MARK, O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
    if (fd >= 0) { if (read(fd, &c, 1) != 1 || c < '0' || c > '2') c = '0'; close(fd); }
    if (c >= '2') { unlinkat(dir, P117_MARK, 0); return false; }
    c++; fd = openat(dir, P117_MARK, O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW | O_CLOEXEC, 0600);
    if (fd >= 0) { const ssize_t w = write(fd, &c, 1); (void)w; close(fd); }
    return true;
}

static void p117_early_set(bool on) { atomic_store_explicit(&p117_early, on, memory_order_relaxed); }

/* ---- the trial ---- */
static struct { bool ready, off; int dir; struct p116_trial t; } p117_try = { .dir = -1 };
static bool p117_set(bool on) {   /* on: the new way */
    if (p117.off) { atomic_store_explicit(&p117_early, on, memory_order_relaxed); return true; }
    if (p117.own) { atomic_store_explicit(&p117_use, on, memory_order_relaxed); return true; }
    return p116_send(on ? "env DM_VK_PRESENT_PREWAIT=0\n" : "env DM_VK_PRESENT_PREWAIT=1\n");
}
/* Every 5 s. true: nothing of the trial is running, so other measurements may. */
static bool p117_tick(bool busy) {
    if (!p117.game) return true;
    if (p117_try.dir >= 0 && atomic_load(&p117_total) >= 600) { unlinkat(p117_try.dir, P117_MARK, 0); close(p117_try.dir); p117_try.dir = -1; }
    if (!p117_try.ready) {
        const char *e = getenv("MC7_PRESENT_TRY");
        p117_try.ready = true;
        p117_try.off = (e && !strcmp(e, "0")) || (!p117.off && !p117.own && (!getenv("DM_CTL") || getenv("DM_VK_PRESENT_PREWAIT")));
        const char *p = getenv("MC7_PRESENT_EARLY");
        if (p117.off && p117.asked) p117_try.off = true;
        if (p117.off && p && (!strcmp(p, "0") || !strcmp(p, "1"))) { p117_try.off = true; (void)p117_set(*p == '1'); p117_note(*p == '1' ? "P123 the wait for the last window copy before the queue's lock: always" : "P123 off"); }
    }
    if (p117_try.off || p117_try.t.over) return true;
    const bool own = p117.own != VK_NULL_HANDLE;
    const unsigned turn = p117_try.t.turn;
    if (!p116_step(&p117_try.t, busy, own, p117_set)) {
        if (!p117.off || p117_try.t.turn == turn || p117_try.t.turn < 2) return !busy;   /* P123: once both were timed, not to go on with one that is clearly worse */
        const double a = p116_ms(&p117_try.t, false), b = p116_ms(&p117_try.t, true);
        if (!(a > 0 && b > a * 1.08)) return !busy;
        p117_try.t.run = false; p117_try.t.over = true;
    }
    const double was = p116_ms(&p117_try.t, false), is = p116_ms(&p117_try.t, true);
    const bool keep = was > 0 && is > 0 && is <= was * (own ? 1.02 : 0.98);
    (void)p117_set(keep);
    char s[320]; snprintf(s, sizeof s, "P117 window copy: ms between frames %.2f as the host does it (%llu frames), %.2f %s (%llu frames): %s stays (MC7_PRESENT_TRY=0: no trial)",
        was, p117_try.t.n[0], is, own ? "with its own queue" : p117.off ? "waiting for the last copy before the queue's lock (P123)" : "right behind its frame", p117_try.t.n[1], keep ? "the second" : "the first");
    p117_note(s);
    return true;
}
/* Every 30 s: what the copies did since the last line. */
static void p117_log(void) {
    if (!p117.game) return;
    pthread_mutex_lock(&p117.mu);
    struct p117_sum a[2]; memcpy(a, p117.sum, sizeof a); memset(p117.sum, 0, sizeof p117.sum); const unsigned failed = p117.failed;
    pthread_mutex_unlock(&p117.mu);
    char d[640]; size_t n = 0;
    for (unsigned i = 0; i < 2; i++) {
        if (!a[i].n) continue;
        const int w = snprintf(d + n, sizeof d - n, "%s%llu %s: done %.2f ms after they were handed over (longest %.1f), the display still had the image of %llu (%.2f ms on average), release call %.2f ms (longest %.1f)",
            n ? "; " : "P117 window copies: ", a[i].n, i ? "on their own queue" : "on the game's queue", (double)a[i].done / (double)a[i].n / 1000, (double)a[i].done_max / 1000, a[i].held_n,
            a[i].held_n ? (double)a[i].held / (double)a[i].held_n / 1000 : 0, (double)a[i].call / (double)a[i].n / 1000, (double)a[i].call_max / 1000);
        if (w < 0 || (size_t)w >= sizeof d - n) { d[n] = 0; break; }
        n += (size_t)w;
    }
    if (failed && n && n < sizeof d) snprintf(d + n, sizeof d - n, "; %u not taken by it", failed);
    if (n) p117_note(d);
    const unsigned long long en = atomic_exchange(&p117_early_n, 0), eu = atomic_exchange(&p117_early_us, 0), el = atomic_exchange(&p117_early_long, 0);
    if (en) { snprintf(d, sizeof d, "P123 waited for the last window copy before the queue's lock: %llu times, %.2f ms on average (longest %.1f)", en, (double)eu / (double)en / 1000, (double)el / 1000); p117_note(d); }
}
