/* SPDX-License-Identifier: GPL-3.0-or-later
 * P47 (118.40.85): the crowd's buffer textures, kept as the GPU sees them.
 *
 * FC 27 draws its crowd (vertex shader e38404aa6d2bcaa9, ~257 instances a
 * draw) from per-instance data in two buffer textures. The host reads them
 * through images of 16384-texel rows (16384x34 and 16384x14, R32 float),
 * which it fills from the CPU's bytes. The game does not write that memory
 * with the CPU: every frame it copies the new data from a staging buffer
 * into one slot of the texture's storage with a GPU buffer copy. The host
 * keeps such a write only as a "GPU write" and uploads the rows again once
 * the copy's submission is done (the host log: "texture serial 4274
 * 16384x34 format 0x2e: a GPU write into its storage (copy ...) is done,
 * re-uploaded"). Nothing refreshes the image between the copy and the draws
 * that follow it in the same frame, so the crowd is drawn from rows that are
 * several frames old (the storage is a ring of slots), and from a different
 * age from one frame to the next when the replay runs late: the crowd
 * flickers whenever the camera or the crowd changes. The host has a copy on
 * the GPU for this (vka_tbuf.c), but it only takes it for stores through a
 * storage texel buffer, not for buffer copies.
 *
 * What this does, with Vulkan calls the host already makes:
 *   - keeps, for memory and buffers, where the CPU sees them (the placed
 *     mapping the bridge made, or the host's own vkMapMemory);
 *   - finds, for each 16384-wide image, which guest memory it shows, from
 *     the host's uploads of its rows and the GPU copies of 16 KiB or more
 *     seen before: 64-byte probes of a copy's source, or of what landed at
 *     its destination, found once in the upload at the same distance from
 *     each other; or probes of the upload found in guest memory at 256-byte
 *     steps around the copies' destinations. The same answer at two uploads
 *     gives the storage's address (an answer that fits two places gives none);
 *   - from then on every GPU copy into that storage is also copied into the
 *     image's rows, from the pool buffer the host copied into (the GPU's own
 *     bytes, in GPU order), before the next render pass begins; so is every
 *     range again after the host uploaded the rows (its upload may hold
 *     older bytes than the copy wrote).
 * Nothing is written for memory the bridge cannot see through a CPU mapping
 * (the Mali fork's shadow buffers): the mirror is then inert.
 *
 * Default: on for FC 27 on Peanuts Native (MC7_TBUF_MIRROR=0 off, =1 on for any title). */
#pragma once
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

enum { MC7_TM_MEMS=4096, MC7_TM_BUFS=16384, MC7_TM_IMGS=32, MC7_TM_RANGES=24, MC7_TM_RECENT=64,
       MC7_TM_PROBES=3, MC7_TM_PROBE=64, MC7_TM_ROW=16384, MC7_TM_JOBS=96, MC7_TM_MIN=16384, MC7_TM_NPROBE=8, MC7_TM_WINDOWS=12, MC7_TM_ALIGN=256, MC7_TM_MAXBYTES=24<<20, MC7_TM_KNOWN=16 };
struct mc7_tm_mem { uint64_t h; uint8_t *p; uint64_t size; int placed; };
struct mc7_tm_buf { uint64_t h, mem, off; };
struct mc7_tm_range { uint64_t buf, boff, io, n; uint8_t once; };
struct mc7_tm_img {
    uint64_t h; VkImageLayout layout; VkImageAspectFlags aspect;
    uint32_t bpt, rows, tries, skip, upl, cand_upl; uint64_t sbuf, soff, sn, born; const uint8_t *base, *cand; uint8_t weak, weakbad;
    unsigned nr, next, nsp; uint64_t spio[4], spn[4]; uint8_t pending[MC7_TM_RANGES]; struct mc7_tm_range r[MC7_TM_RANGES];
    /* 118.40.122: the guest-memory pass in slices (mc7_tm_pool_pass): where the next search goes on (0: a new pass), the one address that
     * fitted so far in this pass; the size of upload whose pass over the copies did not fit in one search */
    uintptr_t ps_at; const uint8_t *ps_found; uint64_t cs_cut;
};
/* storages found for an image that was destroyed: the host makes the image of a texture again when it is drawn after a while, over the same storage */
struct mc7_tm_known { const uint8_t *base; uint64_t buf, soff, sn; uint32_t rows, bpt; };
struct mc7_tm_copy {
    const uint8_t *d; uint64_t dbuf, doff, n, seq; unsigned np; uint32_t poff[MC7_TM_PROBES]; uint8_t probe[MC7_TM_PROBES][MC7_TM_PROBE];
};
static inline unsigned mc7_tm_slot(uint64_t h,unsigned mask){h^=h>>31;h*=0x9e3779b97f4a7c15ull;return (unsigned)(h>>40)&mask;}
/* open addressing with deletion by backward shift: no tombstones to wear the table */
#define MC7_TM_TABLE(NAME,TYPE,N) \
static TYPE NAME##_tab[N]; \
static TYPE *NAME##_find(uint64_t h){ \
    unsigned s=mc7_tm_slot(h,N-1); \
    for(unsigned i=0;i<N;i++,s=(s+1)&(N-1)){if(NAME##_tab[s].h==h)return &NAME##_tab[s];if(!NAME##_tab[s].h)return NULL;} \
    return NULL;} \
static TYPE *NAME##_put(uint64_t h){ \
    unsigned s=mc7_tm_slot(h,N-1); \
    for(unsigned i=0;i<N;i++,s=(s+1)&(N-1)){ \
        if(NAME##_tab[s].h==h)return &NAME##_tab[s]; \
        if(!NAME##_tab[s].h){memset(&NAME##_tab[s],0,sizeof(TYPE));NAME##_tab[s].h=h;return &NAME##_tab[s];}} \
    return NULL;} \
static void NAME##_del(uint64_t h){ \
    unsigned s=mc7_tm_slot(h,N-1),i; \
    for(i=0;i<N;i++,s=(s+1)&(N-1)){if(NAME##_tab[s].h==h)break;if(!NAME##_tab[s].h)return;} \
    if(i==N)return; \
    unsigned hole=s; \
    for(unsigned j=(s+1)&(N-1);NAME##_tab[j].h;j=(j+1)&(N-1)){ \
        unsigned home=mc7_tm_slot(NAME##_tab[j].h,N-1); \
        int in=hole<=j?(home>hole&&home<=j):(home>hole||home<=j); \
        if(!in){NAME##_tab[hole]=NAME##_tab[j];hole=j;}} \
    memset(&NAME##_tab[hole],0,sizeof(TYPE));}
MC7_TM_TABLE(mc7_tm_mem,struct mc7_tm_mem,MC7_TM_MEMS)
MC7_TM_TABLE(mc7_tm_buf,struct mc7_tm_buf,MC7_TM_BUFS)
static struct mc7_tm_img mc7_tm_imgs[MC7_TM_IMGS];
static unsigned mc7_tm_nimg;
static struct mc7_tm_known mc7_tm_kn[MC7_TM_KNOWN];
static unsigned mc7_tm_nkn;
static struct mc7_tm_copy mc7_tm_recent[MC7_TM_RECENT];
static unsigned mc7_tm_nrecent;
/* destinations of smaller GPU copies (256 bytes to 16 KiB) and of fills and inline updates, while a storage is not known: where the
 * guest-memory scan looks too (an image of few distinct values, such as indices, is written that way and its upload has no probe a
 * copy's bytes could be matched with) */
enum { MC7_TM_DSTS=128, MC7_TM_SMALL=256, MC7_TM_POOLWIN=36 };
struct mc7_tm_dst { const uint8_t *d; uint64_t dbuf, n; };
static struct mc7_tm_dst mc7_tm_dsts[MC7_TM_DSTS];
static unsigned mc7_tm_ndst;
static pthread_mutex_t mc7_tm_mu=PTHREAD_MUTEX_INITIALIZER;
static atomic_int mc7_tm_state=-1,mc7_tm_dirty;
static atomic_ullong mc7_tm_st_copies,mc7_tm_st_passes,mc7_tm_st_replays,mc7_tm_st_kib,mc7_tm_st_tries,mc7_tm_st_fail,mc7_tm_st_learned,mc7_tm_st_uploads,
    mc7_tm_st_big,mc7_tm_st_nomap,mc7_tm_st_noscr,mc7_tm_st_search,mc7_tm_st_known;
/* 118.40.120: searches timed and paced (mc7_tm_up) */
static atomic_ullong mc7_tm_st_paced,mc7_tm_search_us,mc7_tm_search_max_us,mc7_tm_search_next_us;
/* 118.40.122: searches stopped at their time budget (the pass goes on at the next one) */
static atomic_ullong mc7_tm_st_cut;
static VkDevice mc7_tm_dev;
static PFN_vkAllocateMemory mc7_tm_n_alloc;
static PFN_vkFreeMemory mc7_tm_n_free;
static PFN_vkMapMemory mc7_tm_n_map;
static PFN_vkMapMemory2KHR mc7_tm_n_map2,mc7_tm_n_map2khr;
static PFN_vkUnmapMemory mc7_tm_n_unmap;
static PFN_vkUnmapMemory2KHR mc7_tm_n_unmap2,mc7_tm_n_unmap2khr;
static PFN_vkBindBufferMemory mc7_tm_n_bind;
static PFN_vkBindBufferMemory2 mc7_tm_n_bind2,mc7_tm_n_bind2khr;
static PFN_vkCreateImage mc7_tm_n_cimg;
static PFN_vkDestroyImage mc7_tm_n_dimg;
static PFN_vkDestroyBuffer mc7_tm_n_dbuf;
static PFN_vkCmdCopyBuffer mc7_tm_n_cbuf;
static PFN_vkCmdCopyBuffer2 mc7_tm_n_cbuf2,mc7_tm_n_cbuf2khr;
static PFN_vkCmdFillBuffer mc7_tm_n_fill;
static PFN_vkCmdUpdateBuffer mc7_tm_n_upd;
static PFN_vkCmdCopyBufferToImage mc7_tm_n_up;
static PFN_vkCmdPipelineBarrier mc7_tm_n_bar;
static PFN_vkCmdBeginRendering mc7_tm_n_begin,mc7_tm_n_beginkhr;
static PFN_vkCmdBeginRenderPass mc7_tm_n_rp;
static PFN_vkCmdBeginRenderPass2 mc7_tm_n_rp2,mc7_tm_n_rp2khr;
static int mc7_tm_on(void){
    int s=atomic_load(&mc7_tm_state);
    if(s>=0)return s;
    const char *e=getenv("MC7_TBUF_MIRROR");
    if(!e&&!getenv("DM_TEMP"))return 0;
    s=e?strcmp(e,"0")!=0:(nx_compat_mode()&&p1_title("/0100C49025D3E000"));   /* nx_compat_mode: Peanuts Native, not the Mali fork's hosts */
    atomic_store(&mc7_tm_state,s);
    LOGI("P47 buffer-texture mirror: %s (GPU copies into the crowd's buffer textures are copied into their row images before the next render pass; MC7_TBUF_MIRROR=0/1)",s?"on":"off");
    return s;
}
static uint32_t mc7_tm_bpt(VkFormat f){
    switch(f){
    case VK_FORMAT_R8G8B8A8_UNORM:case VK_FORMAT_R8G8B8A8_SNORM:case VK_FORMAT_R8G8B8A8_UINT:case VK_FORMAT_R8G8B8A8_SINT:
    case VK_FORMAT_R8G8B8A8_SRGB:case VK_FORMAT_B8G8R8A8_UNORM:case VK_FORMAT_B8G8R8A8_SRGB:
    case VK_FORMAT_R16G16_UNORM:case VK_FORMAT_R16G16_SNORM:case VK_FORMAT_R16G16_UINT:case VK_FORMAT_R16G16_SINT:case VK_FORMAT_R16G16_SFLOAT:
    case VK_FORMAT_A2B10G10R10_UNORM_PACK32:case VK_FORMAT_A2B10G10R10_UINT_PACK32:case VK_FORMAT_B10G11R11_UFLOAT_PACK32:
    case VK_FORMAT_R32_UINT:case VK_FORMAT_R32_SINT:case VK_FORMAT_R32_SFLOAT:return 4;
    case VK_FORMAT_R16G16B16A16_UNORM:case VK_FORMAT_R16G16B16A16_SNORM:case VK_FORMAT_R16G16B16A16_UINT:case VK_FORMAT_R16G16B16A16_SINT:
    case VK_FORMAT_R16G16B16A16_SFLOAT:case VK_FORMAT_R32G32_UINT:case VK_FORMAT_R32G32_SINT:case VK_FORMAT_R32G32_SFLOAT:return 8;
    case VK_FORMAT_R32G32B32A32_UINT:case VK_FORMAT_R32G32B32A32_SINT:case VK_FORMAT_R32G32B32A32_SFLOAT:return 16;
    default:return 0;
    }
}
/* The CPU's address of [off, off + n) of a buffer, or NULL; *placed: it is a guest address (placed mapping). Caller holds mc7_tm_mu. */
static const uint8_t *mc7_tm_ptr(uint64_t buf,uint64_t off,uint64_t n,int *placed){
    if(placed)*placed=0;
    if(!buf||off>((uint64_t)1<<48)||n>((uint64_t)1<<40))return NULL;
    struct mc7_tm_buf *b=mc7_tm_buf_find(buf);
    if(!b)return NULL;
    struct mc7_tm_mem *m=mc7_tm_mem_find(b->mem);
    if(!m||!m->p||b->off>m->size)return NULL;
    uint64_t o=b->off+off;
    if(o>m->size||n>m->size-o)return NULL;
    if(placed)*placed=m->placed;
    return m->p+o;
}
static struct mc7_tm_img *mc7_tm_img_find(uint64_t h){
    for(unsigned i=0;i<mc7_tm_nimg;i++)if(mc7_tm_imgs[i].h==h)return &mc7_tm_imgs[i];
    return NULL;
}
/* VkBufferImageCopy list (at most 3) that copies n bytes of a buffer, starting at bufferOffset boff, into the rows of an
 * image of 16384-texel rows from byte io of the image on. 0 = nothing that can be copied (misaligned or past the image). */
static unsigned mc7_tm_regions(VkBufferImageCopy *o,uint64_t boff,uint64_t io,uint64_t n,uint32_t bpt,uint32_t rows,VkImageAspectFlags aspect){
    const uint64_t pitch=(uint64_t)MC7_TM_ROW*bpt;
    if(!bpt||!rows||!n||io%bpt||n%bpt||boff%bpt||io>=pitch*rows)return 0;
    if(n>pitch*rows-io)n=pitch*rows-io;
    unsigned c=0;
    uint64_t y=io/pitch,x=(io%pitch)/bpt,t=n/bpt;
    VkImageSubresourceLayers sub={aspect?aspect:VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
    if(x){
        uint64_t k=MC7_TM_ROW-x;if(k>t)k=t;
        o[c++]=(VkBufferImageCopy){boff,MC7_TM_ROW,0,sub,{(int32_t)x,(int32_t)y,0},{(uint32_t)k,1,1}};
        boff+=k*bpt;t-=k;y++;
    }
    if(t>=MC7_TM_ROW){
        uint64_t r=t/MC7_TM_ROW;
        o[c++]=(VkBufferImageCopy){boff,MC7_TM_ROW,0,sub,{0,(int32_t)y,0},{MC7_TM_ROW,(uint32_t)r,1}};
        boff+=r*MC7_TM_ROW*bpt;t-=r*MC7_TM_ROW;y+=r;
    }
    if(t)o[c++]=(VkBufferImageCopy){boff,MC7_TM_ROW,0,sub,{0,(int32_t)y,0},{(uint32_t)t,1,1}};
    return c;
}
/* A 64-byte window that can tell one place from another: not constant, at least 6 different words of its 16. */
/* A 64-byte window that can tell one place from another: at least `mind` different 32-bit words, and not one 16-byte texel four times. */
static int mc7_tm_probe_ok_d(const uint8_t *p,unsigned mind){
    uint32_t w[MC7_TM_PROBE/4];memcpy(w,p,sizeof(w));
    unsigned d=0;
    for(unsigned i=0;i<MC7_TM_PROBE/4;i++){
        unsigned j=0;for(;j<i;j++)if(w[j]==w[i])break;
        if(j==i)d++;
    }
    return d>=mind&&memcmp(w,(const uint8_t *)w+16,MC7_TM_PROBE-16)!=0;   /* (118.40.122: on the copy: the window is read once, it may be uncached) */
}
static int mc7_tm_probe_ok(const uint8_t *p){return mc7_tm_probe_ok_d(p,6);}
/* Up to `parts` 64-byte windows of [p, p + n) that can tell one place from another, near k/(parts+1) of it: their offsets and bytes. */
static unsigned mc7_tm_probes(const uint8_t *p,uint64_t n,unsigned parts,uint32_t *poff,uint8_t (*pr)[MC7_TM_PROBE]){
    unsigned np=0;
    if(!p||n<MC7_TM_PROBE*4||parts>MC7_TM_NPROBE)return 0;
    for(unsigned k=0;k<parts;k++){
        uint64_t o=(n/(parts+1)*(k+1))&~(uint64_t)15;
        for(unsigned t=0;t<8&&o+MC7_TM_PROBE<=n;t++,o+=MC7_TM_PROBE){
            if(!mc7_tm_probe_ok(p+o))continue;
            if(np&&poff[np-1]==(uint32_t)o)break;
            memcpy(pr[np],p+o,MC7_TM_PROBE);poff[np]=(uint32_t)o;np++;
            break;
        }
    }
    return np;
}
/* The same for an upload's rows, where the data may sit anywhere in a storage whose rest is zeros: every 1 KiB is looked at, and the
 * windows taken are spread over the stretch where there are any. 118.40.122: 1024 windows at most (was 4096): the host's upload is uncached
 * memory, and a 4 MiB one cost 4096 reads of 64 bytes before each search; a window every 4 KiB of it still finds a stretch of data. */
static unsigned mc7_tm_probes_spread_d(const uint8_t *p,uint64_t n,unsigned parts,uint32_t *poff,uint8_t (*pr)[MC7_TM_PROBE],unsigned mind){
    enum { MAXW=1024 };
    static __thread uint32_t w[MAXW];
    unsigned nw=0,np=0;
    if(!p||n<MC7_TM_PROBE*4||parts>MC7_TM_NPROBE)return 0;
    uint64_t step=(n/MAXW)&~(uint64_t)63;if(step<1024)step=1024;   /* a window every 1 KiB, or fewer than 1024 of them */
    for(uint64_t o=0;o+MC7_TM_PROBE<=n&&nw<MAXW;o+=step)if(mc7_tm_probe_ok_d(p+o,mind))w[nw++]=(uint32_t)o;
    if(nw<2)return 0;
    for(unsigned k=0;k<parts;k++){
        unsigned i=(unsigned)((uint64_t)(nw-1)*k/(parts>1?parts-1:1));
        if(np&&poff[np-1]==w[i])continue;
        memcpy(pr[np],p+w[i],MC7_TM_PROBE);poff[np]=w[i];np++;
    }
    return np;
}
static inline unsigned mc7_tm_probes_spread(const uint8_t *p,uint64_t n,unsigned parts,uint32_t *poff,uint8_t (*pr)[MC7_TM_PROBE]){
    return mc7_tm_probes_spread_d(p,n,parts,poff,pr,6);
}
/* A GPU copy of 16 KiB or more, remembered with 64-byte probes of its source. Caller holds mc7_tm_mu. */
static void mc7_tm_remember(uint64_t dbuf,uint64_t doff,const uint8_t *d,const uint8_t *s,uint64_t n){
    struct mc7_tm_copy *c=&mc7_tm_recent[mc7_tm_nrecent%MC7_TM_RECENT];
    mc7_tm_nrecent++;
    memset(c,0,sizeof(*c));
    c->d=d;c->dbuf=dbuf;c->doff=doff;c->n=n;c->seq=mc7_tm_nrecent;
    c->np=mc7_tm_probes(s,n,MC7_TM_PROBES,c->poff,c->probe);
}
/* Adds (or marks again) the part of a GPU copy that lands in a mapped image. Caller holds mc7_tm_mu. */
static void mc7_tm_range(struct mc7_tm_img *im,uint64_t dbuf,uint64_t doff,const uint8_t *d,uint64_t n){
    if(!im->base||!d||!n)return;
    const uint8_t *ib=im->base,*ie=im->base+(uint64_t)MC7_TM_ROW*im->bpt*im->rows;
    const uint8_t *lo=d>ib?d:ib,*hi=d+n<ie?d+n:ie;
    if(lo>=hi)return;
    uint64_t io=(uint64_t)(lo-ib),len=(uint64_t)(hi-lo),boff=doff+(uint64_t)(lo-d);
    if(io%im->bpt||boff%im->bpt)return;
    len-=len%im->bpt;
    if(!len)return;
    unsigned k=0;
    for(;k<im->nr;k++)if(im->r[k].buf==dbuf&&im->r[k].boff==boff&&im->r[k].io==io&&im->r[k].n==len)break;
    if(k==im->nr){
        k=im->nr<MC7_TM_RANGES?im->nr++:im->next++%MC7_TM_RANGES;
        im->r[k]=(struct mc7_tm_range){dbuf,boff,io,len,0};
    }
    im->pending[k]=1;
    atomic_store_explicit(&mc7_tm_dirty,1,memory_order_release);
}
/* All the remembered GPU copies looked for in one pass over the host's upload. Each copy has probes of what it read (its source) and of
 * what landed at its destination (as the CPU sees it now); one 8-byte word of each probe goes into a hash table, every word of the upload
 * is looked up in it, and a hit whose copy has all its other probes in the upload at the same distances says where the storage is: the
 * copy lies in it, there. The copies' destinations vote: the address most of them agree on. (The host's upload holds what the GPU copied
 * several frames ago, so the newest copies are not in it: all of them are looked at, not only a few.) */
enum { MC7_TM_HT=1024, MC7_TM_ANC=2*MC7_TM_RECENT*MC7_TM_PROBES, MC7_TM_VOTES=64, MC7_TM_VERIFY=4096 };
struct mc7_tm_anc { uint64_t w; uint16_t cs; uint8_t k, aoff, landed; int16_t next; };
struct mc7_tm_cs { const struct mc7_tm_copy *c; unsigned lnp; uint32_t lpoff[MC7_TM_PROBES]; uint8_t lpr[MC7_TM_PROBES][MC7_TM_PROBE]; };
struct mc7_tm_vote { const uint8_t *base, *d; };
static struct mc7_tm_anc mc7_tm_anc[MC7_TM_ANC];
static struct mc7_tm_cs mc7_tm_cs[MC7_TM_RECENT];
static struct mc7_tm_vote mc7_tm_vt[MC7_TM_VOTES];
/* One anchor for a probe: the first 8-byte word, at a 16-byte step of it, whose two halves differ and are not zero. */
static void mc7_tm_anc_add(int16_t *head,unsigned *nanc,unsigned cs,unsigned k,unsigned landed,const uint8_t *probe){
    for(unsigned j=0;j<MC7_TM_PROBE;j+=16){
        uint32_t lo,hi;memcpy(&lo,probe+j,4);memcpy(&hi,probe+j+4,4);
        if(!lo||!hi||lo==hi)continue;
        if(*nanc>=MC7_TM_ANC)return;
        uint64_t w;memcpy(&w,probe+j,8);
        const unsigned h=(unsigned)((w*0x9e3779b97f4a7c15ull)>>54);
        struct mc7_tm_anc *a=&mc7_tm_anc[*nanc];
        a->w=w;a->cs=(uint16_t)cs;a->k=(uint8_t)k;a->aoff=(uint8_t)j;a->landed=(uint8_t)landed;a->next=head[h];
        head[h]=(int16_t)*nanc;(*nanc)++;
        return;
    }
}
/* Probe `a` is at hay[f0]: the others are at the same distances from it. */
static int mc7_tm_verify(const uint8_t *hay,uint64_t hn,uint64_t f0,const uint32_t *poff,const uint8_t (*pr)[MC7_TM_PROBE],unsigned np,unsigned a){
    for(unsigned k=0;k<np;k++){
        if(k==a)continue;
        int64_t at=(int64_t)f0+(int64_t)poff[k]-(int64_t)poff[a];
        if(at<0||(uint64_t)at+MC7_TM_PROBE>hn||memcmp(hay+at,pr[k],MC7_TM_PROBE))return 0;
    }
    return 1;
}
static uint64_t mc7_tm_now_us(void);
/* The address most copies agree on, or NULL (none, or two that fit about as well). *bestv, *restv: the votes of the best and of the next.
 * 118.40.122: `dl` (0: none) is the search's deadline: past it the pass stops, *cut is set and nothing is answered (the host's upload is
 * uncached memory on this Mali: a pass over 4 MiB of it took 45-66 ms in the 121 log). */
static const uint8_t *mc7_tm_scan_copies(const uint8_t *scr,uint64_t hn,uint64_t io0,uint64_t total,unsigned stride,
                                         unsigned *ncopies,unsigned *nanchors,unsigned *nsrc,unsigned *nlan,unsigned *bestv,unsigned *restv,
                                         uint64_t dl,int *cut){
    int16_t head[MC7_TM_HT];
    for(unsigned i=0;i<MC7_TM_HT;i++)head[i]=-1;
    const unsigned have=mc7_tm_nrecent<MC7_TM_RECENT?mc7_tm_nrecent:MC7_TM_RECENT;
    unsigned ncs=0,nanc=0,src=0,lan=0,nvt=0,budget=MC7_TM_VERIFY;
    *cut=0;
    for(unsigned a=0;a<have;a++){
        const struct mc7_tm_copy *c=&mc7_tm_recent[(mc7_tm_nrecent-1-a)%MC7_TM_RECENT];
        if(!c->d)continue;
        if(dl&&mc7_tm_now_us()>=dl){*cut=1;*ncopies=ncs;*nanchors=nanc;*nsrc=*nlan=*bestv=*restv=0;return NULL;}
        struct mc7_tm_cs *s=&mc7_tm_cs[ncs];
        const uint8_t *dn=mc7_tm_ptr(c->dbuf,c->doff,c->n,NULL);          /* what landed there, as the CPU sees it now */
        s->c=c;s->lnp=dn?mc7_tm_probes(dn,c->n,MC7_TM_PROBES,s->lpoff,s->lpr):0;
        if(c->np>=2)for(unsigned k=0;k<c->np;k++)mc7_tm_anc_add(head,&nanc,ncs,k,0,c->probe[k]);
        if(s->lnp>=2)for(unsigned k=0;k<s->lnp;k++)mc7_tm_anc_add(head,&nanc,ncs,k,1,s->lpr[k]);
        ncs++;
    }
    unsigned steps=0;
    for(uint64_t p=0;nanc&&p+8<=hn&&budget;p+=stride){
        if(dl&&!(++steps&4095u)&&mc7_tm_now_us()>=dl){*cut=1;*ncopies=ncs;*nanchors=nanc;*nsrc=src;*nlan=lan;*bestv=*restv=0;return NULL;}
        uint64_t v;memcpy(&v,scr+p,8);
        if(!v)continue;
        for(int ai=head[(unsigned)((v*0x9e3779b97f4a7c15ull)>>54)];ai>=0&&budget;ai=mc7_tm_anc[ai].next){
            const struct mc7_tm_anc *an=&mc7_tm_anc[ai];
            if(an->w!=v||p<an->aoff)continue;
            budget--;
            const struct mc7_tm_cs *s=&mc7_tm_cs[an->cs];
            const struct mc7_tm_copy *c=s->c;
            const uint32_t *poff=an->landed?s->lpoff:c->poff;
            const uint8_t (*pr)[MC7_TM_PROBE]=an->landed?(const uint8_t (*)[MC7_TM_PROBE])s->lpr:(const uint8_t (*)[MC7_TM_PROBE])c->probe;
            const unsigned np=an->landed?s->lnp:c->np;
            const uint64_t f0=p-an->aoff;
            if(!mc7_tm_verify(scr,hn,f0,poff,pr,np,an->k))continue;
            const int64_t rel=(int64_t)(io0+f0)-(int64_t)poff[an->k];     /* where the copy is in the image */
            if(rel<0||(uint64_t)rel+c->n>total||(uint64_t)rel>(uint64_t)(uintptr_t)c->d)continue;   /* it must lie inside it */
            const uint8_t *bi=c->d-(uintptr_t)rel;
            unsigned q=0;
            for(;q<nvt;q++)if(mc7_tm_vt[q].base==bi&&mc7_tm_vt[q].d==c->d)break;
            if(q==nvt&&nvt<MC7_TM_VOTES){mc7_tm_vt[nvt].base=bi;mc7_tm_vt[nvt].d=c->d;nvt++;}
            if(an->landed)lan++;else src++;
        }
    }
    const uint8_t *best=NULL;unsigned bv=0,rv=0;
    for(unsigned q=0;q<nvt;q++){
        unsigned r=0;
        for(;r<q;r++)if(mc7_tm_vt[r].base==mc7_tm_vt[q].base)break;
        if(r<q)continue;                                               /* counted at its first vote */
        unsigned n=0;
        for(r=q;r<nvt;r++)if(mc7_tm_vt[r].base==mc7_tm_vt[q].base)n++;
        if(n>bv){rv=bv;bv=n;best=mc7_tm_vt[q].base;}else if(n>rv)rv=n;
    }
    *ncopies=ncs;*nanchors=nanc;*nsrc=src;*nlan=lan;*bestv=bv;*restv=rv;
    if((bv>=2&&bv>=rv+2)||(bv>=1&&!rv))return best;                    /* two or more copies that agree and no close rival; or one, alone */
    return NULL;
}
/* The other way round: probes of the upload looked for in guest memory around the GPU writes' destinations, at 256-byte steps
 * (storage starts are aligned): the one address where at least `need` of them are. The windows of writes that land near each other overlap:
 * they are joined first, so that no address is looked at twice. Probes need 6 different 32-bit words (an upload of few distinct values: 3,
 * and then 4 probes must agree, not 2).
 * 118.40.122: guest memory is uncached on this Mali (memory type 0x7), and one 4-byte read of it costs about as much as a cache miss: in the
 * 121 log a search over 12-36 windows took 46-123 ms, nine of them during the match's loading screen, on the thread recording the host's
 * uploads with the mirror's lock held. The pass now goes in slices: a search stops at its deadline `dl` (0: none) or after
 * mc7_tm_slice_steps addresses, and the next search of that image goes on from the address it stopped at, with its own upload's probes
 * (the windows are sorted by address, so where it stopped means the same in the next one). The pass answers when it ends: the one address
 * that fitted in all its slices; two different ones end it at once with no answer, as one search did. Each answer still needs a second
 * from another upload (mc7_tm_answer). Returns 1 (ended, *ans fits), 0 (no answer: ended without one, or no probes in this upload), 2 (stopped
 * at the deadline, goes on). Caller holds mc7_tm_mu. */
static atomic_llong mc7_tm_slice_st=-1;
static unsigned mc7_tm_slice_steps;           /* addresses one search looks at, at most (0: no limit; a test aid) */
static uint64_t mc7_tm_slice_us(void){
    long long v=atomic_load_explicit(&mc7_tm_slice_st,memory_order_relaxed);
    if(v<0){const char *e=getenv("MC7_TM_SEARCH_US");long long x=e&&*e?strtoll(e,NULL,10):3000;
        if(x<0)x=0;
        if(x>1000000)x=1000000;
        v=x;atomic_store_explicit(&mc7_tm_slice_st,v,memory_order_relaxed);
        LOGI("P47 mirror: a search reads guest memory for %lld us at most and the next one goes on where it stopped (MC7_TM_SEARCH_US; 0: whole searches, as in 118.40.121)",v);}
    return (uint64_t)v;
}
static int mc7_tm_pool_pass(struct mc7_tm_img *im,const uint8_t *scr,uint64_t hn,uint64_t io0,uint64_t total,unsigned *windows,unsigned *hits,
                            uint64_t dl,const uint8_t **ans){
    uint32_t soff[MC7_TM_NPROBE];uint8_t pr[MC7_TM_NPROBE][MC7_TM_PROBE];
    unsigned need=2,np=mc7_tm_probes_spread_d(scr,hn,MC7_TM_NPROBE,soff,pr,6);
    if(np<2){need=4;np=mc7_tm_probes_spread_d(scr,hn,MC7_TM_NPROBE,soff,pr,3);}
    *ans=NULL;
    if(np<need)return 0;                                  /* nothing in this upload to look with: the pass waits for another one */
    struct mc7_tm_iv{uintptr_t lo,hi,mlo,mhi;} iv[MC7_TM_POOLWIN];unsigned niv=0;
    uintptr_t seen[MC7_TM_POOLWIN];unsigned ns=0;
    const unsigned have=mc7_tm_nrecent<MC7_TM_RECENT?mc7_tm_nrecent:MC7_TM_RECENT,hd=mc7_tm_ndst<MC7_TM_DSTS?mc7_tm_ndst:MC7_TM_DSTS;
    unsigned big=0;
    for(unsigned a=0;a<have+hd&&ns<MC7_TM_POOLWIN;a++){
        const uint8_t *cd;uint64_t cn,cb;
        if(a<have){
            if(big>=MC7_TM_WINDOWS)continue;
            const struct mc7_tm_copy *c=&mc7_tm_recent[(mc7_tm_nrecent-1-a)%MC7_TM_RECENT];
            cd=c->d;cn=c->n;cb=c->dbuf;
        }else{
            if(total>(4u<<20))break;                      /* the small writes' windows only for images of up to 4 MiB: cost bounded */
            const struct mc7_tm_dst *c=&mc7_tm_dsts[(mc7_tm_ndst-1-(a-have))%MC7_TM_DSTS];
            cd=c->d;cn=c->n;cb=c->dbuf;
        }
        if(!cd)continue;
        unsigned i=0;
        for(;i<ns;i++)if(seen[i]==(uintptr_t)cd)break;
        if(i<ns)continue;
        seen[ns++]=(uintptr_t)cd;if(a<have)big++;
        struct mc7_tm_buf *bf=mc7_tm_buf_find(cb);
        struct mc7_tm_mem *mm=bf?mc7_tm_mem_find(bf->mem):NULL;
        if(!mm||!mm->p)continue;
        uintptr_t mlo=(uintptr_t)mm->p,mhi=mlo+(uintptr_t)mm->size,d=(uintptr_t)cd;
        if(d<mlo||d>=mhi||cn>total)continue;
        uintptr_t gmin=d+cn>total?d+cn-(uintptr_t)total:0;           /* the write lies inside the image: storage start in [gmin, d] */
        if(gmin<mlo)gmin=mlo;
        gmin=(gmin+MC7_TM_ALIGN-1)&~(uintptr_t)(MC7_TM_ALIGN-1);
        if(d<gmin)continue;
        (*windows)++;
        for(i=0;i<niv;i++)if(iv[i].mlo==mlo&&gmin<=iv[i].hi+MC7_TM_ALIGN&&d+MC7_TM_ALIGN>=iv[i].lo)break;
        if(i<niv){if(gmin<iv[i].lo)iv[i].lo=gmin;if(d>iv[i].hi)iv[i].hi=d;}
        else{iv[niv].lo=gmin;iv[niv].hi=d;iv[niv].mlo=mlo;iv[niv].mhi=mhi;niv++;}
    }
    for(unsigned i=1;i<niv;i++){                          /* by address: where a slice stopped means the same in the next one */
        struct mc7_tm_iv x=iv[i];unsigned j=i;
        for(;j>0&&iv[j-1].lo>x.lo;j--)iv[j]=iv[j-1];
        iv[j]=x;
    }
    unsigned steps=0;
    for(unsigned w=0;w<niv;w++){
        const uintptr_t mlo=iv[w].mlo,mhi=iv[w].mhi;
        uintptr_t g=iv[w].lo;
        if(im->ps_at>g){if(im->ps_at>iv[w].hi)continue;g=im->ps_at;}
        for(;g<=iv[w].hi;g+=MC7_TM_ALIGN){
            ++steps;
            if((mc7_tm_slice_steps&&steps>mc7_tm_slice_steps)||(dl&&!(steps&31u)&&mc7_tm_now_us()>=dl)){im->ps_at=g;return 2;}
            unsigned m=0,q=0;
            for(unsigned k=0;k<np&&k<5&&!q;k++){          /* a quick look at five probes before the full count */
                uintptr_t at=g+io0+soff[k];
                uint32_t v,w0;
                if(at<mlo||at+MC7_TM_PROBE>mhi)continue;
                memcpy(&v,(const void *)at,4);memcpy(&w0,pr[k],4);
                if(v==w0)q=1;
            }
            if(!q)continue;
            for(unsigned k=0;k<np&&m+(np-k)>=need;k++){
                uintptr_t at=g+io0+soff[k];
                if(at<mlo||at+MC7_TM_PROBE>mhi)continue;
                uint32_t v,w0;memcpy(&v,(const void *)at,4);memcpy(&w0,pr[k],4);
                if(v==w0&&!memcmp((const void *)at,pr[k],MC7_TM_PROBE))m++;
            }
            if(m<need)continue;
            (*hits)++;
            if(im->ps_found&&im->ps_found!=(const uint8_t *)g){im->ps_at=0;im->ps_found=NULL;return 0;}   /* two storages fit: no answer */
            im->ps_found=(const uint8_t *)g;
        }
    }
    *ans=im->ps_found;im->ps_at=0;im->ps_found=NULL;     /* the pass is over */
    return *ans?1:0;
}
/* One more answer for where image `im` is: a second, from another upload of its rows, makes it known. */
static int mc7_tm_answer(struct mc7_tm_img *im,const uint8_t *base){
    if(im->cand==base&&im->cand_upl!=im->upl){im->base=base;im->cand=NULL;return 1;}
    if(im->cand!=base){im->cand=base;im->cand_upl=im->upl;}
    return 0;
}
static uint64_t mc7_tm_now_ms(void){
    struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);
    return (uint64_t)t.tv_sec*1000u+(uint64_t)t.tv_nsec/1000000u;
}
static uint64_t mc7_tm_now_us(void){
    struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);
    return (uint64_t)t.tv_sec*1000000u+(uint64_t)t.tv_nsec/1000u;
}
/* 118.40.120: a search looks at up to 36 windows of guest memory around the GPU copies' destinations (9 MiB each for the 16384x34
 * rows), on the thread recording the host's uploads and with the mirror's lock held, so the replay's copies wait for it too. In the
 * 118.40.119 test eight came in one frame of the match loading screen (664 ms) and four in the next long one (the encoder busy 357 ms).
 * A search that took 2 ms or more now makes the next one wait four times as long (searches take a fifth of the time at most); an upload
 * in between passes without one and the next upload asks. Each search is timed. MC7_TM_SEARCH_PACE=0: one at every upload asked, as
 * before. */
static int mc7_tm_pace_on(void){
    static atomic_int st=-1;int v=atomic_load(&st);
    if(v<0){const char *e=getenv("MC7_TM_SEARCH_PACE");v=!(e&&!strcmp(e,"0"));atomic_store(&st,v);
        LOGI("P47 mirror: searches paced (after one of 2 ms or more, four times its time before the next): %s (MC7_TM_SEARCH_PACE=0 off)",v?"on":"off");}
    return v;
}
static void mc7_tm_search_done(uint64_t now,uint64_t dt){
    atomic_fetch_add_explicit(&mc7_tm_search_us,dt,memory_order_relaxed);
    unsigned long long m=atomic_load_explicit(&mc7_tm_search_max_us,memory_order_relaxed);
    while(dt>m&&!atomic_compare_exchange_weak_explicit(&mc7_tm_search_max_us,&m,dt,memory_order_relaxed,memory_order_relaxed)){}
    if(dt>=2000u)atomic_store_explicit(&mc7_tm_search_next_us,now+4u*dt,memory_order_relaxed);
}
/* Where in a pool buffer the storage of image `im` (its address known) starts, from a GPU copy seen into it. Caller holds mc7_tm_mu. */
static int mc7_tm_storage(struct mc7_tm_img *im){
    const uint64_t total=(uint64_t)MC7_TM_ROW*im->bpt*im->rows;
    for(unsigned a=0;a<MC7_TM_RECENT;a++){
        const struct mc7_tm_copy *c=&mc7_tm_recent[a];
        if(!c->d||c->d<im->base||c->d+c->n>im->base+total)continue;
        uint64_t off=(uint64_t)(c->d-im->base);
        if(c->doff<off)continue;
        struct mc7_tm_buf *b=mc7_tm_buf_find(c->dbuf);
        struct mc7_tm_mem *m=b?mc7_tm_mem_find(b->mem):NULL;
        if(!m||!m->p||b->off>m->size)continue;
        uint64_t so=c->doff-off,start=b->off+so;
        if(start>=m->size)continue;
        uint64_t avail=m->size-start,n=total<avail?total:avail;
        n-=n%im->bpt;
        if(!n)continue;
        im->sbuf=c->dbuf;im->soff=so;im->sn=n;
        return 1;
    }
    return 0;
}
static void mc7_tm_known_add(const struct mc7_tm_img *im){
    if(!im->base||!im->sbuf)return;
    unsigned k=0;
    for(;k<mc7_tm_nkn;k++)if(mc7_tm_kn[k].base==im->base&&mc7_tm_kn[k].rows==im->rows&&mc7_tm_kn[k].bpt==im->bpt)break;
    if(k==mc7_tm_nkn){
        if(mc7_tm_nkn<MC7_TM_KNOWN)k=mc7_tm_nkn++;
        else{memmove(&mc7_tm_kn[0],&mc7_tm_kn[1],(MC7_TM_KNOWN-1)*sizeof(mc7_tm_kn[0]));k=MC7_TM_KNOWN-1;}
    }
    mc7_tm_kn[k]=(struct mc7_tm_known){im->base,im->sbuf,im->soff,im->sn,im->rows,im->bpt};
}
static void mc7_tm_known_drop(unsigned k){
    memmove(&mc7_tm_kn[k],&mc7_tm_kn[k+1],(mc7_tm_nkn-k-1)*sizeof(mc7_tm_kn[0]));mc7_tm_nkn--;
}
/* The rows the host just uploaded are put back from the pool buffer before the next pass: its upload holds the CPU's older bytes, and a
 * range of the table may be gone (the game's ring is longer than the table) or may not have been written by a GPU copy at all. */
static void mc7_tm_span(struct mc7_tm_img *im,uint32_t row0,uint32_t rows){
    if(!im->base||!im->sbuf||!im->sn||!rows)return;
    const uint64_t pitch=(uint64_t)MC7_TM_ROW*im->bpt,io=(uint64_t)row0*pitch;
    uint64_t n=(uint64_t)rows*pitch;
    if(io>=im->sn)return;
    if(n>im->sn-io)n=im->sn-io;
    /* Every span uses the same known pool buffer and byte-to-texel
     * mapping. Union touching/overlapping intervals before the four
     * slot limit, without reading holes or delaying a refresh. */
    uint64_t lo=io,hi=io+n;
    for(unsigned k=0;k<im->nsp;){
        uint64_t a=im->spio[k],z=a+im->spn[k];
        if(hi<a||z<lo){k++;continue;}
        if(a<lo)lo=a;
        if(z>hi)hi=z;
        im->nsp--;
        im->spio[k]=im->spio[im->nsp];im->spn[k]=im->spn[im->nsp];
        k=0;
    }
    if(im->nsp==4){im->spio[0]=0;im->spn[0]=im->sn;im->nsp=1;}
    else{im->spio[im->nsp]=lo;im->spn[im->nsp]=hi-lo;im->nsp++;}
    atomic_store_explicit(&mc7_tm_dirty,1,memory_order_release);
}
/* The whole storage once, from the pool buffer: the host's first upload of a new image holds the CPU's bytes and its overlays, not the GPU's. */
static void mc7_tm_full(struct mc7_tm_img *im){
    if(!im->base||!im->sbuf||!im->sn)return;
    unsigned k=im->nr<MC7_TM_RANGES?im->nr++:im->next++%MC7_TM_RANGES;
    im->r[k]=(struct mc7_tm_range){im->sbuf,im->soff,0,im->sn,1};
    im->pending[k]=1;
    atomic_store_explicit(&mc7_tm_dirty,1,memory_order_release);
}
/* A new image of a shape whose storage was found before: is it that storage? The host's upload is what guest memory holds there (but for
 * what the GPU is writing now), so one of its probes is enough: it must be what the pool holds at the same place, in exactly one of the
 * storages known for that shape. 1 = yes (the image is mapped now), 0 = not known (or nothing in the upload to tell by, or two fit alike).
 * Caller holds mc7_tm_mu. */
static int mc7_tm_try_known(struct mc7_tm_img *im,const uint8_t *scr,uint64_t hn,uint64_t io0){
    unsigned any=0;
    for(unsigned k=0;k<mc7_tm_nkn;k++)if(mc7_tm_kn[k].rows==im->rows&&mc7_tm_kn[k].bpt==im->bpt){any=1;break;}
    if(!any)return 0;
    uint32_t soff[MC7_TM_NPROBE];uint8_t pr[MC7_TM_NPROBE][MC7_TM_PROBE];
    const unsigned np=mc7_tm_probes_spread_d(scr,hn,MC7_TM_NPROBE,soff,pr,4);
    if(!np){                 /* nothing in this part of the upload to tell by (the host uploads a big image in parts): the one storage of that
                              * shape is taken for now, and checked at the next upload that has something in it */
        const struct mc7_tm_known *one=NULL;unsigned cnt=0;
        for(unsigned k=0;k<mc7_tm_nkn;k++){
            const struct mc7_tm_known *kn=&mc7_tm_kn[k];
            if(kn->rows!=im->rows||kn->bpt!=im->bpt)continue;
            const uint8_t *p0=mc7_tm_ptr(kn->buf,kn->soff,1,NULL);
            if(!p0||p0!=kn->base)continue;
            if(!one||one->base!=kn->base)cnt++;
            one=kn;
        }
        if(cnt!=1)return 0;
        im->base=one->base;im->sbuf=one->buf;im->soff=one->soff;im->sn=one->sn;im->weak=1;
        return 1;
    }
    struct mc7_tm_known best;memset(&best,0,sizeof(best));
    unsigned bestm=0,tie=0;
    for(unsigned k=0;k<mc7_tm_nkn;k++){
        struct mc7_tm_known *kn=&mc7_tm_kn[k];
        if(kn->rows!=im->rows||kn->bpt!=im->bpt)continue;
        const uint8_t *p0=mc7_tm_ptr(kn->buf,kn->soff,1,NULL);
        if(!p0||p0!=kn->base){mc7_tm_known_drop(k--);continue;}     /* the pool is gone or moved */
        unsigned m=0;
        for(unsigned j=0;j<np;j++){
            const uint8_t *q=mc7_tm_ptr(kn->buf,kn->soff+io0+soff[j],MC7_TM_PROBE,NULL);
            if(q&&!memcmp(q,pr[j],MC7_TM_PROBE))m++;
        }
        if(m>bestm){bestm=m;best=*kn;tie=0;}
        else if(m&&m==bestm)tie=1;
    }
    if(tie)return 0;
    if(!bestm){            /* the upload may hold older bytes than the pool (the host's parts are several frames behind the GPU): the one storage
                            * of that shape is still the one; it is taken for now and checked at the next uploads (let go only after three that disagree) */
        const struct mc7_tm_known *one=NULL;unsigned cnt=0;
        for(unsigned k=0;k<mc7_tm_nkn;k++){
            const struct mc7_tm_known *kn=&mc7_tm_kn[k];
            if(kn->rows!=im->rows||kn->bpt!=im->bpt)continue;
            if(!one||one->base!=kn->base)cnt++;
            one=kn;
        }
        if(cnt!=1)return 0;
        im->base=one->base;im->sbuf=one->buf;im->soff=one->soff;im->sn=one->sn;im->weak=1;im->weakbad=0;
        return 1;
    }
    im->base=best.base;im->sbuf=best.buf;im->soff=best.soff;im->sn=best.sn;
    return 1;
}
/* The host uploaded rows of image `im` from `scr` (rows [row0, row0 + rows)): where is its storage? Two ways: the upload's probes in
 * guest memory around the remembered GPU copies' destinations (the cheaper), and the copies' own probes (what they read, what landed)
 * in the upload. 1 = known now, 0 = searched and not known yet, 2 = the guest-memory pass stopped at the deadline `dl` and goes on at the
 * next search (118.40.122), -1 = no remembered copy. Caller holds mc7_tm_mu. */
static int mc7_tm_learn(struct mc7_tm_img *im,const uint8_t *scr,uint32_t row0,uint32_t rows,uint64_t dl){
    const uint64_t t0=mc7_tm_now_us();
    const uint64_t pitch=(uint64_t)MC7_TM_ROW*im->bpt,hn=pitch*rows,io0=pitch*row0,total=pitch*im->rows;
    const unsigned stride=im->bpt>=16?16:im->bpt>=8?8:4;
    const unsigned have=mc7_tm_nrecent<MC7_TM_RECENT?mc7_tm_nrecent:MC7_TM_RECENT;
    unsigned tried=0,windows=0,hits=0,ncs=0,nanc=0,nsrc=0,nlan=0,bv=0,rv=0;
    const uint8_t *got=NULL,*pb=NULL;
    for(unsigned a=0;a<have;a++)if(mc7_tm_recent[a].d){tried=1;break;}
    if(mc7_tm_ndst)tried=1;
    int ps=0,ccut=0;
    if(tried){                                        /* the cheapest first: guest memory around the copies' destinations */
        ps=mc7_tm_pool_pass(im,scr,hn,io0,total,&windows,&hits,dl,&pb);
        if(ps!=1)pb=NULL;
        if(pb&&mc7_tm_answer(im,pb))got=pb;
    }
    /* then every copy's own bytes in the upload, in one pass over it: not when the time is spent, nor for an upload as big as one whose
     * pass did not fit in a search before (it never would) */
    if(tried&&!got&&ps!=2&&!(im->cs_cut&&hn>=im->cs_cut)&&!(dl&&mc7_tm_now_us()>=dl)){
        const uint8_t *b=mc7_tm_scan_copies(scr,hn,io0,total,stride,&ncs,&nanc,&nsrc,&nlan,&bv,&rv,dl,&ccut);
        if(ccut){if(!im->cs_cut||hn<im->cs_cut)im->cs_cut=hn;b=NULL;}
        if(b&&pb&&b!=pb){}                            /* the two ways name two places: no answer */
        else if(b&&(bv>=2||pb)){im->base=b;im->cand=NULL;got=b;}   /* two copies at different places agree, or the two ways do */
        else if(b&&mc7_tm_answer(im,b))got=b;         /* one copy: a second upload must say the same */
    }
    if(tried&&(ps==2||ccut))atomic_fetch_add_explicit(&mc7_tm_st_cut,1,memory_order_relaxed);
    unsigned long long q=atomic_fetch_add_explicit(&mc7_tm_st_search,1,memory_order_relaxed)+1;
    if(tried&&(q<=24||!(q&63)))LOGI("P47 mirror: search %llu for image 16384x%u (%u-byte texels, %u of its rows uploaded): %u guest-memory windows with %u fitting addresses; %u copies, %u probes, %u found from a copy's source and %u from what landed, best address %u votes, next %u, %.1f ms%s%s",
                                    q,im->rows,im->bpt,rows,windows,hits,ncs,nanc,nsrc,nlan,bv,rv,(double)(mc7_tm_now_us()-t0)/1000.0,got?" -> storage found":"",
                                    ps==2?" (time budget: the guest-memory pass goes on at the next search)":ccut?" (time budget: the copies' pass stopped, not again for uploads this big)":"");
    if(got)return 1;
    if(tried&&ps==2)return 2;
    return tried?0:-1;
}
/* The part of a host upload this module can look at: whole rows of an image of 16384-texel rows, as bytes it can read. 0 = not that. */
static int mc7_tm_scratch(uint64_t bh,const VkBufferImageCopy *r,const struct mc7_tm_img *im,const uint8_t **scr,uint32_t *row0,uint32_t *rows){
    uint32_t rl=r->bufferRowLength?r->bufferRowLength:r->imageExtent.width;
    if(r->imageOffset.x||r->imageExtent.width!=MC7_TM_ROW||rl!=MC7_TM_ROW||r->imageOffset.y<0||!r->imageExtent.height)return 0;
    *scr=mc7_tm_ptr(bh,r->bufferOffset,(uint64_t)r->imageExtent.height*MC7_TM_ROW*im->bpt,NULL);
    *row0=(uint32_t)r->imageOffset.y;*rows=r->imageExtent.height;
    return 1;
}
/* An image's storage is known: say so, note the copies seen into it, and put the whole storage into its rows once. Caller holds mc7_tm_mu. */
static void mc7_tm_learned(struct mc7_tm_img *im,int known){
    unsigned long long ln=atomic_fetch_add(&mc7_tm_st_learned,1)+1;
    if(known)atomic_fetch_add_explicit(&mc7_tm_st_known,1,memory_order_relaxed);
    if(!im->sbuf)mc7_tm_storage(im);
    mc7_tm_known_add(im);
    if(ln<=30)LOGI("P47 mirror: image 16384x%u (%u-byte texels) is guest memory %p%s: its GPU copies are mirrored into its rows, %llu ms and %u uploads after the image was made (%llu mapped)",
                   im->rows,im->bpt,(const void *)im->base,known?" (the storage of an image of its shape that is gone)":"",(unsigned long long)(mc7_tm_now_ms()-im->born),im->upl,ln);
    for(unsigned c=0;c<MC7_TM_RECENT&&c<mc7_tm_nrecent;c++){
        const struct mc7_tm_copy *cp=&mc7_tm_recent[c];
        if(cp->d)mc7_tm_range(im,cp->dbuf,cp->doff,cp->d,cp->n);
    }
    mc7_tm_full(im);
}
static VKAPI_ATTR VkResult VKAPI_CALL mc7_tm_alloc(VkDevice dev,const VkMemoryAllocateInfo *ai,const VkAllocationCallbacks *a,VkDeviceMemory *out){
    VkResult r=mc7_tm_n_alloc(dev,ai,a,out);
    if(r==VK_SUCCESS&&ai&&out&&*out){
        pthread_mutex_lock(&mc7_tm_mu);
        struct mc7_tm_mem *m=mc7_tm_mem_put((uint64_t)(uintptr_t)*out);
        if(m){m->size=ai->allocationSize;m->p=NULL;}
        pthread_mutex_unlock(&mc7_tm_mu);
    }
    return r;
}
/* b16: retire cached observations with their mapping/buffer, following
 * Core v2's dirty-span lifetime principle. No write protection or
 * signal handler: this bridge does not own the engine's dirty pages.
 * Caller holds mc7_tm_mu. Do not let reused addresses prove identity. */
static bool mc7_tm_retired_buf(uint64_t h,uint64_t mem,uint64_t buf){
    if(!h)return false;
    if(buf&&h==buf)return true;
    struct mc7_tm_buf *b=mc7_tm_buf_find(h);
    return mem&&b&&b->mem==mem;
}
static bool mc7_tm_retired_ptr(const uint8_t *p,const struct mc7_tm_mem *m){
    return p&&m&&m->p&&(uintptr_t)p>=(uintptr_t)m->p&&
        (uint64_t)((uintptr_t)p-(uintptr_t)m->p)<m->size;
}
static atomic_ullong mc7_tm_st_retired,mc7_tm_st_covered;
static void mc7_tm_retire(uint64_t mem,uint64_t buf){
    struct mc7_tm_mem *m=mem?mc7_tm_mem_find(mem):NULL;
    unsigned retired=0;
    for(unsigned k=0;k<MC7_TM_RECENT;k++){
        struct mc7_tm_copy *c=&mc7_tm_recent[k];
        if(c->d&&(mc7_tm_retired_buf(c->dbuf,mem,buf)||mc7_tm_retired_ptr(c->d,m))){
            memset(c,0,sizeof(*c));retired++;
        }
    }
    for(unsigned k=0;k<MC7_TM_DSTS;k++){
        struct mc7_tm_dst *c=&mc7_tm_dsts[k];
        if(c->d&&(mc7_tm_retired_buf(c->dbuf,mem,buf)||mc7_tm_retired_ptr(c->d,m))){
            memset(c,0,sizeof(*c));retired++;
        }
    }
    for(unsigned k=0;k<mc7_tm_nkn;){
        struct mc7_tm_known *kn=&mc7_tm_kn[k];
        if(mc7_tm_retired_buf(kn->buf,mem,buf)||mc7_tm_retired_ptr(kn->base,m)){
            mc7_tm_known_drop(k);retired++;
        }else k++;
    }
    for(unsigned i=0;i<mc7_tm_nimg;i++){
        struct mc7_tm_img *im=&mc7_tm_imgs[i];
        if(mc7_tm_retired_buf(im->sbuf,mem,buf)||mc7_tm_retired_ptr(im->base,m)){
            im->base=NULL;im->sbuf=im->soff=im->sn=0;
            im->nr=im->next=im->nsp=0;im->weak=im->weakbad=0;
            memset(im->pending,0,sizeof(im->pending));retired++;
        }
        for(unsigned k=0;k<im->nr;){
            if(mc7_tm_retired_buf(im->r[k].buf,mem,buf)){
                im->r[k]=im->r[im->nr-1];im->pending[k]=im->pending[im->nr-1];
                im->nr--;if(im->next>=im->nr)im->next=0;retired++;
            }else k++;
        }
        /* Search evidence may have depended on a retired observation.
         * Restart unfinished searches, without changing proven live images. */
        if(!im->base||mc7_tm_retired_ptr(im->cand,m)){
            im->cand=NULL;im->cand_upl=0;im->ps_at=0;im->ps_found=NULL;
            im->cs_cut=0;im->skip=0;im->tries=0;
        }
    }
    if(retired)atomic_fetch_add_explicit(&mc7_tm_st_retired,retired,memory_order_relaxed);
}
static VKAPI_ATTR void VKAPI_CALL mc7_tm_free(VkDevice dev,VkDeviceMemory mem,const VkAllocationCallbacks *a){
    if(mem){pthread_mutex_lock(&mc7_tm_mu);mc7_tm_retire((uint64_t)(uintptr_t)mem,0);mc7_tm_mem_del((uint64_t)(uintptr_t)mem);pthread_mutex_unlock(&mc7_tm_mu);}
    mc7_tm_n_free(dev,mem,a);
}
static void mc7_tm_mapped(VkDeviceMemory mem,VkDeviceSize off,VkDeviceSize size,void *p,int placed){
    pthread_mutex_lock(&mc7_tm_mu);
    struct mc7_tm_mem *m=mc7_tm_mem_find((uint64_t)(uintptr_t)mem);
    if(m){
        if(m->p)mc7_tm_retire((uint64_t)(uintptr_t)mem,0);
        /* Existing search windows use allocation size. Observe only
         * whole mappings; a partial map must never expose unmapped pages. */
        m->p=off==0&&(size==VK_WHOLE_SIZE||size==m->size)?(uint8_t *)p:NULL;
        m->placed=m->p?placed:0;
    }
    pthread_mutex_unlock(&mc7_tm_mu);
}
static void mc7_tm_unmapped(VkDeviceMemory mem){
    pthread_mutex_lock(&mc7_tm_mu);
    struct mc7_tm_mem *m=mc7_tm_mem_find((uint64_t)(uintptr_t)mem);
    if(m){mc7_tm_retire((uint64_t)(uintptr_t)mem,0);m->p=NULL;m->placed=0;}
    pthread_mutex_unlock(&mc7_tm_mu);
}
static VKAPI_ATTR VkResult VKAPI_CALL mc7_tm_map(VkDevice dev,VkDeviceMemory mem,VkDeviceSize off,VkDeviceSize size,VkMemoryMapFlags fl,void **pp){
    VkResult r=mc7_tm_n_map(dev,mem,off,size,fl,pp);
    if(r==VK_SUCCESS&&pp&&*pp)mc7_tm_mapped(mem,off,size,*pp,0);
    return r;
}
static VKAPI_ATTR VkResult VKAPI_CALL mc7_tm_map2(VkDevice dev,const VkMemoryMapInfoKHR *i,void **pp){
    VkResult r=mc7_tm_n_map2(dev,i,pp);
    if(r==VK_SUCCESS&&i&&pp&&*pp)mc7_tm_mapped(i->memory,i->offset,i->size,*pp,(i->flags&VK_MEMORY_MAP_PLACED_BIT_EXT)!=0);
    return r;
}
static VKAPI_ATTR VkResult VKAPI_CALL mc7_tm_map2khr(VkDevice dev,const VkMemoryMapInfoKHR *i,void **pp){
    VkResult r=mc7_tm_n_map2khr(dev,i,pp);
    if(r==VK_SUCCESS&&i&&pp&&*pp)mc7_tm_mapped(i->memory,i->offset,i->size,*pp,(i->flags&VK_MEMORY_MAP_PLACED_BIT_EXT)!=0);
    return r;
}
static VKAPI_ATTR void VKAPI_CALL mc7_tm_unmap(VkDevice dev,VkDeviceMemory mem){
    mc7_tm_unmapped(mem);
    mc7_tm_n_unmap(dev,mem);
}
static VKAPI_ATTR VkResult VKAPI_CALL mc7_tm_unmap2(VkDevice dev,const VkMemoryUnmapInfoKHR *i){
    if(i)mc7_tm_unmapped(i->memory);
    return mc7_tm_n_unmap2(dev,i);
}
static VKAPI_ATTR VkResult VKAPI_CALL mc7_tm_unmap2khr(VkDevice dev,const VkMemoryUnmapInfoKHR *i){
    if(i)mc7_tm_unmapped(i->memory);
    return mc7_tm_n_unmap2khr(dev,i);
}
static void mc7_tm_bound(VkBuffer b,VkDeviceMemory m,VkDeviceSize off){
    pthread_mutex_lock(&mc7_tm_mu);
    struct mc7_tm_buf *e=mc7_tm_buf_put((uint64_t)(uintptr_t)b);
    if(e){e->mem=(uint64_t)(uintptr_t)m;e->off=off;}
    pthread_mutex_unlock(&mc7_tm_mu);
}
static VKAPI_ATTR VkResult VKAPI_CALL mc7_tm_bind(VkDevice dev,VkBuffer b,VkDeviceMemory m,VkDeviceSize off){
    VkResult r=mc7_tm_n_bind(dev,b,m,off);
    if(r==VK_SUCCESS)mc7_tm_bound(b,m,off);
    return r;
}
static VKAPI_ATTR VkResult VKAPI_CALL mc7_tm_bind2(VkDevice dev,uint32_t n,const VkBindBufferMemoryInfo *bi){
    VkResult r=mc7_tm_n_bind2(dev,n,bi);
    if(r==VK_SUCCESS&&bi)for(uint32_t i=0;i<n;i++)mc7_tm_bound(bi[i].buffer,bi[i].memory,bi[i].memoryOffset);
    return r;
}
static VKAPI_ATTR VkResult VKAPI_CALL mc7_tm_bind2khr(VkDevice dev,uint32_t n,const VkBindBufferMemoryInfo *bi){
    VkResult r=mc7_tm_n_bind2khr(dev,n,bi);
    if(r==VK_SUCCESS&&bi)for(uint32_t i=0;i<n;i++)mc7_tm_bound(bi[i].buffer,bi[i].memory,bi[i].memoryOffset);
    return r;
}
static VKAPI_ATTR VkResult VKAPI_CALL mc7_tm_cimg(VkDevice dev,const VkImageCreateInfo *ci,const VkAllocationCallbacks *a,VkImage *out){
    VkResult r=mc7_tm_n_cimg(dev,ci,a,out);
    if(r==VK_SUCCESS&&ci&&out&&*out&&ci->imageType==VK_IMAGE_TYPE_2D&&ci->extent.width==MC7_TM_ROW&&ci->extent.height>=1&&
       ci->mipLevels==1&&ci->arrayLayers==1&&ci->samples==VK_SAMPLE_COUNT_1_BIT){
        uint32_t bpt=mc7_tm_bpt(ci->format);
        if(bpt&&(uint64_t)ci->extent.height*MC7_TM_ROW*bpt>MC7_TM_MAXBYTES){
            static atomic_int said;
            if(atomic_fetch_add(&said,1)<4)LOGI("P47 mirror: image 16384x%u (%u-byte texels, %llu MiB of rows) is not followed: too big",ci->extent.height,bpt,(unsigned long long)((uint64_t)ci->extent.height*MC7_TM_ROW*bpt>>20));
        }
        if(bpt&&(uint64_t)ci->extent.height*MC7_TM_ROW*bpt<=MC7_TM_MAXBYTES){   /* the searches read the whole image: not the big ones */
            pthread_mutex_lock(&mc7_tm_mu);
            mc7_tm_dev=dev;
            if(mc7_tm_nimg<MC7_TM_IMGS){
                struct mc7_tm_img *im=&mc7_tm_imgs[mc7_tm_nimg++];
                memset(im,0,sizeof(*im));
                im->h=(uint64_t)(uintptr_t)*out;im->bpt=bpt;im->rows=ci->extent.height;im->layout=VK_IMAGE_LAYOUT_GENERAL;im->born=mc7_tm_now_ms();
            }
            pthread_mutex_unlock(&mc7_tm_mu);
        }
    }
    return r;
}
static VKAPI_ATTR void VKAPI_CALL mc7_tm_dimg(VkDevice dev,VkImage img,const VkAllocationCallbacks *a){
    pthread_mutex_lock(&mc7_tm_mu);
    for(unsigned i=0;i<mc7_tm_nimg;i++)if(mc7_tm_imgs[i].h==(uint64_t)(uintptr_t)img){mc7_tm_imgs[i]=mc7_tm_imgs[--mc7_tm_nimg];break;}
    pthread_mutex_unlock(&mc7_tm_mu);
    mc7_tm_n_dimg(dev,img,a);
}
static VKAPI_ATTR void VKAPI_CALL mc7_tm_dbuf(VkDevice dev,VkBuffer b,const VkAllocationCallbacks *a){
    uint64_t h=(uint64_t)(uintptr_t)b;
    pthread_mutex_lock(&mc7_tm_mu);
    mc7_tm_retire(0,h);
    mc7_tm_buf_del(h);
    pthread_mutex_unlock(&mc7_tm_mu);
    mc7_tm_n_dbuf(dev,b,a);
}
/* Every GPU buffer copy: what lands in a mapped image's storage is noted for the next render pass; a copy of 4 KiB or more is
 * remembered while an image's storage is still not known. */
static void mc7_tm_note_write(VkBuffer src,VkBuffer dst,uint64_t soff,uint64_t doff,uint64_t n){
    uint64_t sb=(uint64_t)(uintptr_t)src,db=(uint64_t)(uintptr_t)dst;
    if(!n||n==VK_WHOLE_SIZE)return;
    atomic_fetch_add_explicit(&mc7_tm_st_copies,1,memory_order_relaxed);
    pthread_mutex_lock(&mc7_tm_mu);
    if(mc7_tm_nimg){
        int placed=0;
        const uint8_t *d=mc7_tm_ptr(db,doff,n,&placed);
        if(n>=MC7_TM_MIN){
            unsigned long long big=atomic_fetch_add_explicit(&mc7_tm_st_big,1,memory_order_relaxed)+1;
            if(!d)atomic_fetch_add_explicit(&mc7_tm_st_nomap,1,memory_order_relaxed);
            if(big<=6)LOGI("P47 mirror: GPU write of %llu bytes: destination %s, source %s",(unsigned long long)n,d?(placed?"guest memory":"mapped, not placed"):"has no CPU mapping",
                           sb?(mc7_tm_ptr(sb,soff,n,NULL)?"readable":"has no CPU mapping"):"none (fill or update)");
        }
        if(d&&placed){
            int unknown=0;
            for(unsigned i=0;i<mc7_tm_nimg;i++){
                struct mc7_tm_img *im=&mc7_tm_imgs[i];
                if(im->base)mc7_tm_range(im,db,doff,d,n);else unknown=1;
            }
            if(unknown&&n>=MC7_TM_MIN&&sb)mc7_tm_remember(db,doff,d,mc7_tm_ptr(sb,soff,n,NULL),n);
            else if(unknown&&n>=MC7_TM_SMALL){
                struct mc7_tm_dst *w=&mc7_tm_dsts[mc7_tm_ndst++%MC7_TM_DSTS];
                w->d=d;w->dbuf=db;w->n=n;
            }
        }
    }
    pthread_mutex_unlock(&mc7_tm_mu);
}
static void mc7_tm_note_copy(VkBuffer src,VkBuffer dst,const VkBufferCopy *r){
    mc7_tm_note_write(src,dst,r->srcOffset,r->dstOffset,r->size);
}
static VKAPI_ATTR void VKAPI_CALL mc7_tm_fill(VkCommandBuffer cb,VkBuffer b,VkDeviceSize off,VkDeviceSize size,uint32_t data){
    mc7_tm_note_write(VK_NULL_HANDLE,b,0,off,size);
    mc7_tm_n_fill(cb,b,off,size,data);
}
static VKAPI_ATTR void VKAPI_CALL mc7_tm_upd(VkCommandBuffer cb,VkBuffer b,VkDeviceSize off,VkDeviceSize size,const void *data){
    mc7_tm_note_write(VK_NULL_HANDLE,b,0,off,size);
    mc7_tm_n_upd(cb,b,off,size,data);
}
static VKAPI_ATTR void VKAPI_CALL mc7_tm_cbuf(VkCommandBuffer cb,VkBuffer src,VkBuffer dst,uint32_t n,const VkBufferCopy *r){
    if(r)for(uint32_t i=0;i<n;i++)mc7_tm_note_copy(src,dst,&r[i]);
    mc7_tm_n_cbuf(cb,src,dst,n,r);
}
static void mc7_tm_note_copy2(const VkCopyBufferInfo2 *i){
    if(!i||!i->pRegions)return;
    for(uint32_t k=0;k<i->regionCount;k++){
        VkBufferCopy r={i->pRegions[k].srcOffset,i->pRegions[k].dstOffset,i->pRegions[k].size};
        mc7_tm_note_copy(i->srcBuffer,i->dstBuffer,&r);
    }
}
static VKAPI_ATTR void VKAPI_CALL mc7_tm_cbuf2(VkCommandBuffer cb,const VkCopyBufferInfo2 *i){
    mc7_tm_note_copy2(i);mc7_tm_n_cbuf2(cb,i);
}
static VKAPI_ATTR void VKAPI_CALL mc7_tm_cbuf2khr(VkCommandBuffer cb,const VkCopyBufferInfo2 *i){
    mc7_tm_note_copy2(i);mc7_tm_n_cbuf2khr(cb,i);
}
/* 118.40.104: an image taken without proof is not mirrored until an upload agrees with that storage. In the 103 test a second 16384x16
 * image of 8-byte texels was taken for the storage of the first (still alive, its own texture) and stayed unchecked for 1373 uploads (they
 * never held two probes): the mirror wrote the first one's bytes into its rows, the crowd's wrong colours. Its ranges wait, and are put
 * in once it is checked. */
/* An image taken for a known storage without proof: the first upload with something in it must agree with guest memory there (one probe
 * is enough), else it is not that storage and is let go (its ranges too; the host's uploads put its own bytes back). Caller holds mc7_tm_mu. */
static void mc7_tm_check_weak(struct mc7_tm_img *im,const uint8_t *scr,uint64_t hn,uint64_t io0){
    uint32_t soff[MC7_TM_NPROBE];uint8_t pr[MC7_TM_NPROBE][MC7_TM_PROBE];
    const unsigned np=mc7_tm_probes_spread_d(scr,hn,MC7_TM_NPROBE,soff,pr,4);
    if(!np)return;
    unsigned m=0;
    for(unsigned j=0;j<np;j++){
        const uint8_t *q=mc7_tm_ptr(im->sbuf,im->soff+io0+soff[j],MC7_TM_PROBE,NULL);
        if(q&&!memcmp(q,pr[j],MC7_TM_PROBE))m++;
    }
    if(m){im->weak=0;return;}
    if(np<2)return;
    if(++im->weakbad<3)return;
    static atomic_uint nlog;
    if(atomic_fetch_add_explicit(&nlog,1,memory_order_relaxed)<8)
        LOGI("P47 mirror: image 16384x%u was taken for storage %p before its upload said anything; now it says otherwise three times: let go",im->rows,(const void *)im->base);
    im->base=NULL;im->sbuf=0;im->nr=0;im->next=0;im->weak=0;im->weakbad=0;im->cand=NULL;
}
/* The host's own upload of rows into an image of 16384-texel rows: learn where the image is, and mark the mirrored ranges again,
 * since this upload may hold older bytes than the GPU copies wrote. */
/* 118.40.103: the host's upload of a mapped image comes from the pool buffer itself (the GPU's bytes, in GPU order) instead of its
 * staging copy of the CPU's view, which for the ring slot the GPU is writing in this frame holds the slot's old bytes. The mirror put the
 * new rows back only at the next render pass that is not a resumed one, so a draw between the two (a pass the host suspends around its
 * uploads, 4506 uploads of the 16384x34 rows in 187 s in the 102 test) saw the old crowd: the crowd full in one frame and thin in the
 * next. MC7_TM_POOL_UPLOAD=0 keeps the host's bytes. */
static int mc7_tm_pool_upload_on(void){
    static atomic_int st=-1;int v=atomic_load(&st);
    if(v<0){const char *e=getenv("MC7_TM_POOL_UPLOAD");v=!(e&&!strcmp(e,"0"));atomic_store(&st,v);
        LOGI("P53 mirror: host uploads of a mapped crowd image read the pool buffer (the GPU's bytes): %s (MC7_TM_POOL_UPLOAD=0 off)",v?"on":"off");}
    return v;
}
static atomic_ullong mc7_tm_st_poolup;
static VKAPI_ATTR void VKAPI_CALL mc7_tm_up(VkCommandBuffer cb,VkBuffer buf,VkImage img,VkImageLayout l,uint32_t n,const VkBufferImageCopy *r){
    enum { PU_MAX=16 };
    VkBufferImageCopy pr[PU_MAX*3];unsigned npr=0;VkBuffer pbuf=VK_NULL_HANDLE;int pool=0;
    if(r&&n){
        uint64_t ih=(uint64_t)(uintptr_t)img,bh=(uint64_t)(uintptr_t)buf;
        pthread_mutex_lock(&mc7_tm_mu);
        struct mc7_tm_img *im=mc7_tm_img_find(ih);
        if(im){
            unsigned long long nup=atomic_fetch_add_explicit(&mc7_tm_st_uploads,1,memory_order_relaxed)+1;
            if(nup<=4)LOGI("P47 mirror: host upload into image 16384x%u: %u region(s), first at row %d with %u rows, row length %u, buffer %s",im->rows,n,r[0].imageOffset.y,
                           r[0].imageExtent.height,r[0].bufferRowLength,mc7_tm_ptr(bh,r[0].bufferOffset,1,NULL)?"readable":"has no CPU mapping");
            im->layout=l;im->aspect=r[0].imageSubresource.aspectMask;im->upl++;
            for(uint32_t k=0;k<n&&!im->base&&mc7_tm_nkn;k++){      /* a storage found for an image of this shape before: the same one? */
                const uint8_t *scr=NULL;uint32_t row0=0,rows=0;
                if(mc7_tm_scratch(bh,&r[k],im,&scr,&row0,&rows)&&scr&&mc7_tm_try_known(im,scr,(uint64_t)rows*MC7_TM_ROW*im->bpt,(uint64_t)row0*MC7_TM_ROW*im->bpt))mc7_tm_learned(im,1);
            }
            if(!im->base&&(mc7_tm_nrecent||mc7_tm_ndst)){
                const uint64_t t0=mc7_tm_now_us();
                if(im->skip)im->skip--;
                else if(mc7_tm_pace_on()&&t0<atomic_load_explicit(&mc7_tm_search_next_us,memory_order_relaxed))
                    atomic_fetch_add_explicit(&mc7_tm_st_paced,1,memory_order_relaxed);   /* the last search was long: the next upload asks */
                else{
                    int searched=0,going=0;
                    const uint64_t us=mc7_tm_slice_us(),dl=us?t0+us:0;   /* 118.40.122: one deadline for the upload's regions */
                    for(uint32_t k=0;k<n&&!im->base&&!going;k++){
                        const uint8_t *scr=NULL;uint32_t row0=0,rows=0;
                        if(!mc7_tm_scratch(bh,&r[k],im,&scr,&row0,&rows))continue;
                        if(!scr){
                            if(atomic_fetch_add_explicit(&mc7_tm_st_noscr,1,memory_order_relaxed)<2)LOGI("P47 mirror: the host's upload buffer of image 16384x%u has no CPU mapping: the storage cannot be found",im->rows);
                            continue;
                        }
                        int got=mc7_tm_learn(im,scr,row0,rows,dl);
                        if(got>=0)searched=1;
                        if(got==2)going=1;
                        if(got==1)mc7_tm_learned(im,0);
                    }
                    if(searched){const uint64_t t1=mc7_tm_now_us();mc7_tm_search_done(t1,t1-t0);}
                    if(going&&!im->base)im->skip=0;                   /* a pass under way: not a search without an answer, the next upload goes on */
                    else if(searched&&!im->base){
                        unsigned long long t=atomic_fetch_add(&mc7_tm_st_tries,1)+1;
                        if(im->cand)im->skip=0;                       /* one search has answered: ask again at the next upload */
                        else{im->tries++;im->skip=im->tries>=48?255:im->tries<3?(1u<<im->tries)-1:7;atomic_fetch_add(&mc7_tm_st_fail,1);}   /* after 48 searches without an answer: one in 256 uploads */
                        if(t<=12)LOGI("P47 mirror: image 16384x%u: where it is is not settled (%s; unanswered searches %u)",im->rows,im->cand?"one search gave an address, a second must agree":"no search gave an address",im->tries);
                    }
                }
            }
            for(uint32_t k=0;k<n&&im->base&&im->weak&&im->sbuf;k++){   /* taken without proof: checked now */
                const uint8_t *scr=NULL;uint32_t row0=0,rows=0;
                if(mc7_tm_scratch(bh,&r[k],im,&scr,&row0,&rows)&&scr)mc7_tm_check_weak(im,scr,(uint64_t)rows*MC7_TM_ROW*im->bpt,(uint64_t)row0*MC7_TM_ROW*im->bpt);
            }
            /* every region whole rows inside the known storage: the same rows, read from the pool buffer */
            if(!mc7_tm_n_bar&&mc7_tm_dev)mc7_tm_n_bar=(PFN_vkCmdPipelineBarrier)r56_cached_proc(mc7_tm_dev,"vkCmdPipelineBarrier");
            if(im->base&&!im->weak&&im->sbuf&&im->sn&&n<=PU_MAX&&mc7_tm_n_bar&&mc7_tm_pool_upload_on()){
                const uint64_t pitch=(uint64_t)MC7_TM_ROW*im->bpt;
                pool=1;
                for(uint32_t k=0;k<n&&pool;k++){
                    const uint32_t rl=r[k].bufferRowLength?r[k].bufferRowLength:r[k].imageExtent.width;
                    const uint64_t io=(uint64_t)(uint32_t)r[k].imageOffset.y*pitch,nb=(uint64_t)r[k].imageExtent.height*pitch;
                    if(r[k].imageOffset.x||r[k].imageOffset.y<0||r[k].imageOffset.z||r[k].imageExtent.width!=MC7_TM_ROW||rl!=MC7_TM_ROW||
                       r[k].imageExtent.depth!=1||!r[k].imageExtent.height||io+nb>im->sn){pool=0;break;}
                    unsigned c=mc7_tm_regions(&pr[npr],im->soff+io,io,nb,im->bpt,im->rows,r[k].imageSubresource.aspectMask);
                    if(!c){pool=0;break;}
                    npr+=c;
                }
                if(pool)pbuf=(VkBuffer)(uintptr_t)im->sbuf;
            }
            /* 118.40.105: an upload taken from the pool buffer already holds the GPU's bytes of the rows it writes, and leaves the other rows as
             * they were: its rows are not copied in again before the next pass (in the 104 test the mirror copied ~450 MiB/s, most of it the
             * same rows as these uploads). An upload of the host's own bytes still puts every range back. */
            if(!pool){
                if(im->base)for(unsigned k=0;k<im->nr;k++){im->pending[k]=1;atomic_store_explicit(&mc7_tm_dirty,1,memory_order_release);}
                for(uint32_t k=0;k<n&&im->base&&im->sbuf;k++){          /* the rows it uploaded: from the pool buffer again */
                    const uint8_t *scr=NULL;uint32_t row0=0,rows=0;
                    if(mc7_tm_scratch(bh,&r[k],im,&scr,&row0,&rows))mc7_tm_span(im,row0,rows);
                }
            }
        }
        pthread_mutex_unlock(&mc7_tm_mu);
    }
    if(pool&&npr){
        PFN_vkCmdPipelineBarrier bar=mc7_tm_n_bar;
        if(!bar&&mc7_tm_dev)bar=(PFN_vkCmdPipelineBarrier)r56_cached_proc(mc7_tm_dev,"vkCmdPipelineBarrier");
        if(bar){
            /* the GPU's copies into the storage earlier in this command buffer are done before the rows are read */
            const VkPipelineStageFlags work=VK_PIPELINE_STAGE_ALL_GRAPHICS_BIT|VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT|VK_PIPELINE_STAGE_TRANSFER_BIT;
            VkMemoryBarrier pre={VK_STRUCTURE_TYPE_MEMORY_BARRIER,NULL,VK_ACCESS_TRANSFER_WRITE_BIT|VK_ACCESS_SHADER_WRITE_BIT,VK_ACCESS_TRANSFER_READ_BIT};
            bar(cb,work,VK_PIPELINE_STAGE_TRANSFER_BIT,0,1,&pre,0,NULL,0,NULL);
            unsigned long long k=atomic_fetch_add(&mc7_tm_st_poolup,1)+1;
            if(k<=4||!(k&4095u))LOGI("P53 mirror: host upload %llu of a crowd image taken from the pool buffer (%u regions)",k,npr);
            mc7_tm_n_up(cb,pbuf,img,l,npr,pr);
            return;
        }
    }
    mc7_tm_n_up(cb,buf,img,l,n,r);
}
/* Where each followed image stands, now and then (so a log says which are mapped, since when, and how many ranges they carry). */
static void mc7_tm_state_log(void){
    static atomic_uint lines;
    const uint64_t now=mc7_tm_now_ms();
    pthread_mutex_lock(&mc7_tm_mu);
    for(unsigned i=0;i<mc7_tm_nimg;i++){
        const struct mc7_tm_img *im=&mc7_tm_imgs[i];
        if(atomic_fetch_add_explicit(&lines,1,memory_order_relaxed)>=160)break;
        LOGI("P47 mirror: image 16384x%u (%u-byte texels): %s, made %llu ms ago, %u host uploads, %u ranges, %u searches without an answer%s",
             im->rows,im->bpt,im->base?(im->weak?"mapped (not checked yet)":"mapped"):"not mapped",(unsigned long long)(now-im->born),im->upl,im->nr,im->tries,
             im->cand?" (one answer, a second must agree)":"");
    }
    pthread_mutex_unlock(&mc7_tm_mu);
}
/* Before a render pass begins: copy the noted ranges from the pool buffer into the image rows, in GPU order. */
/* A later complete span already copies the identical bytes from
 * the same pool buffer. Omit only a fully covered pending range.
 * No holes, cross-buffer guesses, CPU equality or fence removal. */
static bool mc7_tm_span_covers(const struct mc7_tm_img *im,const struct mc7_tm_range *r){
    if(!im->base||!im->sbuf||r->buf!=im->sbuf||r->boff<im->soff||
       r->boff-im->soff!=r->io||!r->n||r->io>=im->sn||r->n>im->sn-r->io)return false;
    for(unsigned k=0;k<im->nsp;k++)
        if(r->io>=im->spio[k]&&r->io-im->spio[k]<=im->spn[k]&&
           r->n<=im->spn[k]-(r->io-im->spio[k]))return true;
    return false;
}
static void mc7_tm_replay(VkCommandBuffer cb){
    unsigned long long passes=atomic_fetch_add_explicit(&mc7_tm_st_passes,1,memory_order_relaxed)+1;
    if(!(passes%12000))mc7_tm_state_log();
    if(!(passes%6000))
        LOGI("P47 mirror: %llu GPU buffer copies seen (%llu of 16 KiB or more, %llu of them with no CPU mapping), %llu row uploads of the host, %llu images mapped (%llu of them at once, from a storage found before) of %u followed now, %llu refreshes (%llu KiB), %llu searches without an answer; %llu searches took %.0f ms (longest %.1f), %llu uploads passed while paced",
             (unsigned long long)atomic_load(&mc7_tm_st_copies),(unsigned long long)atomic_load(&mc7_tm_st_big),(unsigned long long)atomic_load(&mc7_tm_st_nomap),
             (unsigned long long)atomic_load(&mc7_tm_st_uploads),(unsigned long long)atomic_load(&mc7_tm_st_learned),(unsigned long long)atomic_load(&mc7_tm_st_known),mc7_tm_nimg,
             (unsigned long long)atomic_load(&mc7_tm_st_replays),(unsigned long long)atomic_load(&mc7_tm_st_kib),(unsigned long long)atomic_load(&mc7_tm_st_fail),
             (unsigned long long)atomic_load(&mc7_tm_st_search),(double)atomic_load(&mc7_tm_search_us)/1000.0,(double)atomic_load(&mc7_tm_search_max_us)/1000.0,
             (unsigned long long)atomic_load(&mc7_tm_st_paced));
    if(!(passes%6000)&&atomic_load(&mc7_tm_st_cut))
        LOGI("P47 mirror: %llu searches stopped at their time budget (%llu us; the pass went on at the next one)",(unsigned long long)atomic_load(&mc7_tm_st_cut),(unsigned long long)mc7_tm_slice_us());
    if(!atomic_load_explicit(&mc7_tm_dirty,memory_order_acquire))return;
    PFN_vkCmdCopyBufferToImage cp=mc7_tm_n_up;
    PFN_vkCmdPipelineBarrier bar=mc7_tm_n_bar;
    if(!bar&&mc7_tm_dev)bar=(PFN_vkCmdPipelineBarrier)r56_cached_proc(mc7_tm_dev,"vkCmdPipelineBarrier");
    if(!cp||!bar)return;
    struct job{VkBuffer buf;VkImage img;VkImageLayout layout;uint32_t n;VkBufferImageCopy r[3];} jobs[MC7_TM_JOBS];
    unsigned nj=0,left=0;uint64_t bytes=0;
    /* The lock is kept while the commands are recorded: a destroy of one of these images or buffers waits for them (it is the host's call
     * that comes first, the driver's own destroy is held back by MC7_DEFER_DESTROY) */
    pthread_mutex_lock(&mc7_tm_mu);
    unsigned pending_total=0;
    for(unsigned i=0;i<mc7_tm_nimg;i++){
        const struct mc7_tm_img *im=&mc7_tm_imgs[i];
        if(im->weak)continue;
        pending_total+=im->nsp;
        for(unsigned k=0;k<im->nr;k++)pending_total+=!!im->pending[k];
    }
    for(unsigned i=0;i<mc7_tm_nimg&&!left;i++){
        struct mc7_tm_img *im=&mc7_tm_imgs[i];
        if(im->weak)continue;                          /* 118.40.104: not checked yet, see mc7_tm_check_weak: its ranges wait */
        for(unsigned k=0;k<im->nr;){
            if(!im->pending[k]){k++;continue;}
            if(nj==MC7_TM_JOBS){left=1;break;}
            struct job *j=&jobs[nj];
            const int once=im->r[k].once;
            bool covered=pending_total<=MC7_TM_JOBS&&mc7_tm_span_covers(im,&im->r[k]);
            j->n=covered?0:mc7_tm_regions(j->r,im->r[k].boff,im->r[k].io,im->r[k].n,im->bpt,im->rows,im->aspect);
            if(covered)atomic_fetch_add_explicit(&mc7_tm_st_covered,im->r[k].n,memory_order_relaxed);
            if(j->n){
                j->buf=(VkBuffer)(uintptr_t)im->r[k].buf;j->img=(VkImage)(uintptr_t)im->h;j->layout=im->layout;
                bytes+=im->r[k].n;nj++;
            }
            if(once){                                  /* a one-time range goes: the last one takes its place and is looked at next */
                im->r[k]=im->r[im->nr-1];im->pending[k]=im->pending[im->nr-1];im->nr--;
                if(im->next>=im->nr)im->next=0;
            }else{im->pending[k]=0;k++;}
        }
    }
    for(unsigned i=0;i<mc7_tm_nimg&&!left;i++){
        struct mc7_tm_img *im=&mc7_tm_imgs[i];
        if(im->weak)continue;
        for(unsigned k=0;k<im->nsp;){
            if(nj==MC7_TM_JOBS){left=1;break;}
            struct job *j=&jobs[nj];
            j->n=im->base&&im->sbuf?mc7_tm_regions(j->r,im->soff+im->spio[k],im->spio[k],im->spn[k],im->bpt,im->rows,im->aspect):0;
            if(j->n){j->buf=(VkBuffer)(uintptr_t)im->sbuf;j->img=(VkImage)(uintptr_t)im->h;j->layout=im->layout;bytes+=im->spn[k];nj++;}
            im->spio[k]=im->spio[im->nsp-1];im->spn[k]=im->spn[im->nsp-1];im->nsp--;
        }
    }
    atomic_store_explicit(&mc7_tm_dirty,left,memory_order_release);
    if(nj){
        const VkPipelineStageFlags work=VK_PIPELINE_STAGE_ALL_GRAPHICS_BIT|VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT|VK_PIPELINE_STAGE_TRANSFER_BIT;
        VkMemoryBarrier pre={VK_STRUCTURE_TYPE_MEMORY_BARRIER,NULL,VK_ACCESS_TRANSFER_WRITE_BIT|VK_ACCESS_SHADER_WRITE_BIT,VK_ACCESS_TRANSFER_READ_BIT|VK_ACCESS_TRANSFER_WRITE_BIT};
        VkMemoryBarrier post={VK_STRUCTURE_TYPE_MEMORY_BARRIER,NULL,VK_ACCESS_TRANSFER_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_TRANSFER_READ_BIT};
        bar(cb,work,VK_PIPELINE_STAGE_TRANSFER_BIT,0,1,&pre,0,NULL,0,NULL);
        for(unsigned i=0;i<nj;i++)cp(cb,jobs[i].buf,jobs[i].img,jobs[i].layout,jobs[i].n,jobs[i].r);
        bar(cb,VK_PIPELINE_STAGE_TRANSFER_BIT,work,0,1,&post,0,NULL,0,NULL);
    }
    pthread_mutex_unlock(&mc7_tm_mu);
    if(!nj)return;
    unsigned long long k=atomic_fetch_add(&mc7_tm_st_replays,1)+1;
    atomic_fetch_add(&mc7_tm_st_kib,bytes>>10);
    if(k<=4||!(k&2047u))LOGI("P47 mirror: refresh %llu: %u ranges (%llu KiB) copied from the pool buffers into the crowd's rows before a pass; b16 retired=%llu covered_KiB=%llu",k,nj,(unsigned long long)(bytes>>10),(unsigned long long)atomic_load(&mc7_tm_st_retired),(unsigned long long)(atomic_load(&mc7_tm_st_covered)>>10));
}
static VKAPI_ATTR void VKAPI_CALL mc7_tm_begin(VkCommandBuffer cb,const VkRenderingInfo *ri){
    if(!ri||!(ri->flags&VK_RENDERING_RESUMING_BIT))mc7_tm_replay(cb);
    mc7_tm_n_begin(cb,ri);
}
static VKAPI_ATTR void VKAPI_CALL mc7_tm_beginkhr(VkCommandBuffer cb,const VkRenderingInfo *ri){
    if(!ri||!(ri->flags&VK_RENDERING_RESUMING_BIT))mc7_tm_replay(cb);
    mc7_tm_n_beginkhr(cb,ri);
}
static VKAPI_ATTR void VKAPI_CALL mc7_tm_rp(VkCommandBuffer cb,const VkRenderPassBeginInfo *bi,VkSubpassContents c){
    mc7_tm_replay(cb);mc7_tm_n_rp(cb,bi,c);
}
static VKAPI_ATTR void VKAPI_CALL mc7_tm_rp2(VkCommandBuffer cb,const VkRenderPassBeginInfo *bi,const VkSubpassBeginInfo *sb){
    mc7_tm_replay(cb);mc7_tm_n_rp2(cb,bi,sb);
}
static VKAPI_ATTR void VKAPI_CALL mc7_tm_rp2khr(VkCommandBuffer cb,const VkRenderPassBeginInfo *bi,const VkSubpassBeginInfo *sb){
    mc7_tm_replay(cb);mc7_tm_n_rp2khr(cb,bi,sb);
}
static PFN_vkVoidFunction mc7_tm_wrap(const char *name,PFN_vkVoidFunction f){
    if(!f||!name||!mc7_tm_on())return f;
    if(!strcmp(name,"vkCmdPipelineBarrier")){mc7_tm_n_bar=(PFN_vkCmdPipelineBarrier)f;return f;}
#define TM(n,nat,my) if(!strcmp(name,n)){nat=(__typeof__(nat))f;return (PFN_vkVoidFunction)my;}
    TM("vkAllocateMemory",mc7_tm_n_alloc,mc7_tm_alloc)
    TM("vkFreeMemory",mc7_tm_n_free,mc7_tm_free)
    TM("vkMapMemory",mc7_tm_n_map,mc7_tm_map)
    TM("vkMapMemory2",mc7_tm_n_map2,mc7_tm_map2)
    TM("vkMapMemory2KHR",mc7_tm_n_map2khr,mc7_tm_map2khr)
    TM("vkUnmapMemory",mc7_tm_n_unmap,mc7_tm_unmap)
    TM("vkUnmapMemory2",mc7_tm_n_unmap2,mc7_tm_unmap2)
    TM("vkUnmapMemory2KHR",mc7_tm_n_unmap2khr,mc7_tm_unmap2khr)
    TM("vkBindBufferMemory",mc7_tm_n_bind,mc7_tm_bind)
    TM("vkBindBufferMemory2",mc7_tm_n_bind2,mc7_tm_bind2)
    TM("vkBindBufferMemory2KHR",mc7_tm_n_bind2khr,mc7_tm_bind2khr)
    TM("vkCreateImage",mc7_tm_n_cimg,mc7_tm_cimg)
    TM("vkDestroyImage",mc7_tm_n_dimg,mc7_tm_dimg)
    TM("vkDestroyBuffer",mc7_tm_n_dbuf,mc7_tm_dbuf)
    TM("vkCmdCopyBuffer",mc7_tm_n_cbuf,mc7_tm_cbuf)
    TM("vkCmdCopyBuffer2",mc7_tm_n_cbuf2,mc7_tm_cbuf2)
    TM("vkCmdCopyBuffer2KHR",mc7_tm_n_cbuf2khr,mc7_tm_cbuf2khr)
    TM("vkCmdFillBuffer",mc7_tm_n_fill,mc7_tm_fill)
    TM("vkCmdUpdateBuffer",mc7_tm_n_upd,mc7_tm_upd)
    TM("vkCmdCopyBufferToImage",mc7_tm_n_up,mc7_tm_up)
    TM("vkCmdBeginRendering",mc7_tm_n_begin,mc7_tm_begin)
    TM("vkCmdBeginRenderingKHR",mc7_tm_n_beginkhr,mc7_tm_beginkhr)
    TM("vkCmdBeginRenderPass",mc7_tm_n_rp,mc7_tm_rp)
    TM("vkCmdBeginRenderPass2",mc7_tm_n_rp2,mc7_tm_rp2)
    TM("vkCmdBeginRenderPass2KHR",mc7_tm_n_rp2khr,mc7_tm_rp2khr)
#undef TM
    return f;
}
