/* SPDX-License-Identifier: GPL-3.0-or-later */
/* P176: the stock on made-up calls: what is given is what was asked for, never twice, nothing left behind, nothing kept when memory is short; and how much of a menu's burst it takes off the asking thread. */
#define _GNU_SOURCE
#include <assert.h>
#include <stdatomic.h>
#include <stdio.h>
#include <unistd.h>
#define LOGI(...) (void)printf(__VA_ARGS__),(void)puts("")
#include "mc7_p176_pool_stock.h"
#define MOST 60000
static atomic_uint made,gone,room_=3000;static atomic_bool refuse;static _Atomic(uint64_t) size_of[MOST];static atomic_uchar state[MOST];   /* 1 ready, 2 given, 3 dropped */
static VkDevice D(void){return (VkDevice)(uintptr_t)0x10;}
static bool make(VkDevice d,const struct p176_kind *k,VkBuffer *b,VkDeviceMemory *m){assert(d==D());if(atomic_load(&refuse))return false;usleep(1900);const unsigned n=atomic_fetch_add(&made,1)+1;assert(n<MOST);atomic_store(&size_of[n],k->size);atomic_store(&state[n],1);*b=(VkBuffer)(uintptr_t)(n*2);*m=(VkDeviceMemory)(uintptr_t)(n*2+1);return true;}
static void drop(VkDevice d,VkBuffer b,VkDeviceMemory m){assert(d==D()&&(uintptr_t)m==(uintptr_t)b+1);const unsigned n=(unsigned)((uintptr_t)b/2);assert(atomic_exchange(&state[n],3)==1);atomic_fetch_add(&gone,1);}
static unsigned room(void){return atomic_load(&room_);}
static const struct p176_calls C={make,drop,room};
static bool ask(VkDeviceSize s,uint32_t type,bool address){   /* as the driver does */
 VkBuffer b;VkDeviceMemory m;uint32_t t;bool a;const bool got=p176_take(D(),s,0x1ff,&b,&m,&t,&a);
 if(got){const unsigned n=(unsigned)((uintptr_t)b/2);assert((uintptr_t)m==(uintptr_t)b+1&&atomic_load(&size_of[n])==s&&t==type&&a==address);assert(atomic_exchange(&state[n],2)==1);}else usleep(1900);
 p176_asked(D(),&C,s,s,0x1ff,type,address,got);return got;}
static uint64_t held(void){pthread_mutex_lock(&p176.mu);const uint64_t h=p176.held;uint64_t s=0;for(int i=0;i<P176_KINDS;i++)s+=p176.kind[i].have*p176.kind[i].bytes;assert(h==s&&h<=p176.most);pthread_mutex_unlock(&p176.mu);return h;}
static void *many(void *x){unsigned seed=(unsigned)(uintptr_t)x;for(int i=0;i<250;i++){static const unsigned q[]={64,64,64,32,24,8};ask((VkDeviceSize)q[rand_r(&seed)%6]<<16,0,true);if(!(i%64))held();}return NULL;}
int main(void){
 assert(!p176_mib(NULL)&&!p176_mib("")&&!p176_mib("0")&&p176_mib("20")==20&&p176_mib("999")==128&&!p176_mib("x")&&!p176_mib("-1"));setenv("MC7_POOL_STOCK","48",1);
 VkBuffer b;VkDeviceMemory m;uint32_t t;bool a;
 assert(!p176_take(D(),4u<<20,0x1ff,&b,&m,&t,&a));
 for(int i=0;i<3;i++)assert(!ask(4u<<20,0,true));
 usleep(120000);const uint64_t h=held();assert(h>=4u<<20&&h<=48u<<20);
 assert(!p176_take(D(),4u<<20,0x3ff,&b,&m,&t,&a)&&!p176_take(D(),(4u<<20)+4096,0x1ff,&b,&m,&t,&a)&&!p176_take((VkDevice)(uintptr_t)0x20,4u<<20,0x1ff,&b,&m,&t,&a));   /* another use, size or device */
 /* a menu's burst: 40 pools of 4 MiB, 2.2 ms of other work each */
 unsigned got=0;for(int i=0;i<40;i++){got+=ask(4u<<20,0,true);usleep(2200);}printf("P176: %u of a burst of 40 given at once\n",got);assert(got>=30);
 for(int i=0;i<4;i++)ask((VkDeviceSize)32<<20,0,true);   /* too big to keep */
 usleep(60000);held();
 pthread_t th[4];for(uintptr_t i=0;i<4;i++)assert(!pthread_create(&th[i],NULL,many,(void*)(i+1)));for(int i=0;i<4;i++)pthread_join(th[i],NULL);
 usleep(100000);assert(held()>0);
 atomic_store(&room_,500);usleep(300000);ask(4u<<20,0,true);usleep(500000);ask(4u<<20,0,true);usleep(200000);assert(!held());   /* memory is short */
 atomic_store(&room_,1000);usleep(300000);ask(4u<<20,0,true);usleep(200000);assert(!held());
 atomic_store(&room_,2000);usleep(300000);ask(4u<<20,0,true);usleep(300000);assert(held()>0);
 atomic_store(&refuse,true);for(int i=0;i<20;i++)ask(4u<<20,0,true);usleep(50000);assert(!p176_take(D(),4u<<20,0x1ff,&b,&m,&t,&a)&&p176.rest>p176_ms());atomic_store(&refuse,false);   /* none to be had: left alone for a while */
 p176_end(D());assert(!p176.running&&!p176.dev&&!p176.held);
 for(unsigned i=1;i<=atomic_load(&made);i++)assert(atomic_load(&state[i])>=2);
 for(int i=0;i<5;i++)ask(2u<<20,0,false);
 usleep(80000);assert(held()>0);p176_end(D());assert(!p176.held);   /* the next device */
 for(unsigned i=1;i<=atomic_load(&made);i++)assert(atomic_load(&state[i])>=2);
 puts("P176 PASS");return 0;}
