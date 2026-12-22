/* SPDX-License-Identifier: GPL-3.0-or-later
 * R64 cache of the exact R63 optimizer output. All files app-private.
 * Fixed slot namespace, exact input comparison, bounded reads, atomic publish.
 * Not a security boundary against other code running under the same app UID. */
#pragma once
#include "mc7_fc157.h"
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
#define R64_CACHE_SLOTS 2048u
#define R64_CACHE_MAX_WORDS 16384u
#define R64_CACHE_TAG UINT64_C(0x4d43375236330001)
struct r64_cache_header {uint64_t tag,input_hash,output_hash;uint32_t in_words,out_words;};
static uint64_t r64_hash(const uint32_t *p,size_t n){
    uint64_t h=UINT64_C(14695981039346656037);
    for(size_t i=0;i<n;i++){h^=p[i];h*=UINT64_C(1099511628211);}
    return h;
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
/* A second bounded bank preserves colliding entries from the original
 * 2048-slot namespace. Existing R64 files are reused without migration. */
static void r105_slot2(char name[24],uint64_t hash){
    snprintf(name,24,"t%04x.bin",(unsigned)((hash>>32)&(R64_CACHE_SLOTS-1)));
}
/* R114: only allocate a third positive slot on two occupied banks.
 * Preserve all legacy filenames and exact-input verification. */
static void r114_slot3(char name[24],uint64_t hash){
    snprintf(name,24,"u%04x.bin",(unsigned)(((hash>>21)^(hash>>43))&1023u));
}
/* R108: negative entries no longer replace useful optimized modules.
 * Keep old banks readable; new negative entries use a separate bounded bank. */
static void r108_negative_slot(char name[24],uint64_t hash){
    snprintf(name,24,"n%04x.bin",(unsigned)((hash^(hash>>32))&(R64_CACHE_SLOTS-1)));
}
/* P12: adapt the Mesa disk_cache_has_key principle to existing MC7
 * filenames: a bounded advisory RAM index of occupied slots. Like Mesa,
 * a concurrent process inserting a new key can cause an extra cache miss,
 * never an incorrect shader hit. All successful reads still validate the
 * full input, output checksum, file type, ownership and size.
 * Initialize once for the process-lifetime shader directory. */
#include <dirent.h>
#define P12_INDEX_WORDS 112u
static uint64_t p12_index_bits[P12_INDEX_WORDS];
static int p12_index_dir=-1;
static uint64_t p12_index_skipped;
static int p12_slot_index(const char *name){
    if(!name||strlen(name)!=9||strcmp(name+5,".bin"))return -1;
    unsigned base,limit;
    switch(name[0]){
    case 's':base=0;limit=2048;break;
    case 't':base=2048;limit=2048;break;
    case 'u':base=4096;limit=1024;break;
    case 'n':base=5120;limit=2048;break;
    default:return -1;
    }
    unsigned v=0;
    for(unsigned i=1;i<=4;i++){
        unsigned c=(unsigned char)name[i];
        if(c>='0'&&c<='9')c-='0';
        else if(c>='a'&&c<='f')c=c-'a'+10;
        else return -1;
        v=(v<<4)|c;
    }
    return v<limit?(int)(base+v):-1;
}
static void p12_index_mark(int dir,const char *name){
    if(__atomic_load_n(&p12_index_dir,__ATOMIC_ACQUIRE)!=dir)return;
    int i=p12_slot_index(name);
    if(i>=0)__atomic_fetch_or(&p12_index_bits[(unsigned)i>>6],
        UINT64_C(1)<<((unsigned)i&63u),__ATOMIC_RELEASE);
}
static bool p12_index_possible(int dir,const char *name){
    if(__atomic_load_n(&p12_index_dir,__ATOMIC_ACQUIRE)!=dir)return true;
    int i=p12_slot_index(name);
    if(i<0)return true;
    bool present=(__atomic_load_n(&p12_index_bits[(unsigned)i>>6],__ATOMIC_ACQUIRE)&
        (UINT64_C(1)<<((unsigned)i&63u)))!=0;
    if(!present)__atomic_add_fetch(&p12_index_skipped,1,__ATOMIC_RELAXED);
    return present;
}
static bool p12_index_init(int dir){
    if(dir<0||__atomic_load_n(&p12_index_dir,__ATOMIC_ACQUIRE)>=0)return false;
    int scan=openat(dir,".",O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
    if(scan<0)return false;
    DIR *dp=fdopendir(scan);
    if(!dp){close(scan);return false;}
    uint64_t bits[P12_INDEX_WORDS]={0};
    unsigned count=0;
    bool ok=true;
    for(;;){
        errno=0;struct dirent *entry=readdir(dp);
        if(!entry){if(errno)ok=false;break;}
        if(++count>16384u){ok=false;break;}
        int i=p12_slot_index(entry->d_name);
        if(i>=0)bits[(unsigned)i>>6]|=UINT64_C(1)<<((unsigned)i&63u);
    }
    if(closedir(dp))ok=false;
    if(!ok)return false;
    memcpy(p12_index_bits,bits,sizeof(bits));
    __atomic_store_n(&p12_index_dir,dir,__ATOMIC_RELEASE);
    return true;
}
static int r105_cache_read_slot(int dir,const char *name,uint64_t h,
    const uint32_t *src,size_t n,uint32_t **out,size_t *on){
    if(!p12_index_possible(dir,name))return 0;
    int fd=openat(dir,name,O_RDONLY|O_NOFOLLOW|O_CLOEXEC|O_NONBLOCK);
    if(fd<0)return 0;
    struct stat st;struct r64_cache_header hdr;uint32_t *result=NULL;
    int hit=0;
    if(fstat(fd,&st)||!S_ISREG(st.st_mode)||st.st_uid!=getuid()||(st.st_mode&077)||
       !r64_io(fd,&hdr,sizeof(hdr),false)||hdr.tag!=R64_CACHE_TAG||
       hdr.input_hash!=h||hdr.in_words!=n||(hdr.out_words&&hdr.out_words<5)||hdr.out_words>=n||
       st.st_size!=(off_t)(sizeof(hdr)+(n+hdr.out_words)*4u))goto done;
    /* Check exact original bytes without an additional heap allocation. */
    uint32_t part[1024];
    for(size_t pos=0;pos<n;){
        size_t count=n-pos<1024?n-pos:1024;
        if(!r64_io(fd,part,count*4u,false)||memcmp(src+pos,part,count*4u))goto done;
        pos+=count;
    }
    /* Zero output marks a deterministic no-benefit result, not a failure. */
    if(!hdr.out_words){if(!hdr.output_hash)hit=2;goto done;}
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
    int hit=r105_cache_read_slot(dir,name,h,src,n,out,on);
    if(hit)return hit;
    r105_slot2(name,h);
    hit=r105_cache_read_slot(dir,name,h,src,n,out,on);
    if(hit)return hit;
    r114_slot3(name,h);
    hit=r105_cache_read_slot(dir,name,h,src,n,out,on);
    if(hit)return hit;
    r108_negative_slot(name,h);
    return r105_cache_read_slot(dir,name,h,src,n,out,on);
}
/* Only the replacement decision uses the header; reads still require
 * exact input, output checksum, owner and size checks. */
static bool r105_primary_collision(int dir,const char *name,uint64_t h){
    int fd=openat(dir,name,O_RDONLY|O_NOFOLLOW|O_CLOEXEC|O_NONBLOCK);
    if(fd<0)return false;
    struct stat st;struct r64_cache_header hdr;
    bool different=!fstat(fd,&st)&&S_ISREG(st.st_mode)&&st.st_uid==getuid()&&
        !(st.st_mode&077)&&r64_io(fd,&hdr,sizeof(hdr),false)&&
        hdr.tag==R64_CACHE_TAG&&hdr.input_hash!=h;
    close(fd);return different;
}
static bool r64_cache_put(int dir,const uint32_t *src,size_t n,const uint32_t *out,size_t on){
    if(dir<0||!src||n<256||n>R64_CACHE_MAX_WORDS||on>=n||
       (on&&(!out||on<5||out[0]!=0x07230203u)))return false;
    uint64_t h=r64_hash(src,n);char name[24],tmp[64];r64_slot(name,h);
    if(!on)r108_negative_slot(name,h);
    else if(r105_primary_collision(dir,name,h)){
        r105_slot2(name,h);
        if(r105_primary_collision(dir,name,h))r114_slot3(name,h);
    }
    /* One temporary file per thread/process; O_EXCL prevents aliasing. */
    static unsigned long serial;
    unsigned long seq=__atomic_add_fetch(&serial,1,__ATOMIC_RELAXED);
    snprintf(tmp,sizeof(tmp),".tmp-%ld-%lu",(long)getpid(),seq);
    int fd=openat(dir,tmp,O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0600);
    if(fd<0)return false;
    struct r64_cache_header hdr={R64_CACHE_TAG,h,on?r64_hash(out,on):0,(uint32_t)n,(uint32_t)on};
    bool ok=r64_io(fd,&hdr,sizeof(hdr),true)&&r64_io(fd,(void*)src,n*4u,true)&&(!on||r64_io(fd,(void*)out,on*4u,true));
    if(close(fd))ok=false;
    /* Mark before publishing: concurrent readers may miss a not-yet
     * published file but cannot permanently skip our new entry. */
    if(ok)p12_index_mark(dir,name);
    if(ok&&renameat(dir,tmp,dir,name))ok=false;
    if(!ok)unlinkat(dir,tmp,0);
    return ok;
}
static int r64_open_cache_mode(bool deep){
    char path[160];uid_t uid=getuid();
    snprintf(path,sizeof(path),"/data/user/%u/%s/cache",(unsigned)(uid/100000u),mc7_fc157_cache_owner());
    int parent=open(path,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
    if(parent<0)return -1;
    struct stat st;
    if(fstat(parent,&st)||st.st_uid!=uid){close(parent);return -1;}
    const char *cache_name=deep?"mc7-r63-spv-deep-v1":"mc7-r63-spv-v1";
    if(mkdirat(parent,cache_name,0700)&&errno!=EEXIST){close(parent);return -1;}
    int dir=openat(parent,cache_name,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
    close(parent);
    if(dir>=0&&(fstat(dir,&st)||st.st_uid!=uid||(st.st_mode&077))){close(dir);return -1;}
    return dir;
}

static inline int r64_open_cache(void){return r64_open_cache_mode(false);}

/* P9 hybrid: Mesa's pinned src/util/xxhash.h (BSD-2-Clause) supplies
 * the RAM lookup hash, as used by Mesa src/util/hash_table.c.
 * Disk hash and file format stay unchanged, preserving earlier caches.
 * Four-way set associative LRU: 128 entries, <16 MiB payload; exact key checks unchanged.
 * Full original input comparison is authoritative, never the hash. */
#include <pthread.h>
uint64_t mc7_mesa_hash(const uint32_t *src,size_t n);
#define R103_RAM_SLOTS 128u
#define MC7_RAM_WAYS 4u
#define MC7_RAM_SETS (R103_RAM_SLOTS/MC7_RAM_WAYS)
struct r103_ram_entry {
    uint64_t hash,stamp;
    size_t n,on;
    uint32_t *payload;
};
static pthread_mutex_t r103_ram_mu=PTHREAD_MUTEX_INITIALIZER;
static struct r103_ram_entry r103_ram[R103_RAM_SLOTS];
static uint64_t mc7_ram_clock;
/* P83: trim only CPU-owned optimized shader copies. Live Vulkan objects,
 * texture caches, in-flight memory and the on-disk namespace remain intact.
 * A pressure level halves/quarters the ways in each LRU set. */
static unsigned p83_ram_ways=MC7_RAM_WAYS; /* protected by r103_ram_mu */
static inline unsigned p83_pressure_level(unsigned available,unsigned previous){
    if(!available)return previous; /* meminfo unavailable */
    if(available<512u)return 2;
    if(available<768u)return previous==2?2:1;
    if(previous==2&&available<896u)return 2;
    if(available<1024u&&previous)return 1;
    return 0;
}
/* PSI/fault signals are advisory and only shrink private CPU copies.
 * Avoid interpreting normal file-backed shader startup as memory pressure. */
static inline unsigned p85_pressure_level(unsigned available,unsigned previous,double psi,double faults){
    unsigned level=p83_pressure_level(available,previous);
    if(available&&available<1536u){
        unsigned signal=(psi>=8.0||faults>=200.0)?2u:(psi>=3.0||faults>=50.0)?1u:0u;
        if(signal>level)level=signal;
    }
    return level;
}
static inline unsigned p83_trim_ram(unsigned level){
    const unsigned cap=level>=2?1u:level==1?2u:MC7_RAM_WAYS;
    unsigned removed=0;
    uint32_t *retired[R103_RAM_SLOTS];
    pthread_mutex_lock(&r103_ram_mu);
    if(cap<p83_ram_ways){
        for(unsigned base=0;base<R103_RAM_SLOTS;base+=MC7_RAM_WAYS){
            for(;;){
                unsigned live=0;struct r103_ram_entry *oldest=NULL;
                for(unsigned i=0;i<MC7_RAM_WAYS;i++){
                    struct r103_ram_entry *e=&r103_ram[base+i];
                    if(!e->payload)continue;
                    live++;if(!oldest||e->stamp<oldest->stamp)oldest=e;
                }
                if(live<=cap)break;
                retired[removed++]=oldest->payload;*oldest=(struct r103_ram_entry){0};
            }
        }
    }
    p83_ram_ways=cap;
    pthread_mutex_unlock(&r103_ram_mu);
    /* Readers take a copy under the lock. No payload pointer escapes. */
    for(unsigned i=0;i<removed;i++)free(retired[i]);
    return removed;
}
static inline unsigned mc7_ram_set(uint64_t h){
    return (unsigned)(h&(MC7_RAM_SETS-1))*MC7_RAM_WAYS;
}
static inline bool mc7_ram_equal(const struct r103_ram_entry *e,uint64_t h,const uint32_t *src,size_t n){
    return e->payload&&e->hash==h&&e->n==n&&!memcmp(e->payload,src,n*sizeof(*src));
}
/* Return 0 miss, 1 optimized output, 2 no-benefit result. */
static int r103_ram_get(const uint32_t *src,size_t n,uint32_t **out,size_t *on){
    *out=NULL;*on=0;
    if(!src||n<256||n>R64_CACHE_MAX_WORDS)return 0;
    uint64_t h=mc7_mesa_hash(src,n);
    unsigned base=mc7_ram_set(h);
    int hit=0;
    pthread_mutex_lock(&r103_ram_mu);
    for(unsigned i=0;i<MC7_RAM_WAYS;i++){
        struct r103_ram_entry *e=&r103_ram[base+i];
        if(!mc7_ram_equal(e,h,src,n))continue;
        e->stamp=++mc7_ram_clock;
        if(!e->on)hit=2;
        else {
            uint32_t *copy=malloc(e->on*4u);
            if(copy){memcpy(copy,e->payload+n,e->on*4u);*out=copy;*on=e->on;hit=1;}
        }
        break;
    }
    pthread_mutex_unlock(&r103_ram_mu);
    return hit;
}
static void r103_ram_put(const uint32_t *src,size_t n,const uint32_t *out,size_t on){
    if(!src||n<256||n>R64_CACHE_MAX_WORDS||
       (on&&(!out||on<5||on>=n||out[0]!=0x07230203u)))return;
    uint32_t *p=malloc((n+on)*4u);
    if(!p)return;
    memcpy(p,src,n*4u);
    if(on)memcpy(p+n,out,on*4u);
    uint64_t h=mc7_mesa_hash(src,n);
    unsigned base=mc7_ram_set(h);
    pthread_mutex_lock(&r103_ram_mu);
    /* Explicit priority: exact match, first unused way, oldest live way.
     * Never let an empty way participate in LRU comparisons. */
    struct r103_ram_entry *match=NULL,*empty=NULL,*oldest=NULL;
    unsigned live=0;
    for(unsigned i=0;i<MC7_RAM_WAYS;i++){
        struct r103_ram_entry *e=&r103_ram[base+i];
        if(mc7_ram_equal(e,h,src,n)){match=e;break;}
        if(!e->payload){if(!empty)empty=e;continue;}
        live++;
        if(!oldest||e->stamp<oldest->stamp)oldest=e;
    }
    struct r103_ram_entry *victim=match?match:(empty&&live<p83_ram_ways)?empty:oldest;
    /* Never replace a validated positive entry with a negative one. */
    if(!on&&match&&match->on){
        match->stamp=++mc7_ram_clock;
        pthread_mutex_unlock(&r103_ram_mu);free(p);return;
    }
    uint32_t *old=victim->payload;
    *victim=(struct r103_ram_entry){.hash=h,.stamp=++mc7_ram_clock,.n=n,.on=on,.payload=p};
    pthread_mutex_unlock(&r103_ram_mu);
    free(old);
}
