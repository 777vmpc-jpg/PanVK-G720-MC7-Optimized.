/* SPDX-License-Identifier: GPL-3.0-or-later
 * P130 (118.40.203): FC 27's crowd uploads carry only the rows that changed.
 *
 * The host copies the crowd's buffer textures (16384x34 and 16384x14, 16 bytes a texel) whole into their images in every frame that reads them, changed or not. P129
 * looked at 1453 such uploads in the 202 run: 1,031,501 places as before, 9,907 changed where the mirror (P47) had seen the GPU copy to, none elsewhere. The mirror
 * brings the ranges the GPU copies to into the image itself, before the next pass; so once an image has been uploaded whole and its place is proven, an upload needs only
 * the rows the GPU has copied to since the image's last one, or with a range still waiting. The rows are noted here and not taken from the mirror's table: that holds 24
 * ranges an image, and both images fill it. The mirror below still takes those rows from the pool buffer and still orders them behind the GPU's copies.
 *
 * Whole again: the first uploads after the place is known, any upload with a stretch waiting that has no range (nsp), every 250 ms at the latest, and for ten seconds
 * once a place outside every range, in a row the GPU has not copied to in the last seconds, is seen to change (64 bytes in every 16 KiB of the host's bytes are looked at, another quarter each time). MC7_FC_ROWS=0: off. */
#ifndef MC7_P130_ROWS_H
#define MC7_P130_ROWS_H
enum { P130_IMGS=4,P130_ROWS=64,P130_AT=4096,P130_STEP=4,P130_SETTLE=4,P130_WHOLE_MS=250,P130_HOLD_MS=10000,P130_LATELY_MS=5000,P130_OUT=16 };
static PFN_vkCmdCopyBufferToImage p130_n_up;
struct p130_img { uint64_t h,base,sbuf,soff,hold_ms;uint64_t wrote,lately[2],turn_ms;uint32_t *seen,phase;uint64_t have[P130_STEP];uint64_t sent_ms[P130_ROWS];uint8_t sent[P130_ROWS]; };   /* sent: whole uploads of a row since its place is known (P130_SETTLE at most) */
static struct p130_img p130_imgs[P130_IMGS];                                                    /* under mc7_tm_mu */
static uint64_t p130_all,p130_cut,p130_none,p130_rows_was,p130_rows_now,p130_odd;
static inline uint64_t p130_mask(uint32_t y,uint32_t n){return y>=64||!n?0:(n>=64?~0ull:(1ull<<n)-1)<<y;}
/* A buffer copy, fill or update of the GPU: the rows it lands in, for the images followed here. */
static void p130_wrote(VkBuffer dst,uint64_t off,uint64_t n){
    if(!n)return;
    pthread_mutex_lock(&mc7_tm_mu);
    const uint8_t *d=n==VK_WHOLE_SIZE?NULL:mc7_tm_ptr((uint64_t)(uintptr_t)dst,off,n,NULL);
    for(unsigned i=0;i<P130_IMGS;i++){
        struct p130_img *g=&p130_imgs[i];if(!g->h)continue;
        const struct mc7_tm_img *im=mc7_tm_img_find(g->h);if(!im||!im->base)continue;
        if(!d){if(n==VK_WHOLE_SIZE)g->wrote=g->lately[0]=~0ull;continue;}
        const uint64_t pitch=(uint64_t)MC7_TM_ROW*im->bpt;const uint8_t *b=im->base,*e=b+pitch*im->rows,*lo=d>b?d:b,*hi=d+n<e?d+n:e;
        if(lo<hi){const uint32_t y=(uint32_t)((uint64_t)(lo-b)/pitch);const uint64_t w=p130_mask(y,(uint32_t)((uint64_t)(hi-1-b)/pitch)-y+1);g->wrote|=w;g->lately[0]|=w;}
    }
    pthread_mutex_unlock(&mc7_tm_mu);
}
/* The rows of an image with a range waiting for the mirror. */
static inline uint64_t p130_waiting(const struct mc7_tm_img *im){
    const uint64_t pitch=(uint64_t)MC7_TM_ROW*im->bpt;uint64_t m=0;
    for(unsigned k=0;k<im->nr;k++)if(im->pending[k]&&im->r[k].n)
        for(uint64_t y=im->r[k].io/pitch,e=(im->r[k].io+im->r[k].n-1)/pitch;y<=e&&y<P130_ROWS;y++)m|=1ull<<y;
    return m;
}
/* One whole-row region as runs of the rows in m: how many, or -1 if they do not fit in room. */
static inline int p130_runs(const VkBufferImageCopy *r,uint64_t pitch,uint64_t m,VkBufferImageCopy *o,unsigned room){
    unsigned n=0;
    for(uint32_t y=0;y<r->imageExtent.height;){
        const uint32_t at=(uint32_t)r->imageOffset.y+y;
        if(!(m>>at&1)){y++;continue;}
        uint32_t e=y+1;while(e<r->imageExtent.height&&m>>((uint32_t)r->imageOffset.y+e)&1)e++;
        if(n==room)return -1;
        o[n]=*r;o[n].bufferOffset+=y*pitch;o[n].imageOffset.y=(int32_t)at;o[n].imageExtent.height=e-y;n++;y=e;
    }
    return (int)n;
}
/* Did a place outside every range change since it was last looked at? */
static bool p130_moved(struct p130_img *g,const struct mc7_tm_img *im,const uint8_t *scr,uint32_t row0,uint32_t rows){
    const uint64_t pitch=(uint64_t)MC7_TM_ROW*im->bpt;const uint32_t per=(uint32_t)(pitch/P130_AT),q=g->phase;bool moved=false;
    for(uint32_t y=row0;y<row0+rows;y++){
        const bool had=g->have[q]>>y&1;g->have[q]|=1ull<<y;
        for(uint32_t i=q;i<per;i+=P130_STEP){
            const uint32_t v=p129_hash(scr+(y-row0)*pitch+(uint64_t)i*P130_AT),was=g->seen[y*64+i];g->seen[y*64+i]=v;
            if(!had||v==was)continue;
            if((g->lately[0]|g->lately[1])>>y&1)continue;                              /* a row the GPU copied to in the last seconds: the CPU sees that later */
            const uint64_t io=y*pitch+(uint64_t)i*P130_AT;bool c=false;
            for(unsigned k=0;k<im->nr&&!c;k++)c=im->r[k].io<io+64&&io<im->r[k].io+im->r[k].n;
            if(!c)moved=true;
        }
    }
    return moved;
}
/* The regions to upload in place of the host's: their number (0: nothing), or -1 for the host's own. Under mc7_tm_mu. */
static int p130_pick(uint64_t buf,uint64_t img,uint32_t n,const VkBufferImageCopy *r,VkBufferImageCopy *o,uint64_t now){
    const struct mc7_tm_img *im=mc7_tm_img_find(img);
    struct p130_img *g=NULL;for(unsigned i=0;i<P130_IMGS&&!g;i++)if(p130_imgs[i].h==img)g=&p130_imgs[i];
    if(!im||!im->base||im->weak||!im->sbuf||im->bpt<8||im->rows>P130_ROWS){if(g)g->h=0;return -1;}
    const uint64_t pitch=(uint64_t)MC7_TM_ROW*im->bpt;
    if(pitch/P130_AT>64||pitch%P130_AT)return -1;
    uint64_t rows=0;
    for(uint32_t k=0;k<n;k++){
        const uint32_t rl=r[k].bufferRowLength?r[k].bufferRowLength:r[k].imageExtent.width;
        if(r[k].imageOffset.x||r[k].imageOffset.y<0||r[k].imageOffset.z||r[k].imageExtent.width!=MC7_TM_ROW||rl!=MC7_TM_ROW||r[k].imageExtent.depth!=1||!r[k].imageExtent.height||
           (uint64_t)(uint32_t)r[k].imageOffset.y+r[k].imageExtent.height>im->rows||((uint64_t)(uint32_t)r[k].imageOffset.y+r[k].imageExtent.height)*pitch>im->sn)return -1;
        rows+=r[k].imageExtent.height;
    }
    if(!g){for(unsigned i=0;i<P130_IMGS&&!g;i++)if(!p130_imgs[i].h)g=&p130_imgs[i];
        if(!g){static unsigned out;g=&p130_imgs[out++%P130_IMGS];}
        uint32_t *s=g->seen;if(!s&&!(s=malloc(P130_ROWS*64*sizeof *s)))return -1;
        *g=(struct p130_img){.h=img,.seen=s};}
    if(g->base!=(uint64_t)(uintptr_t)im->base||g->sbuf!=im->sbuf||g->soff!=im->soff){
        g->base=(uint64_t)(uintptr_t)im->base;g->sbuf=im->sbuf;g->soff=im->soff;g->hold_ms=0;memset(g->have,0,sizeof g->have);memset(g->sent,0,sizeof g->sent);}
    p130_all++;p130_rows_was+=rows;
    if(now-g->turn_ms>=P130_LATELY_MS){g->turn_ms=now;g->lately[1]=g->lately[0];g->lately[0]=0;}
    for(uint32_t k=0;k<n;k++){
        const uint8_t *scr=NULL;uint32_t y=0,h=0;
        if(!mc7_tm_scratch(buf,&r[k],im,&scr,&y,&h)||!scr||y+(uint64_t)h>im->rows){memset(g->sent,0,sizeof g->sent);p130_rows_now+=rows;return -1;}      /* not to be looked at: whole */
        if(p130_moved(g,im,scr,y,h)){g->hold_ms=now+P130_HOLD_MS;p130_odd++;}
    }
    /* 204: by row. The host sends the taller image in pieces of 4 MiB, a call each, and 203 cut only calls with a whole image: 19 % of them. */
    uint64_t mine=0,due=0;
    for(uint32_t k=0;k<n;k++)mine|=p130_mask((uint32_t)r[k].imageOffset.y,r[k].imageExtent.height);
    for(uint32_t y=0;y<im->rows;y++)if(mine>>y&1&&(g->sent[y]<P130_SETTLE||now-g->sent_ms[y]>=P130_WHOLE_MS))due|=1ull<<y;
    if(mine>>(im->rows-1)&1)g->phase=(g->phase+1)%P130_STEP;             /* (its last piece) */
    if(due||im->nsp||now<g->hold_ms||!p121_way(P121_ROWS)){
        for(uint32_t y=0;y<im->rows;y++)if(mine>>y&1){g->sent_ms[y]=now;if(g->sent[y]<P130_SETTLE)g->sent[y]++;}
        g->wrote&=~mine;
        p130_rows_now+=rows;return -1;
    }
    const uint64_t m=(p130_waiting(im)|g->wrote)&mine;unsigned c=0;
    for(uint32_t k=0;k<n;k++){const int a=p130_runs(&r[k],pitch,m,o+c,P130_OUT-c);if(a<0){p130_rows_now+=rows;return -1;}c+=(unsigned)a;}
    for(unsigned k=0;k<c;k++)p130_rows_now+=o[k].imageExtent.height;
    g->wrote&=~mine;if(c)p130_cut++;else p130_none++;
    return (int)c;
}
static VKAPI_ATTR void VKAPI_CALL p130_up(VkCommandBuffer cb,VkBuffer buf,VkImage img,VkImageLayout l,uint32_t n,const VkBufferImageCopy *r){
    if(r&&n&&n<=P130_OUT&&r[0].imageExtent.width==MC7_TM_ROW){
        VkBufferImageCopy o[P130_OUT];const uint64_t now=mc7_tm_now_ms();
        pthread_mutex_lock(&mc7_tm_mu);
        const int c=p130_pick((uint64_t)(uintptr_t)buf,(uint64_t)(uintptr_t)img,n,r,o,now);
        static uint64_t said;const bool say=p130_all>=64&&(!said||now>=said+60000);if(say)said=now;
        const unsigned long long a=p130_all,b=p130_cut,z=p130_none,w=p130_rows_was,x=p130_rows_now,d=p130_odd;
        pthread_mutex_unlock(&mc7_tm_mu);
        if(say)LOGI("P130 crowd uploads: %llu, %llu with only the rows that changed, %llu with none to send; %llu rows of %llu sent; %llu times a place changed that no GPU copy explains (MC7_FC_ROWS=0 off)",a,b,z,x,w,d);
        if(!c)return;
        if(c>0){p130_n_up(cb,buf,img,l,(uint32_t)c,o);return;}
    }
    p130_n_up(cb,buf,img,l,n,r);
}
static bool p130_on(void){static atomic_int st=-1;int v=atomic_load(&st);if(v<0){const char *e=getenv("MC7_FC_ROWS");v=!(e&&!strcmp(e,"0"));atomic_store(&st,v);}return v;}
static PFN_vkCmdCopyBuffer p130_n_cb;static PFN_vkCmdCopyBuffer2 p130_n_cb2,p130_n_cb2k;static PFN_vkCmdFillBuffer p130_n_fill;static PFN_vkCmdUpdateBuffer p130_n_upd;
static VKAPI_ATTR void VKAPI_CALL p130_cb(VkCommandBuffer cb,VkBuffer s,VkBuffer d,uint32_t n,const VkBufferCopy *r){for(uint32_t i=0;r&&i<n;i++)p130_wrote(d,r[i].dstOffset,r[i].size);p130_n_cb(cb,s,d,n,r);}
static void p130_copy2(const VkCopyBufferInfo2 *c){for(uint32_t i=0;c&&c->pRegions&&i<c->regionCount;i++)p130_wrote(c->dstBuffer,c->pRegions[i].dstOffset,c->pRegions[i].size);}
static VKAPI_ATTR void VKAPI_CALL p130_cb2(VkCommandBuffer cb,const VkCopyBufferInfo2 *c){p130_copy2(c);p130_n_cb2(cb,c);}
static VKAPI_ATTR void VKAPI_CALL p130_cb2k(VkCommandBuffer cb,const VkCopyBufferInfo2 *c){p130_copy2(c);p130_n_cb2k(cb,c);}
static VKAPI_ATTR void VKAPI_CALL p130_fill(VkCommandBuffer cb,VkBuffer d,VkDeviceSize o,VkDeviceSize n,uint32_t v){p130_wrote(d,o,n);p130_n_fill(cb,d,o,n,v);}
static VKAPI_ATTR void VKAPI_CALL p130_upd(VkCommandBuffer cb,VkBuffer d,VkDeviceSize o,VkDeviceSize n,const void *p){p130_wrote(d,o,n);p130_n_upd(cb,d,o,n,p);}
static PFN_vkVoidFunction p130_wrap(const char *name,PFN_vkVoidFunction f){
    if(!f||!name||!mc7_tm_on()||!p130_on()||!mc7_tm_pool_upload_on())return f;
#define P130_R(fn,slot,mine) if(!strcmp(name,#fn)){if(slot&&slot!=(__typeof__(slot))f)return f;slot=(__typeof__(slot))f;return (PFN_vkVoidFunction)mine;}
    P130_R(vkCmdCopyBufferToImage,p130_n_up,p130_up) P130_R(vkCmdCopyBuffer,p130_n_cb,p130_cb) P130_R(vkCmdCopyBuffer2,p130_n_cb2,p130_cb2) P130_R(vkCmdCopyBuffer2KHR,p130_n_cb2k,p130_cb2k)
    P130_R(vkCmdFillBuffer,p130_n_fill,p130_fill) P130_R(vkCmdUpdateBuffer,p130_n_upd,p130_upd)
#undef P130_R
    return f;
}
#endif
