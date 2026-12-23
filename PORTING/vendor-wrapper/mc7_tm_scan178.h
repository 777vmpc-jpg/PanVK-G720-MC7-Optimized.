/* SPDX-License-Identifier: GPL-3.0-or-later
 * 178: the 114 address search, the same full search, shared by up to four
 * threads. FC 27's 177 log: 15 uploads of 23 to 177 ms while a match loads,
 * all of it this search reading uncached guest memory (about 290 ns a read)
 * on the thread that records the uploads. Nothing is sliced over frames and
 * nothing is skipped (135 tried that and lost crowd images): the caller waits
 * until every address of the window was looked at, so each decision is taken
 * at the same moment and with the same answer as by the plain loop.
 * MC7_TM_SCAN_THREADS=0 keeps the plain loop; 1 to 3 helpers (3).
 *
 * 182: the same search with fewer uncached reads. The probes of an upload lie at
 * multiples of 1 KiB and the addresses at steps of 256 bytes, so the first look (a
 * 32-bit word at each of five probes) reads the same words of guest memory up to
 * five times over. They are read once into a table, by all threads and without a
 * branch between two reads; an address whose first look succeeds there is then
 * decided by the same function as before. Offsets that do not share the step, or a
 * window much smaller than the probes' spread: the loop of 178.
 *
 * 191: the same helpers also answer "is this range all zero" (`zero`, mc7_p108_host_scan.h): n blocks of `step` bytes from lo. */
#pragma once
#include <pthread.h>
#include <sched.h>
#include <stdatomic.h>
#include <stdlib.h>
#include "mc7_tm_search164.h"
enum { MC7_TS_HELPERS=3, MC7_TS_CHUNK=128, MC7_TS_MIN=1024, MC7_TS_ZCHUNK=16, MC7_TS_ZMIN=64 };   /* candidates of a chunk; windows below MIN: the plain loop */
struct mc7_ts_job {
    uintptr_t mlo,mhi,lo;size_t n,step;uint64_t io;
    const uint32_t *off;const uint8_t (*ref)[64];unsigned np,need;
    atomic_size_t next;atomic_uint nhit;atomic_uintptr_t hit[2];
    uint32_t *word;          /* not NULL: fill it, word[i] at lo + i * step, instead of looking */
    bool (*zero)(const uint8_t *,size_t);   /* not NULL: nhit = 2 as soon as one block is not all zero */
};
static struct {
    pthread_mutex_t mu;pthread_cond_t go,done;
    struct mc7_ts_job *job;unsigned gen,busy,threads;int state;   /* state: 0 not started, 1 ready, -1 off */
} mc7_ts={.mu=PTHREAD_MUTEX_INITIALIZER,.go=PTHREAD_COND_INITIALIZER,.done=PTHREAD_COND_INITIALIZER};
static void mc7_ts_run(struct mc7_ts_job *j){
    const size_t chunk=j->zero?MC7_TS_ZCHUNK:MC7_TS_CHUNK;
    for(;;){
        const size_t at=atomic_fetch_add_explicit(&j->next,chunk,memory_order_relaxed);
        if(at>=j->n||atomic_load_explicit(&j->nhit,memory_order_relaxed)>1)return;   /* two addresses that fit: no answer, whatever the rest says */
        const size_t end=j->n-at>chunk?at+chunk:j->n;
        if(j->zero){
            if(!j->zero((const uint8_t *)j->lo+at*j->step,(end-at)*j->step))atomic_store_explicit(&j->nhit,2,memory_order_relaxed);
            continue;
        }
        if(j->word){
            const uint8_t *p=(const uint8_t *)j->lo;
            for(size_t i=at;i<end;i++)memcpy(&j->word[i],p+i*j->step,4);
            continue;
        }
        for(size_t i=at;i<end;i++){
            const uintptr_t g=j->lo+i*j->step;
            if(!mc7_tm_pool_match164(j->mlo,j->mhi,g,j->io,j->off,j->ref,j->np,j->need))continue;
            const unsigned k=atomic_fetch_add(&j->nhit,1);
            if(k<2)atomic_store(&j->hit[k],g);
        }
    }
}
static void *mc7_ts_helper(void *arg){
    (void)arg;
#ifdef CPU_SETSIZE   /* with _GNU_SOURCE, as in the driver */
    cpu_set_t all;CPU_ZERO(&all);
    for(unsigned i=0;i<CPU_SETSIZE;i++)CPU_SET(i,&all);
    (void)sched_setaffinity(0,sizeof all,&all);   /* not only the cores the recording thread is kept on */
    (void)pthread_setname_np(pthread_self(),"mc7-tm-scan");
#endif
    pthread_mutex_lock(&mc7_ts.mu);
    for(unsigned seen=0;;){
        while(mc7_ts.gen==seen||!mc7_ts.job){seen=mc7_ts.gen;pthread_cond_wait(&mc7_ts.go,&mc7_ts.mu);}
        seen=mc7_ts.gen;struct mc7_ts_job *j=mc7_ts.job;mc7_ts.busy++;
        pthread_mutex_unlock(&mc7_ts.mu);
        mc7_ts_run(j);
        pthread_mutex_lock(&mc7_ts.mu);
        if(!--mc7_ts.busy)pthread_cond_signal(&mc7_ts.done);
    }
    return NULL;
}
/* The job done by the caller and, from MC7_TS_MIN steps on, the helpers. */
static void mc7_ts_share(struct mc7_ts_job *j){
    bool shared=false;
    if(j->n>=(size_t)(j->zero?MC7_TS_ZMIN:MC7_TS_MIN)){
        pthread_mutex_lock(&mc7_ts.mu);
        if(!mc7_ts.state){
            const char *e=getenv("MC7_TM_SCAN_THREADS");
            const unsigned want=e&&e[0]>='0'&&e[0]<='0'+MC7_TS_HELPERS&&!e[1]?(unsigned)(e[0]-'0'):MC7_TS_HELPERS;
            pthread_attr_t at;pthread_t t;
            if(want&&!pthread_attr_init(&at)){
                pthread_attr_setdetachstate(&at,PTHREAD_CREATE_DETACHED);
                while(mc7_ts.threads<want&&!pthread_create(&t,&at,mc7_ts_helper,NULL))mc7_ts.threads++;
                pthread_attr_destroy(&at);
            }
            mc7_ts.state=mc7_ts.threads?1:-1;
        }
        if(mc7_ts.state>0&&!mc7_ts.job){shared=true;mc7_ts.job=j;mc7_ts.gen++;pthread_cond_broadcast(&mc7_ts.go);}
        pthread_mutex_unlock(&mc7_ts.mu);
    }
    mc7_ts_run(j);
    if(shared){
        pthread_mutex_lock(&mc7_ts.mu);
        mc7_ts.job=NULL;                          /* a helper that wakes up now finds nothing */
        while(mc7_ts.busy)pthread_cond_wait(&mc7_ts.done,&mc7_ts.mu);
        pthread_mutex_unlock(&mc7_ts.mu);
    }
}
/* 182, see above: 0, 1 or 2 as below, or -1 = not for these offsets, or no memory. */
static int mc7_tm_scan182(const struct mc7_ts_job *q,uintptr_t *a,uintptr_t *b){
    const unsigned nk=q->np<5?q->np:5;
    if(!nk||!q->need||q->step<4||(q->step&(q->step-1)))return -1;
    uint32_t mn=q->off[0],mx=mn,ref[5];size_t rel[5];
    for(unsigned k=0;k<nk;k++){
        if((q->off[k]-q->off[0])&(q->step-1))return -1;
        if(q->off[k]<mn)mn=q->off[k];
        if(q->off[k]>mx)mx=q->off[k];
        memcpy(&ref[k],q->ref[k],4);
    }
    for(unsigned k=0;k<nk;k++)rel[k]=(q->off[k]-mn)/q->step;
    const size_t slots=q->n+(mx-mn)/q->step;
    if(slots>q->n*(nk-1)||slots>(size_t)1<<22)return -1;
    /* the words inside the mapping: slots [va, vb) */
    const uintptr_t at0=q->lo+q->io+mn;
    size_t va=0,vb=0;
    if(at0<q->mlo)va=(q->mlo-at0+q->step-1)/q->step;
    if(q->mhi-q->mlo>=64&&at0<=q->mhi-64)vb=(q->mhi-64-at0)/q->step+1;
    if(vb>slots)vb=slots;
    if(va>=vb)return 0;
    uint32_t *w=malloc((vb-va)*4);
    if(!w)return -1;
    struct mc7_ts_job f={.lo=at0+va*q->step,.n=vb-va,.step=q->step,.word=w};
    mc7_ts_share(&f);
    unsigned n=0;uintptr_t hit[2]={0,0};
    for(size_t i=0;i<q->n&&n<2;i++){
        unsigned k=0;
        for(;k<nk;k++){const size_t s=i+rel[k];if(s>=va&&s<vb&&w[s-va]==ref[k])break;}
        if(k==nk)continue;
        const uintptr_t g=q->lo+i*q->step;
        if(mc7_tm_pool_match164(q->mlo,q->mhi,g,q->io,q->off,q->ref,q->np,q->need))hit[n++]=g;
    }
    free(w);*a=hit[0];*b=hit[1];
    return (int)n;
}
/* The addresses lo, lo+step .. <= hi where the probes fit: 0, 1 (*a) or 2 = more than one (*a, *b two of them). */
static unsigned mc7_tm_scan178(uintptr_t mlo,uintptr_t mhi,uintptr_t lo,uintptr_t hi,uintptr_t step,uint64_t io,
                               const uint32_t *off,const uint8_t (*ref)[64],unsigned np,unsigned need,uintptr_t *a,uintptr_t *b){
    if(hi<lo)return 0;
    struct mc7_ts_job j={.mlo=mlo,.mhi=mhi,.lo=lo,.n=(size_t)((hi-lo)/step)+1,.step=step,.io=io,.off=off,.ref=ref,.np=np,.need=need};
    const int r=mc7_tm_scan182(&j,a,b);
    if(r>=0)return (unsigned)r;
    mc7_ts_share(&j);
    const unsigned n=atomic_load(&j.nhit);
    *a=atomic_load(&j.hit[0]);*b=atomic_load(&j.hit[1]);
    return n>2?2:n;
}
/* 182: an upload's bytes in cached memory. The staging buffer the host fills is not cached for reading (the 181 log: 64 of
 * the 85 ms of a search went into 229,000 separate 8-byte reads of one 3.5 MiB upload). One plain copy, in big reads, and the
 * same search looks at the copy. The upload is complete when it is recorded, so the bytes are the same. The caller holds the
 * mirror's lock; no memory: the upload itself. */
static const uint8_t *mc7_tm_cached182(const uint8_t *p,uint64_t n){
    static uint8_t *buf;static uint64_t have;
    if(!p||!n||n>((uint64_t)24<<20))return p;
    if(n>have){free(buf);buf=malloc((size_t)n);have=buf?n:0;if(!buf)return p;}
    memcpy(buf,p,(size_t)n);
    return buf;
}
