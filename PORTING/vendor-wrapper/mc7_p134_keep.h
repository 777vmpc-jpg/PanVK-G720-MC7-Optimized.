/* SPDX-License-Identifier: GPL-3.0-or-later */
/* P134 (118.40.204): the game's memory that came back from swap once is kept in.
 *
 * FC 27's worst freezes are not the GPU's. In the 203 run the picture stood still for 716 ms at the wipe into a replay, for 330 ms at the next and for 232 ms at a
 * third; the GPU worked 2 ms of the first. The game's three job threads read 5024 pages back in it, one after the other: with 540 MiB free the kernel had put away what
 * the game had not touched for some seconds, and a replay touches all of it at once.
 *
 * A thread of its own asks the kernel which pages of the game's block are in memory (mincore: /proc/self/pagemap is closed to an app). A page seen in, then out, then
 * in again is one the game came back for:
 *  - it is touched every two seconds, so the kernel takes something nobody uses in its place (at most P134_KEEP pages, and only while enough is free);
 *  - while many pages come back at once, the rest of the 256 KiB around them, and the 256 KiB after, are read in on three threads, ahead of the game's own.
 * Pages are read in with MADV_POPULATE_READ (Linux 5.14): it changes no byte, and gives an error where there is nothing to read instead of a signal. A kernel without it: off.
 * MC7_KEEP=0 off. */
#pragma once
#include <errno.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <time.h>
#include <unistd.h>
#ifndef MADV_POPULATE_READ
#define MADV_POPULATE_READ 22
#endif
enum { P134_PAGE=4096,P134_BLOCK=64,P134_KEEP=98304,P134_BURST=32,P134_TICK_US=10000,P134_SCAN_MS=1000,P134_TOUCH_MS=2000,P134_FREE_MIB=300,P134_HANDS=3 };
enum { P134_EVER=1,P134_OUT=2,P134_BACK=4,P134_NEW=8 };                /* seen in; not in at the last look; came back; since the last look */
struct p134 {
    uint8_t *base,*st,*vec;size_t pages;                               /* the block, a byte for each of its pages */
    size_t in,out,back,ahead,touched;unsigned bursts;bool off;
    int (*look)(void *,size_t,unsigned char *);int (*fetch)(void *,size_t,int);      /* mincore, madvise (test_p134_keep.c has its own) */
};
static void (*p134_say)(const char *);
static uint64_t p134_ms(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return (uint64_t)t.tv_sec*1000u+(uint64_t)t.tv_nsec/1000000u;}
/* Which pages are in now, and what that says about each. The pages that came back since the last look. */
static size_t p134_scan(struct p134 *k){
    size_t came=0;k->in=k->out=k->back=0;
    for(size_t at=0;at<k->pages;at+=4096){                             /* 16 MiB a call: the kernel lets go of the map in between */
        const size_t n=k->pages-at<4096?k->pages-at:4096;
        if(k->look(k->base+at*P134_PAGE,n*P134_PAGE,k->vec))continue;  /* (part of it is not mapped: as it was) */
        for(size_t i=0;i<n;i++){
            uint8_t s=k->st[at+i]&(uint8_t)~P134_NEW;
            if(k->vec[i]&1){if(s&P134_OUT){s|=P134_BACK|P134_NEW;came++;}s=(uint8_t)((s|P134_EVER)&~P134_OUT);k->in++;}
            else if(s&P134_EVER){s|=P134_OUT;k->out++;}
            k->back+=!!(s&P134_BACK);k->st[at+i]=s;
        }
    }
    return came;
}
/* Reads in the runs of pages with (state & mask) == want, among [from, to). fails: the kernel does not know the request. */
static size_t p134_fetch(struct p134 *k,size_t from,size_t to,uint8_t mask,uint8_t want,size_t room){
    size_t done=0;
    for(size_t i=from;i<to&&done<room;){
        if((k->st[i]&mask)!=want){i++;continue;}
        size_t e=i+1;while(e<to&&e-i<P134_BLOCK&&(k->st[e]&mask)==want)e++;
        if(!k->fetch(k->base+i*P134_PAGE,(e-i)*P134_PAGE,MADV_POPULATE_READ))done+=e-i;
        i=e;
    }
    return done;
}
/* What is around the pages that have just come back, on several threads: each takes the next stretch. */
struct p134_job { struct p134 *k;atomic_size_t next,done; };
static void *p134_hand(void *arg){
    struct p134_job *j=arg;struct p134 *k=j->k;size_t mine=0;
    for(size_t b;(b=atomic_fetch_add(&j->next,P134_BLOCK*16))<k->pages;)
        for(size_t at=b;at<b+P134_BLOCK*16&&at<k->pages;at+=P134_BLOCK){
            const size_t e=k->pages-at<P134_BLOCK?k->pages:at+P134_BLOCK,from=at>=P134_BLOCK?at-P134_BLOCK:at;unsigned n=0;
            for(size_t i=from;i<e&&n<2;i++)n+=!!(k->st[i]&P134_NEW);   /* two in this block or the one before it */
            if(n>=2)mine+=p134_fetch(k,at,e,P134_EVER|P134_OUT,P134_EVER|P134_OUT,P134_BLOCK);
        }
    atomic_fetch_add(&j->done,mine);return NULL;
}
static size_t p134_ahead(struct p134 *k){
    struct p134_job j={.k=k};pthread_t th[P134_HANDS-1];unsigned n=0;
    while(n<P134_HANDS-1&&!pthread_create(&th[n],NULL,p134_hand,&j))n++;
    p134_hand(&j);while(n)pthread_join(th[--n],NULL);
    return atomic_load(&j.done);
}
static unsigned p134_free_mib(void){
    FILE *f=fopen("/proc/meminfo","re");if(!f)return 0;
    char l[128];unsigned long v=0;while(fgets(l,sizeof l,f))if(sscanf(l,"MemAvailable: %lu",&v)==1)break;
    fclose(f);return (unsigned)(v>>10);
}
static bool p134_open(struct p134 *k,uint8_t *base,size_t bytes){
    k->base=base;k->pages=bytes/P134_PAGE;k->look=mincore;k->fetch=madvise;
    k->st=calloc(k->pages,1);k->vec=malloc(4096);return k->st&&k->vec;
}
/* The game's block: the host names every map in it. */
static bool p134_find(uint8_t **base,size_t *bytes){
    FILE *f=fopen("/proc/self/maps","re");if(!f)return false;
    char l[512];uintptr_t lo=0,hi=0;
    while(fgets(l,sizeof l,f)){
        unsigned long long a,b;if(sscanf(l,"%llx-%llx",&a,&b)!=2)continue;
        if(lo&&a==hi){hi=(uintptr_t)b;continue;}
        if(lo&&hi-lo>=(1ull<<30)&&hi-lo<=(16ull<<30))break;
        lo=hi=0;if(a&&!(a&0xfffffffffull)){lo=(uintptr_t)a;hi=(uintptr_t)b;}                        /* at a 64 GiB boundary */
    }
    fclose(f);if(!lo||hi-lo<(1ull<<30)||hi-lo>(16ull<<30))return false;
    *base=(uint8_t *)lo;*bytes=hi-lo;return true;
}
static void *p134_main(void *arg){
    (void)arg;
#ifdef __ANDROID__
    (void)pthread_setname_np(pthread_self(),"mc7-keep");
#endif
    static struct p134 k;char s[420];uint8_t *base=NULL;size_t bytes=0;
    for(unsigned i=0;i<120&&!p134_find(&base,&bytes);i++)sleep(1);
    void *p=mmap(NULL,P134_PAGE,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
    const int no=p==MAP_FAILED?ENOMEM:madvise(p,P134_PAGE,MADV_POPULATE_READ)?errno:0;if(p!=MAP_FAILED)munmap(p,P134_PAGE);
    if(!base||no||!p134_open(&k,base,bytes)){snprintf(s,sizeof s,"P134 off: %s (errno %d)",!base?"the game's block was not found":no?"this kernel cannot read pages in ahead":"no memory",no);p134_say(s);return NULL;}
    snprintf(s,sizeof s,"P134 the game's memory that came back from swap is kept in: on, block %p + %zu MiB (MC7_KEEP=0 off)",(void *)base,bytes>>20);p134_say(s);
    struct rusage ru;long faults=0,last=0;uint64_t scan=0,touch=0,said=p134_ms(),burst=0;unsigned mib=p134_free_mib(),low=0;
    getrusage(RUSAGE_SELF,&ru);faults=last=ru.ru_majflt;
    for(;;){
        usleep(P134_TICK_US);getrusage(RUSAGE_SELF,&ru);
        const uint64_t now=p134_ms();const bool many=ru.ru_majflt-faults>=P134_BURST;faults=ru.ru_majflt;
        if(many||now-scan>=P134_SCAN_MS){
            const size_t came=p134_scan(&k);scan=now;
            if(many&&came>=P134_BURST&&mib>=P134_FREE_MIB/2){k.ahead+=p134_ahead(&k);if(now-burst>1000)k.bursts++;burst=now;}
            getrusage(RUSAGE_SELF,&ru);faults=ru.ru_majflt;             /* (its own do not count) */
        }
        if(now-touch>=P134_TOUCH_MS){
            touch=now;mib=p134_free_mib();
            if(mib>=P134_FREE_MIB)k.touched=p134_fetch(&k,0,k.pages,P134_BACK,P134_BACK,P134_KEEP);else low++;
            getrusage(RUSAGE_SELF,&ru);faults=ru.ru_majflt;
        }
        if(now-said>=30000){
            snprintf(s,sizeof s,"P134 game memory: %zu MiB in, %zu MiB put away by the kernel, %zu MiB came back at least once; %zu MiB of these kept in, %zu MiB read in ahead in %u bursts; %ld pages read back in 30 s; %u MiB free (%u times too little to keep any)",
                k.in>>8,k.out>>8,k.back>>8,k.touched>>8,k.ahead>>8,k.bursts,ru.ru_majflt-last,mib,low);
            p134_say(s);last=ru.ru_majflt;said=now;
        }
    }
}
static void p134_start(void){
    static atomic_int once;const char *e=getenv("MC7_KEEP");
    if(!p134_say||atomic_exchange(&once,1))return;
    if(e&&!strcmp(e,"0")){p134_say("P134 off (MC7_KEEP=0)");return;}
    pthread_t t;pthread_attr_t a;pthread_attr_init(&a);pthread_attr_setdetachstate(&a,PTHREAD_CREATE_DETACHED);
    if(pthread_create(&t,&a,p134_main,NULL))p134_say("P134 off: no thread");
    pthread_attr_destroy(&a);
}
