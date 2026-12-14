/* P41 (118.40.55): deferred destruction of small image resources (opt-in,
 * MC7_DEFER_DESTROY=1). The host destroys the images, views and texel buffer
 * views it made for FC 27's buffer textures (crowd positions, textures and
 * colours are read through them) one fence too early when it evicts or
 * resets them: the command buffer being recorded still reads them
 * (MaliPeanutGPT's M5D "tbuf lifetime" fix: fence + 1). Here every
 * vkDestroyBufferView / vkDestroyImageView / vkDestroyImage, and the
 * vkFreeMemory of a small never mapped allocation, is held back by
 * MC7_DEFER_SUBMITS queue submits (default 12) and then made. */
#include <stdlib.h>
#include <string.h>
struct mc7_df_item { int kind; VkDevice dev; uint64_t h; uint64_t stamp; };
struct mc7_df_mem { VkDeviceMemory m; uint64_t size; int mapped; struct mc7_df_mem *next; };
static pthread_mutex_t mc7_df_mu=PTHREAD_MUTEX_INITIALIZER;
static struct mc7_df_item *mc7_df_q;static size_t mc7_df_n,mc7_df_cap,mc7_df_head;
static atomic_uint_fast64_t mc7_df_compacts,mc7_df_released,mc7_df_enqueue_oom;
static struct mc7_df_mem *mc7_df_mem[2048];
static uint64_t mc7_df_stamp;
static atomic_int mc7_df_state=-1;
static int mc7_df_hold=16;
static PFN_vkDestroyBufferView mc7_df_bv_n;
static PFN_vkDestroyImageView mc7_df_iv_n;
static PFN_vkDestroyImage mc7_df_im_n;
static PFN_vkFreeMemory mc7_df_fr_n;
static PFN_vkAllocateMemory mc7_df_al_n;
static PFN_vkMapMemory mc7_df_mp_n;
static VkResult (VKAPI_PTR *mc7_df_mp2_n)(VkDevice,const void *,void **);
static PFN_vkQueueSubmit mc7_df_sub_n;
static VkResult (VKAPI_PTR *mc7_df_sub2_n)(VkQueue,uint32_t,const void *,VkFence);
struct mc7_df_mapinfo { VkStructureType sType; const void *pNext; VkFlags flags; VkDeviceMemory memory; };
static int mc7_df_on(void){
    /* 118.40.81: on by default for FC 27 (its crowd and the people around
     * the pitch flicker; this helped in the 118.40.55 test). Defer decision
     * until DM_TEMP exists so Readiness Check cannot lock state to 0. */
    int s=atomic_load(&mc7_df_state);
    if(s>=0)return s;
    const char *e=getenv("MC7_DEFER_DESTROY");
    if(!e&&!getenv("DM_TEMP"))return 0;
    s=e?strcmp(e,"0")!=0:(nx_compat_mode()&&p1_title("/0100C49025D3E000"));
    const char *h=getenv("MC7_DEFER_SUBMITS");if(h&&atoi(h)>0)mc7_df_hold=atoi(h);
    atomic_store(&mc7_df_state,s);
    if(s)LOGI("P41 deferred destroy of small image resources: on, held %d submits (MC7_DEFER_DESTROY=0/1)",mc7_df_hold);
    return s;
}
static unsigned mc7_df_key(VkDeviceMemory m){return (unsigned)(((uintptr_t)m^((uintptr_t)m>>11))&2047u);}
static void mc7_df_push(int kind,VkDevice dev,uint64_t h){
    pthread_mutex_lock(&mc7_df_mu);
    /* Amortized FIFO: compact only when the tail is full and at
     * least half the capacity has been consumed. Otherwise grow.
     * Preserve the old release order and hold; never release early. */
    if(mc7_df_head==mc7_df_n)mc7_df_head=mc7_df_n=0;
    if(mc7_df_n==mc7_df_cap){
        if(mc7_df_head&&mc7_df_head>=mc7_df_cap/2){
            size_t live=mc7_df_n-mc7_df_head;
            memmove(mc7_df_q,mc7_df_q+mc7_df_head,live*sizeof(*mc7_df_q));
            mc7_df_n=live;mc7_df_head=0;
            atomic_fetch_add_explicit(&mc7_df_compacts,1,memory_order_relaxed);
        }else{
            size_t c=mc7_df_cap?mc7_df_cap*2:1024;
            struct mc7_df_item *p=(c>mc7_df_cap&&c<=SIZE_MAX/sizeof(*p))?realloc(mc7_df_q,c*sizeof(*p)):NULL;
            if(!p){
                uint64_t n=atomic_fetch_add_explicit(&mc7_df_enqueue_oom,1,memory_order_relaxed)+1;
                if(n==1||!(n&1023u))LOGI("P41 deferred destroy queue OOM: retained resources=%llu (no early free)",(unsigned long long)n);
                pthread_mutex_unlock(&mc7_df_mu);return;
            }
            mc7_df_q=p;mc7_df_cap=c;
        }
    }
    mc7_df_q[mc7_df_n++]=(struct mc7_df_item){kind,dev,h,mc7_df_stamp};
    pthread_mutex_unlock(&mc7_df_mu);
}
static void mc7_df_flush(void){
    for(;;){
        struct mc7_df_item it;int have=0;
        pthread_mutex_lock(&mc7_df_mu);
        /* oldest first: the queue is in stamp order */
        if(mc7_df_head<mc7_df_n&&mc7_df_stamp-mc7_df_q[mc7_df_head].stamp>=(uint64_t)mc7_df_hold){
            it=mc7_df_q[mc7_df_head++];have=1;
            if(mc7_df_head==mc7_df_n)mc7_df_head=mc7_df_n=0;
        }
        pthread_mutex_unlock(&mc7_df_mu);
        if(!have)return;
        uint64_t released=atomic_fetch_add_explicit(&mc7_df_released,1,memory_order_relaxed)+1;
        if(released==1||!(released&4095u))LOGI("P41 deferred FIFO released=%llu compactions=%llu",(unsigned long long)released,(unsigned long long)atomic_load(&mc7_df_compacts));
        switch(it.kind){
        case 0:if(mc7_df_bv_n)mc7_df_bv_n(it.dev,(VkBufferView)(uintptr_t)it.h,NULL);break;
        case 1:if(mc7_df_iv_n)mc7_df_iv_n(it.dev,(VkImageView)(uintptr_t)it.h,NULL);break;
        case 2:if(mc7_df_im_n)mc7_df_im_n(it.dev,(VkImage)(uintptr_t)it.h,NULL);break;
        default:if(mc7_df_fr_n)mc7_df_fr_n(it.dev,(VkDeviceMemory)(uintptr_t)it.h,NULL);break;
        }
    }
}
static void mc7_df_tick(void){
    pthread_mutex_lock(&mc7_df_mu);mc7_df_stamp++;pthread_mutex_unlock(&mc7_df_mu);
    mc7_df_flush();
}
static VKAPI_ATTR void VKAPI_CALL mc7_df_bv(VkDevice d,VkBufferView v,const VkAllocationCallbacks *a){
    if(!v)return;if(a){mc7_df_bv_n(d,v,a);return;}mc7_df_push(0,d,(uint64_t)(uintptr_t)v);
}
static VKAPI_ATTR void VKAPI_CALL mc7_df_iv(VkDevice d,VkImageView v,const VkAllocationCallbacks *a){
    if(!v)return;if(a){mc7_df_iv_n(d,v,a);return;}mc7_df_push(1,d,(uint64_t)(uintptr_t)v);
}
static VKAPI_ATTR void VKAPI_CALL mc7_df_im(VkDevice d,VkImage v,const VkAllocationCallbacks *a){
    if(!v)return;if(a){mc7_df_im_n(d,v,a);return;}mc7_df_push(2,d,(uint64_t)(uintptr_t)v);
}
static VKAPI_ATTR VkResult VKAPI_CALL mc7_df_al(VkDevice d,const VkMemoryAllocateInfo *ai,const VkAllocationCallbacks *a,VkDeviceMemory *out){
    VkResult r=mc7_df_al_n(d,ai,a,out);
    if(r==VK_SUCCESS&&out&&ai&&ai->allocationSize<=(8u<<20)){
        struct mc7_df_mem *e=malloc(sizeof(*e));
        if(e){e->m=*out;e->size=ai->allocationSize;e->mapped=0;unsigned k=mc7_df_key(*out);
            pthread_mutex_lock(&mc7_df_mu);e->next=mc7_df_mem[k];mc7_df_mem[k]=e;pthread_mutex_unlock(&mc7_df_mu);}
    }
    return r;
}
static void mc7_df_mark_mapped(VkDeviceMemory m){
    pthread_mutex_lock(&mc7_df_mu);
    for(struct mc7_df_mem *e=mc7_df_mem[mc7_df_key(m)];e;e=e->next)if(e->m==m){e->mapped=1;break;}
    pthread_mutex_unlock(&mc7_df_mu);
}
static VKAPI_ATTR VkResult VKAPI_CALL mc7_df_mp(VkDevice d,VkDeviceMemory m,VkDeviceSize o,VkDeviceSize s,VkMemoryMapFlags f,void **pp){
    mc7_df_mark_mapped(m);return mc7_df_mp_n(d,m,o,s,f,pp);
}
static VKAPI_ATTR VkResult VKAPI_CALL mc7_df_mp2(VkDevice d,const void *info,void **pp){
    if(info)mc7_df_mark_mapped(((const struct mc7_df_mapinfo *)info)->memory);
    return mc7_df_mp2_n(d,info,pp);
}
static VKAPI_ATTR void VKAPI_CALL mc7_df_fr(VkDevice d,VkDeviceMemory m,const VkAllocationCallbacks *a){
    if(!m)return;
    int defer=0;
    pthread_mutex_lock(&mc7_df_mu);
    struct mc7_df_mem **p=&mc7_df_mem[mc7_df_key(m)];while(*p&&(*p)->m!=m)p=&(*p)->next;
    if(*p){struct mc7_df_mem *e=*p;defer=!e->mapped&&!a;*p=e->next;free(e);}
    pthread_mutex_unlock(&mc7_df_mu);
    if(defer)mc7_df_push(3,d,(uint64_t)(uintptr_t)m);else mc7_df_fr_n(d,m,a);
}
static VKAPI_ATTR VkResult VKAPI_CALL mc7_df_sub(VkQueue q,uint32_t n,const VkSubmitInfo *si,VkFence f){
    VkResult r=mc7_df_sub_n(q,n,si,f);if(r==VK_SUCCESS)mc7_df_tick();return r;
}
static VKAPI_ATTR VkResult VKAPI_CALL mc7_df_sub2(VkQueue q,uint32_t n,const void *si,VkFence f){
    VkResult r=mc7_df_sub2_n(q,n,si,f);if(r==VK_SUCCESS)mc7_df_tick();return r;
}
static PFN_vkVoidFunction mc7_df_wrap(const char *name,PFN_vkVoidFunction f){
    if(!f||!name||!mc7_df_on())return f;
#define DF(n,nat,my) if(!strcmp(name,n)){nat=(__typeof__(nat))f;return (PFN_vkVoidFunction)my;}
    DF("vkDestroyBufferView",mc7_df_bv_n,mc7_df_bv)
    DF("vkDestroyImageView",mc7_df_iv_n,mc7_df_iv)
    DF("vkDestroyImage",mc7_df_im_n,mc7_df_im)
    DF("vkFreeMemory",mc7_df_fr_n,mc7_df_fr)
    DF("vkAllocateMemory",mc7_df_al_n,mc7_df_al)
    DF("vkMapMemory",mc7_df_mp_n,mc7_df_mp)
    DF("vkMapMemory2",mc7_df_mp2_n,mc7_df_mp2)
    DF("vkMapMemory2KHR",mc7_df_mp2_n,mc7_df_mp2)
    DF("vkQueueSubmit",mc7_df_sub_n,mc7_df_sub)
    DF("vkQueueSubmit2",mc7_df_sub2_n,mc7_df_sub2)
    DF("vkQueueSubmit2KHR",mc7_df_sub2_n,mc7_df_sub2)
#undef DF
    return f;
}
