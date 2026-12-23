/* SPDX-License-Identifier: GPL-3.0-or-later
 * 178: the 114 address search, the same full search, shared by up to four
 * threads. FC 27's 177 log: 15 uploads of 23 to 177 ms while a match loads,
 * all of it this search reading uncached guest memory (about 290 ns a read)
 * on the thread that records the uploads. Nothing is sliced over frames and
 * nothing is skipped (135 tried that and lost crowd images): the caller waits
 * until every address of the window was looked at, so each decision is taken
 * at the same moment and with the same answer as by the plain loop.
 * MC7_TM_SCAN_THREADS=0 keeps the plain loop; 1 to 3 helpers (3). */
#pragma once
#include <pthread.h>
#include <sched.h>
#include <stdatomic.h>
#include <stdlib.h>
#include "mc7_tm_search164.h"
enum { MC7_TS_HELPERS=3, MC7_TS_CHUNK=128, MC7_TS_MIN=1024 };   /* candidates of a chunk; windows below MIN: the plain loop */
struct mc7_ts_job {
    uintptr_t mlo,mhi,lo;size_t n,step;uint64_t io;
    const uint32_t *off;const uint8_t (*ref)[64];unsigned np,need;
    atomic_size_t next;atomic_uint nhit;atomic_uintptr_t hit[2];
};
static struct {
    pthread_mutex_t mu;pthread_cond_t go,done;
    struct mc7_ts_job *job;unsigned gen,busy,threads;int state;   /* state: 0 not started, 1 ready, -1 off */
} mc7_ts={.mu=PTHREAD_MUTEX_INITIALIZER,.go=PTHREAD_COND_INITIALIZER,.done=PTHREAD_COND_INITIALIZER};
static void mc7_ts_run(struct mc7_ts_job *j){
    for(;;){
        const size_t at=atomic_fetch_add_explicit(&j->next,MC7_TS_CHUNK,memory_order_relaxed);
        if(at>=j->n||atomic_load_explicit(&j->nhit,memory_order_relaxed)>1)return;   /* two addresses that fit: no answer, whatever the rest says */
        const size_t end=j->n-at>MC7_TS_CHUNK?at+MC7_TS_CHUNK:j->n;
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
/* The addresses lo, lo+step .. <= hi where the probes fit: 0, 1 (*a) or 2 = more than one (*a, *b two of them). */
static unsigned mc7_tm_scan178(uintptr_t mlo,uintptr_t mhi,uintptr_t lo,uintptr_t hi,uintptr_t step,uint64_t io,
                               const uint32_t *off,const uint8_t (*ref)[64],unsigned np,unsigned need,uintptr_t *a,uintptr_t *b){
    if(hi<lo)return 0;
    struct mc7_ts_job j={.mlo=mlo,.mhi=mhi,.lo=lo,.n=(size_t)((hi-lo)/step)+1,.step=step,.io=io,.off=off,.ref=ref,.np=np,.need=need};
    bool shared=false;
    if(j.n>=MC7_TS_MIN){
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
        if(mc7_ts.state>0&&!mc7_ts.job){shared=true;mc7_ts.job=&j;mc7_ts.gen++;pthread_cond_broadcast(&mc7_ts.go);}
        pthread_mutex_unlock(&mc7_ts.mu);
    }
    mc7_ts_run(&j);
    if(shared){
        pthread_mutex_lock(&mc7_ts.mu);
        mc7_ts.job=NULL;                          /* a helper that wakes up now finds nothing */
        while(mc7_ts.busy)pthread_cond_wait(&mc7_ts.done,&mc7_ts.mu);
        pthread_mutex_unlock(&mc7_ts.mu);
    }
    const unsigned n=atomic_load(&j.nhit);
    *a=atomic_load(&j.hit[0]);*b=atomic_load(&j.hit[1]);
    return n>2?2:n;
}
