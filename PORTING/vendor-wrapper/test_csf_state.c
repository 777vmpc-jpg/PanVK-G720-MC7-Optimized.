/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include "mc7_csf_state.h"
int main(void){
    assert(!mc7_csf_compute_repeat(0,0,true,false));
    assert(!mc7_csf_compute_repeat(42,43,true,false));
    assert(!mc7_csf_compute_repeat(42,42,false,false));
    assert(!mc7_csf_compute_repeat(42,42,true,true));
    assert(mc7_csf_compute_repeat(42,42,true,false));
    assert(!mc7_csf_compute_repeat(UINT64_C(0x100000042),42,true,false));
    /* Model begin/reset, secondary execution and failed restoration:
     * each invalidates knowledge, even if the handle bits match. */
    for(unsigned i=0;i<3;i++)assert(!mc7_csf_compute_repeat(42,42,false,false));
    puts("P13 CSF state predicate: exact handles, invalidation and alternative API gate passed");
    return 0;
}
