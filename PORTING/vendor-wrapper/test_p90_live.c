/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "mc7_p90_live.h"
#include <assert.h>
#include <stdio.h>

int main(void) {
    struct mc7_p90_slot slots[256]={0};
    struct mc7_p90_map m={slots,256,0};
    /* A busy replay must not consume a permanent slot per past CB. */
    for(uint64_t cb=1;cb<=100000;cb++){
        assert(mc7_p90_active_set(&m,cb,false));
        assert(!mc7_p90_get(&m,cb));
        assert(mc7_p90_active_set(&m,cb,true));
        assert(mc7_p90_active_set(&m,cb,true));
        assert(m.count==1&&mc7_p90_get(&m,cb)==1);
        assert(mc7_p90_active_set(&m,cb,false));
        assert(!m.count&&!mc7_p90_get(&m,cb));
    }
    /* Fill, reject overflow, remove/reuse; collisions and wraparound. */
    for(uint64_t k=1;k<256;k++)assert(mc7_p90_put(&m,k,k+1000));
    assert(m.count==255&&!mc7_p90_put(&m,300,1));
    for(uint64_t k=1;k<256;k+=2)assert(mc7_p90_take(&m,k)==k+1000);
    for(uint64_t k=2;k<256;k+=2)assert(mc7_p90_get(&m,k)==k+1000);
    for(uint64_t k=300;k<428;k++)assert(mc7_p90_put(&m,k,k+1000));
    assert(m.count==255);
    for(uint64_t k=2;k<256;k+=2)assert(mc7_p90_take(&m,k)==k+1000);
    for(uint64_t k=300;k<428;k++)assert(mc7_p90_take(&m,k)==k+1000);
    assert(m.count==0);
    for(unsigned i=0;i<m.cap;i++)assert(!slots[i].key);
    /* Duplicate must not silently lose the original companion pipeline. */
    assert(mc7_p90_put(&m,45,900));
    assert(!mc7_p90_put(&m,45,901));
    assert(mc7_p90_take(&m,45)==900);
    puts("P90 live exposure command and companion pipeline maps PASS");
}
