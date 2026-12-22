/* SPDX-License-Identifier: GPL-3.0-or-later
 * P76: bounded, driver-private Vulkan pipeline cache. DXML-inspired
 * policy (independent implementation). Never substitutes a caller cache,
 * modifies a pipeline, or substitutes a failed/late draw.
 */
#pragma once
#include <vulkan/vulkan.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/resource.h>
#include <fcntl.h>
#include <errno.h>
#include <time.h>
#include "mc7_cv14_pipeline_cache.h"
#define P76_MAX_BYTES (16u*1024u*1024u)
#define P76_MAGIC UINT64_C(0x4d43375037360001)
struct p76_header { uint64_t magic,hash; uint32_t driver,bytes; };
_Static_assert(sizeof(struct p76_header)==24,"cache file ABI");
static uint64_t p76_hash(const void *p,size_t n){
    const unsigned char *b=p;uint64_t h=UINT64_C(14695981039346656037);
    while(n--){h^=*b++;h*=UINT64_C(1099511628211);}return h;
}
static bool p76_io(int fd,void *p,size_t n,bool write_it){
    unsigned char *b=p;
    while(n){ssize_t k=write_it?write(fd,b,n):read(fd,b,n);
        if(k<0&&errno==EINTR)continue;
        if(k<=0)return false;
        b+=k;n-=(size_t)k;}
    return true;
}
static void *p76_load(int dir,const VkPhysicalDeviceProperties *props,size_t *n){
    *n=0;if(dir<0)return NULL;
    int fd=openat(dir,"native.bin",O_RDONLY|O_NOFOLLOW|O_CLOEXEC|O_NONBLOCK);
    if(fd<0)return NULL;
    struct p76_header h;struct stat st;void *data=NULL;
    if(fstat(fd,&st)||!S_ISREG(st.st_mode)||st.st_uid!=getuid()||(st.st_mode&077)||
       !p76_io(fd,&h,sizeof h,false)||h.magic!=P76_MAGIC||h.driver!=props->driverVersion||
       h.bytes<32||h.bytes>P76_MAX_BYTES||st.st_size!=(off_t)(sizeof h+h.bytes))goto end;
    data=malloc(h.bytes);
    if(!data||!p76_io(fd,data,h.bytes,false)||p76_hash(data,h.bytes)!=h.hash||
       !cv14_cache_valid(data,h.bytes,props)){free(data);data=NULL;goto end;}
    *n=h.bytes;
end:
    close(fd);return data;
}
static bool p76_save(int dir,const VkPhysicalDeviceProperties *props,void *data,size_t n){
    if(dir<0||n>P76_MAX_BYTES||!cv14_cache_valid(data,n,props))return false;
    static atomic_uint counter;
    char tmp[64];int fd=-1;
    for(unsigned i=0;i<8;i++){
        snprintf(tmp,sizeof tmp,".native-%ld-%u.tmp",(long)getpid(),atomic_fetch_add(&counter,1));
        fd=openat(dir,tmp,O_CREAT|O_EXCL|O_WRONLY|O_NOFOLLOW|O_CLOEXEC,0600);
        if(fd>=0||errno!=EEXIST)break;
    }
    if(fd<0)return false;
    struct p76_header h={P76_MAGIC,p76_hash(data,n),props->driverVersion,(uint32_t)n};
    bool ok=p76_io(fd,&h,sizeof h,true)&&p76_io(fd,data,n,true);
    if(close(fd))ok=false;
    if(ok&&renameat(dir,tmp,dir,"native.bin"))ok=false;
    if(!ok)unlinkat(dir,tmp,0);
    return ok;
}
struct p76_cache {
    VkDevice dev;VkPhysicalDeviceProperties props;
    VkPipelineCache cache;
    PFN_vkGetPipelineCacheData data;
    PFN_vkDestroyPipelineCache destroy;
    _Atomic(PFN_vkCreateGraphicsPipelines) graphics;
    _Atomic(PFN_vkCreateComputePipelines) compute;
    pthread_rwlock_t access;
    pthread_mutex_t mu;
    pthread_cond_t wake;
    pthread_t worker;
    bool started,stop;
    atomic_bool saturated,pressure;
    atomic_uint_fast64_t built,contention,slow_calls;
    bool (*memory_ok)(void);
    uint64_t saved; /* worker-owned until joined */
    uint64_t persisted_hash;
    size_t persisted_bytes;
    bool persisted;
    size_t loaded;
    int dir;
};
/* A failed lock never waits behind I/O or cache serialization. Native
 * compiler calls with the original NULL cache remain a valid fallback. */
/* Binary-import and compile-required probes must retain the caller's
 * NULL cache semantics. Flags2 are conservatively left to the host. */
static bool p76_cacheable(VkPipelineCreateFlags flags,const void *chain){
    if(flags&VK_PIPELINE_CREATE_FAIL_ON_PIPELINE_COMPILE_REQUIRED_BIT)return false;
    const VkBaseInStructure *p=chain;
    for(unsigned i=0;p&&i<64;i++,p=p->pNext)
        if(p->sType==VK_STRUCTURE_TYPE_PIPELINE_BINARY_INFO_KHR||
           p->sType==VK_STRUCTURE_TYPE_PIPELINE_CREATE_FLAGS_2_CREATE_INFO_KHR)return false;
    return !p;
}
static VkPipelineCache p76_acquire(struct p76_cache *p,VkPipelineCache caller){
    if(caller||!p||atomic_load_explicit(&p->saturated,memory_order_relaxed)||
       atomic_load_explicit(&p->pressure,memory_order_relaxed))return caller;
    if(pthread_rwlock_tryrdlock(&p->access)){
        atomic_fetch_add_explicit(&p->contention,1,memory_order_relaxed);return caller;}
    return p->cache;
}
static void p76_release(struct p76_cache *p,VkPipelineCache selected,VkPipelineCache caller,VkResult result,uint32_t n){
    if(!p||caller||!selected)return;
    if(result==VK_SUCCESS)atomic_fetch_add_explicit(&p->built,n,memory_order_relaxed);
    pthread_rwlock_unlock(&p->access);
}
static bool p76_snapshot(struct p76_cache *p,bool final){
    if(!p||p->dir<0||!p->cache)return false;
    /* Sample once per worker tick, even with no new pipelines. Recovery
     * must re-enable cache use without waiting for a new pipeline. */
    bool pressure=p->memory_ok&&!p->memory_ok();
    atomic_store_explicit(&p->pressure,pressure,memory_order_relaxed);
    if(pressure||atomic_load_explicit(&p->saturated,memory_order_relaxed))return false;
    uint64_t built=atomic_load_explicit(&p->built,memory_order_relaxed);
    /* The previous 32-pipeline minimum could leave short game sessions
     * without a saved cache. One early snapshot after four creations,
     * then batch at least sixteen; final teardown still saves any delta. */
    const uint64_t minimum=p->saved?16u:4u;
    if(built<=p->saved||(!final&&built-p->saved<minimum))return false;
    if(final?pthread_rwlock_wrlock(&p->access):pthread_rwlock_trywrlock(&p->access))return false;
    void *data=NULL;size_t n=0;
    built=atomic_load_explicit(&p->built,memory_order_relaxed);
    VkResult r=p->data(p->dev,p->cache,&n,NULL);
    if(n>P76_MAX_BYTES)atomic_store_explicit(&p->saturated,true,memory_order_relaxed);
    if(r==VK_SUCCESS&&n>=32&&n<=P76_MAX_BYTES){
        size_t cap=n;data=malloc(cap);
        if(data){r=p->data(p->dev,p->cache,&n,data);
            if(r!=VK_SUCCESS||n>cap||!cv14_cache_valid(data,n,&p->props)){free(data);data=NULL;}}
    }
    pthread_rwlock_unlock(&p->access);
    /* Never hold the cache lock while hashing/writing. Reject truncated
     * VK_INCOMPLETE data, preserve last known complete file. */
    bool ok=false;
    if(data){
        uint64_t hash=p76_hash(data,n);
        if(p->persisted&&p->persisted_bytes==n&&p->persisted_hash==hash)ok=true;
        else if(p76_save(p->dir,&p->props,data,n)){
            ok=true;p->persisted=true;p->persisted_hash=hash;p->persisted_bytes=n;
#ifdef LOGI
            LOGI("P93 private pipeline cache checkpoint bytes=%zu, pipelines=%llu",n,(unsigned long long)built);
#endif
        }
        free(data);
    }
    if(ok)p->saved=built;
    return ok;
}
static void *p76_worker(void *arg){
    struct p76_cache *p=arg;
    /* Linux/Android nice is per thread; never change the host threads. */
    (void)setpriority(PRIO_PROCESS,0,10);
    pthread_mutex_lock(&p->mu);
    while(!p->stop){
        struct timespec until;clock_gettime(CLOCK_REALTIME,&until);
        until.tv_sec+=p->saved&&!atomic_load_explicit(&p->pressure,memory_order_relaxed)?20:5;
        int r=0;
        while(!p->stop&&r==0)r=pthread_cond_timedwait(&p->wake,&p->mu,&until);
        if(p->stop||r!=ETIMEDOUT)break;
        pthread_mutex_unlock(&p->mu);
        p76_snapshot(p,false);
        pthread_mutex_lock(&p->mu);
    }
    pthread_mutex_unlock(&p->mu);return NULL;
}
static struct p76_cache *p76_new(int dir,VkDevice dev,const VkPhysicalDeviceProperties *props,
    PFN_vkCreatePipelineCache create,PFN_vkGetPipelineCacheData get,PFN_vkDestroyPipelineCache destroy,
    bool (*memory_ok)(void)){
    if(dir<0)return NULL;
    if(!create||!get||!destroy){close(dir);return NULL;}
    struct p76_cache *p=calloc(1,sizeof *p);if(!p){close(dir);return NULL;}
    p->dir=dir;p->dev=dev;p->props=*props;p->data=get;p->destroy=destroy;p->memory_ok=memory_ok;
    atomic_init(&p->graphics,NULL);atomic_init(&p->compute,NULL);
    atomic_init(&p->saturated,false);atomic_init(&p->pressure,false);
    atomic_init(&p->built,0);atomic_init(&p->contention,0);atomic_init(&p->slow_calls,0);
    if(pthread_rwlock_init(&p->access,NULL))goto fail;
    if(pthread_mutex_init(&p->mu,NULL))goto fail_rw;
    if(pthread_cond_init(&p->wake,NULL))goto fail_mu;
    size_t n=0;void *data=p76_load(dir,props,&n);
    VkPipelineCacheCreateInfo ci={.sType=VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO,.initialDataSize=n,.pInitialData=data};
    VkResult r=create(dev,&ci,NULL,&p->cache);
    if(r==VK_SUCCESS){
        p->loaded=n;
        if(data&&n){p->persisted=true;p->persisted_hash=p76_hash(data,n);p->persisted_bytes=n;}
    }
    free(data);
    if(r!=VK_SUCCESS&&n&&r!=VK_ERROR_DEVICE_LOST&&r!=VK_ERROR_OUT_OF_DEVICE_MEMORY&&r!=VK_ERROR_OUT_OF_HOST_MEMORY){
        ci.initialDataSize=0;ci.pInitialData=NULL;p->cache=VK_NULL_HANDLE;
        r=create(dev,&ci,NULL,&p->cache);
    }
    if(r!=VK_SUCCESS||!p->cache)goto fail_cv;
    p->started=pthread_create(&p->worker,NULL,p76_worker,p)==0;
    return p;
fail_cv:pthread_cond_destroy(&p->wake);
fail_mu:pthread_mutex_destroy(&p->mu);
fail_rw:pthread_rwlock_destroy(&p->access);
fail:close(dir);free(p);return NULL;
}
static void p76_delete(struct p76_cache *p){
    if(!p)return;
    if(p->started){
        pthread_mutex_lock(&p->mu);p->stop=true;pthread_cond_signal(&p->wake);pthread_mutex_unlock(&p->mu);
        pthread_join(p->worker,NULL);
    }
    if(!atomic_load_explicit(&p->saturated,memory_order_relaxed))p76_snapshot(p,true);
    p->destroy(p->dev,p->cache,NULL);close(p->dir);
    pthread_cond_destroy(&p->wake);pthread_mutex_destroy(&p->mu);pthread_rwlock_destroy(&p->access);free(p);
}

