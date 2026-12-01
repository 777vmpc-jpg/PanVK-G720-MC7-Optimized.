/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdint.h>
#include <string.h>
#include <stdio.h>
typedef struct {uint64_t srcOffset,dstOffset,size;} VkBufferCopy;
#include "mc7_copy_coalesce.h"
static uint32_t seed=47;
static uint32_t rnd(void){seed=seed*1664525u+1013904223u;return seed;}
int main(void){
    assert(mc7_copy_scratch_end(8,true)==16);
    assert(mc7_copy_scratch_end(16,true)==16);
    assert(mc7_copy_scratch_end(24,true)==32);
    assert(mc7_copy_scratch_end(16,false)==64);
    for(uint64_t i=0;i<4096;i++){
        uint64_t a=mc7_copy_scratch_end(i,true),b=mc7_copy_scratch_end(i,false);
        assert(a>=i&&a-i<16&&!(a&15)&&a<=b&&!(b&63));
    }
    VkBufferCopy tight[]={{0,0,16},{16,16,16},{32,32,16}};
    assert(mc7_coalesce_copies(tight,3)==1&&tight[0].size==48);
    VkBufferCopy fixed[]={{0,0,8},{8,8,8},{16,24,8},{32,32,8}};
    assert(mc7_coalesce_copies(fixed,4)==3&&fixed[0].size==16);
    VkBufferCopy overflow[]={{UINT64_MAX-3,0,8},{4,8,8}};
    assert(mc7_coalesce_copies(overflow,2)==2);
    unsigned char source[4096],a[4096],b[4096];
    for(unsigned i=0;i<sizeof(source);i++)source[i]=(unsigned char)(rnd()>>24);
    for(unsigned t=0;t<10000;t++){
        VkBufferCopy r[64];unsigned n=1+rnd()%64;uint64_t s=0,d=0;
        memset(a,0xcd,sizeof(a));memset(b,0xcd,sizeof(b));
        for(unsigned i=0;i<n;i++){
            unsigned z=1+rnd()%32;r[i]=(VkBufferCopy){s,d,z};
            memcpy(a+d,source+s,z);s+=z+(rnd()>>30);d+=z+(rnd()>>30);
        }
        uint32_t k=mc7_coalesce_copies(r,n);assert(k<=n);
        for(unsigned i=0;i<k;i++)memcpy(b+r[i].dstOffset,source+r[i].srcOffset,r[i].size);
        assert(!memcmp(a,b,sizeof(a)));
    }
    puts("R47 coalescing: 10000 randomized byte-for-byte cases passed");
}
