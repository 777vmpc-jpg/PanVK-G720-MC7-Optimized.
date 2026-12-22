/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <time.h>
#include <assert.h>
#include "mc7_tm_search164.h"
static int old(uintptr_t mlo,uintptr_t mhi,uintptr_t g,uint64_t io,const uint32_t *off,
               const uint8_t (*ref)[64],unsigned np,unsigned need){
    unsigned m=0,q=0;
    for(unsigned k=0;k<np&&k<5&&!q;k++){
        uintptr_t at=g+io+off[k];uint32_t v,w;
        if(at<mlo||at+64>mhi)continue;
        memcpy(&v,(void*)at,4);memcpy(&w,ref[k],4);
        if(v==w)q=1;
    }
    if(!q)return 0;
    for(unsigned k=0;k<np&&m+(np-k)>=need;k++){
        uintptr_t at=g+io+off[k];uint32_t v,w;
        if(at<mlo||at+64>mhi)continue;
        memcpy(&v,(void*)at,4);memcpy(&w,ref[k],4);
        if(v==w&&!memcmp((void*)at,ref[k],64))m++;
    }
    return m>=need;
}
static uint32_t rnd=0x1234567;
static uint32_t random32(void){rnd^=rnd<<13;rnd^=rnd>>17;rnd^=rnd<<5;return rnd;}
static uint64_t nanos(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return (uint64_t)t.tv_sec*1000000000ull+t.tv_nsec;}
int main(void){
    const size_t size=24u<<20;
    uint8_t *data=malloc(size);assert(data);
    uintptr_t lo=(uintptr_t)data,hi=lo+size;
    uint32_t off[8];uint8_t ref[8][64];
    for(size_t i=0;i<size;i++)data[i]=(uint8_t)random32();
    for(unsigned t=0;t<50000;t++){
        const uintptr_t g=lo+(random32()%(size-1024));
        unsigned np=1+random32()%8,need=(random32()&1)?2:4;
        for(unsigned k=0;k<8;k++){
            off[k]=random32()%460;memcpy(ref[k],(const void *)(g+off[k]),64);
            unsigned variant=random32()%4;
            if(variant==1)ref[k][63]^=0x80;else if(variant==2)ref[k][0]^=0x80;
        }
        assert(old(lo,hi,g,0,off,ref,np,need)==mc7_tm_pool_match164(lo,hi,g,0,off,ref,np,need));
    }
    /* First five may only match a 32-bit prefix; the last three may contain
     * the exact winning probes. Bounds must reject a truncated final probe. */
    memset(data,0,size);for(unsigned k=0;k<8;k++){off[k]=k*64;memset(ref[k],0,64);if(k<5)ref[k][63]=1;}
    assert(old(lo,hi,lo,0,off,ref,8,2)==1);
    assert(mc7_tm_pool_match164(lo,hi,lo,0,off,ref,8,2)==1);
    assert(mc7_tm_pool_match164(lo,lo+480,lo,0,off,ref,8,3)==0);
    for(unsigned scenario=0;scenario<2;scenario++){
        for(size_t i=0;i<size;i++)data[i]=(uint8_t)(random32()&7);
        if(scenario)for(size_t i=0;i+4<=size;i+=256)memset(data+i,0,4);
        for(unsigned k=0;k<8;k++){off[k]=k*0x10000;memcpy(ref[k],data+off[k],64);}
        unsigned sums[2]={0};
        for(unsigned round=0;round<2;round++)for(unsigned j=0;j<2;j++){
            const unsigned mode=(j+round)&1;
            unsigned sum=0;uint64_t start=nanos();
            for(unsigned iter=0;iter<16;iter++)for(uintptr_t g=lo;g+off[7]+64<=hi;g+=256)
                sum+=(unsigned)(mode?mc7_tm_pool_match164(lo,hi,g,0,off,ref,8,2):old(lo,hi,g,0,off,ref,8,2));
            printf("%s round=%u %s elapsed_ms=%.3f matches=%u\n",scenario?"dense-prefix":"sparse-prefix",round,mode?"164":"114",(nanos()-start)*1e-6,sum);
            sums[mode]=sum;
        }
        assert(sums[0]==sums[1]);
    }
    puts("PASS 50000 exact acceptance comparisons");free(data);
}
