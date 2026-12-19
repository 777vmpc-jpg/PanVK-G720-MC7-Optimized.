/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include <stdint.h>
/* Vulkan opaque handles on 64-bit targets, represented as nonzero integers here. */
typedef uintptr_t VkCommandBuffer;
typedef uintptr_t VkPipeline;
#include "mc7_p95_exposure.h"
int main(void){
    VkCommandBuffer cb=17;
    p68_cb_clear(cb);
    struct p68_cb_ent *x=p68_cb_slot(cb,false);
    assert(x&&!x->in256&&!x->orig);
    x->orig=101;x->twin=202;x->bound=p68_cb_choose(x);
    assert(x->bound==101);
    p68_cb_set(cb,true);
    assert(atomic_load(&p68_scope_epoch)==1);
    assert(p68_cb_choose(x)==202&&x->bound==101);
    x->bound=p68_cb_choose(x);
    assert(x->bound==202&&p68_cb_choose(x)==x->bound);
    p68_cb_set(cb,false);
    assert(atomic_load(&p68_scope_epoch)==2);
    assert(p68_cb_choose(x)==101&&x->bound==202);
    p68_cb_clear(cb);
    assert(!x->orig&&!x->twin&&!x->bound&&!x->in256);
    p68_cb_set(cb,true); x->orig=123;
    assert(p68_cb_choose(x)==123); /* no twin: native */
    p68_cb_forget(cb);assert(!p68_cb_slot(cb,false));
    /* Fill table, then recycle keys while retaining all other entries. */
    for(uintptr_t i=1;i<=P68_CB_CAP;i++)p68_cb_set(i,true);
    assert(!p68_cb_slot(P68_CB_CAP+1,true));
    p68_cb_forget(42);assert(!p68_cb_slot(42,false));
    for(uintptr_t i=1;i<=P68_CB_CAP;i++)if(i!=42)assert(p68_cb_slot(i,false)->in256);
    assert(p68_cb_slot(P68_CB_CAP+1,true));
    puts("P95 exposure state: pass transitions, no-twin, reset and capacity PASS");
}
