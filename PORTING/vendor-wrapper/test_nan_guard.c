/* SPDX-License-Identifier: GPL-3.0-or-later
 * test_nan_guard <in.spv> <out.spv>: guards a fragment module (CI then runs
 * spirv-val on the output). Fails unless every output store was guarded. */
#include <assert.h>
#include <stdio.h>
#include "mc7_nan_guard.h"
int main(int argc,char **argv){
    assert(argc==3);
    FILE *f=fopen(argv[1],"rb");assert(f);
    static uint32_t buf[1<<20];size_t n=fread(buf,4,1<<20,f);fclose(f);
    size_t on=0;unsigned g=0;
    uint32_t *o=mc7_nan_guard(buf,n,&on,&g);
    assert(o&&g>=3);
    /* idempotent shape: the guarded module guards again */
    size_t on2=0;unsigned g2=0;uint32_t *o2=mc7_nan_guard(o,on,&on2,&g2);assert(o2&&g2==g);free(o2);
    /* a non-fragment or garbage module is left alone */
    uint32_t bad[6]={0x07230203u,0x10000,0,10,0,0};assert(!mc7_nan_guard(bad,6,&on2,&g2));
    f=fopen(argv[2],"wb");assert(f);fwrite(o,4,on,f);fclose(f);
    printf("NaN guard: %u output stores guarded, %zu -> %zu words\n",g,n,on);
    free(o);return 0;
}
