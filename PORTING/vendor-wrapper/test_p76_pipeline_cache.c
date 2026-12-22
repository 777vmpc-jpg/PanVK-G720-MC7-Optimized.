#define _GNU_SOURCE
/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include "mc7_p76_pipeline_cache.h"

static VkPhysicalDeviceProperties props;
static unsigned creates,destroys,queries;
static size_t initial_bytes;
static bool incomplete,oversize,reject_seed;
static unsigned samples;
static bool low;
static bool memory_ok(void){samples++;return !low;}
static unsigned char blob[96];

static VKAPI_ATTR VkResult VKAPI_CALL create_cache(VkDevice dev,const VkPipelineCacheCreateInfo *ci,
    const VkAllocationCallbacks *a,VkPipelineCache *out){
    (void)dev;(void)a;creates++;initial_bytes=ci->initialDataSize;
    if(initial_bytes){
        assert(initial_bytes==sizeof blob);
        assert(!memcmp(ci->pInitialData,blob,sizeof blob));
        if(reject_seed)return VK_ERROR_INITIALIZATION_FAILED;
    }
    *out=(VkPipelineCache)(uintptr_t)123;return VK_SUCCESS;
}
static VKAPI_ATTR VkResult VKAPI_CALL get_data(VkDevice dev,VkPipelineCache cache,size_t *n,void *out){
    (void)dev;assert(cache==(VkPipelineCache)(uintptr_t)123);queries++;
    if(!out){*n=oversize?P76_MAX_BYTES+1u:sizeof blob;return VK_SUCCESS;}
    assert(*n>=sizeof blob);memcpy(out,blob,sizeof blob);*n=sizeof blob;
    return incomplete?VK_INCOMPLETE:VK_SUCCESS;
}
static VKAPI_ATTR void VKAPI_CALL destroy_cache(VkDevice dev,VkPipelineCache cache,const VkAllocationCallbacks *a){
    (void)dev;(void)a;assert(cache==(VkPipelineCache)(uintptr_t)123);destroys++;
}
int main(void){
    char dirpath[]="/tmp/mc7-p76-XXXXXX";assert(mkdtemp(dirpath));
    int dir=open(dirpath,O_RDONLY|O_DIRECTORY|O_CLOEXEC);assert(dir>=0);
    props.vendorID=0x13b5;props.deviceID=0x720;props.driverVersion=0xc401000;
    memset(props.pipelineCacheUUID,42,VK_UUID_SIZE);
    uint32_t h[]={32,VK_PIPELINE_CACHE_HEADER_VERSION_ONE,props.vendorID,props.deviceID};
    memcpy(blob,h,sizeof h);memcpy(blob+16,props.pipelineCacheUUID,VK_UUID_SIZE);memset(blob+32,87,sizeof blob-32);
    size_t n=9;assert(!p76_load(dir,&props,&n)&&!n);
    assert(p76_save(dir,&props,blob,sizeof blob));
    void *data=p76_load(dir,&props,&n);assert(data&&n==sizeof blob&&!memcmp(data,blob,n));free(data);
    VkPhysicalDeviceProperties wrong=props;wrong.driverVersion++;
    assert(!p76_load(dir,&wrong,&n)&&!n);wrong=props;wrong.pipelineCacheUUID[0]++;
    assert(!p76_load(dir,&wrong,&n));wrong=props;wrong.deviceID++;
    assert(!p76_load(dir,&wrong,&n));
    int fd=openat(dir,"native.bin",O_RDWR|O_CLOEXEC);assert(fd>=0);
    unsigned char bad=0;assert(pwrite(fd,&bad,1,sizeof(struct p76_header)+32)==1);close(fd);
    assert(!p76_load(dir,&props,&n));
    assert(p76_save(dir,&props,blob,sizeof blob));
    assert(fchmodat(dir,"native.bin",0644,0)==0);assert(!p76_load(dir,&props,&n));
    assert(p76_save(dir,&props,blob,sizeof blob));
    assert(unlinkat(dir,"native.bin",0)==0);
    assert(symlinkat("/dev/zero",dir,"native.bin")==0);
    assert(!p76_load(dir,&props,&n));assert(unlinkat(dir,"native.bin",0)==0);
    assert(p76_save(dir,&props,blob,sizeof blob));
    VkPipelineCache external=(VkPipelineCache)(uintptr_t)789;
    assert(p76_acquire(NULL,external)==external&&p76_acquire(NULL,VK_NULL_HANDLE)==VK_NULL_HANDLE);
    assert(p76_cacheable(0,NULL));
    assert(!p76_cacheable(VK_PIPELINE_CREATE_FAIL_ON_PIPELINE_COMPILE_REQUIRED_BIT,NULL));
    VkBaseInStructure binary={.sType=VK_STRUCTURE_TYPE_PIPELINE_BINARY_INFO_KHR};
    assert(!p76_cacheable(0,&binary));
    VkBaseInStructure flags={.sType=VK_STRUCTURE_TYPE_PIPELINE_CREATE_FLAGS_2_CREATE_INFO_KHR};
    assert(!p76_cacheable(0,&flags));
    VkBaseInStructure normal={.sType=VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
    assert(p76_cacheable(0,&normal));
    normal.pNext=&binary;assert(!p76_cacheable(0,&normal));
    struct p76_cache *p=p76_new(dup(dir),VK_NULL_HANDLE,&props,create_cache,get_data,destroy_cache,memory_ok);
    assert(p&&creates==1&&p->loaded==sizeof blob);
    assert(p76_acquire(p,external)==external);
    p76_release(p,external,external,VK_SUCCESS,99);assert(!atomic_load(&p->built));
    assert(!pthread_rwlock_wrlock(&p->access));
    assert(p76_acquire(p,VK_NULL_HANDLE)==VK_NULL_HANDLE);
    pthread_rwlock_unlock(&p->access);assert(atomic_load(&p->contention)==1);
    low=true;assert(!p76_snapshot(p,false)&&samples==1&&atomic_load(&p->pressure));
    assert(p76_acquire(p,VK_NULL_HANDLE)==VK_NULL_HANDLE);
    low=false;assert(!p76_snapshot(p,false)&&samples==2&&!atomic_load(&p->pressure));
    VkPipelineCache c=p76_acquire(p,VK_NULL_HANDLE);assert(c==p->cache);
    p76_release(p,c,VK_NULL_HANDLE,VK_PIPELINE_COMPILE_REQUIRED,99);assert(!atomic_load(&p->built));
    c=p76_acquire(p,VK_NULL_HANDLE);p76_release(p,c,VK_NULL_HANDLE,VK_SUCCESS,4);
    assert(atomic_load(&p->built)==4);
    incomplete=true;assert(!p76_snapshot(p,false));assert(!p->saved);
    incomplete=false;assert(p76_snapshot(p,false));assert(p->saved==4&&samples==4);
    assert(!p76_snapshot(p,false));
    c=p76_acquire(p,VK_NULL_HANDLE);p76_release(p,c,VK_NULL_HANDLE,VK_SUCCESS,16);
    oversize=true;assert(!p76_snapshot(p,false));assert(atomic_load(&p->saturated));
    assert(p76_acquire(p,VK_NULL_HANDLE)==VK_NULL_HANDLE);
    oversize=false;p76_delete(p);assert(destroys==1);
    data=p76_load(dir,&props,&n);assert(data&&n==sizeof blob);free(data);
    reject_seed=true;p=p76_new(dup(dir),VK_NULL_HANDLE,&props,create_cache,get_data,destroy_cache,NULL);
    assert(p&&creates==3&&!initial_bytes&&!p->loaded);
    p76_delete(p);assert(destroys==2&&queries>=5);
    unlinkat(dir,"native.bin",0);close(dir);assert(!rmdir(dirpath));
    puts("PASS P93/P76: private binary cache, driver identity, corrupt/symlink/mode guards, cache rejection, caller cache and lock fallback, oversize and teardown");
}

