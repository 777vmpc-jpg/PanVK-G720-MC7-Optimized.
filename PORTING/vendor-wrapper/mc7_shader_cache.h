/* SPDX-License-Identifier: GPL-3.0-or-later
 * R64 cache of the exact R63 optimizer output. All files app-private.
 * Fixed slot namespace, exact input comparison, bounded reads, atomic publish.
 * Not a security boundary against other code running under the same app UID. */
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <errno.h>
#include <pthread.h>
#define R64_CACHE_SLOTS 4096u
#define R74_LEGACY_CACHE_SLOTS 2048u
#define R64_CACHE_MAX_WORDS 16384u
#define R64_CACHE_TAG UINT64_C(0x4d43375236330001)
struct r64_cache_header {uint64_t tag,input_hash,output_hash;uint32_t in_words,out_words;};
static uint64_t r64_hash(const uint32_t *p,size_t n){
    uint64_t h=UINT64_C(14695981039346656037);
    for(size_t i=0;i<n;i++){h^=p[i];h*=UINT64_C(1099511628211);}
    return h;
}
/* R89: bounded process-local cache of exact shader inputs for which the
 * optimizer returned no improvement. Never cache failures or substitute code.
 * Slots own their byte copies; same hash alone is not a hit. */
#define R89_NOOPT_SLOTS 32u
struct r89_noopt_entry { uint64_t hash; size_t n; bool strong; uint32_t *words; };
static struct r89_noopt_entry r89_noopt[R89_NOOPT_SLOTS];
static pthread_mutex_t r89_noopt_mu=PTHREAD_MUTEX_INITIALIZER;
static bool r89_noopt_get(const uint32_t *src,size_t n,bool strong){
    if(!src||n<256||n>R64_CACHE_MAX_WORDS)return false;
    uint64_t hash=r64_hash(src,n);
    pthread_mutex_lock(&r89_noopt_mu);
    const struct r89_noopt_entry *e=&r89_noopt[hash&(R89_NOOPT_SLOTS-1)];
    bool hit=e->words&&e->hash==hash&&e->n==n&&e->strong==strong&&!memcmp(e->words,src,n*4u);
    pthread_mutex_unlock(&r89_noopt_mu);
    return hit;
}
static void r89_noopt_put(const uint32_t *src,size_t n,bool strong){
    if(!src||n<256||n>R64_CACHE_MAX_WORDS)return;
    uint32_t *copy=malloc(n*4u);if(!copy)return;
    memcpy(copy,src,n*4u);
    uint64_t hash=r64_hash(src,n);
    pthread_mutex_lock(&r89_noopt_mu);
    struct r89_noopt_entry *e=&r89_noopt[hash&(R89_NOOPT_SLOTS-1)];
    free(e->words);
    *e=(struct r89_noopt_entry){.hash=hash,.n=n,.strong=strong,.words=copy};
    pthread_mutex_unlock(&r89_noopt_mu);
}
static bool r64_io(int fd,void *data,size_t n,bool wr){
    unsigned char *p=data;
    while(n){
        ssize_t k=wr?write(fd,p,n):read(fd,p,n);
        if(k<0&&errno==EINTR)continue;
        if(k<=0)return false;
        p+=k;n-=(size_t)k;
    }
    return true;
}
static void r64_slot(char name[24],uint64_t hash){
    snprintf(name,24,"s%04x.bin",(unsigned)(hash&(R64_CACHE_SLOTS-1)));
}
static int r74_cache_get_slot(int dir,const char *name,uint64_t h,const uint32_t *src,size_t n,uint32_t **out,size_t *on){
    int fd=openat(dir,name,O_RDONLY|O_NOFOLLOW|O_CLOEXEC|O_NONBLOCK);
    if(fd<0)return 0;
    struct stat st;struct r64_cache_header hdr;uint32_t *result=NULL;
    int hit=0;
    if(fstat(fd,&st)||!S_ISREG(st.st_mode)||st.st_uid!=getuid()||(st.st_mode&077)||
       !r64_io(fd,&hdr,sizeof(hdr),false)||hdr.tag!=R64_CACHE_TAG||
       hdr.input_hash!=h||hdr.in_words!=n||hdr.out_words<5||hdr.out_words>=n||
       st.st_size!=(off_t)(sizeof(hdr)+(n+hdr.out_words)*4u))goto done;
    /* Compare the exact input in bounded chunks; no full-size allocation. */
    uint32_t original[1024];
    for(size_t i=0;i<n;){
        size_t count=n-i<1024?n-i:1024;
        if(!r64_io(fd,original,count*4u,false)||memcmp(src+i,original,count*4u))goto done;
        i+=count;
    }
    result=malloc(hdr.out_words*4u);if(!result)goto done;
    if(!r64_io(fd,result,hdr.out_words*4u,false)||result[0]!=0x07230203u||
       r64_hash(result,hdr.out_words)!=hdr.output_hash)goto done;
    *out=result;*on=hdr.out_words;result=NULL;hit=1;
done:
    free(result);close(fd);return hit;
}
static int r64_cache_get(int dir,const uint32_t *src,size_t n,uint32_t **out,size_t *on){
    *out=NULL;*on=0;
    if(dir<0||!src||n<256||n>R64_CACHE_MAX_WORDS)return 0;
    uint64_t h=r64_hash(src,n);char name[24];r64_slot(name,h);
    if(r74_cache_get_slot(dir,name,h,src,n,out,on))return 1;
    /* Existing R63/R64 entries still work, with the same exact-input checks. */
    if(h&R74_LEGACY_CACHE_SLOTS){
        snprintf(name,sizeof(name),"s%04x.bin",(unsigned)(h&(R74_LEGACY_CACHE_SLOTS-1)));
        return r74_cache_get_slot(dir,name,h,src,n,out,on);
    }
    return 0;
}
static bool r64_cache_put(int dir,const uint32_t *src,size_t n,const uint32_t *out,size_t on){
    if(dir<0||!src||!out||n<256||n>R64_CACHE_MAX_WORDS||on<5||on>=n||out[0]!=0x07230203u)return false;
    uint64_t h=r64_hash(src,n);char name[24],tmp[64];r64_slot(name,h);
    /* One temporary file per thread/process; O_EXCL prevents aliasing. */
    static unsigned long serial;
    unsigned long seq=__atomic_add_fetch(&serial,1,__ATOMIC_RELAXED);
    snprintf(tmp,sizeof(tmp),".tmp-%ld-%lu",(long)getpid(),seq);
    int fd=openat(dir,tmp,O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0600);
    if(fd<0)return false;
    struct r64_cache_header hdr={R64_CACHE_TAG,h,r64_hash(out,on),(uint32_t)n,(uint32_t)on};
    bool ok=r64_io(fd,&hdr,sizeof(hdr),true)&&r64_io(fd,(void*)src,n*4u,true)&&r64_io(fd,(void*)out,on*4u,true);
    if(close(fd))ok=false;
    if(ok&&renameat(dir,tmp,dir,name))ok=false;
    if(!ok)unlinkat(dir,tmp,0);
    return ok;
}
static int r64_open_cache(bool strong){
    char path[160];uid_t uid=getuid();
    snprintf(path,sizeof(path),"/data/user/%u/dev.nxnative.android.peanuts/cache",(unsigned)(uid/100000u));
    int parent=open(path,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
    if(parent<0)return -1;
    struct stat st;
    if(fstat(parent,&st)||st.st_uid!=uid){close(parent);return -1;}
    const char *name=strong?"mc7-r78-spv-v1":"mc7-r63-spv-v1";
    if(mkdirat(parent,name,0700)&&errno!=EEXIST){close(parent);return -1;}
    int dir=openat(parent,name,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
    close(parent);
    if(dir>=0&&(fstat(dir,&st)||st.st_uid!=uid||(st.st_mode&077))){close(dir);return -1;}
    return dir;
}
