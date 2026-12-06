/* P41 (118.40.56): re-copy the buffer-texture images at every render pass
 * (opt-in, MC7_TBUF_REFRESH=1; a cause test, it costs frame rate). The host
 * copies a buffer texture's guest memory into its image once, at first use
 * in a frame; FC 27's crowd reads its positions, textures and colours through
 * such images, and anything written to that memory after the copy (a compute
 * pass the host does not see as a write) is read stale. Here every
 * vkCmdCopyBufferToImage that fills a 16384-texel-row image is remembered
 * (the last one per image), and all of them are made again before each
 * vkCmdBeginRendering, between two full barriers. */
#include <stdlib.h>
#include <string.h>
#define MC7_TR_MAX 384
struct mc7_tr_ent { VkBuffer buf; VkImage img; VkImageLayout layout; uint32_t n; VkBufferImageCopy r[2]; };
static struct mc7_tr_ent mc7_tr_tab[MC7_TR_MAX];
static unsigned mc7_tr_n;
static pthread_mutex_t mc7_tr_mu=PTHREAD_MUTEX_INITIALIZER;
static int mc7_tr_state=-1;
static PFN_vkCmdCopyBufferToImage mc7_tr_copy_n;
static PFN_vkCmdPipelineBarrier mc7_tr_bar_n;
static PFN_vkCmdBeginRendering mc7_tr_begin_n,mc7_tr_beginkhr_n;
static PFN_vkDestroyImage mc7_tr_dimg_n;
static PFN_vkDestroyBuffer mc7_tr_dbuf_n;
static atomic_ullong mc7_tr_replays;
static int mc7_tr_on(void){
    if(mc7_tr_state<0){const char *e=getenv("MC7_TBUF_REFRESH");mc7_tr_state=e&&strcmp(e,"0")!=0;
        if(mc7_tr_state)LOGI("P41 buffer-texture refresh at every render pass: on (MC7_TBUF_REFRESH=1)");}
    return mc7_tr_state;
}
static VKAPI_ATTR void VKAPI_CALL mc7_tr_copy(VkCommandBuffer cb,VkBuffer b,VkImage im,VkImageLayout l,uint32_t n,const VkBufferImageCopy *r){
    if(n>=1&&n<=2&&r&&(r[0].bufferRowLength==16384||r[0].imageExtent.width==16384)){
        pthread_mutex_lock(&mc7_tr_mu);
        unsigned k=0;for(;k<mc7_tr_n&&mc7_tr_tab[k].img!=im;k++){}
        if(k<MC7_TR_MAX){
            mc7_tr_tab[k].buf=b;mc7_tr_tab[k].img=im;mc7_tr_tab[k].layout=l;mc7_tr_tab[k].n=n;
            memcpy(mc7_tr_tab[k].r,r,n*sizeof(*r));
            if(k==mc7_tr_n)mc7_tr_n++;
        }
        pthread_mutex_unlock(&mc7_tr_mu);
    }
    mc7_tr_copy_n(cb,b,im,l,n,r);
}
static void mc7_tr_replay(VkCommandBuffer cb){
    if(!mc7_tr_copy_n||!mc7_tr_bar_n)return;
    struct mc7_tr_ent *snap=NULL;unsigned n=0;
    pthread_mutex_lock(&mc7_tr_mu);
    if(mc7_tr_n&&(snap=malloc(mc7_tr_n*sizeof(*snap)))){memcpy(snap,mc7_tr_tab,mc7_tr_n*sizeof(*snap));n=mc7_tr_n;}
    pthread_mutex_unlock(&mc7_tr_mu);
    if(!n)return;
    VkMemoryBarrier mb={VK_STRUCTURE_TYPE_MEMORY_BARRIER,NULL,VK_ACCESS_MEMORY_WRITE_BIT,VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT};
    mc7_tr_bar_n(cb,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,1,&mb,0,NULL,0,NULL);
    for(unsigned i=0;i<n;i++)mc7_tr_copy_n(cb,snap[i].buf,snap[i].img,snap[i].layout,snap[i].n,snap[i].r);
    mc7_tr_bar_n(cb,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,1,&mb,0,NULL,0,NULL);
    free(snap);
    unsigned long long k=atomic_fetch_add(&mc7_tr_replays,1)+1;
    if(k<=3||!(k&4095u))LOGI("P41 buffer-texture refresh: %llu render passes, %u images this time",k,n);
}
static VKAPI_ATTR void VKAPI_CALL mc7_tr_begin(VkCommandBuffer cb,const VkRenderingInfo *ri){
    mc7_tr_replay(cb);mc7_tr_begin_n(cb,ri);
}
static VKAPI_ATTR void VKAPI_CALL mc7_tr_beginkhr(VkCommandBuffer cb,const VkRenderingInfo *ri){
    mc7_tr_replay(cb);mc7_tr_beginkhr_n(cb,ri);
}
static VKAPI_ATTR void VKAPI_CALL mc7_tr_dimg(VkDevice d,VkImage im,const VkAllocationCallbacks *a){
    pthread_mutex_lock(&mc7_tr_mu);
    for(unsigned k=0;k<mc7_tr_n;k++)if(mc7_tr_tab[k].img==im){mc7_tr_tab[k]=mc7_tr_tab[--mc7_tr_n];break;}
    pthread_mutex_unlock(&mc7_tr_mu);
    mc7_tr_dimg_n(d,im,a);
}
static VKAPI_ATTR void VKAPI_CALL mc7_tr_dbuf(VkDevice d,VkBuffer b,const VkAllocationCallbacks *a){
    pthread_mutex_lock(&mc7_tr_mu);
    for(unsigned k=0;k<mc7_tr_n;){if(mc7_tr_tab[k].buf==b)mc7_tr_tab[k]=mc7_tr_tab[--mc7_tr_n];else k++;}
    pthread_mutex_unlock(&mc7_tr_mu);
    mc7_tr_dbuf_n(d,b,a);
}
static PFN_vkVoidFunction mc7_tr_wrap(const char *name,PFN_vkVoidFunction f){
    if(!f||!name||!mc7_tr_on())return f;
    if(!strcmp(name,"vkCmdPipelineBarrier")){mc7_tr_bar_n=(PFN_vkCmdPipelineBarrier)f;return f;}
#define TR(n,nat,my) if(!strcmp(name,n)){nat=(__typeof__(nat))f;return (PFN_vkVoidFunction)my;}
    TR("vkCmdCopyBufferToImage",mc7_tr_copy_n,mc7_tr_copy)
    TR("vkCmdBeginRendering",mc7_tr_begin_n,mc7_tr_begin)
    TR("vkCmdBeginRenderingKHR",mc7_tr_beginkhr_n,mc7_tr_beginkhr)
    TR("vkDestroyImage",mc7_tr_dimg_n,mc7_tr_dimg)
    TR("vkDestroyBuffer",mc7_tr_dbuf_n,mc7_tr_dbuf)
#undef TR
    return f;
}
