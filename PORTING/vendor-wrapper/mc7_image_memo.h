/* SPDX-License-Identifier: GPL-3.0-or-later
 * Value-only cache. Caller serializes mutations and lookup fills with
 * the image-table mutex; legal Vulkan image lifetime is host synchronized. */
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stdatomic.h>
#define MC7_IMAGE_MEMO_BUCKETS 1024u
#define MC7_IMAGE_MEMO_SLOTS 1024u /* one metadata memo slot per bucket; avoids cross-bucket collisions */
struct mc7_image_memo_entry { uint64_t key, generation; uint32_t format, native; };
static inline unsigned mc7_image_memo_bucket(uint64_t key){
    return (unsigned)((key^(key>>12)^(key>>24))&(MC7_IMAGE_MEMO_BUCKETS-1));
}
static inline bool mc7_image_memo_get(struct mc7_image_memo_entry *cache,
    atomic_uint_fast64_t *generations,uint64_t key,uint32_t *format,uint32_t *native){
    unsigned b=mc7_image_memo_bucket(key);
    struct mc7_image_memo_entry *e=&cache[b&(MC7_IMAGE_MEMO_SLOTS-1)];
    uint64_t gen=atomic_load_explicit(&generations[b],memory_order_acquire);
    if(!key||e->key!=key||e->generation!=gen)return false;
    *format=e->format;*native=e->native;return true;
}
static inline void mc7_image_memo_put(struct mc7_image_memo_entry *cache,
    atomic_uint_fast64_t *generations,uint64_t key,uint32_t format,uint32_t native){
    unsigned b=mc7_image_memo_bucket(key);
    cache[b&(MC7_IMAGE_MEMO_SLOTS-1)]=(struct mc7_image_memo_entry){
        key,atomic_load_explicit(&generations[b],memory_order_relaxed),format,native};
}
static inline void mc7_image_memo_invalidate(atomic_uint_fast64_t *generations,unsigned b){
    atomic_fetch_add_explicit(&generations[b],1,memory_order_release);
}
