/* SPDX-License-Identifier: GPL-3.0-or-later
 * R121: two-way positive internal dispatch cache. No app-specific policy.
 * Each entry is tied to its device, literal name and destruction epoch.
 * The caller owns the TLS cache and publishes epochs on device destruction.
 */
#pragma once
#include <stdint.h>
#include <stddef.h>

#define MC7_PROC_BUCKETS 64u
struct mc7_proc_entry {
    VkDevice dev;
    const char *name;
    PFN_vkVoidFunction fn;
    uint64_t epoch;
};
struct mc7_proc_bucket { struct mc7_proc_entry way[2]; };
static inline unsigned mc7_proc_slot(const char *literal)
{
    uintptr_t key=(uintptr_t)literal;
    return (unsigned)((key^(key>>6)^(key>>12))&(MC7_PROC_BUCKETS-1u));
}
static inline int mc7_proc_match(const struct mc7_proc_entry *e,VkDevice dev,
                                 const char *literal,uint64_t epoch)
{
    return e->epoch==epoch&&e->dev==dev&&e->name==literal&&e->fn;
}
static inline PFN_vkVoidFunction mc7_proc_get(struct mc7_proc_bucket *b,
    VkDevice dev,const char *literal,uint64_t epoch)
{
    if(mc7_proc_match(&b->way[0],dev,literal,epoch))return b->way[0].fn;
    if(mc7_proc_match(&b->way[1],dev,literal,epoch)){
        struct mc7_proc_entry tmp=b->way[0];b->way[0]=b->way[1];b->way[1]=tmp;
        return b->way[0].fn;
    }
    return NULL;
}
static inline void mc7_proc_put(struct mc7_proc_bucket *b,VkDevice dev,
    const char *literal,PFN_vkVoidFunction fn,uint64_t epoch)
{
    if(!fn)return;
    b->way[1]=b->way[0];
    b->way[0]=(struct mc7_proc_entry){.dev=dev,.name=literal,.fn=fn,.epoch=epoch};
}
