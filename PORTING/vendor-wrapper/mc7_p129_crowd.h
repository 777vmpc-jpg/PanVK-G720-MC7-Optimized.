/* SPDX-License-Identifier: GPL-3.0-or-later
 * P129 (118.40.202): how much of FC 27's crowd changes between two uploads? Counted, nothing is changed.
 *
 * The host sends the crowd's buffer textures (16384x34 and 16384x14, 16 bytes a texel: 12 MiB) whole, about 17 times a second in the 201 run, 1.1 ms of GPU each
 * time and near 100 GB in seven and a half minutes; the GPU's own copies into their storage came to 8 GB. Before rows can be left out it has to be known that nothing else
 * writes them. For one second in 16: 64 bytes of every 4 KiB of the host's bytes against the last upload's, and whether a place that changed is one the
 * mirror (P47) has seen the GPU copy to. Off with MC7_FC_WATCH=0. */
#ifndef MC7_P129_CROWD_H
#define MC7_P129_CROWD_H
enum { P129_IMGS=4,P129_ROWS=64,P129_AT=4096 };
static PFN_vkCmdCopyBufferToImage p129_n_up;
static struct p129_img { uint64_t h;uint32_t *s;uint64_t have,turn; } p129_imgs[P129_IMGS];     /* a hash of each place, rows with one, the second they are from */
static uint64_t p129_same,p129_copied,p129_other,p129_uploads;static uint32_t p129_rows;             /* under mc7_tm_mu */
static inline uint32_t p129_hash(const uint8_t *p){uint64_t h=1469598103934665603ull,v;for(unsigned i=0;i<64;i+=8){memcpy(&v,p+i,8);h=(h^v)*1099511628211ull;h^=h>>29;}return (uint32_t)(h^h>>32);}
static void p129_look(const struct mc7_tm_img *im,const uint8_t *scr,uint32_t row0,uint32_t rows,uint64_t turn){
    const uint64_t pitch=(uint64_t)MC7_TM_ROW*im->bpt;const uint32_t per=(uint32_t)(pitch/P129_AT);
    if(!per||per>64||row0+(uint64_t)rows>P129_ROWS||im->rows>P129_ROWS)return;
    struct p129_img *g=NULL;for(unsigned i=0;i<P129_IMGS&&!g;i++)if(p129_imgs[i].h==im->h||!p129_imgs[i].h)g=&p129_imgs[i];
    if(!g){static unsigned out;g=&p129_imgs[out++%P129_IMGS];g->h=0;}
    if(!g->s&&!(g->s=malloc(P129_ROWS*64*sizeof *g->s)))return;
    if(g->h!=im->h||g->turn!=turn){g->h=im->h;g->turn=turn;g->have=0;}
    for(uint32_t y=row0;y<row0+rows;y++){
        const bool had=g->have>>y&1;g->have|=1ull<<y;
        for(uint32_t i=0;i<per;i++){
            const uint32_t v=p129_hash(scr+(y-row0)*pitch+(uint64_t)i*P129_AT),was=g->s[y*64+i];g->s[y*64+i]=v;
            if(!had)continue;
            if(v==was){p129_same++;continue;}
            const uint64_t io=y*pitch+(uint64_t)i*P129_AT;bool c=false;
            for(unsigned k=0;k<im->nr&&!c;k++)c=im->r[k].io<io+64&&io<im->r[k].io+im->r[k].n;
            if(c)p129_copied++;else{p129_other++;p129_rows=y;}
        }
    }
}
static VKAPI_ATTR void VKAPI_CALL p129_up(VkCommandBuffer cb,VkBuffer buf,VkImage img,VkImageLayout l,uint32_t n,const VkBufferImageCopy *r){
    const uint64_t now=mc7_tm_now_ms()/1000u;
    if(!(now&15u)&&r&&n&&r[0].imageExtent.width==MC7_TM_ROW){
        pthread_mutex_lock(&mc7_tm_mu);
        const struct mc7_tm_img *im=mc7_tm_img_find((uint64_t)(uintptr_t)img);
        if(im&&im->base&&!im->weak&&im->bpt>=8){
            for(uint32_t k=0;k<n;k++){const uint8_t *scr=NULL;uint32_t y=0,rows=0;if(mc7_tm_scratch((uint64_t)(uintptr_t)buf,&r[k],im,&scr,&y,&rows)&&scr)p129_look(im,scr,y,rows,now);}
            p129_uploads++;static uint64_t said;
            if(now>=said+60&&p129_same+p129_copied+p129_other>50000){said=now;
                LOGI("P129 crowd uploads looked at: %llu; places as in the upload before %llu, changed where the GPU copies %llu, changed elsewhere %llu (last in row %u)",(unsigned long long)p129_uploads,
                    (unsigned long long)p129_same,(unsigned long long)p129_copied,(unsigned long long)p129_other,p129_rows);}
        }
        pthread_mutex_unlock(&mc7_tm_mu);
    }
    p129_n_up(cb,buf,img,l,n,r);
}
static PFN_vkVoidFunction p129_wrap(const char *name,PFN_vkVoidFunction f){
    if(!f||!name||strcmp(name,"vkCmdCopyBufferToImage")||!mc7_tm_on()||!p128_on())return f;
    if(p129_n_up&&p129_n_up!=(PFN_vkCmdCopyBufferToImage)f)return f;
    p129_n_up=(PFN_vkCmdCopyBufferToImage)f;return (PFN_vkVoidFunction)p129_up;
}
#endif
