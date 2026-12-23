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
enum{KEEP=60*1024+64};
int main(void){
    const size_t size=16u<<20,step=256;
    uint8_t *d=malloc(size);assert(d);
    for(size_t i=0;i<size;i+=4){uint32_t v=r32()&0x03030303u;memcpy(d+i,&v,4);}
    const uintptr_t mlo=(uintptr_t)d,mhi=mlo+size;
    const uintptr_t base=(mlo+255)&~(uintptr_t)255;
    uint32_t off[8];uint8_t ref[8][64];
    unsigned seen[3]={0},table=0;
    for(unsigned t=0;t<400;t++){
        const int grid=t%8!=7;                         /* as an upload's probes lie: at multiples of 1 KiB; now and then not (the loop of 178) */
        const uint64_t io=t%16<12?0:(r32()%4)*65536u;
        for(unsigned k=0;k<8;k++){off[k]=grid?(r32()%60)*1024:(r32()%1000)*4;for(unsigned i=0;i<64;i+=4){uint32_t v=r32();memcpy(ref[k]+i,&v,4);}}
        const size_t cand=t&1?1+r32()%900:1024+r32()%60000;
        const uintptr_t lo=base+(r32()%1000)*step,hi=lo+(cand-1)*step;
        const unsigned copies=t%5==4?0:1+(t%7==0)+(t%11==0)*3;
        uintptr_t put[8];static uint8_t keep[8][KEEP];
        for(unsigned c=0;c<copies;c++){
            put[c]=lo+(r32()%(cand+4))*step;           /* now and then past the window */
            memcpy(keep[c],(void *)(put[c]+io),KEEP);
            for(unsigned k=0;k<8;k++)memcpy((void *)(put[c]+io+off[k]),ref[k],64);
        }
        unsigned n=0;uintptr_t first=0;
        for(uintptr_t g=lo;g<=hi;g+=step)if(mc7_tm_pool_match164(mlo,mhi,g,io,off,ref,8,2)){if(!n++)first=g;}
        uintptr_t a=0,b=0;
        const unsigned m=mc7_tm_scan178(mlo,mhi,lo,hi,step,io,off,ref,8,2,&a,&b);
        assert(m==(n>2?2:n));
        /* the table alone, where it is meant for: the same, also when the mapping ends inside the window */
        const uintptr_t cl=lo+(r32()%64)*step+(r32()%64)*4,ch=hi>cl?hi-(r32()%64)*4:cl;
        for(int cut=0;cut<2;cut++){
            const struct mc7_ts_job q={.mlo=cut?cl:mlo,.mhi=cut?ch:mhi,.lo=lo,.n=cand,.step=step,.io=io,.off=off,.ref=ref,.np=8,.need=2};
            uintptr_t x=0,y=0;const int w=mc7_tm_scan182(&q,&x,&y);
            if(w<0)continue;
            table++;
            unsigned p=0;uintptr_t f1=0;
            for(uintptr_t g=lo;g<=hi&&p<2;g+=step)if(mc7_tm_pool_match164(q.mlo,q.mhi,g,io,off,ref,8,2)){if(!p++)f1=g;}
            assert((unsigned)w==p&&(!p||x==f1));
        }
        if(n==1)assert(a==first);
        if(m==2)assert(a!=b&&a>=lo&&b>=lo&&a<=hi&&b<=hi);
        seen[m]++;
        for(unsigned c=copies;c-->0;)memcpy((void *)(put[c]+io),keep[c],KEEP);
    }
    assert(table>200);
    /* an upload's copy: the same bytes, also after a larger and a smaller one */
    for(size_t k=1;k<=size;k=k*5+3)assert(!memcmp(mc7_tm_cached182(d+16,k<size-16?k:size-16),d+16,k<size-16?k:size-16));
    assert(!memcmp(mc7_tm_cached182(d,4096),d,4096)&&!mc7_tm_cached182(NULL,9)&&mc7_tm_cached182(d,(uint64_t)25<<20)==d);
    assert(seen[0]>20&&seen[1]>100&&seen[2]>10);
    uintptr_t a,b;assert(!mc7_tm_scan178(mlo,mhi,base+step,base,step,0,off,ref,8,2,&a,&b));
    for(unsigned k=0;k<8;k++)off[k]=k*7*1024;
    double t0=now();unsigned s=0;
    for(unsigned i=0;i<20;i++)for(uintptr_t g=base;g+KEEP<mhi;g+=step)s+=(unsigned)mc7_tm_pool_match164(mlo,mhi,g,0,off,ref,8,2);
    double t1=now();
    for(unsigned i=0;i<20;i++)s+=mc7_tm_scan178(mlo,mhi,base,mhi-KEEP,step,0,off,ref,8,2,&a,&b);
    double t2=now();
    printf("P47 shared search: 400 windows as the plain loop, %u of them by the table (%u none, %u one, %u more); 16 MiB window %.2f ms plain, %.2f ms shared (%u helpers, %u)\n",
        table,seen[0],seen[1],seen[2],(t1-t0)/20,(t2-t1)/20,mc7_ts.threads,s);
    free(d);
    return 0;
}
