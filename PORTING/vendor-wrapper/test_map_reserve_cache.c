/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include "mc7_map_reserve_cache.h"
int main(void)
{
    struct mc7_map_reservation r = {0};
    assert(!mc7_map_reservation_matches(&r, 0x100000, 0x20000));
    mc7_map_reservation_set(&r, 0x100000, 0x20000);
    assert(mc7_map_reservation_matches(&r, 0x100000, 0x20000));
    assert(!mc7_map_reservation_matches(&r, 0x110000, 0x20000));
    assert(!mc7_map_reservation_matches(&r, 0x100000, 0x10000));
    assert(!mc7_map_reservation_matches(&r, 0x100000, 0));
    mc7_map_reservation_clear(&r);
    assert(!mc7_map_reservation_matches(&r, 0x100000, 0x20000));
    mc7_map_reservation_set(&r, 0, 0x20000);
    assert(!r.valid);
    mc7_map_reservation_set(&r, 0x100000, 0);
    assert(!r.valid);
    puts("R75 exact-address/size reservation cache tests passed");
    return 0;
}
