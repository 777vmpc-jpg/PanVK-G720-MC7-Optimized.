/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "mc7_optional_live.h"
int main(void){
    atomic_uint live=0;
    bool occupied[256]={0};
    uint32_t rng=0xabcd0011;
    for(unsigned i=0;i<50000;i++){
        rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;
        unsigned idx=rng&255u;
        if(occupied[idx]){occupied[idx]=false;mc7_optional_remove(&live);}
        else{occupied[idx]=true;mc7_optional_add(&live);}
        unsigned expected=0;
        for(unsigned j=0;j<256;j++)expected+=occupied[j];
        assert(atomic_load(&live)==expected&&mc7_optional_any(&live)==(expected!=0));
        if((i&255u)==0){
            for(unsigned j=0;j<256;j++)if(occupied[j]){
                occupied[j]=false;mc7_optional_remove(&live);
            }
            assert(!mc7_optional_any(&live));
        }
    }
    puts("PASS optional registry occupancy: 50000 inserts/removals and empty fast path");
}
