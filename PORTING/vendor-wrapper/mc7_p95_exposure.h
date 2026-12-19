/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <pthread.h>
#include <stdbool.h>
#include <stdatomic.h>
#include <stdint.h>
/* Included by Vulkan HAL and deterministic fixture with the same handle ABI. */
enum { P68_CB_CAP = 4096 };
static pthread_mutex_t p68_mu = PTHREAD_MUTEX_INITIALIZER;
static atomic_uint_fast64_t p68_scope_epoch;
struct p68_cb_ent { VkCommandBuffer cb; VkPipeline orig, twin, bound; bool in256; };
static struct p68_cb_ent p68_cb_tab[P68_CB_CAP];

static unsigned p68_ptr_hash(uintptr_t v, unsigned mask) {
    v ^= v >> 17; v *= (uintptr_t)0x9e3779b97f4a7c15ull; return (unsigned)(v >> 16) & mask;
}
/* All accesses under p68_mu. A missing entry fails open to the native pipeline.
 * Keep the key on reset for probe-chain correctness; recycle on free. */
static struct p68_cb_ent *p68_cb_slot(VkCommandBuffer cb, bool create) {
    if(!cb)return NULL;
    unsigned s=p68_ptr_hash((uintptr_t)cb,P68_CB_CAP-1);
    for(unsigned i=0;i<P68_CB_CAP;i++,s=(s+1)&(P68_CB_CAP-1)){
        struct p68_cb_ent *x=&p68_cb_tab[s];
        if(x->cb==cb)return x;
        if(!x->cb){if(create){x->cb=cb;return x;}return NULL;}
    }
    return NULL;
}
static void p68_cb_set(VkCommandBuffer cb,bool in256) {
    pthread_mutex_lock(&p68_mu);
    struct p68_cb_ent *x=p68_cb_slot(cb,true);
    if(x){
        if(x->in256!=in256&&x->twin)atomic_fetch_add_explicit(&p68_scope_epoch,1,memory_order_release);
        x->in256=in256;
    }
    pthread_mutex_unlock(&p68_mu);
}
static void p68_cb_clear(VkCommandBuffer cb) {
    pthread_mutex_lock(&p68_mu);
    struct p68_cb_ent *x=p68_cb_slot(cb,true);
    if(x)*x=(struct p68_cb_ent){.cb=cb};
    pthread_mutex_unlock(&p68_mu);
}
static void p68_cb_forget(VkCommandBuffer cb) {
    pthread_mutex_lock(&p68_mu);
    struct p68_cb_ent *x=p68_cb_slot(cb,false);
    if(x){
        unsigned hole=(unsigned)(x-p68_cb_tab);
        p68_cb_tab[hole]=(struct p68_cb_ent){0};
        for(unsigned i=0,j=(hole+1)&(P68_CB_CAP-1);i<P68_CB_CAP-1&&p68_cb_tab[j].cb;i++,j=(j+1)&(P68_CB_CAP-1)){
            unsigned home=p68_ptr_hash((uintptr_t)p68_cb_tab[j].cb,P68_CB_CAP-1);
            if(((j-home)&(P68_CB_CAP-1))>((hole-home)&(P68_CB_CAP-1))){
                p68_cb_tab[hole]=p68_cb_tab[j];p68_cb_tab[j]=(struct p68_cb_ent){0};hole=j;
            }
        }
    }
    pthread_mutex_unlock(&p68_mu);
}
/* Caller holds p68_mu. Original and twin share all non-shader state. */
static inline VkPipeline p68_cb_choose(const struct p68_cb_ent *x){
    return x->in256&&x->twin?x->twin:x->orig;
}
