/* P41 (118.40.56): re-copy the 16384-texel-row buffer-texture images.
 * The host copies a buffer texture's guest memory into its image once, at
 * first use in a frame; FC 27's crowd reads its positions, textures and
 * colours through such images, and anything written after the copy (a
 * compute pass the host does not see as a write) is read stale.
 *
 * Modes (MC7_TBUF_REFRESH):
 *   0 = off (the default)
 *   1 = smart: only re-copy active 16384-row images when a vkCmdDispatch*
 *       ran since their last copy
 *   2 = aggressive: re-copy before every vkCmdBeginRendering
 *
 * 118.40.84: MC7_TBUF_REFRESH is ignored unless MC7_TBUF_REFRESH_FORCE=1.
 * The replay re-issues the host's own vkCmdCopyBufferToImage from the source
 * buffer it remembered. The host fills the crowd's rows from the CPU's bytes
 * through its scratch memory (DM_VK_TBUF_GW=0, which this bridge sets on
 * Mali), and a scratch block goes back to use as soon as the submission that
 * filled it is done: every later pass then copied whatever the block holds
 * now (uniforms, vertices, other rows) over the crowd's rows. A leftover
 * MC7_TBUF_REFRESH=2 in the launcher's Extra environment is enough for that
 * (the 118.40.82 v6 test log shows mode=2 on Peanuts Native). Tests of the
 * refresh itself set both variables. */
#include <stdlib.h>
#include <string.h>
#define MC7_TR_MAX 384
struct mc7_tr_ent { VkBuffer buf; VkImage img; VkImageLayout layout; uint32_t n; VkBufferImageCopy r[2]; uint64_t copied_disp; uint64_t last_pass; };
static struct mc7_tr_ent mc7_tr_tab[MC7_TR_MAX];
static unsigned mc7_tr_n;
static pthread_mutex_t mc7_tr_mu=PTHREAD_MUTEX_INITIALIZER;
static atomic_int mc7_tr_state=-1;
static atomic_uint_fast64_t mc7_tr_disp_seq=1,mc7_tr_pass_seq;
static PFN_vkCmdCopyBufferToImage mc7_tr_copy_n;
static PFN_vkCmdPipelineBarrier mc7_tr_bar_n;
static PFN_vkCmdBeginRendering mc7_tr_begin_n,mc7_tr_beginkhr_n;
static PFN_vkCmdBeginRenderPass mc7_tr_beginrp_n;
static PFN_vkCmdBeginRenderPass2 mc7_tr_beginrp2_n,mc7_tr_beginrp2khr_n;
static PFN_vkCmdDispatch mc7_tr_disp_n;
static PFN_vkCmdDispatchIndirect mc7_tr_dispi_n;
static PFN_vkCmdDispatchBase mc7_tr_dispb_n,mc7_tr_dispbkhr_n;
static PFN_vkDestroyImage mc7_tr_dimg_n;
static PFN_vkDestroyBuffer mc7_tr_dbuf_n;
static atomic_ullong mc7_tr_replays;
static int mc7_tr_on(void){
    int s=atomic_load(&mc7_tr_state);
    if(s>=0)return s;
    const char *e=getenv("MC7_TBUF_REFRESH");
    if(!e&&!getenv("DM_TEMP"))return 0;
    s=e?(!strcmp(e,"2")?2:strcmp(e,"0")!=0?1:0):0;
    if(s){
        const char *f=getenv("MC7_TBUF_REFRESH_FORCE");
        if(!f||!strcmp(f,"0")){
            LOGI("P41 buffer-texture refresh: MC7_TBUF_REFRESH=%s ignored, it re-copies the host's recycled scratch over the crowd's rows (remove it from Extra environment; MC7_TBUF_REFRESH_FORCE=1 applies it)",e);
            s=0;
        }
    }
    atomic_store(&mc7_tr_state,s);
    if(s)LOGI("P41 buffer-texture refresh: mode=%d forced (MC7_TBUF_REFRESH=0/1 smart-dispatch/2 every-pass)",s);
    return s;
}
static VKAPI_ATTR void VKAPI_CALL mc7_tr_disp(VkCommandBuffer cb,uint32_t x,uint32_t y,uint32_t z){
    atomic_fetch_add_explicit(&mc7_tr_disp_seq,1,memory_order_relaxed);
    mc7_tr_disp_n(cb,x,y,z);
}
static VKAPI_ATTR void VKAPI_CALL mc7_tr_dispi(VkCommandBuffer cb,VkBuffer b,VkDeviceSize o){
    atomic_fetch_add_explicit(&mc7_tr_disp_seq,1,memory_order_relaxed);
    mc7_tr_dispi_n(cb,b,o);
}
static VKAPI_ATTR void VKAPI_CALL mc7_tr_dispb(VkCommandBuffer cb,uint32_t bx,uint32_t by,uint32_t bz,uint32_t x,uint32_t y,uint32_t z){
    atomic_fetch_add_explicit(&mc7_tr_disp_seq,1,memory_order_relaxed);
    mc7_tr_dispb_n(cb,bx,by,bz,x,y,z);
}
static VKAPI_ATTR void VKAPI_CALL mc7_tr_dispbkhr(VkCommandBuffer cb,uint32_t bx,uint32_t by,uint32_t bz,uint32_t x,uint32_t y,uint32_t z){
    atomic_fetch_add_explicit(&mc7_tr_disp_seq,1,memory_order_relaxed);
    mc7_tr_dispbkhr_n(cb,bx,by,bz,x,y,z);
}
static VKAPI_ATTR void VKAPI_CALL mc7_tr_copy(VkCommandBuffer cb,VkBuffer b,VkImage im,VkImageLayout l,uint32_t n,const VkBufferImageCopy *r){
    if(n>=1&&n<=2&&r&&(r[0].bufferRowLength==16384||r[0].imageExtent.width==16384)){
        uint64_t dseq=atomic_load_explicit(&mc7_tr_disp_seq,memory_order_relaxed);
        uint64_t pseq=atomic_load_explicit(&mc7_tr_pass_seq,memory_order_relaxed);
        pthread_mutex_lock(&mc7_tr_mu);
        unsigned k=0;for(;k<mc7_tr_n&&mc7_tr_tab[k].img!=im;k++){}
        if(k==mc7_tr_n&&k==MC7_TR_MAX){
            unsigned oldest=0;
            for(unsigned i=1;i<MC7_TR_MAX;i++)if(mc7_tr_tab[i].last_pass<mc7_tr_tab[oldest].last_pass)oldest=i;
            k=oldest;
        }
        if(k<MC7_TR_MAX){
            mc7_tr_tab[k].buf=b;mc7_tr_tab[k].img=im;mc7_tr_tab[k].layout=l;mc7_tr_tab[k].n=n;
            memcpy(mc7_tr_tab[k].r,r,n*sizeof(*r));
            mc7_tr_tab[k].copied_disp=dseq;mc7_tr_tab[k].last_pass=pseq;
            if(k==mc7_tr_n)mc7_tr_n++;
        }
        pthread_mutex_unlock(&mc7_tr_mu);
    }
    mc7_tr_copy_n(cb,b,im,l,n,r);
}
static void mc7_tr_replay(VkCommandBuffer cb){
    int mode=mc7_tr_on();
    if(!mode||!mc7_tr_copy_n||!mc7_tr_bar_n)return;
    uint64_t pseq=atomic_fetch_add_explicit(&mc7_tr_pass_seq,1,memory_order_relaxed)+1;
    uint64_t dseq=atomic_load_explicit(&mc7_tr_disp_seq,memory_order_relaxed);
    struct mc7_tr_ent snap[MC7_TR_MAX];unsigned n=0;
    pthread_mutex_lock(&mc7_tr_mu);
    for(unsigned i=0;i<mc7_tr_n;i++){
        if(mode==1){
            if(mc7_tr_tab[i].copied_disp==dseq)continue;
            if(pseq>mc7_tr_tab[i].last_pass+1200ull)continue;
        }
        snap[n++]=mc7_tr_tab[i];
        mc7_tr_tab[i].copied_disp=dseq;
    }
    pthread_mutex_unlock(&mc7_tr_mu);
    if(!n)return;
    VkMemoryBarrier pre={VK_STRUCTURE_TYPE_MEMORY_BARRIER,NULL,
        VK_ACCESS_SHADER_WRITE_BIT|VK_ACCESS_TRANSFER_WRITE_BIT,VK_ACCESS_TRANSFER_READ_BIT};
    VkMemoryBarrier post={VK_STRUCTURE_TYPE_MEMORY_BARRIER,NULL,
        VK_ACCESS_TRANSFER_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT};
    if(mode==2){
        pre.srcAccessMask=VK_ACCESS_MEMORY_WRITE_BIT;pre.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT;
        post.srcAccessMask=VK_ACCESS_MEMORY_WRITE_BIT;post.dstAccessMask=VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT;
        mc7_tr_bar_n(cb,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,1,&pre,0,NULL,0,NULL);
        for(unsigned i=0;i<n;i++)mc7_tr_copy_n(cb,snap[i].buf,snap[i].img,snap[i].layout,snap[i].n,snap[i].r);
        mc7_tr_bar_n(cb,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,1,&post,0,NULL,0,NULL);
    }else{
        mc7_tr_bar_n(cb,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT|VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,1,&pre,0,NULL,0,NULL);
        for(unsigned i=0;i<n;i++)mc7_tr_copy_n(cb,snap[i].buf,snap[i].img,snap[i].layout,snap[i].n,snap[i].r);
        mc7_tr_bar_n(cb,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_ALL_GRAPHICS_BIT|VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,0,1,&post,0,NULL,0,NULL);
    }
    unsigned long long k=atomic_fetch_add(&mc7_tr_replays,1)+1;
    if(k<=4||!(k&4095u))LOGI("P41 buffer-texture refresh: %llu replays, %u images refreshed",k,n);
}
static VKAPI_ATTR void VKAPI_CALL mc7_tr_begin(VkCommandBuffer cb,const VkRenderingInfo *ri){
    mc7_tr_replay(cb);mc7_tr_begin_n(cb,ri);
}
static VKAPI_ATTR void VKAPI_CALL mc7_tr_beginkhr(VkCommandBuffer cb,const VkRenderingInfo *ri){
    mc7_tr_replay(cb);mc7_tr_beginkhr_n(cb,ri);
}
static VKAPI_ATTR void VKAPI_CALL mc7_tr_beginrp(VkCommandBuffer cb,const VkRenderPassBeginInfo *bi,VkSubpassContents c){
    mc7_tr_replay(cb);mc7_tr_beginrp_n(cb,bi,c);
}
static VKAPI_ATTR void VKAPI_CALL mc7_tr_beginrp2(VkCommandBuffer cb,const VkRenderPassBeginInfo *bi,const VkSubpassBeginInfo *sb){
    mc7_tr_replay(cb);mc7_tr_beginrp2_n(cb,bi,sb);
}
static VKAPI_ATTR void VKAPI_CALL mc7_tr_beginrp2khr(VkCommandBuffer cb,const VkRenderPassBeginInfo *bi,const VkSubpassBeginInfo *sb){
    mc7_tr_replay(cb);mc7_tr_beginrp2khr_n(cb,bi,sb);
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
    TR("vkCmdBeginRenderPass",mc7_tr_beginrp_n,mc7_tr_beginrp)
    TR("vkCmdBeginRenderPass2",mc7_tr_beginrp2_n,mc7_tr_beginrp2)
    TR("vkCmdBeginRenderPass2KHR",mc7_tr_beginrp2khr_n,mc7_tr_beginrp2khr)
    TR("vkCmdDispatch",mc7_tr_disp_n,mc7_tr_disp)
    TR("vkCmdDispatchIndirect",mc7_tr_dispi_n,mc7_tr_dispi)
    TR("vkCmdDispatchBase",mc7_tr_dispb_n,mc7_tr_dispb)
    TR("vkCmdDispatchBaseKHR",mc7_tr_dispbkhr_n,mc7_tr_dispbkhr)
    TR("vkDestroyImage",mc7_tr_dimg_n,mc7_tr_dimg)
    TR("vkDestroyBuffer",mc7_tr_dbuf_n,mc7_tr_dbuf)
#undef TR
    return f;
}
