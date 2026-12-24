/* SPDX-License-Identifier: GPL-3.0-or-later
 * P110 (118.40.192): texture uploads and image copies recorded one after another share their barriers.
 *
 * Every upload of a BC texture is four steps on the GPU (copy to scratch, convert, copy to the image) with a full barrier before each, and the
 * host adds one more after each copy the game asks for. In the run of 191 Sparking! ZERO recorded 1961 of them in one submission, about 2 MB
 * in all: some 8000 points where the whole GPU empties, more than 6 s of it, and the host closed the game as hung. The stalls of 2-4 s in both
 * games followed 500-2400 small uploads the same way (about 3 ms each, whatever their size).
 *
 * The same for the game's copies from image to image: one frame of an FC 27 match had 125 of them in a row, 4.4 ms of its 24.2 on the GPU, each
 * with the host's full barrier after it.
 *
 * Here an upload the driver can take is kept, not recorded. The next command that is not an upload, or a barrier between two uploads, records
 * all of them: one barrier, every copy to scratch, one barrier, every conversion, one barrier, every copy to its image, one barrier. The
 * shaders, their constants and the bytes written are those of bc_copy_batch.
 *
 * What makes that the same as the order asked for:
 *  - every vkCmd* the host gets from this driver goes through a wrapper that records the kept uploads first; a name not listed here gets one
 *    made for it (mc7_any_cmd.h, 118.40.193: in 192 such a name turned P110 off, and the phone's Vulkan loader asks for all of them, so it
 *    never ran there). Draws are not wrapped: they are only recorded inside a pass, which starts with a wrapped command, and an upload
 *    cannot be recorded inside one;
 *  - nothing kept writes a texel another kept one reads or writes, nor reads one another writes (p110_conflict records the group first);
 *  - a memory barrier between uploads is made after the group, for every stage and access; an image barrier from UNDEFINED for an image no
 *    kept upload writes is made in the group's first barrier, any other barrier records the group first;
 *  - images 16384 texels wide (the crowd's tables) never enter, so the mirror sees its uploads as before.
 * MC7_UP_GROUP=0: every upload on its own, as before. */
#pragma once
#include "mc7_any_cmd.h"
enum { P110_MAX=512,P110_IMG=256,P110_COPIES=256,P110_REGIONS=64 };
#define P110_REGION_BYTES (2ull<<20)   /* scratch of one region; a larger one is recorded on its own */
#define P110_GROUP_BYTES (4ull<<20)
enum p110_kind { P110_NATIVE=0,P110_ASTC,P110_TEXELS,P110_COPY };
/* What one of them reads or writes of an image: a rectangle of some layers of one level (slices of a 3D image are not told apart), or all of the
 * level's texels where the two images of a copy do not count them the same way. */
struct p110_area { VkImage img; uint32_t level,l0,nl; int32_t x,y; uint32_t w,h; bool whole; };
struct p110_item {
    VkBuffer src; VkImage img; VkImageLayout layout; VkFormat fmt;
    VkBufferImageCopy r;            /* as asked for */
    VkBufferImageCopy out;          /* from the scratch buffer (or r) */
    uint64_t in_off,in_size;        /* the compressed bytes in scratch */
    uint32_t pc[14],x,y,z;          /* the conversion's constants and workgroups */
    uint8_t kind,pipe; bool inplace;
    struct p110_area to,from;       /* from: a copy's source image, none otherwise */
    VkImageLayout from_layout; VkImageCopy c;
};
struct p110_group {
    uint32_t n,ni; uint64_t bytes; bool barrier;
    struct p110_item it[P110_MAX];
    VkImageMemoryBarrier im[P110_IMG];
};
static atomic_uint p110_open;       /* command buffers with uploads kept */
static atomic_bool p110_off;        /* a command nothing could be put in front of */
static _Atomic(VkDevice) p110_unrouted;   /* a device whose commands were handed out before the title was known: its uploads are not kept */
static atomic_uint_fast64_t p110_uploads,p110_groups,p110_absorbed,p110_alone,p110_largest,p110_image_copies;
static bool p110_on(void){
    static atomic_int on=-1;
    int v=atomic_load_explicit(&on,memory_order_relaxed);
    if(v<0){
        if(!getenv("DM_TEMP"))return false;                      /* asked again once the title is known */
        const char *e=getenv("MC7_UP_GROUP");
        v=e?!!strcmp(e,"0"):(p1_title("/0100C49025D3E000")||p1_title("/010035F022078000"));
        v=v&&cv7_astc_only();
        int was=-1;
        if(atomic_compare_exchange_strong(&on,&was,v))
            LOGI("P110 texture uploads and image copies that follow one another share their barriers: %s (MC7_UP_GROUP=0 off)",v?"on":"off");
    }
    return v!=0&&!atomic_load_explicit(&p110_off,memory_order_relaxed);
}
static void p110_close(struct p110_group *g){
    if(g->n)atomic_fetch_sub_explicit(&p110_open,1,memory_order_relaxed);
    g->n=g->ni=0;g->bytes=0;g->barrier=false;
}
static void p110_drop(struct bc_cmd *c){if(c->p110)p110_close(c->p110);}
static void p110_free(struct bc_cmd *c){if(c->p110){p110_close(c->p110);free(c->p110);c->p110=NULL;}}
static bool p110_ranges(int64_t a,uint64_t na,int64_t b,uint64_t nb){return a<b+(int64_t)nb&&b<a+(int64_t)na;}
static struct p110_area p110_area_of(VkImage img,const VkImageSubresourceLayers *s,VkOffset3D o,VkExtent3D e,bool whole){
    return (struct p110_area){img,s->mipLevel,s->baseArrayLayer,s->layerCount,o.x,o.y,e.width,e.height,whole};
}
static bool p110_overlap(const struct p110_area *a,const struct p110_area *b){
    return a->img&&a->img==b->img&&a->level==b->level&&p110_ranges(a->l0,a->nl,b->l0,b->nl)&&
        (a->whole||b->whole||(p110_ranges(a->x,a->w,b->x,b->w)&&p110_ranges(a->y,a->h,b->y,b->h)));
}
static bool p110_conflict(const struct p110_item *a,const struct p110_item *b){
    return p110_overlap(&a->to,&b->to)||p110_overlap(&a->to,&b->from)||p110_overlap(&a->from,&b->to);
}
/* One region of an upload into a BC image: its place in scratch (from base) and its conversion, as bc_copy_batch computes them for a region.
 * Returns the scratch bytes, 0 when it is left to bc_copy. */
static uint64_t p110_plan(struct p110_item *t,VkDevice dev,const struct bc_device *d,VkFormat fmt,bool astc,const VkBufferImageCopy *r,uint64_t base){
    const uint32_t block=panvk_bc_block_size(fmt),texel=mc7_bc_texel(fmt);
    const uint64_t w=r->imageExtent.width,h=r->imageExtent.height,z=(uint64_t)r->imageExtent.depth*r->imageSubresource.layerCount;
    uint64_t row=0,slice=0;
    if(!w||!h||!z||w>8192||h>8192||z>2048||(r->imageExtent.depth>1&&r->imageSubresource.layerCount>1)||
       !cv12_upload_pitch((uint32_t)w,(uint32_t)h,r->bufferRowLength,r->bufferImageHeight,block,&row,&slice)||
       r->bufferOffset%block||r->imageOffset.x<0||r->imageOffset.y<0||r->imageOffset.z<0)return 0;
    const uint64_t bw=(w+3)/4,bh=(h+3)/4,tight=bw*block*bh*z,in=(z-1)*slice+(bh-1)*row+bw*block;
    if(in>P110_REGION_BYTES||in>2*tight+4096||r->bufferOffset>UINT64_MAX-in)return 0;   /* (wide rows: bc_copy_batch packs them) */
    const uint64_t dst_row=astc?bw*16:mc7_bc_row(w,texel),rows=astc?bh:h,out=dst_row*rows*z;
    const unsigned pipe=astc?r45_astc_pipe(fmt):panvk_bc_shader_index(fmt);
    if(pipe>=13||!d->pipe[pipe])return 0;
    t->inplace=astc&&r45_astc_mode(dev,fmt,true)&&row==dst_row&&slice==dst_row*rows&&in==out;
    const uint64_t a=(in+63)&~63ull,need=t->inplace?a:a+((out+63)&~63ull);
    if(need>P110_REGION_BYTES)return 0;
    t->in_off=base;t->in_size=in;t->pipe=(uint8_t)pipe;t->kind=astc?P110_ASTC:P110_TEXELS;
    const uint64_t to=t->inplace?base:base+a;
    t->out=*r;t->out.bufferOffset=to;t->out.bufferRowLength=astc?0:(uint32_t)(dst_row/texel);t->out.bufferImageHeight=0;
    if(astc){
        const uint32_t p[14]={(uint32_t)base,0,(uint32_t)to,0,(uint32_t)row,(uint32_t)slice,(uint32_t)dst_row,(uint32_t)(dst_row*rows),
            0,0,(uint32_t)bw,(uint32_t)rows,r45_astc_codec(fmt),0x30000u};
        memcpy(t->pc,p,sizeof p);
        t->x=(uint32_t)(bw+15)/16;t->y=(uint32_t)(rows+3)/4;t->z=(uint32_t)z;
    }else{
        struct panvk_bc_decode_push p={.src_row_B=(uint32_t)row,.src_slice_B=(uint32_t)slice,.dst_row_B=(uint32_t)dst_row,.dst_slice_B=(uint32_t)(dst_row*h),
            .width=(int32_t)w,.height=(int32_t)h,.depth=(int32_t)z,.format=fmt};
        p.src[0]=(uint32_t)base;p.src[1]=1;p.dst[0]=(uint32_t)to;p.dst[1]=1;
        _Static_assert(sizeof p==sizeof t->pc,"P110 push size");
        memcpy(t->pc,&p,sizeof p);
        uint32_t x=(uint32_t)w;
        if(texel<4){uint32_t k=4/texel;x=(x+k-1)/k;}
        t->x=(x+7)/8;t->y=(uint32_t)(h+7)/8;t->z=(uint32_t)z;
    }
    return need;
}
static bool p110_converts(const struct p110_item *q){return q->kind==P110_ASTC||q->kind==P110_TEXELS;}
static void p110_copies(const struct bc_device *d,VkCommandBuffer cb,VkBuffer from,VkBuffer to,VkBufferCopy *v,uint32_t n){
    if(n)d->copy(cb,from,to,mc7_coalesce_copies(v,n),v);
}
static void p110_flush_cmd(VkCommandBuffer cb,struct bc_cmd *c){
    p120_flush(cb);                                                     /* a pass end that was kept goes before the uploads after it */
    struct p110_group *g=c->p110;
    struct bc_device *d=c->decoder;
    PFN_vkCmdCopyBufferToImage up=atomic_load(&bc_native_copy);
    PFN_vkCmdCopyImage copy=atomic_load(&r32_native_copy_image);
    const uint32_t n=g->n;uint32_t copied=0;
    struct p111_cb *own=p111_on()?p111_of(cb):NULL;struct p121_cb *k121=own&&p121_room(&own->clock)?&own->clock:NULL;   /* P121 */
    if(own){own->clock.uploads+=n;own->clock.groups++;for(uint32_t i=0;i<n;i++)own->clock.bytes+=g->it[i].kind==P110_COPY?0:g->it[i].in_size;}
    struct bc_temp *t=NULL;
    const bool alone=g->bytes&&bc_temp_alloc(c,d,g->bytes,&t)!=VK_SUCCESS;
    const VkAccessFlags all=VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT;
    /* Before the group: the host's writes and every command before it, and the new images' first layout (their use can come after the group). */
    VkMemoryBarrier mb={.sType=VK_STRUCTURE_TYPE_MEMORY_BARRIER,.srcAccessMask=VK_ACCESS_MEMORY_WRITE_BIT|VK_ACCESS_HOST_WRITE_BIT,.dstAccessMask=all};
    d->bar(cb,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT|VK_PIPELINE_STAGE_HOST_BIT,
        g->ni?VK_PIPELINE_STAGE_ALL_COMMANDS_BIT:VK_PIPELINE_STAGE_TRANSFER_BIT|VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,0,1,&mb,0,NULL,g->ni,g->ni?g->im:NULL);
    if(k121)p121_mark(cb,k121,P121_G0);
    if(alone){
        /* No scratch of the group's size: each upload on its own (a smaller one). They write different texels, so nothing else orders them. */
        for(uint32_t i=0;i<n;i++){
            const struct p110_item *q=&g->it[i];
            if(q->kind==P110_COPY){copy(cb,q->from.img,q->from_layout,q->img,q->layout,1,&q->c);copied++;}
            else bc_copy(cb,q->src,q->img,q->layout,1,&q->r);
        }
        atomic_fetch_add_explicit(&p110_alone,n,memory_order_relaxed);
    }else{
        if(t){
            VkBufferCopy v[P110_COPIES];uint32_t nv=0;VkBuffer from=VK_NULL_HANDLE;
            for(uint32_t i=0;i<n;i++){
                const struct p110_item *q=&g->it[i];
                if(!p110_converts(q))continue;
                if(nv==P110_COPIES||(nv&&q->src!=from)){p110_copies(d,cb,from,t->buf,v,nv);nv=0;}
                from=q->src;v[nv++]=(VkBufferCopy){q->r.bufferOffset,q->in_off,q->in_size};
            }
            p110_copies(d,cb,from,t->buf,v,nv);
            t->used=true;
            VkBufferMemoryBarrier s={.sType=VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER,.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT,
                .dstAccessMask=VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT,.srcQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED,
                .dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED,.buffer=t->buf,.offset=0,.size=g->bytes};
            d->bar(cb,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,0,0,NULL,1,&s,0,NULL);
            if(k121)p121_mark(cb,k121,P121_G1);
            d->sets(cb,VK_PIPELINE_BIND_POINT_COMPUTE,d->layout,0,1,&t->descriptor_set,0,NULL);
            uint32_t pipes=0;
            for(uint32_t i=0;i<n;i++)if(p110_converts(&g->it[i]))pipes|=1u<<g->it[i].pipe;
            for(unsigned p=0;p<13;p++){
                if(!(pipes>>p&1u))continue;
                d->bind(cb,VK_PIPELINE_BIND_POINT_COMPUTE,d->pipe[p]);
                for(uint32_t i=0;i<n;i++){
                    const struct p110_item *q=&g->it[i];
                    if(!p110_converts(q)||q->pipe!=p)continue;
                    d->push(cb,d->layout,VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof q->pc,q->pc);
                    d->dispatch(cb,q->x,q->y,q->z);
                }
            }
            s.srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT;s.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
            d->bar(cb,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,NULL,1,&s,0,NULL);
            if(k121)p121_mark(cb,k121,P121_G2);
        }
        for(uint32_t i=0;i<n;){
            const struct p110_item *q=&g->it[i];
            uint32_t k=0;
            if(q->kind==P110_COPY){
                VkImageCopy v[P110_REGIONS];
                for(;i<n&&k<P110_REGIONS;i++){
                    const struct p110_item *o=&g->it[i];
                    if(o->kind!=P110_COPY||o->from.img!=q->from.img||o->img!=q->img||o->from_layout!=q->from_layout||o->layout!=q->layout)break;
                    v[k++]=o->c;
                }
                copy(cb,q->from.img,q->from_layout,q->img,q->layout,k,v);copied+=k;
                continue;
            }
            VkBufferImageCopy r[P110_REGIONS];
            const VkBuffer from=q->kind==P110_NATIVE?q->src:t->buf;
            for(;i<n&&k<P110_REGIONS;i++){
                const struct p110_item *o=&g->it[i];
                if(o->kind==P110_COPY||o->img!=q->img||o->layout!=q->layout||(o->kind==P110_NATIVE?o->src:t->buf)!=from)break;
                r[k++]=o->kind==P110_NATIVE?o->r:o->out;
            }
            up(cb,from,q->img,q->layout,k,r);
        }
        if(t)(void)bc_restore_compute(cb,c,d,c->r58_push_tracking?c->r59_native_push:NULL,g->it[0].fmt);
        for(uint32_t i=0;i<n;i++){
            const struct p110_item *q=&g->it[i];
            if(q->kind==P110_ASTC){
                atomic_fetch_add_explicit(&r44_astc_uploads,1,memory_order_relaxed);atomic_fetch_add_explicit(&r32_etc_uploads,1,memory_order_relaxed);
                atomic_fetch_add_explicit(&r45_astc_per_mode[r45_astc_codec(q->fmt)],1,memory_order_relaxed);
                atomic_fetch_add_explicit(&r32_etc_blocks,(uint64_t)q->pc[10]*q->pc[11]*q->z,memory_order_relaxed);
                if(q->inplace){atomic_fetch_add_explicit(&bc_inplace_regions,1,memory_order_relaxed);atomic_fetch_add_explicit(&bc_inplace_bytes,q->in_size,memory_order_relaxed);}
            }else if(q->kind==P110_TEXELS)atomic_fetch_add_explicit(&bc_uploads,1,memory_order_relaxed);
        }
    }
    if(k121)p121_mark(cb,k121,P121_G3);
    /* After it: the barriers the host asked for between and after the uploads. */
    if(g->barrier){
        mb.srcAccessMask=VK_ACCESS_MEMORY_WRITE_BIT;
        d->bar(cb,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,1,&mb,0,NULL,0,NULL);
        p111_covered(cb);
    }
    uint64_t big=atomic_load_explicit(&p110_largest,memory_order_relaxed);
    while(n>big&&!atomic_compare_exchange_weak_explicit(&p110_largest,&big,n,memory_order_relaxed,memory_order_relaxed)){}
    const uint64_t u=atomic_fetch_add_explicit(&p110_uploads,n,memory_order_relaxed),k=atomic_fetch_add_explicit(&p110_groups,1,memory_order_relaxed)+1;
    if(k<=3||(u>>12)!=((u+n)>>12))
        LOGI("P110 %llu uploads and image copies (%llu of these) in %llu groups (largest %llu), %llu barriers between them made once; %llu recorded alone for want of scratch",
            (unsigned long long)(u+n),(unsigned long long)(atomic_load_explicit(&p110_image_copies,memory_order_relaxed)+copied),(unsigned long long)k,(unsigned long long)atomic_load_explicit(&p110_largest,memory_order_relaxed),
            (unsigned long long)atomic_load_explicit(&p110_absorbed,memory_order_relaxed),(unsigned long long)atomic_load_explicit(&p110_alone,memory_order_relaxed));
    atomic_fetch_add_explicit(&p110_image_copies,copied,memory_order_relaxed);
    p110_close(g);
}
/* Before any other command of this command buffer. */
static inline void p110_flush(VkCommandBuffer cb){
    if(!atomic_load_explicit(&p110_open,memory_order_relaxed))return;   /* (a command buffer's own count was made by the thread that records it) */
    struct bc_cmd *c=bc_find_cmd(cb);
    if(c&&c->p110&&c->p110->n)p110_flush_cmd(cb,c);
}
static struct bc_image p110_image(VkDevice dev,VkImage img){
    pthread_mutex_lock(&r47_image_mu);
    const struct bc_image m=r32_copy_image_info(dev,img);
    pthread_mutex_unlock(&r47_image_mu);
    return m;
}
/* Its command buffer, ready to keep something; NULL when it cannot. */
static struct bc_cmd *p110_ready(VkCommandBuffer cb){
    if(!p110_on())return NULL;
    struct bc_cmd *c=bc_find_cmd(cb);
    if(!c||c->dev==atomic_load_explicit(&p110_unrouted,memory_order_relaxed)||c->overflow||c->simultaneous||c->error||
       (c->r58_push_tracking&&!c->r59_native_push)||!atomic_load(&bc_native_copy))return NULL;
    if(!c->decoder)c->decoder=bc_init(c->dev);
    if(!c->decoder)return NULL;
    if(!c->p110){
        struct p110_group *g=c->p110=malloc(sizeof *g);
        if(!g)return NULL;
        g->n=g->ni=0;g->bytes=0;g->barrier=false;
    }
    return c;
}
/* Room for n more (and bytes of scratch) that nothing kept is in the way of: the group is recorded first where there is not. False: two of the n
 * are in each other's way. */
static bool p110_admit(VkCommandBuffer cb,struct bc_cmd *c,const struct p110_item *one,uint32_t n,uint64_t bytes){
    struct p110_group *g=c->p110;
    for(uint32_t k=1;k<n;k++)for(uint32_t j=0;j<k;j++)if(p110_conflict(&one[j],&one[k]))return false;
    bool first=g->n&&(g->n+n>P110_MAX||g->bytes+bytes>P110_GROUP_BYTES);
    for(uint32_t k=0;k<n&&!first;k++)for(uint32_t j=g->n;j&&!first;j--)first=p110_conflict(&g->it[j-1],&one[k]);
    if(first)p110_flush_cmd(cb,c);
    if(!g->n)atomic_fetch_add_explicit(&p110_open,1,memory_order_relaxed);
    return true;
}
/* The upload is kept (true), or left to the caller with nothing changed. */
static bool p110_keep(VkCommandBuffer cb,VkBuffer src,VkImage img,VkImageLayout layout,uint32_t n,const VkBufferImageCopy *r){
    if(!r||!n||n>P110_REGIONS)return false;
    struct bc_cmd *c=p110_ready(cb);
    if(!c)return false;
    struct bc_device *d=c->decoder;struct p110_group *g=c->p110;
    const struct bc_image meta=p110_image(c->dev,img);
    if(!meta.image||meta.extent.width>=16384||!(meta.usage&VK_IMAGE_USAGE_TRANSFER_DST_BIT))return false;
    const bool bc=panvk_format_is_bc(meta.format),astc=bc&&r44_is_astc(meta.etc_format);
    if(bc&&!astc&&(meta.etc_format!=VK_FORMAT_UNDEFINED||!cv12_active_compat_format(meta.format)))return false;
    for(uint32_t k=0;k<n;k++){
        if(r[k].imageSubresource.aspectMask!=VK_IMAGE_ASPECT_COLOR_BIT||r[k].bufferRowLength>=16384||!r[k].imageSubresource.layerCount||
           r[k].imageSubresource.layerCount==VK_REMAINING_ARRAY_LAYERS)return false;
        if(bc&&!cv12_upload_region(meta.extent,meta.mip_levels,meta.array_layers,meta.type,r+k))return false;
    }
    struct p110_item one[P110_REGIONS];uint64_t bytes=0;
    for(uint32_t k=0;k<n;k++){
        one[k]=(struct p110_item){.src=src,.img=img,.layout=layout,.fmt=bc?meta.format:VK_FORMAT_UNDEFINED,.r=r[k],.kind=P110_NATIVE,
            .to=p110_area_of(img,&r[k].imageSubresource,r[k].imageOffset,r[k].imageExtent,false)};
        if(!bc)continue;
        const uint64_t b=p110_plan(&one[k],c->dev,d,meta.format,astc,&r[k],0);
        if(!b)return false;
        bytes+=b;
    }
    if(bytes>P110_GROUP_BYTES||!p110_admit(cb,c,one,n,bytes))return false;
    for(uint32_t k=0;k<n;k++){
        if(bc)g->bytes+=p110_plan(&one[k],c->dev,d,meta.format,astc,&r[k],g->bytes);
        g->it[g->n++]=one[k];
    }
    return true;
}
/* A copy between images the driver hands to the device as it is (r32_copy_image): kept (true), or left to the caller. */
static bool p110_keep_copy(VkCommandBuffer cb,VkImage src,VkImageLayout sl,VkImage dst,VkImageLayout dl,uint32_t n,const VkImageCopy *r){
    if(!r||!n||n>P110_REGIONS||src==dst)return false;
    struct bc_cmd *c=p110_ready(cb);
    if(!c||!atomic_load(&r32_native_copy_image))return false;
    const struct bc_image a=p110_image(c->dev,src),b=p110_image(c->dev,dst);
    if(!a.image||!b.image||a.extent.width>=16384||b.extent.width>=16384)return false;
    const bool abc=panvk_format_is_bc(a.format),bbc=panvk_format_is_bc(b.format);
    if((bbc&&!abc)||!r32_copy_compatible(src,dst))return false;     /* (P42 converts, or the copy is refused) */
    struct p110_item one[P110_REGIONS];
    for(uint32_t k=0;k<n;k++){
        const VkImageSubresourceLayers *s=&r[k].srcSubresource,*t=&r[k].dstSubresource;
        if(s->aspectMask!=VK_IMAGE_ASPECT_COLOR_BIT||t->aspectMask!=VK_IMAGE_ASPECT_COLOR_BIT||!s->layerCount||!t->layerCount||
           s->layerCount==VK_REMAINING_ARRAY_LAYERS||t->layerCount==VK_REMAINING_ARRAY_LAYERS||a.type!=b.type)return false;
        one[k]=(struct p110_item){.img=dst,.layout=dl,.kind=P110_COPY,.from_layout=sl,.c=r[k],
            .to=p110_area_of(dst,t,r[k].dstOffset,r[k].extent,abc!=bbc),.from=p110_area_of(src,s,r[k].srcOffset,r[k].extent,abc!=bbc)};
    }
    if(!p110_admit(cb,c,one,n,0))return false;
    for(uint32_t k=0;k<n;k++)c->p110->it[c->p110->n++]=one[k];
    return true;
}
/* A barrier recorded while uploads are kept: taken into the group's own (true), or the group goes first. */
static bool p110_absorb(struct p110_group *g,VkPipelineStageFlags src,VkPipelineStageFlags dst,VkDependencyFlags dep,uint32_t nm,const VkMemoryBarrier *m,
        uint32_t nb,uint32_t ni,const VkImageMemoryBarrier *im){
    const VkPipelineStageFlags plain=0x1ffffu&~(VkPipelineStageFlags)VK_PIPELINE_STAGE_HOST_BIT;   /* core stages but the CPU's */
    if(dep||nb||((src|dst)&~plain)||g->ni+ni>P110_IMG)return false;
    for(uint32_t k=0;k<nm;k++)if(m[k].pNext||((m[k].srcAccessMask|m[k].dstAccessMask)&(VK_ACCESS_HOST_READ_BIT|VK_ACCESS_HOST_WRITE_BIT)))return false;
    for(uint32_t k=0;k<ni;k++){
        if(im[k].pNext||im[k].oldLayout!=VK_IMAGE_LAYOUT_UNDEFINED||im[k].srcQueueFamilyIndex!=im[k].dstQueueFamilyIndex)return false;
        for(uint32_t j=0;j<g->n;j++)if(g->it[j].img==im[k].image||g->it[j].from.img==im[k].image)return false;
        for(uint32_t j=0;j<g->ni;j++)if(g->im[j].image==im[k].image)return false;
    }
    for(uint32_t k=0;k<ni;k++)g->im[g->ni++]=im[k];
    g->barrier=true;
    atomic_fetch_add_explicit(&p110_absorbed,1,memory_order_relaxed);
    return true;
}
static _Atomic(PFN_vkCmdPipelineBarrier) p110_n_bar;
static VKAPI_ATTR void VKAPI_CALL p110_bar(VkCommandBuffer cb,VkPipelineStageFlags src,VkPipelineStageFlags dst,VkDependencyFlags dep,uint32_t nm,const VkMemoryBarrier *m,
        uint32_t nb,const VkBufferMemoryBarrier *b,uint32_t ni,const VkImageMemoryBarrier *im){
    if(atomic_load_explicit(&p110_open,memory_order_relaxed)){
        struct bc_cmd *c=bc_find_cmd(cb);
        if(c&&c->p110&&c->p110->n){
            if(p110_absorb(c->p110,src,dst,dep,nm,m,nb,ni,im))return;
            p110_flush_cmd(cb,c);
        }
    }
    atomic_load_explicit(&p110_n_bar,memory_order_relaxed)(cb,src,dst,dep,nm,m,nb,b,ni,im);
}
static _Atomic(PFN_vkCmdCopyBufferToImage) p110_n_up;
static VKAPI_ATTR void VKAPI_CALL p110_up(VkCommandBuffer cb,VkBuffer src,VkImage img,VkImageLayout l,uint32_t n,const VkBufferImageCopy *r){
    if(p110_keep(cb,src,img,l,n,r))return;
    p110_flush(cb);
    atomic_load_explicit(&p110_n_up,memory_order_relaxed)(cb,src,img,l,n,r);
}
static _Atomic(PFN_vkCmdCopyImage) p110_n_copy;
static VKAPI_ATTR void VKAPI_CALL p110_copy(VkCommandBuffer cb,VkImage a,VkImageLayout la,VkImage b,VkImageLayout lb,uint32_t n,const VkImageCopy *r){
    if(p110_keep_copy(cb,a,la,b,lb,n,r))return;
    p110_flush(cb);
    atomic_load_explicit(&p110_n_copy,memory_order_relaxed)(cb,a,la,b,lb,n,r);
}
static _Atomic(PFN_vkEndCommandBuffer) p110_n_end;
static VKAPI_ATTR VkResult VKAPI_CALL p110_end(VkCommandBuffer cb){
    p110_flush(cb);
    return atomic_load_explicit(&p110_n_end,memory_order_relaxed)(cb);
}
/* Every other command the host can record outside a pass: (name, parameters after the command buffer, arguments). */
#define P110_CMDS(X) \
    X(vkCmdCopyBuffer,(VkCommandBuffer cb,VkBuffer a,VkBuffer b,uint32_t n,const VkBufferCopy *r),(cb,a,b,n,r)) \
    X(vkCmdUpdateBuffer,(VkCommandBuffer cb,VkBuffer a,VkDeviceSize o,VkDeviceSize n,const void *p),(cb,a,o,n,p)) \
    X(vkCmdFillBuffer,(VkCommandBuffer cb,VkBuffer a,VkDeviceSize o,VkDeviceSize n,uint32_t v),(cb,a,o,n,v)) \
    X(vkCmdCopyImageToBuffer,(VkCommandBuffer cb,VkImage i,VkImageLayout l,VkBuffer b,uint32_t n,const VkBufferImageCopy *r),(cb,i,l,b,n,r)) \
    X(vkCmdBlitImage,(VkCommandBuffer cb,VkImage a,VkImageLayout la,VkImage b,VkImageLayout lb,uint32_t n,const VkImageBlit *r,VkFilter f),(cb,a,la,b,lb,n,r,f)) \
    X(vkCmdResolveImage,(VkCommandBuffer cb,VkImage a,VkImageLayout la,VkImage b,VkImageLayout lb,uint32_t n,const VkImageResolve *r),(cb,a,la,b,lb,n,r)) \
    X(vkCmdClearColorImage,(VkCommandBuffer cb,VkImage i,VkImageLayout l,const VkClearColorValue *v,uint32_t n,const VkImageSubresourceRange *r),(cb,i,l,v,n,r)) \
    X(vkCmdClearDepthStencilImage,(VkCommandBuffer cb,VkImage i,VkImageLayout l,const VkClearDepthStencilValue *v,uint32_t n,const VkImageSubresourceRange *r),(cb,i,l,v,n,r)) \
    X(vkCmdCopyBuffer2,(VkCommandBuffer cb,const VkCopyBufferInfo2 *i),(cb,i)) \
    X(vkCmdCopyBuffer2KHR,(VkCommandBuffer cb,const VkCopyBufferInfo2 *i),(cb,i)) \
    X(vkCmdCopyBufferToImage2,(VkCommandBuffer cb,const VkCopyBufferToImageInfo2 *i),(cb,i)) \
    X(vkCmdCopyBufferToImage2KHR,(VkCommandBuffer cb,const VkCopyBufferToImageInfo2 *i),(cb,i)) \
    X(vkCmdCopyImageToBuffer2,(VkCommandBuffer cb,const VkCopyImageToBufferInfo2 *i),(cb,i)) \
    X(vkCmdCopyImageToBuffer2KHR,(VkCommandBuffer cb,const VkCopyImageToBufferInfo2 *i),(cb,i)) \
    X(vkCmdCopyImage2,(VkCommandBuffer cb,const VkCopyImageInfo2 *i),(cb,i)) \
    X(vkCmdCopyImage2KHR,(VkCommandBuffer cb,const VkCopyImageInfo2 *i),(cb,i)) \
    X(vkCmdBlitImage2,(VkCommandBuffer cb,const VkBlitImageInfo2 *i),(cb,i)) \
    X(vkCmdBlitImage2KHR,(VkCommandBuffer cb,const VkBlitImageInfo2 *i),(cb,i)) \
    X(vkCmdResolveImage2,(VkCommandBuffer cb,const VkResolveImageInfo2 *i),(cb,i)) \
    X(vkCmdResolveImage2KHR,(VkCommandBuffer cb,const VkResolveImageInfo2 *i),(cb,i)) \
    X(vkCmdPipelineBarrier2,(VkCommandBuffer cb,const VkDependencyInfo *i),(cb,i)) \
    X(vkCmdPipelineBarrier2KHR,(VkCommandBuffer cb,const VkDependencyInfo *i),(cb,i)) \
    X(vkCmdBeginRendering,(VkCommandBuffer cb,const VkRenderingInfo *i),(cb,i)) \
    X(vkCmdBeginRenderingKHR,(VkCommandBuffer cb,const VkRenderingInfo *i),(cb,i)) \
    X(vkCmdBeginRenderPass,(VkCommandBuffer cb,const VkRenderPassBeginInfo *i,VkSubpassContents s),(cb,i,s)) \
    X(vkCmdBeginRenderPass2,(VkCommandBuffer cb,const VkRenderPassBeginInfo *i,const VkSubpassBeginInfo *s),(cb,i,s)) \
    X(vkCmdBeginRenderPass2KHR,(VkCommandBuffer cb,const VkRenderPassBeginInfo *i,const VkSubpassBeginInfo *s),(cb,i,s)) \
    X(vkCmdDispatch,(VkCommandBuffer cb,uint32_t x,uint32_t y,uint32_t z),(cb,x,y,z)) \
    X(vkCmdDispatchIndirect,(VkCommandBuffer cb,VkBuffer b,VkDeviceSize o),(cb,b,o)) \
    X(vkCmdDispatchBase,(VkCommandBuffer cb,uint32_t a,uint32_t b,uint32_t c,uint32_t x,uint32_t y,uint32_t z),(cb,a,b,c,x,y,z)) \
    X(vkCmdDispatchBaseKHR,(VkCommandBuffer cb,uint32_t a,uint32_t b,uint32_t c,uint32_t x,uint32_t y,uint32_t z),(cb,a,b,c,x,y,z)) \
    X(vkCmdExecuteCommands,(VkCommandBuffer cb,uint32_t n,const VkCommandBuffer *l),(cb,n,l)) \
    X(vkCmdSetEvent,(VkCommandBuffer cb,VkEvent e,VkPipelineStageFlags s),(cb,e,s)) \
    X(vkCmdResetEvent,(VkCommandBuffer cb,VkEvent e,VkPipelineStageFlags s),(cb,e,s)) \
    X(vkCmdWaitEvents,(VkCommandBuffer cb,uint32_t n,const VkEvent *e,VkPipelineStageFlags a,VkPipelineStageFlags b,uint32_t nm,const VkMemoryBarrier *m,uint32_t nb, \
        const VkBufferMemoryBarrier *bb,uint32_t ni,const VkImageMemoryBarrier *im),(cb,n,e,a,b,nm,m,nb,bb,ni,im)) \
    X(vkCmdWriteTimestamp,(VkCommandBuffer cb,VkPipelineStageFlagBits s,VkQueryPool q,uint32_t i),(cb,s,q,i)) \
    X(vkCmdWriteTimestamp2,(VkCommandBuffer cb,VkPipelineStageFlags2 s,VkQueryPool q,uint32_t i),(cb,s,q,i)) \
    X(vkCmdWriteTimestamp2KHR,(VkCommandBuffer cb,VkPipelineStageFlags2 s,VkQueryPool q,uint32_t i),(cb,s,q,i)) \
    X(vkCmdResetQueryPool,(VkCommandBuffer cb,VkQueryPool q,uint32_t i,uint32_t n),(cb,q,i,n)) \
    X(vkCmdCopyQueryPoolResults,(VkCommandBuffer cb,VkQueryPool q,uint32_t i,uint32_t n,VkBuffer b,VkDeviceSize o,VkDeviceSize s,VkQueryResultFlags f),(cb,q,i,n,b,o,s,f)) \
    X(vkCmdBeginQuery,(VkCommandBuffer cb,VkQueryPool q,uint32_t i,VkQueryControlFlags f),(cb,q,i,f)) \
    X(vkCmdEndQuery,(VkCommandBuffer cb,VkQueryPool q,uint32_t i),(cb,q,i)) \
    X(vkCmdBeginConditionalRenderingEXT,(VkCommandBuffer cb,const VkConditionalRenderingBeginInfoEXT *i),(cb,i)) \
    X(vkCmdEndConditionalRenderingEXT,(VkCommandBuffer cb),(cb)) \
    X(vkCmdBindDescriptorSets,(VkCommandBuffer cb,VkPipelineBindPoint p,VkPipelineLayout l,uint32_t f,uint32_t n,const VkDescriptorSet *s,uint32_t nd,const uint32_t *o),(cb,p,l,f,n,s,nd,o)) \
    X(vkCmdBindPipeline,(VkCommandBuffer cb,VkPipelineBindPoint p,VkPipeline q),(cb,p,q)) \
    X(vkCmdPushConstants,(VkCommandBuffer cb,VkPipelineLayout l,VkShaderStageFlags s,uint32_t o,uint32_t n,const void *p),(cb,l,s,o,n,p)) \
    X(vkCmdPushDescriptorSet,(VkCommandBuffer cb,VkPipelineBindPoint p,VkPipelineLayout l,uint32_t s,uint32_t n,const VkWriteDescriptorSet *w),(cb,p,l,s,n,w)) \
    X(vkCmdPushDescriptorSetKHR,(VkCommandBuffer cb,VkPipelineBindPoint p,VkPipelineLayout l,uint32_t s,uint32_t n,const VkWriteDescriptorSet *w),(cb,p,l,s,n,w)) \
    X(vkCmdPushDescriptorSetWithTemplate,(VkCommandBuffer cb,VkDescriptorUpdateTemplate t,VkPipelineLayout l,uint32_t s,const void *p),(cb,t,l,s,p)) \
    X(vkCmdPushDescriptorSetWithTemplateKHR,(VkCommandBuffer cb,VkDescriptorUpdateTemplate t,VkPipelineLayout l,uint32_t s,const void *p),(cb,t,l,s,p)) \
    X(vkCmdBeginDebugUtilsLabelEXT,(VkCommandBuffer cb,const VkDebugUtilsLabelEXT *i),(cb,i)) \
    X(vkCmdEndDebugUtilsLabelEXT,(VkCommandBuffer cb),(cb)) \
    X(vkCmdInsertDebugUtilsLabelEXT,(VkCommandBuffer cb,const VkDebugUtilsLabelEXT *i),(cb,i))
#define P110_W(name,params,args) \
    static _Atomic(PFN_##name) p110_n_##name; \
    static VKAPI_ATTR void VKAPI_CALL p110_w_##name params{p110_flush(cb);atomic_load_explicit(&p110_n_##name,memory_order_relaxed) args;}
P110_CMDS(P110_W)
#undef P110_W
/* Nothing an upload could be moved across: recorded inside a pass only, or graphics state no conversion uses. */
static bool p110_free_of_uploads(const char *name){
    static const char *const starts[]={"vkCmdDraw","vkCmdSet","vkCmdBindVertexBuffers","vkCmdBindIndexBuffer","vkCmdBindTransformFeedbackBuffersEXT"};
    static const char *const names[]={"vkCmdClearAttachments","vkCmdEndRendering","vkCmdEndRenderingKHR","vkCmdEndRenderPass","vkCmdEndRenderPass2","vkCmdEndRenderPass2KHR",
        "vkCmdNextSubpass","vkCmdNextSubpass2","vkCmdNextSubpass2KHR","vkCmdBeginTransformFeedbackEXT","vkCmdEndTransformFeedbackEXT","vkCmdBeginQueryIndexedEXT","vkCmdEndQueryIndexedEXT"};
    if(!strncmp(name,"vkCmdSetEvent",13)||!strncmp(name,"vkCmdSetDescriptorBuffer",24))return false;
    for(size_t i=0;i<sizeof starts/sizeof*starts;i++)if(!strncmp(name,starts[i],strlen(starts[i])))return true;
    for(size_t i=0;i<sizeof names/sizeof*names;i++)if(!strcmp(name,names[i]))return true;
    return false;
}
static PFN_vkVoidFunction p110_unknown(const char *name,PFN_vkVoidFunction next){
    PFN_vkVoidFunction f=mc7_any_cmd(p110_flush,next);
    if(f)return f;
    if(!atomic_exchange(&p110_off,true))LOGI("P110 off: nothing can be put in front of %s",name);
    return next;
}
static void p110_device_gone(VkDevice dev){VkDevice was=dev;atomic_compare_exchange_strong(&p110_unrouted,&was,VK_NULL_HANDLE);}
/* In front of everything else the bridge returns, so the kept uploads are recorded before any other layer sees the next command. */
static PFN_vkVoidFunction p110_route(VkDevice dev,const char *name,PFN_vkVoidFunction next){
    if(!name||!next||(strncmp(name,"vkCmd",5)&&strcmp(name,"vkEndCommandBuffer")))return next;
    if(!p110_on()){
        if(!p110_free_of_uploads(name))atomic_store_explicit(&p110_unrouted,dev,memory_order_relaxed);
        return next;
    }
#define P110_R(slot,type,mine) do{type was=NULL,f=(type)next; \
        if(atomic_compare_exchange_strong(&slot,&was,f)||was==f)return (PFN_vkVoidFunction)mine; \
        return p110_unknown(name,next);}while(0)
    if(!strcmp(name,"vkCmdCopyBufferToImage"))P110_R(p110_n_up,PFN_vkCmdCopyBufferToImage,p110_up);
    if(!strcmp(name,"vkCmdCopyImage"))P110_R(p110_n_copy,PFN_vkCmdCopyImage,p110_copy);
    if(!strcmp(name,"vkCmdPipelineBarrier"))P110_R(p110_n_bar,PFN_vkCmdPipelineBarrier,p110_bar);
    if(!strcmp(name,"vkEndCommandBuffer"))P110_R(p110_n_end,PFN_vkEndCommandBuffer,p110_end);
#define P110_X(n,params,args) if(!strcmp(name,#n))P110_R(p110_n_##n,PFN_##n,p110_w_##n);
    P110_CMDS(P110_X)
#undef P110_X
#undef P110_R
    return p110_free_of_uploads(name)?next:p110_unknown(name,next);
}
