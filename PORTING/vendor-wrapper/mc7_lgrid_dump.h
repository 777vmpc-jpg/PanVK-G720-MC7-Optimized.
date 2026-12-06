/* SPDX-License-Identifier: GPL-3.0-or-later
 * P41 (118.40.74): Hogwarts light grid snapshot (diagnostic). The grid is
 * two R32_UINT buffer textures in placed guest memory: a count word per
 * cell (list A << 22 | list B << 13 | list C << 7 | list D) and K slots per
 * cell (K = data range / count range), each slot one index of every list
 * ORed in. Every 15 s (118.40.75: every 20 s all session) the newest pair is read through the placed
 * mapping the bridge made (tracked_memory alias), summarized in the log
 * (cells, lights per cell, cells at the cap, slots past a count that hold
 * bits) and written to Download/MC7/lgrid_<n>_{count,data}.bin (118.40.75:
 * <n> is a file slot 1..20 reused in turn, so the files are the last 20).
 * MC7_LGRID_DUMP=1 on (118.40.77: opt-in; was on for Hogwarts). */
#pragma once
#include <time.h>
enum { MC7_LG_BN=8192, MC7_LG_VN=16 };
static struct { VkBuffer b; VkDeviceMemory m; VkDeviceSize off; } mc7_lg_binds[MC7_LG_BN];
static struct { VkBuffer b; VkDeviceSize off,range; uint64_t seq; } mc7_lg_views[MC7_LG_VN];
static unsigned mc7_lg_nv;static uint64_t mc7_lg_seq;
static pthread_mutex_t mc7_lg_mu=PTHREAD_MUTEX_INITIALIZER;
static atomic_uint mc7_lg_dumps;
static void mc7_ld_dump(VkDevice dev,unsigned n);
static int mc7_lg_on(void){
    static atomic_int on=-1;int v=atomic_load(&on);
    if(v>=0)return v;
    if(!nx_compat_mode())return 0;
    const char *e=getenv("MC7_LGRID_DUMP"),*b=getenv("DM_BUILD_COMMIT");
    if(!e&&!b&&!getenv("DM_TEMP"))return 0;
    v=e&&strcmp(e,"0")!=0;(void)b;   /* 118.40.77: opt-in, the grid is right since 118.40.76 */
    atomic_store(&on,v);
    LOGI("P41 light grid snapshots: %s (MC7_LGRID_DUMP=0/1)",v?"on":"off");
    return v;
}
static unsigned mc7_lg_slot(VkBuffer b){
    uint64_t h=(uint64_t)(uintptr_t)b;h^=h>>31;h*=0x9e3779b97f4a7c15ull;return (unsigned)(h>>40)&(MC7_LG_BN-1);
}
static void mc7_lg_bound(VkBuffer b,VkDeviceMemory m,VkDeviceSize off){
    if(!b||!mc7_lg_on())return;
    pthread_mutex_lock(&mc7_lg_mu);
    unsigned s=mc7_lg_slot(b);
    for(unsigned i=0;i<MC7_LG_BN;i++,s=(s+1)&(MC7_LG_BN-1))
        if(!mc7_lg_binds[s].b||mc7_lg_binds[s].b==b){mc7_lg_binds[s].b=b;mc7_lg_binds[s].m=m;mc7_lg_binds[s].off=off;break;}
    pthread_mutex_unlock(&mc7_lg_mu);
}
static bool mc7_lg_find(VkBuffer b,VkDeviceMemory *m,VkDeviceSize *off){
    bool ok=false;pthread_mutex_lock(&mc7_lg_mu);
    unsigned s=mc7_lg_slot(b);
    for(unsigned i=0;i<MC7_LG_BN;i++,s=(s+1)&(MC7_LG_BN-1)){
        if(!mc7_lg_binds[s].b)break;
        if(mc7_lg_binds[s].b==b){*m=mc7_lg_binds[s].m;*off=mc7_lg_binds[s].off;ok=true;break;}
    }
    pthread_mutex_unlock(&mc7_lg_mu);return ok;
}
static VKAPI_ATTR VkResult VKAPI_CALL mc7_lg_bind1(VkDevice dev,VkBuffer b,VkDeviceMemory m,VkDeviceSize off){
    PFN_vkBindBufferMemory fn=(PFN_vkBindBufferMemory)r56_cached_proc(dev,"vkBindBufferMemory");
    if(!fn)return VK_ERROR_INITIALIZATION_FAILED;
    VkResult r=fn(dev,b,m,off);if(r==VK_SUCCESS)mc7_lg_bound(b,m,off);return r;
}
static VKAPI_ATTR VkResult VKAPI_CALL mc7_lg_bind2(VkDevice dev,uint32_t n,const VkBindBufferMemoryInfo *bi){
    PFN_vkBindBufferMemory2 fn=(PFN_vkBindBufferMemory2)r56_cached_proc(dev,"vkBindBufferMemory2");
    if(!fn)fn=(PFN_vkBindBufferMemory2)r56_cached_proc(dev,"vkBindBufferMemory2KHR");
    if(!fn)return VK_ERROR_INITIALIZATION_FAILED;
    VkResult r=fn(dev,n,bi);
    if(r==VK_SUCCESS)for(uint32_t i=0;i<n;i++)mc7_lg_bound(bi[i].buffer,bi[i].memory,bi[i].memoryOffset);
    return r;
}
/* From vkCreateBufferView: R32_UINT views of at least 4 KiB. */
static void mc7_lg_view(const VkBufferViewCreateInfo *ci){
    if(!ci||ci->format!=VK_FORMAT_R32_UINT||ci->range<4096||ci->range==VK_WHOLE_SIZE||!mc7_lg_on())return;
    pthread_mutex_lock(&mc7_lg_mu);
    unsigned i=0;
    for(;i<MC7_LG_VN;i++)if(mc7_lg_views[i].b==ci->buffer&&mc7_lg_views[i].off==ci->offset&&mc7_lg_views[i].range==ci->range)break;
    if(i==MC7_LG_VN)i=mc7_lg_nv++%MC7_LG_VN;
    mc7_lg_views[i].b=ci->buffer;mc7_lg_views[i].off=ci->offset;mc7_lg_views[i].range=ci->range;mc7_lg_views[i].seq=++mc7_lg_seq;
    pthread_mutex_unlock(&mc7_lg_mu);
}
static const uint8_t *mc7_lg_ptr(VkDevice dev,VkBuffer b,VkDeviceSize voff,VkDeviceSize range){
    VkDeviceMemory m;VkDeviceSize boff;
    if(!mc7_lg_find(b,&m,&boff))return NULL;
    struct tracked_memory *t=lookup_memory(dev,m);
    if(!t||!t->alias||boff+voff+range>t->alias_size)return NULL;
    return (const uint8_t *)t->alias+boff+voff;
}
static void mc7_lg_write(const char *name,const void *p,size_t n){
    char path[200];snprintf(path,sizeof(path),MC7_IO_DIR "/%s",name);
    mkdir(MC7_IO_DIR,0775);
    int fd=open(path,O_WRONLY|O_CREAT|O_TRUNC|O_CLOEXEC,0664);if(fd<0)return;
    ssize_t w=write(fd,p,n);(void)w;close(fd);
}
static void mc7_lg_tick(VkDevice dev){
    static atomic_uint calls;static _Atomic int64_t next_ms;
    if((atomic_fetch_add_explicit(&calls,1,memory_order_relaxed)&255u)||!mc7_lg_on())return;
    struct timespec ts;clock_gettime(CLOCK_MONOTONIC,&ts);int64_t now=(int64_t)ts.tv_sec*1000+ts.tv_nsec/1000000;
    int64_t due=atomic_load(&next_ms);
    if(!due){atomic_store(&next_ms,now+20000);return;}
    if(now<due)return;
    atomic_store(&next_ms,now+20000);
    /* the newest pair: a count view of range R and a data view of k*R */
    VkBuffer cb=VK_NULL_HANDLE,db=VK_NULL_HANDLE;VkDeviceSize co=0,cr=0,dof=0,dr=0;uint64_t best=0;
    pthread_mutex_lock(&mc7_lg_mu);
    for(unsigned i=0;i<MC7_LG_VN;i++)for(unsigned j=0;j<MC7_LG_VN;j++){
        if(!mc7_lg_views[i].b||!mc7_lg_views[j].b||i==j)continue;
        VkDeviceSize r=mc7_lg_views[i].range,q=mc7_lg_views[j].range;
        if(q<=r||q%r||q/r>64)continue;
        uint64_t s=mc7_lg_views[i].seq<mc7_lg_views[j].seq?mc7_lg_views[i].seq:mc7_lg_views[j].seq;
        if(s>best){best=s;cb=mc7_lg_views[i].b;co=mc7_lg_views[i].off;cr=r;db=mc7_lg_views[j].b;dof=mc7_lg_views[j].off;dr=q;}
    }
    pthread_mutex_unlock(&mc7_lg_mu);
    if(!cb){LOGI("P41 light grid snapshot: no count/data pair of R32_UINT views yet");return;}
    const uint8_t *cp=mc7_lg_ptr(dev,cb,co,cr),*dp=mc7_lg_ptr(dev,db,dof,dr);
    if(!cp||!dp){LOGI("P41 light grid snapshot: views (%llu, %llu bytes) not in a placed mapping",(unsigned long long)cr,(unsigned long long)dr);return;}
    uint32_t *c=malloc(cr),*d=malloc(dr);
    if(!c||!d){free(c);free(d);return;}
    memcpy(c,cp,cr);memcpy(d,dp,dr);
    unsigned n=atomic_fetch_add(&mc7_lg_dumps,1)+1,slot=(n-1)%20+1;
    uint32_t cells=(uint32_t)(cr/4),k=(uint32_t)(dr/cr);
    static const int sh[4]={22,13,7,0},bits[4]={10,9,6,7};
    char line[900];int L=snprintf(line,sizeof(line),"P41 light grid snapshot %u (files %u): %u cells, %u slots a cell;",n,slot,cells,k);
    uint64_t stale=0,beyond=0;uint32_t maxidx[4]={0};
    for(int li=0;li<4;li++){
        uint32_t nz=0,mx=0,cap=0,over=0,h[5]={0};
        for(uint32_t ci=0;ci<cells;ci++){
            uint32_t v=(c[ci]>>sh[li])&((1u<<bits[li])-1u);
            if(v){nz++;if(v>mx)mx=v;}
            if(v==k)cap++;if(v>k)over++;
            h[v==0?0:v<4?1:v<8?2:v<16?3:4]++;
        }
        if(L<0||L>=(int)sizeof(line)-1)break;
        L+=snprintf(line+L,sizeof(line)-L," list %c: %u cells lit, max %u, at cap %u, over cap %u (0|1-3|4-7|8-15|16+ = %u|%u|%u|%u|%u);",
            'A'+li,nz,mx,cap,over,h[0],h[1],h[2],h[3],h[4]);
    }
    for(uint32_t ci=0;ci<cells;ci++){
        uint32_t cnt[4];for(int li=0;li<4;li++)cnt[li]=(c[ci]>>sh[li])&((1u<<bits[li])-1u);
        for(uint32_t s=0;s<k;s++){
            uint32_t w=d[(uint64_t)ci*k+s];
            for(int li=0;li<4;li++){
                uint32_t f=(w>>sh[li])&((1u<<bits[li])-1u);
                if(s>=cnt[li]){if(f)stale++;}
                else if(f>maxidx[li])maxidx[li]=f;
            }
            if(s>=cnt[0]&&s>=cnt[1]&&s>=cnt[2]&&s>=cnt[3]&&w)beyond++;
        }
    }
    LOGI("%s",line);
    LOGI("P41 light grid snapshot %u: highest index A %u B %u C %u D %u; slots past their count holding bits %llu (words wholly past every count %llu)",
        n,maxidx[0],maxidx[1],maxidx[2],maxidx[3],(unsigned long long)stale,(unsigned long long)beyond);
    /* 118.40.76: cells with lights in list A whose used slots are all zero,
     * below and past element 65535 (the driver dropped atomics past it) */
    {   uint32_t lit[2]={0},empty[2]={0};
        for(uint32_t ci=0;ci<cells;ci++){
            uint32_t a=(c[ci]>>22)&1023u;if(!a)continue;
            int hi=(uint64_t)ci*k>=65536u;lit[hi]++;
            bool allz=true;for(uint32_t s=0;s<a&&s<k;s++)if(d[(uint64_t)ci*k+s]>>22){allz=false;break;}
            if(allz)empty[hi]++;
        }
        LOGI("P41 light grid snapshot %u: cells with lights whose slots are all zero: %u of %u below element 65536, %u of %u past it",
            n,empty[0],lit[0],empty[1],lit[1]);
    }
    char name[64];
    snprintf(name,sizeof(name),"lgrid_%u_count.bin",slot);mc7_lg_write(name,c,cr);
    snprintf(name,sizeof(name),"lgrid_%u_data.bin",slot);mc7_lg_write(name,d,dr);
    free(c);free(d);
    mc7_ld_dump(dev,slot);
}
