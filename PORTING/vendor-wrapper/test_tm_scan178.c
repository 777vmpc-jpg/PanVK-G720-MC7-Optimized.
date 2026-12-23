/* SPDX-License-Identifier: GPL-3.0-or-later
 * The shared address search against the plain loop of 176: same count class (0, 1, more) and
 * same address, over random windows with no, one or several storages that fit. */
#define _GNU_SOURCE
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "mc7_tm_scan178.h"
static uint32_t rnd=0x2468ace1;
static uint32_t r32(void){rnd^=rnd<<13;rnd^=rnd>>17;rnd^=rnd<<5;return rnd;}
static double now(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return (double)t.tv_sec*1e3+(double)t.tv_nsec/1e6;}
int main(void){
    const size_t size=16u<<20,step=256;
    uint8_t *d=malloc(size);assert(d);
    for(size_t i=0;i<size;i+=4){uint32_t v=r32()&0x03030303u;memcpy(d+i,&v,4);}
    const uintptr_t mlo=(uintptr_t)d,mhi=mlo+size;
    const uintptr_t base=(mlo+255)&~(uintptr_t)255;
    uint32_t off[8];uint8_t ref[8][64];
    unsigned seen[3]={0};
    for(unsigned t=0;t<400;t++){
        for(unsigned k=0;k<8;k++){off[k]=(r32()%1000)*4;for(unsigned i=0;i<64;i+=4){uint32_t v=r32();memcpy(ref[k]+i,&v,4);}}
        const size_t cand=t&1?1+r32()%900:1024+r32()%60000;
        const uintptr_t lo=base+(r32()%1000)*step,hi=lo+(cand-1)*step;
        const unsigned copies=t%5==4?0:1+(t%7==0)+(t%11==0)*3;
        uintptr_t put[8];uint8_t keep[8][5000];
        for(unsigned c=0;c<copies;c++){
            put[c]=lo+(r32()%(cand+4))*step;           /* now and then past the window */
            memcpy(keep[c],(void *)put[c],5000);
            for(unsigned k=0;k<8;k++)memcpy((void *)(put[c]+off[k]),ref[k],64);
        }
        unsigned n=0;uintptr_t first=0;
        for(uintptr_t g=lo;g<=hi;g+=step)if(mc7_tm_pool_match164(mlo,mhi,g,0,off,ref,8,2)){if(!n++)first=g;}
        uintptr_t a=0,b=0;
        const unsigned m=mc7_tm_scan178(mlo,mhi,lo,hi,step,0,off,ref,8,2,&a,&b);
        assert(m==(n>2?2:n));
        if(n==1)assert(a==first);
        if(m==2)assert(a!=b&&a>=lo&&b>=lo&&a<=hi&&b<=hi);
        seen[m]++;
        for(unsigned c=copies;c-->0;)memcpy((void *)put[c],keep[c],5000);
    }
    assert(seen[0]>20&&seen[1]>100&&seen[2]>10);
    uintptr_t a,b;assert(!mc7_tm_scan178(mlo,mhi,base+step,base,step,0,off,ref,8,2,&a,&b));
    double t0=now();unsigned s=0;
    for(unsigned i=0;i<20;i++)for(uintptr_t g=base;g+5000<mhi;g+=step)s+=(unsigned)mc7_tm_pool_match164(mlo,mhi,g,0,off,ref,8,2);
    double t1=now();
    for(unsigned i=0;i<20;i++)s+=mc7_tm_scan178(mlo,mhi,base,mhi-5000,step,0,off,ref,8,2,&a,&b);
    double t2=now();
    printf("P47 shared search: 400 windows as the plain loop (%u none, %u one, %u more); 16 MiB window %.2f ms plain, %.2f ms shared (%u helpers, %u)\n",
        seen[0],seen[1],seen[2],(t1-t0)/20,(t2-t1)/20,mc7_ts.threads,s);
    return 0;
}
