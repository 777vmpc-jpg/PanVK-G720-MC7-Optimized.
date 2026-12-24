/* SPDX-License-Identifier: GPL-3.0-or-later */
/* P121 (118.40.198): how long the GPU works on what, one command buffer at a time.
 *
 * The host times one frame in 600 step by step, and of the others only the whole. The 197 runs have stalls of 80 to 220 ms in Sparking! ZERO's fights in which the
 * GPU works on something no step shows, seconds of thousands of small texture uploads, and in FC 27 about 3 ms a frame between the steps and the frame.
 *
 * Every command buffer gets a time at its beginning and its end, and an upload group (P110) four: before it, after the copies to its scratch, after the
 * conversions, and after the copies to the images. They are read when the command buffer is recorded again, so nothing waits for them. The log has a line for
 * each stretch of 60 ms or more on one command buffer or without any, and every 30 s what the GPU's time went to. Nothing drawn changes.
 * MC7_GPU_CLOCK=0 off. */
#pragma once
#include <vulkan/vulkan.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifndef P121_LOG
#define P121_LOG LOGI
#endif
enum { P121_SLOTS=128,P121_Q=32,P121_REC=512,P121_KINDS=4 };
/* What a command buffer holds: passes alone, passes and uploads, uploads alone, neither. */
static const char *const p121_kind[P121_KINDS]={"drawing","drawing and uploads","uploads","other work"};
struct p121_cb { uint32_t slot,gen,n,passes,draws,uploads,groups,w,h;uint8_t at[P121_Q];bool on,done;uint64_t bytes,was;uint8_t way; };   /* slot: 1 + its number, 0 none; at: what each time stands for */
enum { P121_BEGIN,P121_G0,P121_G1,P121_G2,P121_G3,P121_END };
struct p121_rec { uint64_t t0,t1,g[3],bytes;uint32_t passes,draws,uploads,groups,w,h;uint8_t way; };                                    /* ns; g: the three parts of its groups */
static struct { pthread_mutex_t mu;VkDevice dev;VkQueryPool pool;double tick;PFN_vkGetQueryPoolResults get;PFN_vkCmdResetQueryPool reset;PFN_vkCmdWriteTimestamp write;
    PFN_vkDestroyQueryPool destroy;uint32_t gen,slots,nrec,lines;struct p121_rec rec[P121_REC];uint64_t end,flushed,said,span0;double off;
    uint64_t busy[P121_KINDS],count[P121_KINDS],g[3],uploads,bytes,groups,idle; } p121={.mu=PTHREAD_MUTEX_INITIALIZER};
static atomic_bool p121_ready;
/* 204: one thing done two ways, in turns of 16 frames, and the GPU's time a frame each way. The load of a scene or a fight changes over seconds, so both ways meet the
 * same; the first frames of a turn do not count (their work overlaps the last turn's). way of a command buffer: 0 not measured, else 1 without or 2 with, by trial.
 * 205: several trials, one after the other, and each decides: the way that was not better is the one that goes (turns of 10 s, as P116 and P117 had them, gave 7 % one day
 * and nothing the next for the same thing). In a trial by=1 the time between the pictures counts and "with" has to be 1.5 % shorter; by=0 the GPU's time, not longer. */
enum { P121_TURN=16,P121_AB_FRAMES=2400 };
enum { P121_ROWS,P121_FLOOR,P121_EARLY,P121_TRIALS };                         /* P130, P136, P123 */
struct p121_trial { const char *what;bool by;bool begun;atomic_bool with;void (*set)(bool); };      /* with: the way outside the trial (at first the usual one, then what it found) */
static struct p121_trial p121_t[P121_TRIALS]={
    [P121_ROWS]={.what="P130, crowd uploads of the changed rows only",.with=true},
    [P121_FLOOR]={.what="P136, a floor under the recording threads' clock",.by=true},
    [P121_EARLY]={.what="P123, the wait for the last window copy before the queue's lock",.by=true}};
static struct { atomic_bool run;atomic_int cur;atomic_uint frame,n[2],ivn[2];atomic_ullong iv[2];uint64_t last,ns[2],over;bool said; } p121_ab={.cur=-1,.said=true};   /* iv: us; last: one thread; ns, over, said: under p121.mu */
static uint64_t p121_now(void);
static uint32_t p121_turn(uint32_t f){return ((f/P121_TURN)^(f/P121_TURN>>1))&1u;}                              /* without, with, with, without */
static bool p121_way(int trial){
    if(atomic_load_explicit(&p121_ab.cur,memory_order_relaxed)==trial&&atomic_load_explicit(&p121_ab.run,memory_order_relaxed))return p121_turn(atomic_load_explicit(&p121_ab.frame,memory_order_relaxed));
    return atomic_load_explicit(&p121_t[trial].with,memory_order_relaxed);
}
static uint8_t p121_way_of(uint32_t f){return f%P121_TURN<2?0:(uint8_t)(1+p121_turn(f));}
static void p121_frame_at(uint64_t now){                                 /* a picture was handed over (us) */
    const uint64_t last=p121_ab.last;p121_ab.last=now;
    if(!atomic_load_explicit(&p121_ab.run,memory_order_acquire))return;
    const int k=atomic_load_explicit(&p121_ab.cur,memory_order_relaxed);
    const uint32_t g=atomic_load_explicit(&p121_ab.frame,memory_order_relaxed);
    if(last&&now>last&&now-last<100000u&&g%P121_TURN>2){                    /* (loadings and stops are no measure; the picture is a frame or two behind the recording) */
        atomic_fetch_add_explicit(&p121_ab.iv[p121_turn(g)],now-last,memory_order_relaxed);atomic_fetch_add_explicit(&p121_ab.ivn[p121_turn(g)],1,memory_order_relaxed);}
    const uint32_t f=atomic_fetch_add_explicit(&p121_ab.frame,1,memory_order_relaxed)+1;const uint8_t w=p121_way_of(f);
    if(w)atomic_fetch_add_explicit(&p121_ab.n[w-1],1,memory_order_relaxed);
    if(f>=P121_AB_FRAMES)atomic_store(&p121_ab.run,false);
    if(!(f%P121_TURN)&&p121_t[k].set)p121_t[k].set(p121_way(k));
}
static void p121_frame(void){p121_frame_at(p121_now()/1000u);}
/* Begins if it had no turn yet and none is under way. */
static void p121_ab_start(int trial){
    if(!atomic_load(&p121_ready))return;
    pthread_mutex_lock(&p121.mu);
    if(p121_ab.said&&!p121_t[trial].begun){
        p121_t[trial].begun=true;p121_ab.said=false;p121_ab.over=0;
        for(int i=0;i<2;i++){p121_ab.ns[i]=0;atomic_store(&p121_ab.n[i],0);atomic_store(&p121_ab.ivn[i],0);atomic_store(&p121_ab.iv[i],0);}
        atomic_store(&p121_ab.frame,0);atomic_store(&p121_ab.cur,trial);
        if(p121_t[trial].set)p121_t[trial].set(false);
        atomic_store_explicit(&p121_ab.run,true,memory_order_release);
    }
    pthread_mutex_unlock(&p121.mu);
}
/* Its frames are over: 3 s for the last times to come in, then the answer. p121.mu held. */
static void p121_answer(uint64_t now){
    if(p121_ab.said||atomic_load(&p121_ab.run))return;
    if(!p121_ab.over){p121_ab.over=now;return;}
    if(now-p121_ab.over<3000000000ull)return;
    struct p121_trial *t=&p121_t[atomic_load(&p121_ab.cur)];p121_ab.said=true;
    const uint32_t a=atomic_load(&p121_ab.n[0]),b=atomic_load(&p121_ab.n[1]),i=atomic_load(&p121_ab.ivn[0]),j=atomic_load(&p121_ab.ivn[1]);
    const double ga=a?(double)p121_ab.ns[0]/1e6/a:0,gb=b?(double)p121_ab.ns[1]/1e6/b:0,ia=i?(double)atomic_load(&p121_ab.iv[0])/1e3/i:0,ib=j?(double)atomic_load(&p121_ab.iv[1])/1e3/j:0;
    bool with=atomic_load(&t->with);
    if(t->by?ia>0&&ib>0:ga>0&&gb>0)with=t->by?ib<=ia*0.985:gb<=ga;
    atomic_store(&t->with,with);if(t->set)t->set(with);
    P121_LOG("P121 measured in turns of %u frames: %s: %.2f ms between pictures without, %.2f with (%u and %u); GPU %.2f ms a frame without, %.2f with: %s",(unsigned)P121_TURN,t->what,ia,ib,i,j,ga,gb,
        with?"stays on":"off from now on");
}
static uint64_t p121_now(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return (uint64_t)t.tv_sec*1000000000ull+(uint64_t)t.tv_nsec;}
/* tick: ns a count; 0: the device has no such times. */
static void p121_start(VkDevice dev,double tick,PFN_vkCreateQueryPool create,PFN_vkDestroyQueryPool destroy,PFN_vkGetQueryPoolResults get,PFN_vkCmdResetQueryPool reset,PFN_vkCmdWriteTimestamp write){
    const char *e=getenv("MC7_GPU_CLOCK");
    pthread_mutex_lock(&p121.mu);
    if(!p121.dev&&(!e||strcmp(e,"0"))&&tick>0&&create&&destroy&&get&&reset&&write){
        const VkQueryPoolCreateInfo c={.sType=VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO,.queryType=VK_QUERY_TYPE_TIMESTAMP,.queryCount=P121_SLOTS*P121_Q};
        if(!create(dev,&c,NULL,&p121.pool)){
            p121.dev=dev;p121.gen++;p121.tick=tick;p121.get=get;p121.reset=reset;p121.write=write;p121.destroy=destroy;p121.off=1e30;atomic_store(&p121_ready,true);
            P121_LOG("P121 GPU time of every command buffer: on (MC7_GPU_CLOCK=0 off)");
        }
    }
    pthread_mutex_unlock(&p121.mu);
}
static void p121_stop(VkDevice dev){                                   /* the device goes, and with it every command buffer */
    pthread_mutex_lock(&p121.mu);
    if(p121.dev==dev&&dev){atomic_store(&p121_ready,false);p121.destroy(dev,p121.pool,NULL);p121.dev=VK_NULL_HANDLE;p121.pool=VK_NULL_HANDLE;p121.slots=0;p121.nrec=0;p121.end=0;}
    pthread_mutex_unlock(&p121.mu);
}
static int p121_order(const void *a,const void *b){const uint64_t x=((const struct p121_rec *)a)->t1,y=((const struct p121_rec *)b)->t1;return x<y?-1:x>y;}
static uint32_t p121_of(const struct p121_rec *r){return r->passes?r->uploads?1:0:r->uploads?2:3;}
/* What came in up to the time last, in the order the GPU finished it. */
static void p121_work(uint64_t last,uint64_t now){
    qsort(p121.rec,p121.nrec,sizeof *p121.rec,p121_order);
    uint32_t i=0;
    for(;i<p121.nrec&&p121.rec[i].t1<=last;i++){
        const struct p121_rec *r=&p121.rec[i];const uint32_t k=p121_of(r);
        if(!p121.end)p121.span0=p121.end=r->t0;
        const uint64_t from=r->t0>p121.end?r->t0:p121.end,none=from-p121.end,took=r->t1>from?r->t1-from:0;
        p121.busy[k]+=took;p121.count[k]++;p121.idle+=none;
        for(int j=0;j<3;j++)p121.g[j]+=r->g[j];
        if(r->way&&!p121_ab.said&&(r->way-1)/2==atomic_load_explicit(&p121_ab.cur,memory_order_relaxed))p121_ab.ns[(r->way-1)&1]+=took;
        p121.uploads+=r->uploads;p121.groups+=r->groups;p121.bytes+=r->bytes;
        if((took>=60000000u||(none>=60000000u&&none<8000000000u))&&p121.lines<200){
            p121.lines++;const double ago=((double)now-p121.off-(double)r->t1)/1e6;
            if(none>=60000000u)P121_LOG("P121 the GPU had nothing for %.0f ms, until about %.0f ms before this line",none/1e6,ago+took/1e6);
            if(took>=60000000u)P121_LOG("P121 the GPU worked %.0f ms on one command buffer (%s), until about %.0f ms before this line: %u passes (largest %ux%u) with %u draws; %u uploads, %.1f MB, "
                "in %u groups: copies in %.1f, conversion %.1f, copies to the images %.1f ms",took/1e6,p121_kind[k],ago,r->passes,r->w,r->h,r->draws,r->uploads,(double)r->bytes/1e6,r->groups,
                r->g[0]/1e6,r->g[1]/1e6,r->g[2]/1e6);
        }
        if(r->t1>p121.end)p121.end=r->t1;
    }
    p121_answer(now);
    p121.nrec-=i;memmove(p121.rec,p121.rec+i,p121.nrec*sizeof *p121.rec);
    if(now-p121.said>=30000000000ull&&p121.end>p121.span0){
        const double s=(double)(p121.end-p121.span0)/1e9;
        if(p121.said)P121_LOG("P121 the GPU in the last %.1f s: drawing %.1f %% (%llu command buffers), drawing and uploads %.1f %% (%llu), uploads %.1f %% (%llu), other work %.1f %% (%llu), nothing %.1f %%; "
            "%llu uploads, %.1f MB, in %llu groups: copies in %.1f, conversion %.1f, copies to the images %.1f ms",s,
            p121.busy[0]/1e7/s,(unsigned long long)p121.count[0],p121.busy[1]/1e7/s,(unsigned long long)p121.count[1],p121.busy[2]/1e7/s,(unsigned long long)p121.count[2],
            p121.busy[3]/1e7/s,(unsigned long long)p121.count[3],p121.idle/1e7/s,(unsigned long long)p121.uploads,(double)p121.bytes/1e6,(unsigned long long)p121.groups,
            p121.g[0]/1e6,p121.g[1]/1e6,p121.g[2]/1e6);
        p121.said=now;p121.span0=p121.end;memset(p121.busy,0,sizeof p121.busy);memset(p121.count,0,sizeof p121.count);memset(p121.g,0,sizeof p121.g);
        p121.uploads=p121.bytes=p121.groups=p121.idle=0;
    }
}
/* The times of what the command buffer held before: it is recorded again, so the GPU is done with it (or never got it). */
static void p121_read(struct p121_cb *c){
    uint64_t v[P121_Q];
    if(p121.get(p121.dev,p121.pool,(c->slot-1)*P121_Q,c->n,sizeof v,v,sizeof *v,VK_QUERY_RESULT_64_BIT)!=VK_SUCCESS||v[0]==c->was)return;
    c->was=v[0];struct p121_rec r={.passes=c->passes,.draws=c->draws,.uploads=c->uploads,.groups=c->groups,.bytes=c->bytes,.w=c->w,.h=c->h,.way=c->way};
    r.t0=(uint64_t)((double)v[0]*p121.tick);r.t1=(uint64_t)((double)v[c->n-1]*p121.tick);
    if(r.t1<r.t0||r.t1-r.t0>60000000000ull)return;
    for(uint32_t i=1;i<c->n;i++)if(c->at[i]>P121_G0&&c->at[i]<=P121_G3&&v[i]>v[i-1])r.g[c->at[i]-P121_G1]+=(uint64_t)((double)(v[i]-v[i-1])*p121.tick);
    const uint64_t now=p121_now();
    pthread_mutex_lock(&p121.mu);
    const double off=(double)now-(double)r.t1;if(off<p121.off)p121.off=off;
    if(p121.nrec<P121_REC)p121.rec[p121.nrec++]=r;
    if(p121.nrec==P121_REC||now-p121.flushed>=2000000000ull){                /* (all but the last second: more of it may come) */
        uint64_t newest=0;for(uint32_t i=0;i<p121.nrec;i++)if(p121.rec[i].t1>newest)newest=p121.rec[i].t1;
        p121.flushed=now;p121_work(p121.nrec==P121_REC?newest:newest>1000000000ull?newest-1000000000ull:0,now);
    }
    pthread_mutex_unlock(&p121.mu);
}
static void p121_mark(VkCommandBuffer cb,struct p121_cb *c,uint32_t what){
    if(!c->on||c->n>=P121_Q-(what==P121_END?0:1))return;
    p121.write(cb,what==P121_BEGIN?VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT:VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,p121.pool,(c->slot-1)*P121_Q+c->n);c->at[c->n++]=(uint8_t)what;
}
/* Is there room for a whole group's times? */
static bool p121_room(const struct p121_cb *c){return c->on&&c->n+5<=P121_Q;}
static void p121_begin(VkCommandBuffer cb,struct p121_cb *c,VkCommandBufferUsageFlags f){   /* right after vkBeginCommandBuffer */
    if(!atomic_load_explicit(&p121_ready,memory_order_acquire)){c->on=c->done=false;c->slot=0;return;}
    if(!c->slot||c->gen!=p121.gen){                                    /* (a slot is of one device) */
        c->on=c->done=false;c->was=0;c->slot=0;c->gen=p121.gen;
        pthread_mutex_lock(&p121.mu);if(p121.slots<P121_SLOTS)c->slot=++p121.slots;pthread_mutex_unlock(&p121.mu);
        if(!c->slot)return;
    }
    if(c->done)p121_read(c);
    c->way=atomic_load_explicit(&p121_ab.run,memory_order_relaxed)?p121_way_of(atomic_load_explicit(&p121_ab.frame,memory_order_relaxed)):0;
    if(c->way)c->way=(uint8_t)(c->way+2*atomic_load_explicit(&p121_ab.cur,memory_order_relaxed));      /* 1, 2 the first trial's, 3, 4 the second's: one read late counts for none */
    c->n=c->passes=c->draws=c->uploads=c->groups=c->w=c->h=0;c->bytes=0;c->done=false;
    c->on=!(f&(VK_COMMAND_BUFFER_USAGE_RENDER_PASS_CONTINUE_BIT|VK_COMMAND_BUFFER_USAGE_SIMULTANEOUS_USE_BIT));
    if(!c->on)return;
    p121.reset(cb,p121.pool,(c->slot-1)*P121_Q,P121_Q);p121_mark(cb,c,P121_BEGIN);
}
static void p121_finish(VkCommandBuffer cb,struct p121_cb *c){               /* right before vkEndCommandBuffer, outside every pass */
    if(!c->on)return;
    p121_mark(cb,c,P121_END);c->on=false;c->done=true;
}
