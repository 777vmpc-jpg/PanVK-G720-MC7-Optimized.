/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include "mc7_heap_budget.h"
int main(void){
    uint64_t used=0;
    assert(mc7_heap_add(&used,512*MC7_MIB));
    assert(mc7_heap_add(&used,128*MC7_MIB));
    assert(used==640*MC7_MIB);
    assert(mc7_heap_remove(&used,128*MC7_MIB));
    assert(!mc7_heap_remove(&used,513*MC7_MIB));
    assert(used==512*MC7_MIB);
    assert(mc7_shared_heap_budget(8192*MC7_MIB,used,1024*MC7_MIB,640*MC7_MIB)==896*MC7_MIB);
    assert(mc7_shared_heap_budget(8192*MC7_MIB,used,320*MC7_MIB,640*MC7_MIB)==used);
    assert(mc7_shared_heap_budget(768*MC7_MIB,used,2048*MC7_MIB,640*MC7_MIB)==768*MC7_MIB);
    assert(mc7_shared_heap_budget(100,101,0,0)==100);
    used=UINT64_MAX-1;
    assert(!mc7_heap_add(&used,2)&&used==UINT64_MAX-1);
    assert(mc7_heap_add(&used,1)&&used==UINT64_MAX);
    assert(mc7_shared_heap_budget(UINT64_MAX,UINT64_MAX-1,UINT64_MAX,0)==UINT64_MAX);
    puts("P6 heap accounting: add/free, underflow, overflow, reserve and cap passed");
    return 0;
}
