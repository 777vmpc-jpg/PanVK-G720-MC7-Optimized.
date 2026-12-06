/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include "mc7_fc_dualsrc.h"
int main(void)
{
    uint32_t w[]={0x07230203u,0x00010000,0,8,0,(4u<<16)|15,4,1,0,(4u<<16)|71,2,32,1};
    const size_t n=sizeof(w)/sizeof(w[0]);
    assert(mc7_fc_dualsrc(w,n));
    w[12]=0; assert(!mc7_fc_dualsrc(w,n));
    w[12]=1; w[6]=0; assert(!mc7_fc_dualsrc(w,n));
    w[6]=4; assert(!mc7_fc_dualsrc(w,n-1));
    w[9]=71; assert(!mc7_fc_dualsrc(w,n));
    uint32_t m[]={0x07230203u,0x00010000,0,8,0,(4u<<16)|15,4,1,0,(5u<<16)|72,2,0,32,1};
    assert(mc7_fc_dualsrc(m,sizeof(m)/sizeof(m[0])));
    assert(!mc7_fc_dualsrc(NULL,0));
    return 0;
}
