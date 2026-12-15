#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <stdio.h>
#include <stdbool.h>
#include <stdint.h>
#include "mc7_b9_visual.h"
int main(void){
    assert(!setenv("DM_TEMP","/data/game/0100F7E00C70E000",1));
    for(unsigned i=0;i<16;i++){
        uint64_t h=mc7_hl_fog_mods[i].h;
        assert(mc7_b9_legacy_fog("8d8214e74b60",h,5,false));
        assert(!mc7_b9_legacy_fog("unknown",h,5,false));
        assert(!mc7_b9_legacy_fog("8d8214e74b60",h,4,false));
        assert(!mc7_b9_legacy_fog("8d8214e74b60",h,5,true));
    }
    assert(!mc7_b9_legacy_fog("8d8214e74b60",1,5,false));
    assert(!setenv("DM_TEMP","/data/game/0100C49025D3E000",1));
    assert(!mc7_b9_legacy_fog("8d8214e74b60",mc7_hl_fog_mods[0].h,5,false));
    assert(!setenv("DM_TEMP","/data/game/01003D100E9C6000",1));
    assert(!mc7_b9_legacy_fog("8d8214e74b60",mc7_hl_fog_mods[0].h,5,false));
    puts("B9 exact Hogwarts 114 fog precision scope PASS");
    return 0;
}
