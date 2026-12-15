#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
typedef uintptr_t VkShaderModule;
#define LOGI(...) ((void)0)
#include "mc7_dual_spv.h"
int main(void){
    assert(setenv("MC7_DUAL_SPV","1",1)==0);
    /* A synthetic fragment module, two output variables and locations.
     * Tests registry ownership and identical output, not GPU validity. */
    const uint32_t w[]={0x07230203,0x10000,0,16,0,
        (3u<<16)|15u,4,1,
        (4u<<16)|71u,4,30,0,
        (4u<<16)|71u,5,30,1,
        (4u<<16)|59u,2,4,3,
        (4u<<16)|59u,2,5,3,
        (1u<<16)|54u};
    const size_t n=sizeof(w)/sizeof(w[0]);
    assert(!mc7_ds_contains(1));
    mc7_ds_remember(1,w,sizeof(w));
    assert(mc7_ds_contains(1));
    size_t dn=0,expected_n=0;
    uint32_t *actual=mc7_ds_words(1,&dn);
    uint32_t *expected=mc7_ds_patch(w,n,&expected_n);
    assert(actual&&expected&&dn==n+4&&dn==expected_n&&!memcmp(actual,expected,dn*4));
    free(actual);free(expected);
    for(unsigned i=0;i<10000;i++)assert(mc7_ds_contains(1));
    assert(mc7_ds_total==(n+4)*4);
    mc7_ds_forget(1);
    assert(!mc7_ds_contains(1)&&mc7_ds_total==0);
    assert(!mc7_ds_words(1,&dn));
    mc7_ds_remember(1,w,sizeof(w));
    assert(mc7_ds_contains(1));
    mc7_ds_forget(1);
    puts("B8 dual-source registry membership and exact copy PASS");
    return 0;
}
