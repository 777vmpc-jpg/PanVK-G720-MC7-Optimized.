/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include "mc7_fc_adaptive.h"
int main(void)
{
    const char *host="24f42e1b109d",*m="731ae9feaa0c8856657f5123951cf2d2";
    assert(mc7_fc_adaptive_cache(host,m,NULL,"1"));
    assert(mc7_fc_adaptive_cache(host,m,"1","1,hold=5,ease=2,shrink=25"));
    assert(mc7_fc_adaptive_cache(host,"731AE9FEAA0C8856657F5123951CF2D2","",NULL));
    assert(!mc7_fc_adaptive_cache(host,m,"0","1"));
    assert(!mc7_fc_adaptive_cache(host,m,NULL,"0"));
    assert(!mc7_fc_adaptive_cache("663e598b3c93",m,NULL,"1"));
    assert(!mc7_fc_adaptive_cache(host,"731a",NULL,"1"));
    assert(!mc7_fc_adaptive_cache(host,"464512b32a94dd3b6517a5b5d711d0d0",NULL,"1"));
    puts("FC27 docked adaptive residency selection: PASS");
    return 0;
}
