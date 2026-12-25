/* SPDX-License-Identifier: GPL-3.0-or-later
 * P141 (118.40.209): a full-screen picture of FC 27 that nothing reads is not drawn.
 *
 * Every frame the game puts the scene through its colour table twice: into an 8-bit picture without the interface (ab2b6579dacf38a0, 1.1 ms of GPU at 1080p) and then
 * again, from the scene's light, together with the interface (6c1b070417bfd32e). Counted on the phone in 205 (P128): in play the first is the picture for the screen
 * itself, and the second is drawn over all of it before anything looked at it; in the menus nothing touches it until it is drawn again.
 *
 * So what happens to such a picture is followed, in the order the commands are recorded. It was for nothing when the next thing over it is a clear of all of it, one of
 * the last full-screen draws (opaque, three corners), or the same draw again. Anything else was a use: a pass that goes on over it, a set or a push that holds it, a set
 * past the first (the texture pool may hold it), a copy from or into it. After P141_SURE pictures in a row for nothing, the pass that draws it is left out, begin, draw
 * and end; its barrier stays. The first use after that shows one old picture, everything is drawn again from the next on, and after P141_WRONG such cases it stays so for
 * the rest of the run. A command it cannot follow turns it off.
 *
 * Below the parts that look at the game's passes (P99, P101, P105), which see it all as before. Needs P111's record of the views. FC 27; MC7_FC_UNREAD=0 off. */
#ifndef MC7_P141_UNREAD_H
#define MC7_P141_UNREAD_H
#include "mc7_p111_overlap.h"
#ifndef P141_SURE
#define P141_SURE 240u
#endif
enum { P141_IMGS=8,P141_WRONG=3,P141_SETIMG=12 };
enum { P141_EARLY=1,P141_FULL=2 };                                     /* a pixel shader: the picture without the interface; it, or one that draws over everything as well */
enum { P141_LOADED,P141_SAMPLED,P141_POOLED,P141_COPIED,P141_KINDS };
struct p141_slot { uint64_t img,age;uint32_t w,h;bool fresh,out,seen;pthread_t by;VkCommandBuffer cb; };   /* fresh: nothing came after the draw; out: that draw was left out; seen: by another thread's set */
static struct { pthread_mutex_t mu;struct p141_slot s[P141_IMGS];uint64_t drawn,left,unread;uint32_t live[P141_KINDS],wrong; } p141={.mu=PTHREAD_MUTEX_INITIALIZER};
static atomic_uint p141_run,p141_fresh;static atomic_bool p141_off;
struct p141_set { pthread_mutex_t mu;uint32_t n;bool more;struct {uint32_t b;uint64_t img;} i[P141_SETIMG]; };
static struct p111_map p141_mods=P111_MAP,p141_pipes=P111_MAP,p141_rps=P111_MAP,p141_sets=P111_MAP,p141_cbs=P111_MAP;
struct p141_cb { uint32_t kind;bool in,held,empty;uint32_t wait,w,h,natt;uint64_t img;bool whole;    /* held: its begin is kept back; empty: begin and draw were left out; wait: 1 + the slot its first command decides about */
    uint64_t cset,cimg[8];uint32_t ncimg;bool cmore;                                                    /* what is bound for compute */
    VkRenderPassBeginInfo rb;VkRenderPassAttachmentBeginInfo ab;VkImageView view;VkSubpassContents sc; };

/* A module by its shape: P112 and P127 change these shaders in the pack before the host reads them, so their words are not the game's. */
static uint32_t p141_module(const uint32_t *w,size_t n){
    if(!w||n<3000||n>5400||w[0]!=0x07230203u)return 0;
    uint32_t img=0,tab=0,reads=0,sets=0;bool frag=false;
    for(size_t i=5;i<n;i+=w[i]>>16){
        const uint32_t op=w[i]&0xffffu,len=w[i]>>16;if(!len||i+len>n)return 0;
        if(op==15&&len>2)frag=w[i+1]==4;
        else if(op==25&&len>=9){if(w[i+3]==2)tab++;else if(w[i+3]==1)img++;}
        else if(op==88)reads++;
        else if(op==71&&len==4&&w[i+2]==33)sets|=w[i+3]>=256&&w[i+3]<280?1u<<(w[i+3]-256):1u<<31;
        else if(op==87||op==95||op==98||op==99)return 0;
    }
    if(!frag||tab!=1||img!=1)return 0;
    return reads==2&&sets==0x1fu?P141_EARLY|P141_FULL:reads==3&&sets==0x7fu?P141_FULL:0;
}
static uint32_t p141_blend(const VkPipelineColorBlendStateCreateInfo *b){       /* what is left of FULL: something blended or masked is not drawn over everything */
    if(!b)return ~0u;
    for(uint32_t i=0;i<b->attachmentCount;i++)if(b->pAttachments&&(b->pAttachments[i].blendEnable||(b->pAttachments[i].colorWriteMask&7u)!=7u))return ~(uint32_t)P141_FULL;
    return b->logicOpEnable?~(uint32_t)P141_FULL:~0u;
}
static bool p141_on(void){
    static atomic_int on=-1;int v=atomic_load_explicit(&on,memory_order_relaxed);
    if(v<0){
        if(!getenv("DM_TEMP"))return false;
        const char *e=getenv("MC7_FC_UNREAD");v=p1_title("/0100C49025D3E000")&&p111_on()&&!(e&&!strcmp(e,"0"));int was=-1;
        if(atomic_compare_exchange_strong(&on,&was,v))P111_LOG("P141 the picture without the interface: %s (MC7_FC_UNREAD=0 off)",v?"left out while nothing reads it":"drawn in every frame");
    }
    return v!=0;
}
static void p141_strange(VkCommandBuffer cb);
static const char *const p141_what[P141_KINDS]={"drawn over in part","read as a texture","possibly read from the texture pool","copied"};
/* p141.mu held, all of these */
static struct p141_slot *p141_find(uint64_t img){for(uint32_t i=0;img&&i<P141_IMGS;i++)if(p141.s[i].img==img)return &p141.s[i];return NULL;}
static void p141_done(struct p141_slot *s){if(s->fresh)atomic_fetch_sub(&p141_fresh,1);s->fresh=s->out=s->seen=false;}
static void p141_dead(struct p141_slot *s){if(!s->fresh)return;p141_done(s);p141.unread++;atomic_fetch_add_explicit(&p141_run,1,memory_order_relaxed);}
static void p141_live(struct p141_slot *s,uint32_t kind){
    if(!s->fresh)return;
    const bool out=s->out;p141_done(s);
    const uint32_t run=atomic_exchange(&p141_run,0);p141.live[kind]++;
    if(out){
        const bool off=++p141.wrong>=P141_WRONG;if(off)atomic_store(&p141_off,true);
        P111_LOG("P141 the picture without the interface was %s after %u in a row nothing read: one old picture, drawn again from here on%s",p141_what[kind],run,off?" for the rest of the run":"");
    }
}
static struct p141_slot *p141_slot_for(uint64_t img){
    struct p141_slot *s=p141_find(img);if(s||!img)return s;
    s=&p141.s[0];
    for(uint32_t i=0;i<P141_IMGS;i++){struct p141_slot *t=&p141.s[i];if(!t->img){s=t;break;}if(t->fresh<s->fresh||(t->fresh==s->fresh&&t->age<s->age))s=t;}
    p141_done(s);memset(s,0,sizeof *s);s->img=img;atomic_store(&p141_run,0);   /* (a new one: looked at from the start) */
    return s;
}
static uint32_t p141_mask(uint64_t img){uint32_t m=0;for(uint32_t i=0;img&&i<P141_IMGS;i++)if(p141.s[i].fresh&&p141.s[i].img==img)m|=1u<<i;return m;}
static uint32_t p141_all(void){uint32_t m=0;for(uint32_t i=0;i<P141_IMGS;i++)if(p141.s[i].fresh)m|=1u<<i;return m;}
static uint32_t p141_set_mask(VkDescriptorSet set){                     /* fresh pictures a set holds, or may */
    uint64_t v=0;if(!p111_get(&p141_sets,P111_U(set),&v)||!v)return 0;
    struct p141_set *r=(struct p141_set *)(uintptr_t)v;uint32_t m=0;
    pthread_mutex_lock(&r->mu);
    if(r->more)m=p141_all();else for(uint32_t i=0;i<r->n;i++)m|=p141_mask(r->i[i].img);
    pthread_mutex_unlock(&r->mu);return m;
}
/* A picture for the screen is read by the thread that presents, in a command buffer of its own: whether that comes before what the recorder draws over it next is seen
 * only then. So its reading is noted, and a use if nothing was drawn over the picture by the next frame. */
static void p141_used(VkCommandBuffer cb,uint32_t m,uint32_t kind){
    for(uint32_t i=0;i<P141_IMGS;i++)if(m>>i&1){if(p141.s[i].cb==cb||pthread_equal(p141.s[i].by,pthread_self()))p141_live(&p141.s[i],kind);else p141.s[i].seen=true;}
}

static struct p141_cb *p141_of(VkCommandBuffer cb){
    static _Thread_local VkCommandBuffer last;static _Thread_local struct p141_cb *lr;
    if(last==cb&&lr)return lr;
    uint64_t v=0;if(!p111_get(&p141_cbs,P111_U((uintptr_t)cb),&v)||!v)return NULL;
    last=cb;return lr=(struct p141_cb *)(uintptr_t)v;
}
static _Atomic(PFN_vkCmdBeginRenderPass) p141_n_brp;static _Atomic(PFN_vkCmdEndRenderPass) p141_n_erp;static _Atomic(PFN_vkCmdBeginRendering) p141_n_br;static _Atomic(PFN_vkCmdEndRendering) p141_n_er;
static _Atomic(PFN_vkCmdDraw) p141_n_draw;static _Atomic(PFN_vkCmdBindPipeline) p141_n_pipe;static _Atomic(PFN_vkCmdBindDescriptorSets) p141_n_sets;static _Atomic(PFN_vkCmdPushDescriptorSetKHR) p141_n_push,p141_n_pushk;
static _Atomic(PFN_vkCmdClearColorImage) p141_n_cc;static _Atomic(PFN_vkCmdClearAttachments) p141_n_ca;static _Atomic(PFN_vkCmdCopyImage) p141_n_ci;static _Atomic(PFN_vkCmdBlitImage) p141_n_bi;
static _Atomic(PFN_vkCmdResolveImage) p141_n_ri;static _Atomic(PFN_vkCmdCopyImageToBuffer) p141_n_cib;static _Atomic(PFN_vkCmdCopyBufferToImage) p141_n_cbi;static _Atomic(PFN_vkBeginCommandBuffer) p141_n_bcb;
static _Atomic(PFN_vkCreateShaderModule) p141_n_csm;static _Atomic(PFN_vkCreateGraphicsPipelines) p141_n_cgp;static _Atomic(PFN_vkCreateRenderPass) p141_n_crp;static _Atomic(PFN_vkDestroyImage) p141_n_di;
static _Atomic(PFN_vkAllocateDescriptorSets) p141_n_ads;static _Atomic(PFN_vkUpdateDescriptorSets) p141_n_uds;static _Atomic(PFN_vkUpdateDescriptorSetWithTemplate) p141_n_udt;
#define P141_N(f) atomic_load_explicit(&p141_n_##f,memory_order_relaxed)

static void p141_begin_now(VkCommandBuffer cb,struct p141_cb *c){
    c->held=false;VkRenderPassBeginInfo b=c->rb;VkRenderPassAttachmentBeginInfo a=c->ab;a.pAttachments=&c->view;b.pNext=&a;P141_N(brp)(cb,&b,c->sc);
}
/* In front of every command that is not state, and of every draw but the known ones. */
static void p141_other(VkCommandBuffer cb){
    struct p141_cb *c=p141_of(cb);if(!c||!c->in)return;
    if(c->empty){                                                       /* the pass that was left out goes on: into the picture as it was */
        pthread_mutex_lock(&p141.mu);struct p141_slot *s=p141_find(c->img);if(s)p141_live(s,P141_LOADED);pthread_mutex_unlock(&p141.mu);
        c->empty=false;c->held=true;
    }
    if(c->held)p141_begin_now(cb,c);
}
static void p141_first(struct p141_cb *c,bool covers){                  /* the first drawing in a pass over a fresh picture */
    pthread_mutex_lock(&p141.mu);
    struct p141_slot *s=&p141.s[c->wait-1];c->wait=0;
    if(covers)p141_dead(s);else p141_live(s,P141_LOADED);
    pthread_mutex_unlock(&p141.mu);
}
static void p141_any_draw(VkCommandBuffer cb){
    struct p141_cb *c=p141_of(cb);if(!c||!(c->wait||c->held||c->empty))return;
    if(c->wait)p141_first(c,false);
    p141_other(cb);
}
/* The draw of the picture itself. True: left out. */
static bool p141_early(VkCommandBuffer cb,struct p141_cb *c){
    pthread_mutex_lock(&p141.mu);
    p141.drawn++;
    for(uint32_t i=0;i<P141_IMGS;i++){struct p141_slot *t=&p141.s[i];if(t->fresh&&t->seen&&t->img!=c->img)p141_live(t,P141_SAMPLED);}
    struct p141_slot *s=p141_slot_for(c->img);bool out=false;
    if(s){
        if(s->fresh){if(s->seen)p141_live(s,P141_SAMPLED);else p141_dead(s);}
        out=c->held&&!atomic_load(&p141_off)&&atomic_load(&p141_run)>=P141_SURE;
        s->fresh=true;s->seen=false;s->age=p141.drawn;s->w=c->w;s->h=c->h;s->by=pthread_self();s->cb=cb;atomic_fetch_add(&p141_fresh,1);
        const uint32_t k=(uint32_t)(s-p141.s);uint32_t m=c->cset?p141_set_mask((VkDescriptorSet)c->cset)&1u<<k:0;
        for(uint32_t i=0;i<c->ncimg;i++)m|=c->cimg[i]==c->img?1u<<k:0;
        if(m||c->cmore){out=false;p141_used(cb,1u<<k,P141_SAMPLED);}      /* what is bound for compute holds it already */
        s->out=out&&s->fresh;out=s->out;
        if(out&&(++p141.left==1||(p141.left>=1000&&!(p141.left&(p141.left-1)))))
            P111_LOG("P141 the picture without the interface left out %llu times (of %llu; nothing read it %llu times, uses: %u drawn over in part, %u as a texture, %u with the texture pool, %u copied)",(unsigned long long)p141.left,
                (unsigned long long)p141.drawn,(unsigned long long)p141.unread,p141.live[P141_LOADED],p141.live[P141_SAMPLED],p141.live[P141_POOLED],p141.live[P141_COPIED]);
        else if(!out&&!(p141.drawn%3000))
            P111_LOG("P141 the picture without the interface drawn %llu times, left out %llu; nothing read it %llu times, uses: %u drawn over in part, %u as a texture, %u with the texture pool, %u copied%s",(unsigned long long)p141.drawn,
                (unsigned long long)p141.left,(unsigned long long)p141.unread,p141.live[P141_LOADED],p141.live[P141_SAMPLED],p141.live[P141_POOLED],p141.live[P141_COPIED],atomic_load(&p141_off)?"; off":c->held||c->natt!=1?"":"; its pass could not be kept back");
    }
    pthread_mutex_unlock(&p141.mu);return out;
}
static VKAPI_ATTR void VKAPI_CALL p141_draw(VkCommandBuffer cb,uint32_t vc,uint32_t ic,uint32_t fv,uint32_t fi){
    struct p141_cb *c=p141_of(cb);
    if(c&&c->in&&(c->wait||c->held||c->empty||(c->kind&P141_EARLY))){
        const bool three=vc==3&&ic==1;
        if(c->empty)p141_other(cb);
        if(c->wait)p141_first(c,(c->kind&P141_FULL)&&three&&c->whole);
        if((c->kind&P141_EARLY)&&three&&c->natt==1&&c->img&&p141_early(cb,c)){c->held=false;c->empty=true;return;}
        if(c->held)p141_begin_now(cb,c);
    }
    P141_N(draw)(cb,vc,ic,fv,fi);
}
/* cleared: attachments whose old contents go at the begin. */
static void p141_enter(struct p141_cb *c,const VkRect2D *a,uint32_t n,uint32_t natt,const VkImageView *v,uint32_t cleared){
    c->in=true;c->held=c->empty=false;c->wait=0;c->natt=natt;c->img=0;c->whole=false;
    c->w=a->offset.x||a->offset.y?0:a->extent.width;c->h=a->offset.x||a->offset.y?0:a->extent.height;
    if(n==1)(void)p111_get(&p111_views,P111_U(v[0]),&c->img);
    if(!atomic_load(&p141_fresh))return;
    pthread_mutex_lock(&p141.mu);
    for(uint32_t k=0;k<n;k++){
        uint64_t img=0;if(!v[k]||!p111_get(&p111_views,P111_U(v[k]),&img))continue;
        struct p141_slot *s=p141_find(img);if(!s||!s->fresh)continue;
        const bool whole=c->w&&c->w>=s->w&&c->h>=s->h;
        if(cleared>>k&1){if(whole)p141_dead(s);else p141_live(s,P141_LOADED);}
        else if(c->wait)p141_live(s,P141_LOADED);
        else{c->wait=1+(uint32_t)(s-p141.s);c->whole=whole;}
    }
    pthread_mutex_unlock(&p141.mu);
}
static VKAPI_ATTR void VKAPI_CALL p141_begin_rp(VkCommandBuffer cb,const VkRenderPassBeginInfo *i,VkSubpassContents sc){
    struct p141_cb *c=p141_of(cb);
    if(c){
        const VkRenderPassAttachmentBeginInfo *ab=NULL;uint32_t others=0;uint64_t rp=0;
        for(const VkBaseInStructure *p=i->pNext;p;p=p->pNext)if(p->sType==VK_STRUCTURE_TYPE_RENDER_PASS_ATTACHMENT_BEGIN_INFO)ab=(const void *)p;else others++;
        (void)p111_get(&p141_rps,P111_U(i->renderPass),&rp);
        if(!ab){                                                        /* no targets, or in a framebuffer nobody looked into */
            if(!(rp>>61&1))p141_strange(cb);
            p141_enter(c,&i->renderArea,0,0,NULL,0);
        }else if(!rp){                                                  /* a pass of another kind: a use of whatever it is given */
            if(atomic_load(&p141_fresh)){pthread_mutex_lock(&p141.mu);
                for(uint32_t k=0;k<ab->attachmentCount;k++){uint64_t img=0;if(p111_get(&p111_views,P111_U(ab->pAttachments[k]),&img)){struct p141_slot *s=p141_find(img);if(s)p141_live(s,P141_LOADED);}}
                pthread_mutex_unlock(&p141.mu);}
            p141_enter(c,&i->renderArea,0,ab->attachmentCount,NULL,0);
        }else{
            const uint32_t colours=(uint32_t)(rp>>32)&15u;
            p141_enter(c,&i->renderArea,colours<ab->attachmentCount?colours:ab->attachmentCount,ab->attachmentCount,ab->pAttachments,(uint32_t)rp);
            /* kept back until its first command: the picture's own pass, once it may be left out */
            if(c->img&&ab->attachmentCount==1&&colours==1&&!(uint32_t)rp&&(rp>>62&1)&&!others&&sc==VK_SUBPASS_CONTENTS_INLINE&&!atomic_load_explicit(&p141_off,memory_order_relaxed)&&atomic_load_explicit(&p141_run,memory_order_relaxed)>=P141_SURE-1){
                pthread_mutex_lock(&p141.mu);c->held=p141_find(c->img)!=NULL;pthread_mutex_unlock(&p141.mu);
                if(c->held){c->rb=*i;c->ab=*ab;c->ab.pNext=NULL;c->view=ab->pAttachments[0];c->rb.clearValueCount=0;c->rb.pClearValues=NULL;c->sc=sc;return;}
            }
        }
    }
    P141_N(brp)(cb,i,sc);
}
static VKAPI_ATTR void VKAPI_CALL p141_begin(VkCommandBuffer cb,const VkRenderingInfo *i){
    struct p141_cb *c=p141_of(cb);
    if(c){
        VkImageView v[8];uint32_t cleared=0;const uint32_t n=i->colorAttachmentCount<8?i->colorAttachmentCount:8;
        for(uint32_t k=0;k<n;k++){v[k]=i->pColorAttachments[k].imageView;if(i->pColorAttachments[k].loadOp!=VK_ATTACHMENT_LOAD_OP_LOAD)cleared|=1u<<k;}
        p141_enter(c,&i->renderArea,n,n+(i->pDepthAttachment&&i->pDepthAttachment->imageView)+(i->pStencilAttachment&&i->pStencilAttachment->imageView),v,cleared);
    }
    P141_N(br)(cb,i);
}
static bool p141_leave(VkCommandBuffer cb){                             /* true: its end is left out as well */
    struct p141_cb *c=p141_of(cb);if(!c)return false;
    const bool out=c->empty;
    if(c->held)p141_begin_now(cb,c);
    c->in=c->held=c->empty=false;c->wait=0;return out;                  /* (a pass that drew nothing leaves the picture as it was) */
}
static VKAPI_ATTR void VKAPI_CALL p141_end_rp(VkCommandBuffer cb){if(!p141_leave(cb))P141_N(erp)(cb);}
static VKAPI_ATTR void VKAPI_CALL p141_end(VkCommandBuffer cb){(void)p141_leave(cb);P141_N(er)(cb);}
static VKAPI_ATTR void VKAPI_CALL p141_bind_pipe(VkCommandBuffer cb,VkPipelineBindPoint bp,VkPipeline p){
    if(bp==VK_PIPELINE_BIND_POINT_GRAPHICS){struct p141_cb *c=p141_of(cb);uint64_t k=0;if(c){(void)p111_get(&p141_pipes,P111_U(p),&k);c->kind=(uint32_t)k;}}
    P141_N(pipe)(cb,bp,p);
}
static VKAPI_ATTR void VKAPI_CALL p141_bind_sets(VkCommandBuffer cb,VkPipelineBindPoint bp,VkPipelineLayout l,uint32_t first,uint32_t n,const VkDescriptorSet *s,uint32_t nd,const uint32_t *o){
    struct p141_cb *c=bp==VK_PIPELINE_BIND_POINT_COMPUTE?p141_of(cb):NULL;
    if(c&&!first&&n){c->cset=P111_U(s[0]);c->ncimg=0;c->cmore=false;}
    if(atomic_load(&p141_fresh)){
        pthread_mutex_lock(&p141.mu);
        for(uint32_t k=0;k<n;k++)p141_used(cb,first+k?p141_all():p141_set_mask(s[k]),first+k?P141_POOLED:P141_SAMPLED);
        pthread_mutex_unlock(&p141.mu);
    }
    P141_N(sets)(cb,bp,l,first,n,s,nd,o);
}
static void p141_pushed(VkCommandBuffer cb,VkPipelineBindPoint bp,uint32_t set,uint32_t n,const VkWriteDescriptorSet *w){
    struct p141_cb *c=bp==VK_PIPELINE_BIND_POINT_COMPUTE?p141_of(cb):NULL;const bool fresh=atomic_load(&p141_fresh);
    if(c&&!set)c->cset=0;
    if(!c&&!fresh)return;
    for(uint32_t k=0;k<n;k++)if(p111_image_type(w[k].descriptorType)&&w[k].pImageInfo)for(uint32_t e=0;e<w[k].descriptorCount;e++){
        uint64_t img=0;if(!w[k].pImageInfo[e].imageView||!p111_get(&p111_views,P111_U(w[k].pImageInfo[e].imageView),&img))continue;
        if(fresh){pthread_mutex_lock(&p141.mu);p141_used(cb,p141_mask(img),P141_SAMPLED);pthread_mutex_unlock(&p141.mu);}
        if(c){uint32_t i=0;while(i<c->ncimg&&c->cimg[i]!=img)i++;
            if(i==c->ncimg){if(c->ncimg==8)c->ncimg=0;c->cimg[c->ncimg++]=img;}}   /* (the last ones pushed) */
    }
}
static VKAPI_ATTR void VKAPI_CALL p141_push(VkCommandBuffer cb,VkPipelineBindPoint bp,VkPipelineLayout l,uint32_t set,uint32_t n,const VkWriteDescriptorSet *w){p141_pushed(cb,bp,set,n,w);P141_N(push)(cb,bp,l,set,n,w);}
static VKAPI_ATTR void VKAPI_CALL p141_pushk(VkCommandBuffer cb,VkPipelineBindPoint bp,VkPipelineLayout l,uint32_t set,uint32_t n,const VkWriteDescriptorSet *w){p141_pushed(cb,bp,set,n,w);P141_N(pushk)(cb,bp,l,set,n,w);}
static VKAPI_ATTR void VKAPI_CALL p141_clear(VkCommandBuffer cb,VkImage im,VkImageLayout l,const VkClearColorValue *v,uint32_t n,const VkImageSubresourceRange *r){
    p141_other(cb);
    if(atomic_load(&p141_fresh)){
        pthread_mutex_lock(&p141.mu);struct p141_slot *s=p141_find(P111_U(im));
        if(s){bool whole=false;for(uint32_t k=0;k<n;k++)whole|=!r[k].baseMipLevel&&!r[k].baseArrayLayer;if(whole)p141_dead(s);}
        pthread_mutex_unlock(&p141.mu);
    }
    P141_N(cc)(cb,im,l,v,n,r);
}
static VKAPI_ATTR void VKAPI_CALL p141_clear_att(VkCommandBuffer cb,uint32_t na,const VkClearAttachment *a,uint32_t nr,const VkClearRect *r){
    struct p141_cb *c=p141_of(cb);
    if(c&&(c->wait||c->held||c->empty)){
        bool all=false;
        if(c->wait&&c->natt)for(uint32_t i=0;i<na;i++)for(uint32_t k=0;k<nr;k++)
            all|=(a[i].aspectMask&VK_IMAGE_ASPECT_COLOR_BIT)&&!a[i].colorAttachment&&!r[k].baseArrayLayer&&!r[k].rect.offset.x&&!r[k].rect.offset.y&&r[k].rect.extent.width>=c->w&&r[k].rect.extent.height>=c->h;
        if(c->wait)p141_first(c,all&&c->whole&&c->img);                 /* (img: its only colour target) */
        p141_other(cb);
    }
    P141_N(ca)(cb,na,a,nr,r);
}
static void p141_copied(VkCommandBuffer cb,VkImage a,VkImage b){
    p141_other(cb);if(!atomic_load(&p141_fresh))return;
    pthread_mutex_lock(&p141.mu);struct p141_slot *s=p141_find(P111_U(a)),*d=p141_find(P111_U(b));if(s)p141_live(s,P141_COPIED);if(d)p141_live(d,P141_COPIED);pthread_mutex_unlock(&p141.mu);
}
static VKAPI_ATTR void VKAPI_CALL p141_ci(VkCommandBuffer cb,VkImage s,VkImageLayout sl,VkImage d,VkImageLayout dl,uint32_t n,const VkImageCopy *r){p141_copied(cb,s,d);P141_N(ci)(cb,s,sl,d,dl,n,r);}
static VKAPI_ATTR void VKAPI_CALL p141_bi(VkCommandBuffer cb,VkImage s,VkImageLayout sl,VkImage d,VkImageLayout dl,uint32_t n,const VkImageBlit *r,VkFilter f){p141_copied(cb,s,d);P141_N(bi)(cb,s,sl,d,dl,n,r,f);}
static VKAPI_ATTR void VKAPI_CALL p141_ri(VkCommandBuffer cb,VkImage s,VkImageLayout sl,VkImage d,VkImageLayout dl,uint32_t n,const VkImageResolve *r){p141_copied(cb,s,d);P141_N(ri)(cb,s,sl,d,dl,n,r);}
static VKAPI_ATTR void VKAPI_CALL p141_cib(VkCommandBuffer cb,VkImage s,VkImageLayout sl,VkBuffer d,uint32_t n,const VkBufferImageCopy *r){p141_copied(cb,s,VK_NULL_HANDLE);P141_N(cib)(cb,s,sl,d,n,r);}
static VKAPI_ATTR void VKAPI_CALL p141_cbi(VkCommandBuffer cb,VkBuffer s,VkImage d,VkImageLayout dl,uint32_t n,const VkBufferImageCopy *r){p141_copied(cb,VK_NULL_HANDLE,d);P141_N(cbi)(cb,s,d,dl,n,r);}
static VKAPI_ATTR VkResult VKAPI_CALL p141_begin_cb(VkCommandBuffer cb,const VkCommandBufferBeginInfo *i){
    uint64_t v=0;struct p141_cb *c;
    if(p111_get(&p141_cbs,P111_U((uintptr_t)cb),&v)&&v)c=(struct p141_cb *)(uintptr_t)v;
    else if((c=calloc(1,sizeof *c)))p111_put(&p141_cbs,P111_U((uintptr_t)cb),(uint64_t)(uintptr_t)c);else atomic_store(&p141_off,true);
    if(c)memset(c,0,offsetof(struct p141_cb,rb));
    return P141_N(bcb)(cb,i);
}
static void p141_strange(VkCommandBuffer cb){                          /* a command that may use a picture in a way not looked at */
    p141_other(cb);
    if(!atomic_exchange(&p141_off,true))P111_LOG("P141 off: a command it does not follow");
}

/* ---------- Objects ---------- */
static VKAPI_ATTR VkResult VKAPI_CALL p141_create_module(VkDevice d,const VkShaderModuleCreateInfo *i,const VkAllocationCallbacks *a,VkShaderModule *o){
    const uint32_t k=i&&i->pCode?p141_module(i->pCode,i->codeSize/4):0;uint64_t was=0;const VkResult r=P141_N(csm)(d,i,a,o);
    if(!r&&(k||(p111_get(&p141_mods,P111_U(*o),&was)&&was)))p111_put(&p141_mods,P111_U(*o),k);
    return r;}
static VKAPI_ATTR VkResult VKAPI_CALL p141_create_pipes(VkDevice d,VkPipelineCache pc,uint32_t n,const VkGraphicsPipelineCreateInfo *i,const VkAllocationCallbacks *a,VkPipeline *o){
    const VkResult r=P141_N(cgp)(d,pc,n,i,a,o);
    for(uint32_t k=0;k<n;k++)if(o[k]){
        uint64_t f=0,was=0,m;
        for(uint32_t s=0;s<i[k].stageCount;s++)if(i[k].pStages[s].stage==VK_SHADER_STAGE_FRAGMENT_BIT&&p111_get(&p141_mods,P111_U(i[k].pStages[s].module),&m))f|=m;
        for(const VkBaseInStructure *p=i[k].pNext;p;p=p->pNext)if(p->sType==VK_STRUCTURE_TYPE_PIPELINE_LIBRARY_CREATE_INFO_KHR){const VkPipelineLibraryCreateInfoKHR *l=(const void *)p;
            for(uint32_t e=0;e<l->libraryCount;e++)if(p111_get(&p141_pipes,P111_U(l->pLibraries[e]),&m))f|=m;}
        if(f)f&=p141_blend(i[k].pColorBlendState);
        if(f||(p111_get(&p141_pipes,P111_U(o[k]),&was)&&was))p111_put(&p141_pipes,P111_U(o[k]),f);
    }
    return r;}
static VKAPI_ATTR VkResult VKAPI_CALL p141_create_rp(VkDevice d,const VkRenderPassCreateInfo *i,const VkAllocationCallbacks *a,VkRenderPass *o){
    const VkResult r=P141_N(crp)(d,i,a,o);if(r)return r;
    /* bit 63 known, 62 every layout stays and everything is stored, 61 no attachments, 32..35 the colour attachments (they come first, in order), 0..31 those not loaded */
    uint64_t v=0;
    if(i->subpassCount==1&&i->attachmentCount<=9&&i->pSubpasses[0].colorAttachmentCount<=8&&!i->pSubpasses[0].inputAttachmentCount&&!i->pSubpasses[0].pResolveAttachments){
        bool stay=true,order=true;uint32_t c=0;v=1ull<<63;
        for(uint32_t k=0;k<i->pSubpasses[0].colorAttachmentCount;k++){const uint32_t t=i->pSubpasses[0].pColorAttachments[k].attachment;if(t==VK_ATTACHMENT_UNUSED)continue;order=order&&t==c;c++;}
        for(uint32_t k=0;k<i->attachmentCount;k++){const VkAttachmentDescription *q=&i->pAttachments[k];stay=stay&&q->initialLayout==q->finalLayout&&q->storeOp==VK_ATTACHMENT_STORE_OP_STORE;if(q->loadOp!=VK_ATTACHMENT_LOAD_OP_LOAD)v|=1ull<<k;}
        v|=(uint64_t)c<<32|(stay?1ull<<62:0)|(i->attachmentCount?0:1ull<<61);if(!order)v=0;
    }
    p111_put(&p141_rps,P111_U(*o),v);return r;}
static VKAPI_ATTR void VKAPI_CALL p141_destroy_image(VkDevice d,VkImage im,const VkAllocationCallbacks *a){
    if(im){pthread_mutex_lock(&p141.mu);struct p141_slot *s=p141_find(P111_U(im));if(s){p141_dead(s);memset(s,0,sizeof *s);}pthread_mutex_unlock(&p141.mu);}
    P141_N(di)(d,im,a);}
static VKAPI_ATTR VkResult VKAPI_CALL p141_alloc_sets(VkDevice d,const VkDescriptorSetAllocateInfo *i,VkDescriptorSet *o){
    const VkResult r=P141_N(ads)(d,i,o);
    if(!r)for(uint32_t k=0;k<i->descriptorSetCount;k++){uint64_t v=0;if(p111_get(&p141_sets,P111_U(o[k]),&v)&&v){struct p141_set *s=(struct p141_set *)(uintptr_t)v;pthread_mutex_lock(&s->mu);s->n=0;s->more=false;pthread_mutex_unlock(&s->mu);}}
    return r;}
static struct p141_set *p141_set_of(VkDescriptorSet set){
    uint64_t v=0;if(p111_get(&p141_sets,P111_U(set),&v)&&v)return (struct p141_set *)(uintptr_t)v;
    struct p141_set *s=calloc(1,sizeof *s);if(!s){atomic_store(&p141_off,true);return NULL;}
    pthread_mutex_init(&s->mu,NULL);p111_put(&p141_sets,P111_U(set),(uint64_t)(uintptr_t)s);return s;}
static VKAPI_ATTR void VKAPI_CALL p141_update(VkDevice d,uint32_t n,const VkWriteDescriptorSet *w,uint32_t nc,const VkCopyDescriptorSet *c){
    VkDescriptorSet last=VK_NULL_HANDLE;struct p141_set *s=NULL;
    for(uint32_t k=0;k<n;k++){
        if(!p111_image_type(w[k].descriptorType)||!w[k].pImageInfo)continue;
        if(w[k].dstSet!=last){last=w[k].dstSet;s=p141_set_of(last);}
        if(!s)continue;
        pthread_mutex_lock(&s->mu);
        if(w[k].descriptorCount!=1||w[k].dstArrayElement)s->more=true;
        else if(!s->more){
            uint64_t img=0;if(w[k].pImageInfo->imageView&&!p111_get(&p111_views,P111_U(w[k].pImageInfo->imageView),&img))s->more=true;
            uint32_t i=0;while(i<s->n&&s->i[i].b!=w[k].dstBinding)i++;
            if(i==P141_SETIMG)s->more=true;else{s->i[i].b=w[k].dstBinding;s->i[i].img=img;if(i==s->n)s->n++;}
        }
        pthread_mutex_unlock(&s->mu);
    }
    for(uint32_t k=0;k<nc;k++)if((s=p141_set_of(c[k].dstSet))){pthread_mutex_lock(&s->mu);s->more=true;pthread_mutex_unlock(&s->mu);}
    P141_N(uds)(d,n,w,nc,c);
}
static VKAPI_ATTR void VKAPI_CALL p141_update_template(VkDevice d,VkDescriptorSet set,VkDescriptorUpdateTemplate t,const void *p){
    struct p141_set *s=p141_set_of(set);if(s){pthread_mutex_lock(&s->mu);s->more=true;pthread_mutex_unlock(&s->mu);}
    P141_N(udt)(d,set,t,p);}

static PFN_vkVoidFunction p141_front(void (*first)(VkCommandBuffer),PFN_vkVoidFunction next){
    PFN_vkVoidFunction f=mc7_any_cmd(first,next);if(f)return f;
    atomic_store(&p141_off,true);return next;
}
static PFN_vkVoidFunction p141_route(const char *name,PFN_vkVoidFunction next){
    if(!name||!next||!p141_on())return next;
#define P141_R(vkname,slot,mine) if(!strcmp(name,#vkname)){PFN_##vkname was=NULL,f=(PFN_##vkname)next; \
        if(atomic_compare_exchange_strong(&p141_n_##slot,&was,f)||was==f)return (PFN_vkVoidFunction)p141_##mine; \
        if(!atomic_exchange(&p141_off,true))P111_LOG("P141 off: two different " #vkname); \
        return next;}
    P141_R(vkCmdBeginRenderPass,brp,begin_rp) P141_R(vkCmdEndRenderPass,erp,end_rp) P141_R(vkCmdBeginRendering,br,begin) P141_R(vkCmdEndRendering,er,end) P141_R(vkCmdDraw,draw,draw)
    P141_R(vkCmdBindPipeline,pipe,bind_pipe) P141_R(vkCmdBindDescriptorSets,sets,bind_sets) P141_R(vkCmdPushDescriptorSet,push,push) P141_R(vkCmdPushDescriptorSetKHR,pushk,pushk)
    P141_R(vkCmdClearColorImage,cc,clear) P141_R(vkCmdClearAttachments,ca,clear_att) P141_R(vkCmdCopyImage,ci,ci) P141_R(vkCmdBlitImage,bi,bi) P141_R(vkCmdResolveImage,ri,ri)
    P141_R(vkCmdCopyImageToBuffer,cib,cib) P141_R(vkCmdCopyBufferToImage,cbi,cbi) P141_R(vkBeginCommandBuffer,bcb,begin_cb) P141_R(vkCreateShaderModule,csm,create_module)
    P141_R(vkCreateGraphicsPipelines,cgp,create_pipes) P141_R(vkCreateRenderPass,crp,create_rp) P141_R(vkDestroyImage,di,destroy_image) P141_R(vkAllocateDescriptorSets,ads,alloc_sets)
    P141_R(vkUpdateDescriptorSets,uds,update) P141_R(vkUpdateDescriptorSetWithTemplate,udt,update_template)
#undef P141_R
    if(strncmp(name,"vkCmd",5))return next;
    if(!strncmp(name,"vkCmdDraw",9))return p141_front(p141_any_draw,next);
    static const char *const strange[]={"vkCmdBeginRenderPass2","vkCmdBeginRenderPass2KHR","vkCmdEndRenderPass2","vkCmdEndRenderPass2KHR","vkCmdBeginRenderingKHR","vkCmdEndRenderingKHR","vkCmdPushDescriptorSetWithTemplate",
        "vkCmdPushDescriptorSetWithTemplateKHR","vkCmdPushDescriptorSet2","vkCmdPushDescriptorSet2KHR","vkCmdBindDescriptorSets2","vkCmdBindDescriptorSets2KHR","vkCmdBindDescriptorBuffersEXT","vkCmdSetDescriptorBufferOffsetsEXT","vkCmdBindResourceHeapEXT",
        "vkCmdBindShadersEXT","vkCmdExecuteCommands","vkCmdExecuteGeneratedCommandsNV","vkCmdExecuteGeneratedCommandsEXT","vkCmdNextSubpass","vkCmdNextSubpass2","vkCmdNextSubpass2KHR","vkCmdCopyImage2","vkCmdCopyImage2KHR","vkCmdBlitImage2",
        "vkCmdBlitImage2KHR","vkCmdResolveImage2","vkCmdResolveImage2KHR","vkCmdCopyImageToBuffer2","vkCmdCopyImageToBuffer2KHR","vkCmdCopyBufferToImage2","vkCmdCopyBufferToImage2KHR"};
    for(size_t i=0;i<sizeof strange/sizeof *strange;i++)if(!strcmp(name,strange[i]))return p141_front(p141_strange,next);
    /* State goes into a pass whose begin is kept back as it goes in front of it. */
    if(!strncmp(name,"vkCmdBind",9)||!strncmp(name,"vkCmdPush",9)||(!strncmp(name,"vkCmdSet",8)&&strncmp(name,"vkCmdSetEvent",13)))return next;
    return p141_front(p141_other,next);
}
#endif
