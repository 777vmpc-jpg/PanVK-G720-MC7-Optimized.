/* SPDX-License-Identifier: GPL-3.0-or-later
 * P90: live-only command-buffer / pipeline maps. All operations are called
 * with the owning mutex held. One slot remains empty, guaranteeing that
 * backward-shift removal and unsuccessful lookups terminate.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
struct mc7_p90_slot { uint64_t key, val; };
struct mc7_p90_map { struct mc7_p90_slot *slots; unsigned cap, count; };
static inline unsigned mc7_p90_hash(uint64_t v, unsigned mask) {
    v ^= v >> 17; v *= UINT64_C(0x9e3779b97f4a7c15);
    return (unsigned)(v >> 16) & mask;
}
static inline uint64_t mc7_p90_get(const struct mc7_p90_map *m, uint64_t k) {
    if (!k) return 0;
    unsigned mask=m->cap-1, s=mc7_p90_hash(k,mask);
    for(unsigned n=0;n<m->cap;n++,s=(s+1)&mask) {
        if(m->slots[s].key==k)return m->slots[s].val;
        if(!m->slots[s].key)return 0;
    }
    return 0;
}
/* Insert only: a live key must not be silently replaced. */
static inline bool mc7_p90_put(struct mc7_p90_map *m,uint64_t k,uint64_t v) {
    if(!k||!v||m->count>=m->cap-1)return false;
    unsigned mask=m->cap-1,s=mc7_p90_hash(k,mask);
    for(unsigned n=0;n<m->cap;n++,s=(s+1)&mask) {
        if(m->slots[s].key==k)return false;
        if(!m->slots[s].key){m->slots[s]=(struct mc7_p90_slot){k,v};m->count++;return true;}
    }
    return false;
}
static inline uint64_t mc7_p90_take(struct mc7_p90_map *m,uint64_t k) {
    if(!k||!m->count)return 0;
    unsigned mask=m->cap-1,s=mc7_p90_hash(k,mask);
    for(unsigned n=0;n<m->cap;n++,s=(s+1)&mask) {
        if(!m->slots[s].key)return 0;
        if(m->slots[s].key!=k)continue;
        uint64_t v=m->slots[s].val;
        unsigned hole=s;
        for(unsigned j=(s+1)&mask;m->slots[j].key;j=(j+1)&mask) {
            unsigned home=mc7_p90_hash(m->slots[j].key,mask);
            if(((hole-home)&mask)<((j-home)&mask)){m->slots[hole]=m->slots[j];hole=j;}
        }
        m->slots[hole]=(struct mc7_p90_slot){0,0};m->count--;return v;
    }
    return 0;
}
static inline bool mc7_p90_active_set(struct mc7_p90_map *m,uint64_t cb,bool active) {
    if(!active){(void)mc7_p90_take(m,cb);return true;}
    return mc7_p90_get(m,cb)!=0||mc7_p90_put(m,cb,1);
}
