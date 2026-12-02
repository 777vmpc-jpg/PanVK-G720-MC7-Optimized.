#include <assert.h>
#include <stdio.h>
#include "mc7_scratch_pressure.h"
int main(void) {
    assert(mc7_scratch_keep_limit(0,0,true)==(2ull<<20));
    assert(mc7_scratch_keep_limit(32ull<<20,2000,true)==(1ull<<20));
    assert(mc7_scratch_keep_limit(64ull<<20,4000,true)==0);
    assert(mc7_scratch_keep_limit(0,767,true)==0);
    assert(mc7_scratch_keep_limit(0,768,true)==(512ull<<10));
    assert(mc7_scratch_keep_limit(0,1536,true)==(2ull<<20));
    assert(mc7_scratch_keep_limit(0,4000,false)==0);
    puts("R134 scratch pressure policy passed");
}
