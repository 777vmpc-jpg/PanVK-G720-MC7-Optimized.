/* SPDX-License-Identifier: GPL-3.0-or-later
 * P111 (118.40.193): the geometry of a pass no longer waits for the pixels of the pass before it.
 *
 * Mali draws a pass in two halves: first all of its geometry (vertices, tiling), then all of its pixels. The two halves run on their own, so while the
 * pixels of one pass are drawn the geometry of the next can already go through. The host ends each of its passes (17 to 24 a frame in FC 27, about 50 in
 * Sparking! ZERO) with one barrier from what the pass drew to VK_PIPELINE_STAGE_ALL_COMMANDS_BIT: the next pass's geometry waits too, and the geometry half
 * of the GPU stands still during every pass's pixels, the pixel half during every pass's geometry.
 *
 * What that barrier orders is one thing: images the pass drew into, for whoever reads them later. The stages before the rasterizer need it only when a
 * vertex (or geometry, tessellation) shader reads such an image. So the barrier is recorded for every other stage, and what the earlier stages were left
 * without is kept per command buffer (`owed`: the images drawn into since the last full barrier):
 *
 *  - before a draw whose set has one of those images at a binding its layout gives to a stage before the rasterizer, the host's own full barrier is
 *    recorded: the pass is ended and begun again with what it had (loadOp LOAD), and from then on a pass like that gets the barrier before it begins;
 *  - the same before a draw whose shaders before the rasterizer write memory (the pixels of the pass before may still read it) or read the texture pool
 *    (every texture is in it), and before transform feedback: looked up in the shader's words when its pipeline is made;
 *  - at the end of the command buffer the full barrier is recorded, so nothing is owed from one command buffer to another;
 *  - any barrier of the host's that already covers it (its copies and dispatches end in one) clears what is owed.
 *
 * Changed is only a barrier that is exactly the host's pass end: one global memory barrier, attachment stages and writes to every stage. Passes whose shaders
 * write memory end in another one and keep it. A pass that cannot be begun again (a query or a conditional rendering is active in it, a target is not
 * stored) goes on without: counted in the log ("late"), once for each such pass, because the next one like it gets its barrier first.
 * FC 27 and Sparking! ZERO; MC7_OVERLAP=0: every barrier as the host records it. */
/* P120 (118.40.198): a pass the host ends and begins again goes on.
 *
 * Sparking! ZERO records its depth pass, its base pass and its shadows in several command lists each. At the start of each list the game sets the same targets
 * and a barrier, and the host ends the pass at the first draw there and begins it again (about 15 times a frame in a fight): every target is written out and read back
 * in between, and the geometry of the next part waits.
 *
 * So the end of a pass, with the host's pass-end barrier, is kept for a moment. When the next command that is not state begins the same pass again (the same
 * targets and area, everything loaded), end, barrier and begin are left out. Any other command records them first. What the barrier ordered is looked after in
 * the pass that goes on: before a draw that samples one of its targets, or may (the texture pool), or writes memory from any stage, the pass is ended and begun
 * again as the host had it. A depth target nothing has written since the pass began may be sampled (the base pass after a full depth pass).
 * MC7_MERGE=0: every pass as the host records it.
 *
 * P133 (118.40.204): nor is it ended for a query. The host counts the samples of every part, first draw to end, and a pass cannot be ended inside a query, so until
 * 203 a pass that had gone on was ended in front of each: 298,685 times in the 203 run (14 a frame), and in 98 % of them no draw after it needed that. A pass (its
 * targets and area) in which P133_FREE parts in a row did not is no longer ended there. If a draw in it ever does need it, that draw goes without (for one frame, "late")
 * and that pass is ended as before for the rest of the run. MC7_MERGE_QUERY=0: ended in front of every query. In turns of 16 frames it is done and not done for
 * 2400 frames of the first fight; the log then has the GPU's time a frame both ways, by P121's clock. */
#pragma once
#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stddef.h>
#include <time.h>
#include <vulkan/vulkan.h>
#include "mc7_any_cmd.h"
#ifndef P111_LOG
#define P111_LOG(...) LOGI(__VA_ARGS__)
#endif
enum { P111_OWED=48,P111_SET_IMG=12,P111_ATT=18,P111_HINTS=128 };
#define P111_ATT_STAGES ((VkPipelineStageFlags)(VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT|VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT|VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT))
#define P111_ATT_WRITES ((VkAccessFlags)(VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT|VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT))
#define P111_AFTER ((VkPipelineStageFlags)(P111_ATT_STAGES|VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT|VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT|VK_PIPELINE_STAGE_TRANSFER_BIT))
#define P111_PRE ((VkShaderStageFlags)(VK_SHADER_STAGE_ALL_GRAPHICS&~VK_SHADER_STAGE_FRAGMENT_BIT)|0xc0u)   /* 0xc0: task and mesh */
#include "mc7_p121_gpu_clock.h"
enum { P111_WRITES=1,P111_POOL=2,P111_ANY=3,P111_FWRITES=4,P111_FPOOL=8,P111_FANY=12,P111_ZW=16,P111_ZDYN=32 };   /* what a pipeline's shaders before the rasterizer do; its fragment shader; its depth writes */
enum { P120_IMG=64 };
static bool p120_on(void);
static atomic_uint_fast64_t p120_merged,p120_split,p120_query,p120_qfree,p120_other,p120_read,p120_held;   /* passes gone on; ended again before a draw, a query; begun otherwise */
static atomic_bool p111_off;                      /* a table is full, or a command it cannot follow: no barrier is changed from then on */
static atomic_uint_fast64_t p111_narrowed,p111_ended,p111_first,p111_again,p111_late;

/* ---------- Handles ---------- a table from a handle to 64 bits. An entry is written again when its handle comes back, never taken out, so looking one up
 * takes no lock: a table that is full is copied into one twice its size and left behind (all that were left together take less room than the last). */
struct p111_tab { uint32_t cap;struct {_Atomic uint64_t k,v;} e[]; };
struct p111_map { pthread_mutex_t mu;_Atomic(struct p111_tab *) t;uint32_t n; };
#define P111_MAP {PTHREAD_MUTEX_INITIALIZER,NULL,0}
static inline uint32_t p111_mix(uint64_t h){h^=h>>33;h*=0xff51afd7ed558ccdull;h^=h>>33;return (uint32_t)h^(uint32_t)(h>>32);}
static inline uint32_t p111_at(struct p111_tab *t,uint64_t k){       /* its place, or the free one it would take */
    uint32_t i=p111_mix(k)&(t->cap-1);
    for(;;i=(i+1)&(t->cap-1)){const uint64_t h=atomic_load_explicit(&t->e[i].k,memory_order_acquire);if(!h||h==k)return i;}
}
static bool p111_get(struct p111_map *m,uint64_t k,uint64_t *v){
    struct p111_tab *t=atomic_load_explicit(&m->t,memory_order_acquire);if(!t||!k)return false;
    const uint32_t i=p111_at(t,k);if(!atomic_load_explicit(&t->e[i].k,memory_order_relaxed))return false;
    *v=atomic_load_explicit(&t->e[i].v,memory_order_acquire);return true;
}
static void p111_put(struct p111_map *m,uint64_t k,uint64_t v){
    uint64_t was;if(!k||(p111_get(m,k,&was)&&was==v))return;
    pthread_mutex_lock(&m->mu);
    struct p111_tab *t=atomic_load_explicit(&m->t,memory_order_relaxed);
    if(!t||2*(m->n+1)>t->cap){
        const uint32_t c=t?2*t->cap:4096;struct p111_tab *a=c>1u<<21?NULL:calloc(1,sizeof *a+(size_t)c*sizeof *a->e);
        if(!a){pthread_mutex_unlock(&m->mu);atomic_store(&p111_off,true);return;}
        a->cap=c;
        for(uint32_t i=0;t&&i<t->cap;i++){const uint64_t h=atomic_load_explicit(&t->e[i].k,memory_order_relaxed);if(!h)continue;
            const uint32_t j=p111_at(a,h);atomic_store_explicit(&a->e[j].v,atomic_load_explicit(&t->e[i].v,memory_order_relaxed),memory_order_relaxed);atomic_store_explicit(&a->e[j].k,h,memory_order_relaxed);}
        atomic_store_explicit(&m->t,a,memory_order_release);t=a;
    }
    const uint32_t i=p111_at(t,k);
    atomic_store_explicit(&t->e[i].v,v,memory_order_release);
    if(!atomic_load_explicit(&t->e[i].k,memory_order_relaxed)){atomic_store_explicit(&t->e[i].k,k,memory_order_release);m->n++;}
    pthread_mutex_unlock(&m->mu);
}
#define P111_U(h) ((uint64_t)(h))
static struct p111_map p111_views=P111_MAP,p111_layouts=P111_MAP,p111_playouts=P111_MAP,p111_sets=P111_MAP,p111_modules=P111_MAP,p111_pipes=P111_MAP,p111_passes=P111_MAP,p111_cbs=P111_MAP,p120_zviews=P111_MAP,p120_fbs=P111_MAP;

#include "mc7_p128_watch.h"   /* only counts */

/* ---------- Shaders ---------- what the words of a module say of its entry points before the rasterizer. */
static uint32_t p111_module(const uint32_t *w,size_t n){
    if(!w||n<5||w[0]!=0x07230203u||w[3]>1u<<22)return P111_ANY|P111_FANY;
    const uint32_t bound=w[3];uint8_t *cls=calloc(bound,2);if(!cls)return P111_ANY|P111_FANY;
    uint8_t *typ=cls+bound;                       /* a pointer type's storage class +1; cls: the class +1 of what a pointer points into */
    uint32_t f=0;bool pre=false,frag=false;
    static const uint8_t map[]={1,2,3,4,5,6,7,8,9,10,11,12,13};
    for(size_t i=5;i<n;){
        const uint32_t op=w[i]&0xffffu,len=w[i]>>16;const uint32_t *a=w+i+1;
        if(!len||i+len>n){f=P111_ANY;pre=frag=true;break;}
#define P111_ID(x) ((x)<bound?(x):0)
        switch(op){
        case 15:if(len>2){const uint32_t m=a[0];pre|=m<=3||m==5267||m==5268||m==5364||m==5365;frag|=m==4;}break;                       /* OpEntryPoint */
        case 32:if(len==4)typ[P111_ID(a[0])]=a[1]<sizeof map?map[a[1]]:99;break;                                              /* OpTypePointer */
        case 71:if(len==4&&a[1]==34&&a[2])f|=P111_POOL;break;                                                                  /* OpDecorate DescriptorSet, past set 0 */
        case 62:case 63:case 64:{                                                                                               /* OpStore, OpCopyMemory(Sized) */
            const uint8_t c=len>2?cls[P111_ID(a[0])]:0;if(!c||c==3||c==13||c>13)f|=P111_WRITES;break;}                        /* Uniform, StorageBuffer, unknown */
        case 99:f|=P111_WRITES;break;                                                                                           /* OpImageWrite */
        default:
            if(op>=227&&op<=242&&op!=227){f|=P111_WRITES;}                                                                     /* OpAtomicStore..OpAtomicXor */
            else if(op==5614||op==5615||op==6035||op==318||op==319)f|=P111_WRITES;                                             /* atomic float min, max, add; flags */
            else if(len>=3&&(op==59||op==55||op==57||(op>=65&&op<=70)||op==83||op==169||op==245||op==120||op==124||op==61||op==1||op==60)){ /* what can give a pointer */
                const uint8_t c=typ[P111_ID(a[0])];if(c)cls[P111_ID(a[1])]=c;}
        }
#undef P111_ID
        i+=len;
    }
    free(cls);
    return (pre?f:0)|(frag?f<<2:0)|(frag&&p128_module(w,n)?(uint32_t)P128_EARLY:0u);
}
static uint32_t p111_stage(const VkPipelineShaderStageCreateInfo *s){
    const uint32_t of=(s->stage&P111_PRE?P111_ANY:0)|(s->stage&VK_SHADER_STAGE_FRAGMENT_BIT?P111_FANY|P128_EARLY:0);if(!of)return 0;
    if(s->module){uint64_t v;return (p111_get(&p111_modules,P111_U(s->module),&v)?(uint32_t)v:P111_ANY|P111_FANY)&of;}
    for(const VkBaseInStructure *p=s->pNext;p;p=p->pNext)if(p->sType==VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO){
        const VkShaderModuleCreateInfo *m=(const void *)p;return p111_module(m->pCode,m->codeSize/4)&of;}
    return of&~(uint32_t)P128_EARLY;
}
static uint32_t p111_pipeline(const VkGraphicsPipelineCreateInfo *c){
    uint32_t f=0;
    for(uint32_t i=0;i<c->stageCount;i++)f|=p111_stage(&c->pStages[i]);
    for(const VkBaseInStructure *p=c->pNext;p;p=p->pNext)if(p->sType==VK_STRUCTURE_TYPE_PIPELINE_LIBRARY_CREATE_INFO_KHR){
        const VkPipelineLibraryCreateInfoKHR *l=(const void *)p;
        for(uint32_t i=0;i<l->libraryCount;i++){uint64_t v;f|=p111_get(&p111_pipes,P111_U(l->pLibraries[i]),&v)?(uint32_t)v:P111_ANY|P111_FANY;}}
    bool dyn=false;const VkPipelineDepthStencilStateCreateInfo *z=c->pDepthStencilState;
    if(c->pDynamicState)for(uint32_t i=0;i<c->pDynamicState->dynamicStateCount;i++)dyn|=c->pDynamicState->pDynamicStates[i]==VK_DYNAMIC_STATE_DEPTH_WRITE_ENABLE;
    if(dyn)f|=P111_ZDYN;
    else if(!z||z->depthWriteEnable)f|=P111_ZW;                       /* (none given: a pass without depth, or a library) */
    return f;
}

/* ---------- Descriptor sets ---------- the images at bindings a stage before the rasterizer sees. */
struct p111_layout { uint32_t n,images;bool pre;struct {uint32_t binding,count,at;bool pre,image;} b[]; };   /* images, at: P120, every image of any stage */
struct p120_seen { bool any;VkImageView v[P120_IMG]; };                                                          /* the views at them */
struct p111_set { pthread_mutex_t mu;const struct p111_layout *l;uint32_t n;bool any;VkImage img[P111_SET_IMG];struct p120_seen *all; };
static bool p111_image_type(VkDescriptorType t){
    return t==VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER||t==VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE||t==VK_DESCRIPTOR_TYPE_STORAGE_IMAGE||t==VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT;
}
static bool p111_plain_type(VkDescriptorType t){return t==VK_DESCRIPTOR_TYPE_SAMPLER||(t>=VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER&&t<=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC)||t==VK_DESCRIPTOR_TYPE_INLINE_UNIFORM_BLOCK;}
static const struct p111_layout *p111_layout_of(const VkDescriptorSetLayoutCreateInfo *c){   /* NULL: no image before the rasterizer */
    bool any=false,pre=false;const bool more=p120_on();
    for(uint32_t i=0;i<c->bindingCount;i++){
        const bool image=c->pBindings[i].descriptorCount&&!p111_plain_type(c->pBindings[i].descriptorType);
        pre|=(c->pBindings[i].stageFlags&P111_PRE)&&image;any|=image&&(more||(c->pBindings[i].stageFlags&P111_PRE));}
    if(!any)return NULL;
    struct p111_layout *l=malloc(sizeof *l+c->bindingCount*sizeof *l->b);
    if(!l){atomic_store(&p111_off,true);return NULL;}
    l->n=c->bindingCount;l->pre=pre;l->images=0;
    for(uint32_t i=0;i<l->n;i++){const VkDescriptorSetLayoutBinding *b=&c->pBindings[i];
        l->b[i].binding=b->binding;l->b[i].count=b->descriptorCount;l->b[i].pre=(b->stageFlags&P111_PRE)&&!p111_plain_type(b->descriptorType);
        l->b[i].image=!p111_plain_type(b->descriptorType);l->b[i].at=l->images;
        if(l->b[i].image)l->images=b->descriptorCount>P120_IMG-l->images?P120_IMG+1:l->images+b->descriptorCount;
        if(l->images>P120_IMG)for(uint32_t k=i+1;k<l->n;k++)l->b[k].at=0;}
    return l;
}
/* P120: the views one write puts at a layout's image bindings. */
static void p120_note(struct p120_seen *a,const struct p111_layout *l,const VkWriteDescriptorSet *w){
    if(!a||!l->images||l->images>P120_IMG||(!p111_image_type(w->descriptorType)&&w->descriptorCount<2))return;
    uint32_t i=0;while(i<l->n&&l->b[i].binding!=w->dstBinding)i++;
    if(i==l->n||w->dstArrayElement+(uint64_t)w->descriptorCount>l->b[i].count){a->any=true;return;}
    if(!l->b[i].image)return;
    if(!p111_image_type(w->descriptorType)||!w->pImageInfo){a->any=true;return;}
    for(uint32_t k=0;k<w->descriptorCount;k++)a->v[l->b[i].at+w->dstArrayElement+k]=w->pImageInfo[k].imageView;
}
static void p111_set_made(VkDescriptorSet s,VkDescriptorSetLayout sl){
    uint64_t l=0,v=0;(void)p111_get(&p111_layouts,P111_U(sl),&l);
    const bool had=p111_get(&p111_sets,P111_U(s),&v)&&v;
    if(!l&&!had)return;
    struct p111_set *r=(struct p111_set *)(uintptr_t)v;
    if(!r){
        r=calloc(1,sizeof *r);if(!r){atomic_store(&p111_off,true);return;}
        pthread_mutex_init(&r->mu,NULL);
    }
    pthread_mutex_lock(&r->mu);r->l=(const struct p111_layout *)(uintptr_t)l;r->n=0;r->any=false;
    if(p120_on()&&r->l&&r->l->images&&!r->all&&!(r->all=malloc(sizeof *r->all)))atomic_store(&p111_off,true);
    if(r->all)memset(r->all,0,sizeof *r->all);
    pthread_mutex_unlock(&r->mu);
    if(!had)p111_put(&p111_sets,P111_U(s),(uint64_t)(uintptr_t)r);
}
static struct p111_set *p111_set_of(VkDescriptorSet s){uint64_t v=0;return p111_get(&p111_sets,P111_U(s),&v)?(struct p111_set *)(uintptr_t)v:NULL;}
static void p111_set_image(struct p111_set *r,VkImageView view){
    uint64_t i;if(!view)return;
    if(!p111_get(&p111_views,P111_U(view),&i)){r->any=true;return;}
    for(uint32_t k=0;k<r->n;k++)if(P111_U(r->img[k])==i)return;
    if(r->n==P111_SET_IMG){r->any=true;return;}
    r->img[r->n++]=(VkImage)i;
}
static void p111_set_write(struct p111_set *r,const VkWriteDescriptorSet *w){
    pthread_mutex_lock(&r->mu);
    const struct p111_layout *l=r->l;
    if(l)p120_note(r->all,l,w);
    if(l&&l->pre){
        uint32_t i=0;while(i<l->n&&l->b[i].binding!=w->dstBinding)i++;
        if(i==l->n||w->dstArrayElement+(uint64_t)w->descriptorCount>l->b[i].count)r->any=true;                       /* goes on into other bindings */
        else if(l->b[i].pre){
            if(!p111_image_type(w->descriptorType)||!w->pImageInfo)r->any=true;
            else for(uint32_t k=0;k<w->descriptorCount;k++)p111_set_image(r,w->pImageInfo[k].imageView);
        }
    }
    pthread_mutex_unlock(&r->mu);
}
/* Pushed descriptors: the images last pushed to set 0 at such bindings, one by one (the host pushes only what changed). */
struct p111_pushed { const struct p111_layout *l;uint32_t n;bool any;struct {uint32_t binding,at;VkImage img;} i[P111_SET_IMG];struct p120_seen all; };
static bool p111_layout_same(const struct p111_layout *a,const struct p111_layout *b){
    if(a==b)return true;
    if(!a||!b||a->n!=b->n)return false;
    for(uint32_t i=0;i<a->n;i++)if(a->b[i].binding!=b->b[i].binding||a->b[i].count!=b->b[i].count||a->b[i].pre!=b->b[i].pre||a->b[i].image!=b->b[i].image)return false;
    return true;
}
static void p111_pushed_write(struct p111_pushed *p,VkPipelineLayout pl,uint32_t n,const VkWriteDescriptorSet *w){
    uint64_t v;
    if(!p111_get(&p111_playouts,P111_U(pl),&v)){p->any=p->all.any=true;return;}
    const struct p111_layout *l=(const struct p111_layout *)(uintptr_t)v;
    if(!p111_layout_same(p->l,l)){p->n=0;p->any=false;memset(&p->all,0,sizeof p->all);}
    p->l=l;
    if(l&&p120_on())for(uint32_t k=0;k<n;k++)p120_note(&p->all,l,&w[k]);
    if(l&&l->pre)for(uint32_t k=0;k<n;k++,w++){
        if(!p111_image_type(w->descriptorType)&&w->descriptorCount<2)continue;
        uint32_t i=0;while(i<l->n&&l->b[i].binding!=w->dstBinding)i++;
        if(i==l->n||w->dstArrayElement+(uint64_t)w->descriptorCount>l->b[i].count){p->any=true;continue;}
        if(!l->b[i].pre)continue;
        if(!p111_image_type(w->descriptorType)||!w->pImageInfo){p->any=true;continue;}
        for(uint32_t e=0;e<w->descriptorCount;e++){
            uint64_t im=0;const VkImageView view=w->pImageInfo[e].imageView;
            if(view&&!p111_get(&p111_views,P111_U(view),&im)){p->any=true;continue;}
            uint32_t j=0;while(j<p->n&&(p->i[j].binding!=w->dstBinding||p->i[j].at!=w->dstArrayElement+e))j++;
            if(j==P111_SET_IMG){p->any=true;continue;}
            p->i[j].binding=w->dstBinding;p->i[j].at=w->dstArrayElement+e;p->i[j].img=(VkImage)im;if(j==p->n)p->n++;
        }
    }
}
static void p111_set_unknown(VkDescriptorSet s){struct p111_set *r=p111_set_of(s);if(r){pthread_mutex_lock(&r->mu);if(r->l&&r->l->pre)r->any=true;if(r->all)r->all->any=true;pthread_mutex_unlock(&r->mu);}}

/* ---------- Command buffers ---------- */
struct p111_rp { bool again,loads;uint32_t z;uint64_t sig;VkRenderPass load; };   /* load: the same pass with every loadOp LOAD (made at its first use); P120: its own are; z: its depth target; sig: all else it says */
/* what a draw samples of its own targets (P120) */
enum { P120_NONE=0,P120_DEPTH=1,P120_MORE=2 };                         /* the depth target through a view of its depth alone; anything else, or not known */
struct p111_cb {
    VkImage owed[P111_OWED],ended[P111_ATT];uint32_t nowed,nended;bool owed_any,ended_any,wide;   /* wide: this command buffer keeps the host's barriers */
    bool in,known,asked;uint32_t queries;uint64_t qkey;bool cond,hinted;                                        /* in a pass; its targets are known; a barrier was needed */
    VkDescriptorSet set;VkPipeline pipe;uint32_t flags;bool pushed,sure,late;struct p111_pushed push;   /* sure: the bound state needs nothing owed */
    bool dw,zwrote,zold,merged,qwas,qzold,qtold;uint32_t held;VkImage zimg;                                       /* P120: depth writes are on; written since the pass began, and before it went on; 1 its end is kept, 2 and its barrier */
    uint32_t tread,told;                                                                           /* P120_*: sampled since the pass began, and before it went on */
    VkPipelineStageFlags bsrc;VkAccessFlags bacc,bdst;
    bool early;uint32_t natt,kind;VkImage att[P111_ATT];uint64_t key;                                        /* kind 1 a render pass, 2 dynamic rendering, 0 not to be begun again */
    VkRenderPassBeginInfo rb;VkRenderPassAttachmentBeginInfo ab;VkImageView views[P111_ATT];VkSubpassContents sc;VkRenderPass rp;
    VkRenderingInfo ri;VkRenderingAttachmentInfo ra[P111_ATT];
    struct p121_cb clock;                                                                        /* P121 (kept from one use of the command buffer to the next) */
};
static struct p111_cb *p111_of(VkCommandBuffer cb){
    static _Thread_local VkCommandBuffer last;static _Thread_local struct p111_cb *lr;
    if(last==cb&&lr)return lr;
    uint64_t v=0;if(!p111_get(&p111_cbs,P111_U((uintptr_t)cb),&v))return NULL;
    last=cb;return lr=(struct p111_cb *)(uintptr_t)v;       /* a record stays with its handle */
}
static _Atomic(PFN_vkCmdPipelineBarrier) p111_n_bar;static _Atomic(PFN_vkCmdBeginRenderPass) p111_n_brp;static _Atomic(PFN_vkCmdEndRenderPass) p111_n_erp;
static _Atomic(PFN_vkCmdBeginRendering) p111_n_br;static _Atomic(PFN_vkCmdEndRendering) p111_n_er;static _Atomic(PFN_vkCreateRenderPass) p111_n_crp;
static pthread_mutex_t p111_hint_mu=PTHREAD_MUTEX_INITIALIZER;
static struct { uint64_t key;uint32_t idle; } p111_hint[P111_HINTS];static uint32_t p111_hint_next;static atomic_uint p111_hints;

/* P133: by pass, the parts in a row whose end in front of the query no draw needed; need: one did. */
#ifndef P133_FREE
enum { P133_FREE=120 };
#endif
enum { P133_KEYS=256 };
static struct { _Atomic uint64_t key;atomic_uint free;atomic_bool need; } p133_t[P133_KEYS];
static atomic_uint_fast64_t p133_kept,p133_late;
static int p133_at(uint64_t key,bool make){
    static pthread_mutex_t mu=PTHREAD_MUTEX_INITIALIZER;static uint32_t n;
    for(uint32_t i=0;i<P133_KEYS;i++){const uint64_t k=atomic_load_explicit(&p133_t[i].key,memory_order_acquire);if(k==key)return (int)i;if(!k)break;}
    if(!make)return -1;
    pthread_mutex_lock(&mu);int f=-1;
    for(uint32_t i=0;i<n&&f<0;i++)if(atomic_load(&p133_t[i].key)==key)f=(int)i;
    if(f<0&&n<P133_KEYS){f=(int)n++;atomic_store_explicit(&p133_t[f].key,key,memory_order_release);}    /* (full: the passes after these are ended as before) */
    pthread_mutex_unlock(&mu);return f;
}
static void p133_free(uint64_t key){const int i=p133_at(key,true);if(i>=0&&atomic_load_explicit(&p133_t[i].free,memory_order_relaxed)<P133_FREE)atomic_fetch_add_explicit(&p133_t[i].free,1,memory_order_relaxed);}
static void p133_need(uint64_t key){const int i=p133_at(key,true);if(i>=0)atomic_store(&p133_t[i].need,true);}
static bool p133_known(uint64_t key){const int i=p133_at(key,false);return i>=0&&!atomic_load_explicit(&p133_t[i].need,memory_order_relaxed)&&atomic_load_explicit(&p133_t[i].free,memory_order_relaxed)>=P133_FREE;}
static bool p133_on(void);
static void p111_say(void){
    static _Atomic uint64_t next;struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);
    const uint64_t now=(uint64_t)t.tv_sec;uint64_t was=atomic_load_explicit(&next,memory_order_relaxed);
    if(now<was||!atomic_compare_exchange_strong(&next,&was,now+(was?30:5)))return;
    P111_LOG("P111 passes whose pixels the next pass's geometry no longer waits for: %llu; full barriers left: %llu at the end of a command buffer, %llu before a pass that reads "
        "what was drawn in its geometry, %llu in the middle of one (late: %llu)%s",(unsigned long long)atomic_load(&p111_narrowed),(unsigned long long)atomic_load(&p111_ended),
        (unsigned long long)atomic_load(&p111_first),(unsigned long long)atomic_load(&p111_again),(unsigned long long)atomic_load(&p111_late),atomic_load(&p111_off)?"; now off":"");
    if(atomic_load(&p120_held))P111_LOG("P120 pass ends kept %llu: the pass went on %llu times (ended after all before a draw that needs what was drawn: %llu, of them for a query %llu, %llu of these with no draw after it that needed it), "
        "something else came %llu times; not kept because the pass sampled its own targets or the texture pool %llu",(unsigned long long)atomic_load(&p120_held),(unsigned long long)atomic_load(&p120_merged),(unsigned long long)atomic_load(&p120_split),
        (unsigned long long)atomic_load(&p120_query),(unsigned long long)atomic_load(&p120_qfree),(unsigned long long)atomic_load(&p120_other),(unsigned long long)atomic_load(&p120_read));
    if(atomic_load(&p133_kept)){
        unsigned k=0,q=0;for(uint32_t i=0;i<P133_KEYS;i++){k+=p133_known(atomic_load(&p133_t[i].key));q+=atomic_load(&p133_t[i].need);}
        P111_LOG("P133 parts that went on through a query: %llu, in %u passes; %u passes are ended in front of it, %llu draws found out too late",(unsigned long long)atomic_load(&p133_kept),k,q,(unsigned long long)atomic_load(&p133_late));}
}
static inline void p111_count(atomic_uint_fast64_t *c){atomic_fetch_add_explicit(c,1,memory_order_relaxed);}
/* Everything it follows goes through it: asked for once by the host, so found once. */
static bool p111_ready(void);
/* The host's pass-end barrier as it was, for all that is owed. Outside a pass. */
static void p111_full(VkCommandBuffer cb,struct p111_cb *r){
    static const VkMemoryBarrier m={.sType=VK_STRUCTURE_TYPE_MEMORY_BARRIER,.srcAccessMask=P111_ATT_WRITES,.dstAccessMask=VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT};
    atomic_load_explicit(&p111_n_bar,memory_order_relaxed)(cb,P111_ATT_STAGES,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,1,&m,0,NULL,0,NULL);
    r->nowed=0;r->owed_any=false;
}
static inline bool p111_owes(const struct p111_cb *r){return r->nowed||r->owed_any;}
static void p111_covered(VkCommandBuffer cb){                         /* another layer recorded a barrier from everything to everything */
    struct p111_cb *r=p111_of(cb);if(!r||r->in)return;
    r->nowed=r->nended=0;r->owed_any=r->ended_any=false;
}
static void p111_leave(struct p111_cb *r);
static VKAPI_ATTR void VKAPI_CALL p111_bar(VkCommandBuffer cb,VkPipelineStageFlags src,VkPipelineStageFlags dst,VkDependencyFlags dep,uint32_t nm,const VkMemoryBarrier *m,
        uint32_t nb,const VkBufferMemoryBarrier *b,uint32_t ni,const VkImageMemoryBarrier *im);
/* P120: the end that was kept, and its barrier, are recorded now. */
static void p120_release(VkCommandBuffer cb,struct p111_cb *r){
    const uint32_t held=r->held;const bool merged=r->merged;
    r->held=0;r->merged=false;p111_leave(r);
    if(r->kind==1)atomic_load_explicit(&p111_n_erp,memory_order_relaxed)(cb);else atomic_load_explicit(&p111_n_er,memory_order_relaxed)(cb);
    if(held==1&&!merged)return;                                        /* (what the host records next is its own; the first part's barrier was left out) */
    const VkMemoryBarrier m={.sType=VK_STRUCTURE_TYPE_MEMORY_BARRIER,.srcAccessMask=held==2?r->bacc:P111_ATT_WRITES,.dstAccessMask=held==2?r->bdst:VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT};
    p111_bar(cb,held==2?r->bsrc:P111_ATT_STAGES,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,1,&m,0,NULL,0,NULL);
}
static void p120_flush(VkCommandBuffer cb){                            /* in front of every command that is not state */
    if(!p120_on())return;
    struct p111_cb *r=p111_of(cb);if(r&&r->held){p111_count(&p120_other);p120_release(cb,r);}
}
static VKAPI_ATTR void VKAPI_CALL p111_bar(VkCommandBuffer cb,VkPipelineStageFlags src,VkPipelineStageFlags dst,VkDependencyFlags dep,uint32_t nm,const VkMemoryBarrier *m,
        uint32_t nb,const VkBufferMemoryBarrier *b,uint32_t ni,const VkImageMemoryBarrier *im){
    struct p111_cb *r=p111_of(cb);
    if(r&&r->held){
        const VkAccessFlags mem=VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT;
        if(r->held==1&&nm==1&&!nb&&!ni&&!dep&&!m->pNext&&src&&!(src&~P111_ATT_STAGES)&&dst==VK_PIPELINE_STAGE_ALL_COMMANDS_BIT&&!(m->srcAccessMask&~P111_ATT_WRITES)&&
           !(m->dstAccessMask&~mem)){
            if(!r->merged){r->bsrc=src;r->bacc=m->srcAccessMask;r->bdst=m->dstAccessMask;}
            else{r->bsrc|=src;r->bacc|=m->srcAccessMask;r->bdst|=m->dstAccessMask;}
            r->held=2;return;
        }
        p111_count(&p120_other);p120_release(cb,r);
    }
    if(r&&!r->in){
        if(r->late){r->late=false;p111_full(cb,r);}
        const bool att=nm==1&&!nb&&!ni&&!dep&&!m->pNext&&src&&!(src&~P111_ATT_STAGES)&&(dst&VK_PIPELINE_STAGE_ALL_COMMANDS_BIT)&&!(m->srcAccessMask&~P111_ATT_WRITES);
        if(att&&(r->wide||r->ended_any)){r->nended=0;r->ended_any=false;}       /* recorded as it is: what the pass drew is covered */
        else if(att&&!atomic_load_explicit(&p111_off,memory_order_relaxed)&&p111_ready()){
            for(uint32_t i=0;i<r->nended;i++){
                uint32_t k=0;while(k<r->nowed&&r->owed[k]!=r->ended[i])k++;
                if(k<r->nowed)continue;
                if(r->nowed==P111_OWED){r->owed_any=true;break;}
                r->owed[r->nowed++]=r->ended[i];
            }
            r->nended=0;r->sure=false;
            p111_count(&p111_narrowed);
            atomic_load_explicit(&p111_n_bar,memory_order_relaxed)(cb,src,P111_AFTER,0,1,m,0,NULL,0,NULL);
            return;
        }
        const VkPipelineStageFlags all=VK_PIPELINE_STAGE_ALL_COMMANDS_BIT|VK_PIPELINE_STAGE_ALL_GRAPHICS_BIT;
        if((dst&all)&&((src&all)||(src&P111_ATT_STAGES)==P111_ATT_STAGES))for(uint32_t i=0;i<nm;i++){
            const VkAccessFlags s=m[i].srcAccessMask,d=m[i].dstAccessMask;
            if(((s&VK_ACCESS_MEMORY_WRITE_BIT)||(s&P111_ATT_WRITES)==P111_ATT_WRITES)&&(d&VK_ACCESS_MEMORY_READ_BIT)){r->nowed=r->nended=0;r->owed_any=r->ended_any=false;break;}
        }
    }
    atomic_load_explicit(&p111_n_bar,memory_order_relaxed)(cb,src,dst,dep,nm,m,nb,b,ni,im);
}
/* Before a pass begins: what it was found to need. */
static bool p111_hint_has(uint64_t key){
#ifdef P111_TEST_NO_HINTS                                                /* (test_p111_overlap.c: every such pass is begun again) */
    return false;
#endif
    bool f=false;if(!atomic_load_explicit(&p111_hints,memory_order_relaxed))return false;
    pthread_mutex_lock(&p111_hint_mu);
    for(uint32_t i=0;i<P111_HINTS&&!f;i++)f=p111_hint[i].key==key;
    pthread_mutex_unlock(&p111_hint_mu);
    return f;
}
static void p111_hint_used(uint64_t key,bool needed){
    pthread_mutex_lock(&p111_hint_mu);
    uint32_t i=0;while(i<P111_HINTS&&p111_hint[i].key!=key)i++;
    if(i<P111_HINTS){
        if(needed)p111_hint[i].idle=0;
        else if(++p111_hint[i].idle>=600){p111_hint[i].key=0;atomic_fetch_sub(&p111_hints,1);}
    }else if(needed){
        i=p111_hint_next++%P111_HINTS;if(!p111_hint[i].key)atomic_fetch_add(&p111_hints,1);
        p111_hint[i].key=key;p111_hint[i].idle=0;
    }
    pthread_mutex_unlock(&p111_hint_mu);
}
static void p111_target(struct p111_cb *r,VkImageView v){
    uint64_t i;if(!v)return;
    if(r->natt==P111_ATT||!p111_get(&p111_views,P111_U(v),&i)){r->known=false;return;}
    const bool early=p128_image(i,P128_TARGET);if(!r->natt)r->early=early;
    r->att[r->natt++]=(VkImage)i;r->key=(r->key^i)*1099511628211ull;
}
static void p111_enter(VkCommandBuffer cb,struct p111_cb *r,const VkRect2D *area){
    r->key=(r->key^((uint64_t)area->extent.width<<32|area->extent.height))*1099511628211ull;if(!r->key)r->key=1;
    r->clock.passes++;if((uint64_t)area->extent.width*area->extent.height>(uint64_t)r->clock.w*r->clock.h){r->clock.w=area->extent.width;r->clock.h=area->extent.height;}
    r->in=true;r->zold=r->merged=false;r->tread=r->told=P120_NONE;r->asked=r->late=false;r->hinted=r->qzold=r->qtold=false;r->queries=0;r->cond=false;r->sure=false;
    if(p111_owes(r)&&(!r->known||p111_hint_has(r->key))){p111_count(&p111_first);r->hinted=true;p111_full(cb,r);}
}
static void p111_leave(struct p111_cb *r){
    if(r->known&&(r->asked||r->hinted))p111_hint_used(r->key,r->asked);
    if(!r->known)r->ended_any=true;
    for(uint32_t i=0;i<r->natt;i++){
        uint32_t k=0;while(k<r->nended&&r->ended[k]!=r->att[i])k++;
        if(k<r->nended)continue;
        if(r->nended==P111_ATT){r->ended_any=true;break;}
        r->ended[r->nended++]=r->att[i];
    }
    if(r->qwas){r->qwas=false;p111_count(&p120_qfree);p133_free(r->qkey);}
    r->in=false;
}
static VkRenderPass p111_load_pass(VkRenderPass rp){
    uint64_t v;if(!p111_get(&p111_passes,P111_U(rp),&v)||!v)return VK_NULL_HANDLE;
    const struct p111_rp *p=(const struct p111_rp *)(uintptr_t)v;return p->again?p->load:VK_NULL_HANDLE;
}
/* P120: is this the pass that is open, with everything loaded? */
static const struct p111_rp *p120_rp(VkRenderPass rp){uint64_t v;return p111_get(&p111_passes,P111_U(rp),&v)?(const struct p111_rp *)(uintptr_t)v:NULL;}
static bool p120_area(const VkRect2D *a,const VkRect2D *b){return a->offset.x==b->offset.x&&a->offset.y==b->offset.y&&a->extent.width==b->extent.width&&a->extent.height==b->extent.height;}
static bool p120_same_rp(const struct p111_cb *r,const VkRenderPassBeginInfo *i,const VkRenderPassAttachmentBeginInfo *ab){
    if(r->kind!=1||!r->known||!p120_area(&r->rb.renderArea,&i->renderArea)||ab->attachmentCount!=r->ab.attachmentCount)return false;
    if(memcmp(r->views,ab->pAttachments,ab->attachmentCount*sizeof *r->views))return false;
    uint64_t f=0,g=0;
    if(i->framebuffer!=r->rb.framebuffer&&(!p111_get(&p120_fbs,P111_U(i->framebuffer),&f)||!p111_get(&p120_fbs,P111_U(r->rb.framebuffer),&g)||!f||f!=g))return false;
    const struct p111_rp *a=p120_rp(r->rp),*b=p120_rp(i->renderPass);
    return a&&b&&b->loads&&a->again&&a->sig==b->sig;
}
static bool p120_same_target(const VkRenderingAttachmentInfo *a,const VkRenderingAttachmentInfo *b){
    if(!a||!b||!a->imageView||!b->imageView)return !(a&&a->imageView)&&!(b&&b->imageView);
    return a->imageView==b->imageView&&a->imageLayout==b->imageLayout&&!b->resolveMode&&!b->pNext&&b->loadOp==VK_ATTACHMENT_LOAD_OP_LOAD&&b->storeOp==VK_ATTACHMENT_STORE_OP_STORE;
}
static bool p120_same_rendering(const struct p111_cb *r,const VkRenderingInfo *i){
    if(r->kind!=2||!r->known||i->pNext||i->flags||!p120_area(&r->ri.renderArea,&i->renderArea)||i->layerCount!=r->ri.layerCount||i->viewMask!=r->ri.viewMask||
       i->colorAttachmentCount!=r->ri.colorAttachmentCount)return false;
    for(uint32_t k=0;k<i->colorAttachmentCount;k++)if(!p120_same_target(&r->ra[k],&i->pColorAttachments[k]))return false;
    return p120_same_target(r->ri.pDepthAttachment,i->pDepthAttachment)&&p120_same_target(r->ri.pStencilAttachment,i->pStencilAttachment);
}
static void p120_go_on(struct p111_cb *r){r->held=0;r->merged=true;r->zold|=r->zwrote;r->told|=r->tread;r->sure=false;p111_count(&p120_merged);}
/* The pass's end is kept (true) when it could begin again. */
static bool p120_keep(struct p111_cb *r,uint32_t kind){
    if(!p120_on()||!r||!r->in||r->held||r->kind!=kind||!r->known||r->wide||r->queries||r->cond||r->late||atomic_load_explicit(&p111_off,memory_order_relaxed)||!p111_ready()||
       (kind==1&&!p111_load_pass(r->rp)))return false;
    if(r->tread&P120_MORE){p111_count(&p120_read);return false;}       /* what it sampled may be a target the next part draws over */
    r->held=1;p111_count(&p120_held);return true;
}
static VKAPI_ATTR void VKAPI_CALL p111_begin_rp(VkCommandBuffer cb,const VkRenderPassBeginInfo *i,VkSubpassContents sc){
    struct p111_cb *r=p111_of(cb);
    if(r){
        const VkRenderPassAttachmentBeginInfo *ab=NULL;uint32_t others=0;
        for(const VkBaseInStructure *p=i->pNext;p;p=p->pNext)if(p->sType==VK_STRUCTURE_TYPE_RENDER_PASS_ATTACHMENT_BEGIN_INFO)ab=(const void *)p;else others++;
        if(r->held){
            if(!others&&ab&&sc==r->sc&&p120_same_rp(r,i,ab)){p120_go_on(r);return;}
            p111_count(&p120_other);p120_release(cb,r);
        }
        const struct p111_rp *made=p120_on()?p120_rp(i->renderPass):NULL;
        r->zwrote=!made||!made->loads;r->zimg=VK_NULL_HANDLE;
        r->natt=0;r->kind=0;r->key=1469598103934665603ull;r->known=ab!=NULL;
        if(ab)for(uint32_t k=0;k<ab->attachmentCount;k++)p111_target(r,ab->pAttachments[k]);
        if(r->known&&!others&&ab->attachmentCount<=P111_ATT&&sc==VK_SUBPASS_CONTENTS_INLINE){
            r->kind=1;r->rb=*i;r->ab=*ab;memcpy(r->views,ab->pAttachments,ab->attachmentCount*sizeof *r->views);
            r->ab.pNext=NULL;r->rp=i->renderPass;r->sc=sc;
            if(made&&made->z<r->natt&&r->natt==ab->attachmentCount)r->zimg=r->att[made->z];
        }
        p111_enter(cb,r,&i->renderArea);
    }
    atomic_load_explicit(&p111_n_brp,memory_order_relaxed)(cb,i,sc);
}
static VKAPI_ATTR void VKAPI_CALL p111_begin(VkCommandBuffer cb,const VkRenderingInfo *i){
    struct p111_cb *r=p111_of(cb);
    if(r&&r->held){
        if(p120_same_rendering(r,i)){p120_go_on(r);return;}
        p111_count(&p120_other);p120_release(cb,r);
    }
    if(r){
        const VkRenderingAttachmentInfo *d=i->pDepthAttachment,*s=i->pStencilAttachment;bool ok=!i->flags&&!i->pNext&&i->colorAttachmentCount<=P111_ATT-2;
        r->natt=0;r->kind=0;r->key=1469598103934665603ull;r->known=true;
#define P111_A(a) do{if((a)->imageView){p111_target(r,(a)->imageView);if((a)->resolveMode){p111_target(r,(a)->resolveImageView);ok=false;} \
            ok=ok&&!(a)->pNext&&(a)->storeOp==VK_ATTACHMENT_STORE_OP_STORE;}}while(0)
        for(uint32_t k=0;k<i->colorAttachmentCount;k++)P111_A(&i->pColorAttachments[k]);
        if(d)P111_A(d);
        if(s)P111_A(s);
#undef P111_A
        if(r->known&&ok){
            r->kind=2;r->ri=*i;for(uint32_t k=0;k<i->colorAttachmentCount;k++)r->ra[k]=i->pColorAttachments[k];
            r->ri.pColorAttachments=r->ra;
            if(d){r->ra[P111_ATT-2]=*d;r->ri.pDepthAttachment=&r->ra[P111_ATT-2];}
            if(s){r->ra[P111_ATT-1]=*s;r->ri.pStencilAttachment=&r->ra[P111_ATT-1];}
            for(uint32_t k=0;k<P111_ATT;k++)r->ra[k].loadOp=VK_ATTACHMENT_LOAD_OP_LOAD;
        }
        uint64_t z=0;r->zwrote=!d||d->loadOp!=VK_ATTACHMENT_LOAD_OP_LOAD;r->zimg=d&&p111_get(&p111_views,P111_U(d->imageView),&z)?(VkImage)z:VK_NULL_HANDLE;
        p111_enter(cb,r,&i->renderArea);
    }
    atomic_load_explicit(&p111_n_br,memory_order_relaxed)(cb,i);
}
static VKAPI_ATTR void VKAPI_CALL p111_end_rp(VkCommandBuffer cb){
    struct p111_cb *r=p111_of(cb);if(p120_keep(r,1))return;
    if(r&&r->in)p111_leave(r);
    atomic_load_explicit(&p111_n_erp,memory_order_relaxed)(cb);
}
static VKAPI_ATTR void VKAPI_CALL p111_end(VkCommandBuffer cb){
    struct p111_cb *r=p111_of(cb);if(p120_keep(r,2))return;
    if(r&&r->in)p111_leave(r);
    atomic_load_explicit(&p111_n_er,memory_order_relaxed)(cb);
}
/* Does the draw about to be recorded read, before the rasterizer, something that is owed? */
static bool p111_reads(struct p111_cb *r){
    if((r->flags&P111_ANY)||r->owed_any||atomic_load_explicit(&p111_off,memory_order_relaxed))return true;
    if(r->pushed){
        if(r->push.any)return true;
        for(uint32_t i=0;i<r->push.n;i++)for(uint32_t k=0;k<r->nowed;k++)if(r->push.i[i].img==r->owed[k])return true;
        return false;
    }
    struct p111_set *s=r->set?p111_set_of(r->set):NULL;if(!s)return false;
    pthread_mutex_lock(&s->mu);
    bool f=s->l&&s->any;
    if(s->l)for(uint32_t i=0;i<s->n&&!f;i++)for(uint32_t k=0;k<r->nowed&&!f;k++)f=s->img[i]==r->owed[k];
    pthread_mutex_unlock(&s->mu);
    return f;
}
static void p111_need(VkCommandBuffer cb,struct p111_cb *r){          /* a draw that reads what is owed, or may */
    r->asked=true;
    if(!r->in)return;                                                  /* (not a draw the API allows) */
    VkRenderPass load=r->kind==1?p111_load_pass(r->rp):VK_NULL_HANDLE;
    if(r->queries||r->cond||!r->kind||(r->kind==1&&!load)){p111_count(&p111_late);r->late=true;return;}   /* (still owed: p111_bar) */
    p111_count(&p111_again);
    if(r->kind==1){
        atomic_load_explicit(&p111_n_erp,memory_order_relaxed)(cb);p111_full(cb,r);
        VkRenderPassBeginInfo b=r->rb;VkRenderPassAttachmentBeginInfo a=r->ab;a.pAttachments=r->views;b.pNext=&a;b.renderPass=load;b.clearValueCount=0;b.pClearValues=NULL;
        atomic_load_explicit(&p111_n_brp,memory_order_relaxed)(cb,&b,r->sc);
    }else{
        atomic_load_explicit(&p111_n_er,memory_order_relaxed)(cb);p111_full(cb,r);
        atomic_load_explicit(&p111_n_br,memory_order_relaxed)(cb,&r->ri);
    }
}
/* P120: what the draw about to be recorded samples of the pass's targets, or may (from any stage). */
static uint32_t p120_view(const struct p111_cb *r,VkImageView v){
    uint64_t i,z;if(!v)return P120_NONE;
    if(!p111_get(&p111_views,P111_U(v),&i))return P120_MORE;
    for(uint32_t k=0;k<r->natt;k++)if(P111_U(r->att[k])==i)return P111_U(r->zimg)==i&&p111_get(&p120_zviews,P111_U(v),&z)&&z?P120_DEPTH:P120_MORE;
    return P120_NONE;
}
static uint32_t p120_seen_target(const struct p111_cb *r,const struct p111_layout *l,const struct p120_seen *a){
    if(!l||!l->images)return P120_NONE;
    if(!a||a->any||l->images>P120_IMG)return P120_MORE;
    uint32_t f=P120_NONE;for(uint32_t i=0;i<l->images;i++)if(a->v[i])f|=p120_view(r,a->v[i]);
    return f;
}
static uint32_t p120_reads(struct p111_cb *r){
    if(r->flags&(P111_ANY|P111_FANY))return P120_MORE;                 /* (or writes memory: what the parts before it read) */
    if(r->pushed)return r->push.any||r->push.all.any?P120_MORE:p120_seen_target(r,r->push.l,&r->push.all);
    struct p111_set *s=r->set?p111_set_of(r->set):NULL;if(!s)return P120_NONE;
    pthread_mutex_lock(&s->mu);const uint32_t f=p120_seen_target(r,s->l,s->all);pthread_mutex_unlock(&s->mu);
    return f;
}
static void p120_afresh(struct p111_cb *r){r->merged=r->zold=r->zwrote=false;r->tread=r->told=P120_NONE;}
/* The pass is ended here after all, as the host had it, with a barrier for everything it drew. */
static void p120_cut(VkCommandBuffer cb,struct p111_cb *r){
    const bool asked=r->asked;
    if(r->queries){p133_need(r->key);p111_count(&p133_late);}
    p111_need(cb,r);r->asked=asked;atomic_fetch_sub_explicit(&p111_again,1,memory_order_relaxed);
    p120_afresh(r);p111_count(&p120_split);
}
static void p111_draw(VkCommandBuffer cb){                             /* in front of every draw */
    struct p111_cb *r=p111_of(cb);
    if(!r)return;
    r->clock.draws++;
    if((r->flags&P128_EARLY)&&r->in&&r->natt)p128_drawn(P111_U(r->att[0]),r->early);
    const bool z=r->flags&P111_ZDYN?r->dw:r->flags&P111_ZW;
    if(r->sure||r->late||!(p120_on()||p111_owes(r))){r->zwrote|=z;return;}
    const uint32_t reads=p120_on()?p120_reads(r):P120_NONE;
    /* In a pass that went on: a draw that samples what the parts before it drew, or draws the depth they sampled. */
    if(r->qwas&&((reads&P120_MORE)||((reads&P120_DEPTH)&&r->qzold)||(z&&r->qtold))){r->qwas=false;p133_need(r->qkey);}
    if(r->merged&&((reads&P120_MORE)||((reads&P120_DEPTH)&&r->zold)||(z&&r->told))){p133_need(r->key);p120_cut(cb,r);}          /* (a pass like this one is not one to go on through a query) */
    else if(p111_owes(r)&&p111_reads(r)){p111_need(cb,r);if(!r->late)p120_afresh(r);}
    r->zwrote|=z;r->tread|=reads;r->sure=true;
}
static void p111_feedback(VkCommandBuffer cb){                         /* transform feedback writes memory before the rasterizer */
    struct p111_cb *r=p111_of(cb);if(!r)return;
    p120_flush(cb);if(r->in&&r->merged)p120_cut(cb,r);
    if(p111_owes(r)){if(r->in)p111_need(cb,r);else p111_full(cb,r);}
    r->wide=true;
}
static void p111_strange(VkCommandBuffer cb){                          /* a command whose needs are not known: as the host records it from here on */
    p111_feedback(cb);
}
static _Atomic(PFN_vkCmdBindDescriptorSets) p111_n_sets;static _Atomic(PFN_vkCmdBindPipeline) p111_n_pipe;static _Atomic(PFN_vkCmdBeginQuery) p111_n_bq;
static _Atomic(PFN_vkCmdEndQuery) p111_n_eq;static _Atomic(PFN_vkCmdDraw) p111_n_draw;static _Atomic(PFN_vkCmdDrawIndexed) p111_n_drawi;
static VKAPI_ATTR void VKAPI_CALL p111_bind_sets(VkCommandBuffer cb,VkPipelineBindPoint bp,VkPipelineLayout l,uint32_t first,uint32_t n,const VkDescriptorSet *s,uint32_t nd,const uint32_t *o){
    if(bp==VK_PIPELINE_BIND_POINT_GRAPHICS&&!first&&n){struct p111_cb *r=p111_of(cb);if(r){r->set=s[0];r->pushed=false;r->push.l=NULL;r->push.n=0;r->push.any=r->push.all.any=false;r->sure=false;}}   /* the sets past 0: p111_module, P111_POOL */
    if(bp!=VK_PIPELINE_BIND_POINT_GRAPHICS)p120_flush(cb);              /* (what it is bound for is not in the pass) */
    atomic_load_explicit(&p111_n_sets,memory_order_relaxed)(cb,bp,l,first,n,s,nd,o);
}
static VKAPI_ATTR void VKAPI_CALL p111_bind_pipe(VkCommandBuffer cb,VkPipelineBindPoint bp,VkPipeline p){
    if(bp==VK_PIPELINE_BIND_POINT_GRAPHICS){struct p111_cb *r=p111_of(cb);
        if(r&&r->pipe!=p){uint64_t v;r->pipe=p;r->flags=p111_get(&p111_pipes,P111_U(p),&v)?(uint32_t)v:P111_ANY|P111_FANY|P111_ZW;r->sure=false;}}
    if(bp!=VK_PIPELINE_BIND_POINT_GRAPHICS)p120_flush(cb);
    atomic_load_explicit(&p111_n_pipe,memory_order_relaxed)(cb,bp,p);
}
static VKAPI_ATTR void VKAPI_CALL p111_begin_query(VkCommandBuffer cb,VkQueryPool q,uint32_t i,VkQueryControlFlags f){
    struct p111_cb *r=p111_of(cb);p120_flush(cb);
    if(r&&r->in&&r->merged){                                           /* (inside a query it could not be ended any more) */
        if(p133_on()&&p133_known(r->key)&&!r->late)p111_count(&p133_kept);
        else{
            /* Would a draw of the parts from here on need the end? Asked as if the pass had gone on through all of them. */
            r->qzold|=r->zold;r->qtold|=r->told!=P120_NONE;
            p111_count(&p120_query);if(r->qwas){r->qwas=false;p111_count(&p120_qfree);p133_free(r->qkey);}
            p120_cut(cb,r);r->qwas=true;r->qkey=r->key;r->sure=false;
        }
    }
    if(r&&r->in)r->queries++;
    atomic_load_explicit(&p111_n_bq,memory_order_relaxed)(cb,q,i,f);
}
static VKAPI_ATTR void VKAPI_CALL p111_end_query(VkCommandBuffer cb,VkQueryPool q,uint32_t i){
    struct p111_cb *r=p111_of(cb);p120_flush(cb);if(r&&r->in&&r->queries)r->queries--;
    atomic_load_explicit(&p111_n_eq,memory_order_relaxed)(cb,q,i);
}
static void p111_push(VkCommandBuffer cb){struct p111_cb *r=p111_of(cb);if(r){r->pushed=r->push.any=r->push.all.any=true;r->sure=false;}}   /* (the ways to push that are not looked into) */
static _Atomic(PFN_vkCmdPushDescriptorSetKHR) p111_n_push,p111_n_pushk;
static void p111_pushes(VkCommandBuffer cb,VkPipelineBindPoint bp,VkPipelineLayout l,uint32_t set,uint32_t n,const VkWriteDescriptorSet *w){
    p128_writes(n,w,P128_PUSH);
    if(bp!=VK_PIPELINE_BIND_POINT_GRAPHICS)p120_flush(cb);
    if(bp!=VK_PIPELINE_BIND_POINT_GRAPHICS||set)return;                /* (past set 0: p111_module, P111_POOL) */
    struct p111_cb *r=p111_of(cb);if(r){p111_pushed_write(&r->push,l,n,w);r->pushed=true;r->set=VK_NULL_HANDLE;r->sure=false;}
}
static VKAPI_ATTR void VKAPI_CALL p111_cmd_push(VkCommandBuffer cb,VkPipelineBindPoint bp,VkPipelineLayout l,uint32_t set,uint32_t n,const VkWriteDescriptorSet *w){
    p111_pushes(cb,bp,l,set,n,w);atomic_load_explicit(&p111_n_push,memory_order_relaxed)(cb,bp,l,set,n,w);}
static VKAPI_ATTR void VKAPI_CALL p111_cmd_pushk(VkCommandBuffer cb,VkPipelineBindPoint bp,VkPipelineLayout l,uint32_t set,uint32_t n,const VkWriteDescriptorSet *w){
    p111_pushes(cb,bp,l,set,n,w);atomic_load_explicit(&p111_n_pushk,memory_order_relaxed)(cb,bp,l,set,n,w);}
static void p111_objects(VkCommandBuffer cb){struct p111_cb *r=p111_of(cb);if(r){r->flags=P111_ANY|P111_FANY|P111_ZW;r->pipe=VK_NULL_HANDLE;r->sure=false;}}
static void p111_cond(VkCommandBuffer cb){struct p111_cb *r=p111_of(cb);p120_flush(cb);if(r&&r->in&&r->merged)p120_cut(cb,r);if(r)r->cond=true;}
static void p111_cond_end(VkCommandBuffer cb){struct p111_cb *r=p111_of(cb);if(r)r->cond=false;}
static VKAPI_ATTR void VKAPI_CALL p111_cmd_draw(VkCommandBuffer cb,uint32_t a,uint32_t b,uint32_t c,uint32_t d){p111_draw(cb);atomic_load_explicit(&p111_n_draw,memory_order_relaxed)(cb,a,b,c,d);}
static VKAPI_ATTR void VKAPI_CALL p111_cmd_drawi(VkCommandBuffer cb,uint32_t a,uint32_t b,uint32_t c,int32_t d,uint32_t e){p111_draw(cb);atomic_load_explicit(&p111_n_drawi,memory_order_relaxed)(cb,a,b,c,d,e);}

static _Atomic(PFN_vkCmdSetDepthWriteEnable) p120_n_dw,p120_n_dwe;
static VKAPI_ATTR void VKAPI_CALL p120_dw(VkCommandBuffer cb,VkBool32 on){struct p111_cb *r=p111_of(cb);if(r&&r->dw!=!!on){r->dw=on;r->sure=false;}atomic_load_explicit(&p120_n_dw,memory_order_relaxed)(cb,on);}
static VKAPI_ATTR void VKAPI_CALL p120_dwe(VkCommandBuffer cb,VkBool32 on){struct p111_cb *r=p111_of(cb);if(r&&r->dw!=!!on){r->dw=on;r->sure=false;}atomic_load_explicit(&p120_n_dwe,memory_order_relaxed)(cb,on);}
static void p120_clear(VkCommandBuffer cb){struct p111_cb *r=p111_of(cb);p120_flush(cb);if(r&&r->in&&r->merged&&r->told)p120_cut(cb,r);if(r)r->zwrote=true;}
static _Atomic(PFN_vkBeginCommandBuffer) p111_n_bcb;static _Atomic(PFN_vkEndCommandBuffer) p111_n_ecb;
static VKAPI_ATTR VkResult VKAPI_CALL p111_begin_cb(VkCommandBuffer cb,const VkCommandBufferBeginInfo *i){
    uint64_t v=0;struct p111_cb *r;
    if(p111_get(&p111_cbs,P111_U((uintptr_t)cb),&v)&&v)r=(struct p111_cb *)(uintptr_t)v;
    else if((r=calloc(1,sizeof *r)))p111_put(&p111_cbs,P111_U((uintptr_t)cb),(uint64_t)(uintptr_t)r);
    if(r){memset(r,0,offsetof(struct p111_cb,rb));r->dw=true;r->wide=i&&(i->flags&VK_COMMAND_BUFFER_USAGE_RENDER_PASS_CONTINUE_BIT);}
    const VkResult s=atomic_load_explicit(&p111_n_bcb,memory_order_relaxed)(cb,i);
    if(r&&!s)p121_begin(cb,&r->clock,i?i->flags:0);
    return s;
}
static VKAPI_ATTR VkResult VKAPI_CALL p111_end_cb(VkCommandBuffer cb){
    struct p111_cb *r=p111_of(cb);p120_flush(cb);
    if(r&&!r->in&&p111_owes(r)){p111_count(&p111_ended);p111_full(cb,r);p111_say();}
    if(r&&!r->in)p121_finish(cb,&r->clock);
    return atomic_load_explicit(&p111_n_ecb,memory_order_relaxed)(cb);
}

/* ---------- Objects ---------- */
static _Atomic(PFN_vkCreateImageView) p111_n_civ;static _Atomic(PFN_vkCreateDescriptorSetLayout) p111_n_dsl;static _Atomic(PFN_vkAllocateDescriptorSets) p111_n_ads;
static _Atomic(PFN_vkUpdateDescriptorSets) p111_n_uds;static _Atomic(PFN_vkUpdateDescriptorSetWithTemplate) p111_n_udt;static _Atomic(PFN_vkCreateShaderModule) p111_n_csm;
static _Atomic(PFN_vkCreateGraphicsPipelines) p111_n_cgp;static _Atomic(PFN_vkDestroyRenderPass) p111_n_drp;
static VKAPI_ATTR VkResult VKAPI_CALL p111_create_view(VkDevice d,const VkImageViewCreateInfo *i,const VkAllocationCallbacks *a,VkImageView *o){
    VkResult r=atomic_load(&p111_n_civ)(d,i,a,o);if(!r){p111_put(&p111_views,P111_U(*o),P111_U(i->image));if(p120_on())p111_put(&p120_zviews,P111_U(*o),i->subresourceRange.aspectMask==VK_IMAGE_ASPECT_DEPTH_BIT);}
    return r;}
static _Atomic(PFN_vkCreateFramebuffer) p120_n_cfb;
static VKAPI_ATTR VkResult VKAPI_CALL p120_create_fb(VkDevice d,const VkFramebufferCreateInfo *i,const VkAllocationCallbacks *a,VkFramebuffer *o){
    VkResult r=atomic_load(&p120_n_cfb)(d,i,a,o);
    if(!r&&p120_on())p111_put(&p120_fbs,P111_U(*o),i->width<65536&&i->height<65536?(uint64_t)i->width<<48|(uint64_t)i->height<<32|i->layers<<8|(i->flags&255u):0);
    return r;}
static VKAPI_ATTR VkResult VKAPI_CALL p111_create_dsl(VkDevice d,const VkDescriptorSetLayoutCreateInfo *i,const VkAllocationCallbacks *a,VkDescriptorSetLayout *o){
    VkResult r=atomic_load(&p111_n_dsl)(d,i,a,o);if(!r)p111_put(&p111_layouts,P111_U(*o),(uint64_t)(uintptr_t)p111_layout_of(i));return r;}   /* (a layout's record is kept: its sets point to it) */
static _Atomic(PFN_vkCreatePipelineLayout) p111_n_cpl;
static VKAPI_ATTR VkResult VKAPI_CALL p111_create_pl(VkDevice d,const VkPipelineLayoutCreateInfo *i,const VkAllocationCallbacks *a,VkPipelineLayout *o){
    VkResult r=atomic_load(&p111_n_cpl)(d,i,a,o);
    if(!r){uint64_t l=0;if(i->setLayoutCount&&i->pSetLayouts[0])(void)p111_get(&p111_layouts,P111_U(i->pSetLayouts[0]),&l);p111_put(&p111_playouts,P111_U(*o),l);}
    return r;}
static VKAPI_ATTR VkResult VKAPI_CALL p111_alloc_sets(VkDevice d,const VkDescriptorSetAllocateInfo *i,VkDescriptorSet *o){
    VkResult r=atomic_load(&p111_n_ads)(d,i,o);if(!r)for(uint32_t k=0;k<i->descriptorSetCount;k++)p111_set_made(o[k],i->pSetLayouts[k]);return r;}
static VKAPI_ATTR void VKAPI_CALL p111_update(VkDevice d,uint32_t n,const VkWriteDescriptorSet *w,uint32_t nc,const VkCopyDescriptorSet *c){
    VkDescriptorSet last=VK_NULL_HANDLE;struct p111_set *r=NULL;p128_writes(n,w,P128_SET);
    for(uint32_t k=0;k<n;k++){
        if(!p111_image_type(w[k].descriptorType)&&w[k].descriptorCount<2)continue;
        if(w[k].dstSet!=last){last=w[k].dstSet;r=p111_set_of(last);}
        if(r)p111_set_write(r,&w[k]);
    }
    for(uint32_t k=0;k<nc;k++)p111_set_unknown(c[k].dstSet);
    atomic_load(&p111_n_uds)(d,n,w,nc,c);
}
static VKAPI_ATTR void VKAPI_CALL p111_update_template(VkDevice d,VkDescriptorSet s,VkDescriptorUpdateTemplate t,const void *p){p111_set_unknown(s);atomic_load(&p111_n_udt)(d,s,t,p);}
static VKAPI_ATTR VkResult VKAPI_CALL p111_create_module(VkDevice d,const VkShaderModuleCreateInfo *i,const VkAllocationCallbacks *a,VkShaderModule *o){
    VkResult r=atomic_load(&p111_n_csm)(d,i,a,o);if(!r)p111_put(&p111_modules,P111_U(*o),p111_module(i->pCode,i->codeSize/4));return r;}
static VKAPI_ATTR VkResult VKAPI_CALL p111_create_pipes(VkDevice d,VkPipelineCache c,uint32_t n,const VkGraphicsPipelineCreateInfo *i,const VkAllocationCallbacks *a,VkPipeline *o){
    VkResult r=atomic_load(&p111_n_cgp)(d,c,n,i,a,o);for(uint32_t k=0;k<n;k++)if(o[k])p111_put(&p111_pipes,P111_U(o[k]),p111_pipeline(&i[k]));return r;}
static VKAPI_ATTR VkResult VKAPI_CALL p111_create_rp(VkDevice d,const VkRenderPassCreateInfo *i,const VkAllocationCallbacks *a,VkRenderPass *o){
    PFN_vkCreateRenderPass next=atomic_load(&p111_n_crp);VkResult r=next(d,i,a,o);
    if(r)return r;
    struct p111_rp *p=calloc(1,sizeof *p);VkAttachmentDescription at[P111_ATT];
    bool ok=p&&!i->pNext&&i->subpassCount==1&&i->attachmentCount<=P111_ATT&&!i->pSubpasses[0].pResolveAttachments;
    for(uint32_t k=0;ok&&k<i->attachmentCount;k++){
        at[k]=i->pAttachments[k];const VkFormat f=at[k].format;
        const bool depth=f>=VK_FORMAT_D16_UNORM&&f<=VK_FORMAT_D32_SFLOAT_S8_UINT,stencil=f>=VK_FORMAT_S8_UINT&&f<=VK_FORMAT_D32_SFLOAT_S8_UINT;
        ok=(f==VK_FORMAT_S8_UINT||at[k].storeOp==VK_ATTACHMENT_STORE_OP_STORE)&&(!stencil||at[k].stencilStoreOp==VK_ATTACHMENT_STORE_OP_STORE)&&at[k].finalLayout!=VK_IMAGE_LAYOUT_UNDEFINED;
        at[k].loadOp=VK_ATTACHMENT_LOAD_OP_LOAD;at[k].initialLayout=at[k].finalLayout;if(depth&&stencil)at[k].stencilLoadOp=VK_ATTACHMENT_LOAD_OP_LOAD;
        else if(stencil)at[k].stencilLoadOp=VK_ATTACHMENT_LOAD_OP_LOAD;
    }
    if(ok){
        VkRenderPassCreateInfo c=*i;c.pAttachments=at;p->again=!next(d,&c,NULL,&p->load);
        /* P120: what two such passes must agree in to go on as one, and whether this one loads everything as the last left it. */
        const VkSubpassDescription *u=i->pSubpasses;const VkAttachmentReference *dr=u->pDepthStencilAttachment;uint64_t h=1469598103934665603ull;bool loads=!u->inputAttachmentCount;
#define P120_H(v) (h=(h^(uint64_t)(v))*1099511628211ull)
        P120_H(i->flags);P120_H(u->flags);P120_H(i->attachmentCount);P120_H(u->colorAttachmentCount);
        for(uint32_t k=0;k<i->attachmentCount;k++){const VkAttachmentDescription *q=&i->pAttachments[k];
            P120_H(q->flags);P120_H(q->format);P120_H(q->samples);P120_H(q->finalLayout);P120_H(q->storeOp);P120_H(q->stencilStoreOp);
            const bool st=q->format>=VK_FORMAT_S8_UINT&&q->format<=VK_FORMAT_D32_SFLOAT_S8_UINT;
            loads=loads&&(q->format==VK_FORMAT_S8_UINT||q->loadOp==VK_ATTACHMENT_LOAD_OP_LOAD)&&(!st||q->stencilLoadOp==VK_ATTACHMENT_LOAD_OP_LOAD)&&q->initialLayout==q->finalLayout;}
        for(uint32_t k=0;k<u->colorAttachmentCount;k++){P120_H(u->pColorAttachments[k].attachment);P120_H(u->pColorAttachments[k].layout);}
        P120_H(dr?dr->attachment:VK_ATTACHMENT_UNUSED);P120_H(dr?dr->layout:0);
        P120_H(i->dependencyCount);for(uint32_t k=0;k<i->dependencyCount;k++){const VkSubpassDependency *q=&i->pDependencies[k];
            P120_H(q->srcSubpass);P120_H(q->dstSubpass);P120_H(q->srcStageMask);P120_H(q->dstStageMask);P120_H(q->srcAccessMask);P120_H(q->dstAccessMask);P120_H(q->dependencyFlags);}
#undef P120_H
        p->sig=h;p->loads=loads;p->z=dr?dr->attachment:VK_ATTACHMENT_UNUSED;
    }
    if(p)p111_put(&p111_passes,P111_U(*o),(uint64_t)(uintptr_t)p);
    return r;
}
static VKAPI_ATTR void VKAPI_CALL p111_destroy_rp(VkDevice d,VkRenderPass rp,const VkAllocationCallbacks *a){
    uint64_t v;if(rp&&p111_get(&p111_passes,P111_U(rp),&v)&&v){struct p111_rp *p=(struct p111_rp *)(uintptr_t)v;p111_put(&p111_passes,P111_U(rp),0);
        if(p->again)atomic_load(&p111_n_drp)(d,p->load,NULL);free(p);}
    atomic_load(&p111_n_drp)(d,rp,a);
}

/* P128: the picture copied from */
static _Atomic(PFN_vkCmdCopyImage) p128_n_ci;static _Atomic(PFN_vkCmdBlitImage) p128_n_bi;static _Atomic(PFN_vkCmdResolveImage) p128_n_ri;static _Atomic(PFN_vkCmdCopyImageToBuffer) p128_n_cib;
#define P128_COPIED(cb,i) (p120_flush(cb),(void)p128_image(P111_U(i),P128_COPY))
static VKAPI_ATTR void VKAPI_CALL p128_ci(VkCommandBuffer cb,VkImage s,VkImageLayout sl,VkImage d,VkImageLayout dl,uint32_t n,const VkImageCopy *r){P128_COPIED(cb,s);atomic_load_explicit(&p128_n_ci,memory_order_relaxed)(cb,s,sl,d,dl,n,r);}
static VKAPI_ATTR void VKAPI_CALL p128_bi(VkCommandBuffer cb,VkImage s,VkImageLayout sl,VkImage d,VkImageLayout dl,uint32_t n,const VkImageBlit *r,VkFilter f){P128_COPIED(cb,s);atomic_load_explicit(&p128_n_bi,memory_order_relaxed)(cb,s,sl,d,dl,n,r,f);}
static VKAPI_ATTR void VKAPI_CALL p128_ri(VkCommandBuffer cb,VkImage s,VkImageLayout sl,VkImage d,VkImageLayout dl,uint32_t n,const VkImageResolve *r){P128_COPIED(cb,s);atomic_load_explicit(&p128_n_ri,memory_order_relaxed)(cb,s,sl,d,dl,n,r);}
static VKAPI_ATTR void VKAPI_CALL p128_cib(VkCommandBuffer cb,VkImage s,VkImageLayout sl,VkBuffer d,uint32_t n,const VkBufferImageCopy *r){P128_COPIED(cb,s);atomic_load_explicit(&p128_n_cib,memory_order_relaxed)(cb,s,sl,d,n,r);}
static bool p111_ready(void){
    static atomic_bool yes;if(atomic_load_explicit(&yes,memory_order_relaxed))return true;
    const bool f=atomic_load(&p111_n_civ)&&atomic_load(&p111_n_dsl)&&atomic_load(&p111_n_cpl)&&atomic_load(&p111_n_ads)&&atomic_load(&p111_n_uds)&&atomic_load(&p111_n_csm)&&
        atomic_load(&p111_n_cgp)&&atomic_load(&p111_n_sets)&&atomic_load(&p111_n_pipe)&&atomic_load(&p111_n_draw)&&atomic_load(&p111_n_drawi)&&atomic_load(&p111_n_ecb)&&
        atomic_load(&p111_n_bq)&&((atomic_load(&p111_n_brp)&&atomic_load(&p111_n_erp))||(atomic_load(&p111_n_br)&&atomic_load(&p111_n_er)));
    if(f)atomic_store(&yes,true);
    return f;
}

/* ---------- Routing ---------- between P110, whose barriers it sees as they are recorded, and every other layer. */
static bool p111_on(void){
    static atomic_int on=-1;
    int v=atomic_load_explicit(&on,memory_order_relaxed);
    if(v<0){
        if(!getenv("DM_TEMP"))return false;                      /* asked again once the title is known */
        const char *e=getenv("MC7_OVERLAP");
        v=nx_compat_mode()&&(e?!!strcmp(e,"0"):(p1_title("/0100C49025D3E000")||p1_title("/010035F022078000")));
        int was=-1;
        if(atomic_compare_exchange_strong(&on,&was,v))
            P111_LOG("P111 a pass's geometry waits only for pixels it reads: %s (MC7_OVERLAP=0 off)",v?"on":"off");
    }
    return v!=0;
}
static bool p120_on(void){                                             /* (asked where P111 is on) */
    static atomic_int on=-1;
    int v=atomic_load_explicit(&on,memory_order_relaxed);
    if(v<0){
        if(!getenv("DM_TEMP"))return false;
        const char *e=getenv("MC7_MERGE");
        v=p111_on()&&(e?!!strcmp(e,"0"):p1_title("/010035F022078000"));
        int was=-1;
        if(atomic_compare_exchange_strong(&on,&was,v))
            P111_LOG("P120 a pass ended and begun again goes on: %s (MC7_MERGE=0 off)",v?"on":"off");
    }
    return v!=0;
}
static bool p133_on(void){
    static atomic_int on=-1;
    int v=atomic_load_explicit(&on,memory_order_relaxed);
    if(v<0){const char *e=getenv("MC7_MERGE_QUERY");v=p120_on()&&!(e&&!strcmp(e,"0"));atomic_store(&on,v);}
    return v&&p121_way_now();
}
static PFN_vkVoidFunction p111_front(const char *name,void (*first)(VkCommandBuffer),PFN_vkVoidFunction next){
    PFN_vkVoidFunction f=mc7_any_cmd(first,next);if(f)return f;
    if(!atomic_exchange(&p111_off,true))P111_LOG("P111 off: nothing can be put in front of %s",name);
    return next;
}
static PFN_vkVoidFunction p111_route(const char *name,PFN_vkVoidFunction next){
    if(!name||!next||!p111_on())return next;
#define P111_R(vkname,slot,mine) if(!strcmp(name,#vkname)){PFN_##vkname was=NULL,f=(PFN_##vkname)next; \
        if(atomic_compare_exchange_strong(&slot,&was,f)||was==f)return (PFN_vkVoidFunction)mine; \
        if(!atomic_exchange(&p111_off,true)){P111_LOG("P111 off: two different " #vkname);} \
        return next;}
    P111_R(vkCmdPipelineBarrier,p111_n_bar,p111_bar) P111_R(vkCmdBeginRenderPass,p111_n_brp,p111_begin_rp) P111_R(vkCmdEndRenderPass,p111_n_erp,p111_end_rp)
    P111_R(vkCmdBeginRendering,p111_n_br,p111_begin) P111_R(vkCmdEndRendering,p111_n_er,p111_end) P111_R(vkCmdBindDescriptorSets,p111_n_sets,p111_bind_sets)
    P111_R(vkCmdBindPipeline,p111_n_pipe,p111_bind_pipe) P111_R(vkCmdBeginQuery,p111_n_bq,p111_begin_query) P111_R(vkCmdEndQuery,p111_n_eq,p111_end_query)
    P111_R(vkCmdDraw,p111_n_draw,p111_cmd_draw) P111_R(vkCmdDrawIndexed,p111_n_drawi,p111_cmd_drawi)
    P111_R(vkBeginCommandBuffer,p111_n_bcb,p111_begin_cb) P111_R(vkEndCommandBuffer,p111_n_ecb,p111_end_cb)
    P111_R(vkCmdPushDescriptorSet,p111_n_push,p111_cmd_push) P111_R(vkCmdPushDescriptorSetKHR,p111_n_pushk,p111_cmd_pushk) P111_R(vkCreatePipelineLayout,p111_n_cpl,p111_create_pl)
    P111_R(vkCreateImageView,p111_n_civ,p111_create_view) P111_R(vkCreateDescriptorSetLayout,p111_n_dsl,p111_create_dsl) P111_R(vkAllocateDescriptorSets,p111_n_ads,p111_alloc_sets)
    P111_R(vkUpdateDescriptorSets,p111_n_uds,p111_update) P111_R(vkUpdateDescriptorSetWithTemplate,p111_n_udt,p111_update_template)
    P111_R(vkCreateShaderModule,p111_n_csm,p111_create_module) P111_R(vkCreateGraphicsPipelines,p111_n_cgp,p111_create_pipes)
    if(p128_on()&&!p120_on()){P111_R(vkCmdCopyImage,p128_n_ci,p128_ci) P111_R(vkCmdBlitImage,p128_n_bi,p128_bi) P111_R(vkCmdResolveImage,p128_n_ri,p128_ri) P111_R(vkCmdCopyImageToBuffer,p128_n_cib,p128_cib)}
    if(p120_on()){P111_R(vkCreateFramebuffer,p120_n_cfb,p120_create_fb) P111_R(vkCmdSetDepthWriteEnable,p120_n_dw,p120_dw)
        if(!strcmp(name,"vkCmdSetDepthWriteEnableEXT")){PFN_vkCmdSetDepthWriteEnable was=NULL,f=(PFN_vkCmdSetDepthWriteEnable)next;if(atomic_compare_exchange_strong(&p120_n_dwe,&was,f)||was==f)return (PFN_vkVoidFunction)p120_dwe;atomic_store(&p111_off,true);return next;}}
    P111_R(vkCreateRenderPass,p111_n_crp,p111_create_rp) P111_R(vkDestroyRenderPass,p111_n_drp,p111_destroy_rp)
#undef P111_R
    if(strncmp(name,"vkCmd",5))return next;
    if(!strncmp(name,"vkCmdDraw",9))return p111_front(name,p111_draw,next);
    if(!strncmp(name,"vkCmdPushDescriptorSet",22))return p111_front(name,p111_push,next);
    if(!strcmp(name,"vkCmdBindShadersEXT"))return p111_front(name,p111_objects,next);
    if(!strcmp(name,"vkCmdBeginConditionalRenderingEXT"))return p111_front(name,p111_cond,next);
    if(!strcmp(name,"vkCmdEndConditionalRenderingEXT"))return p111_front(name,p111_cond_end,next);
    /* Other ways to begin a pass, to bind descriptors, to run commands recorded elsewhere, and transform feedback. */
    static const char *const strange[]={"vkCmdBeginRenderPass2","vkCmdBeginRenderPass2KHR","vkCmdEndRenderPass2","vkCmdEndRenderPass2KHR","vkCmdBeginRenderingKHR","vkCmdEndRenderingKHR",
        "vkCmdBindDescriptorSets2","vkCmdBindDescriptorSets2KHR","vkCmdBindDescriptorBuffersEXT","vkCmdSetDescriptorBufferOffsetsEXT","vkCmdBindResourceHeapEXT","vkCmdExecuteCommands","vkCmdBindTransformFeedbackBuffersEXT",
        "vkCmdBeginTransformFeedbackEXT","vkCmdBeginQueryIndexedEXT","vkCmdExecuteGeneratedCommandsNV","vkCmdExecuteGeneratedCommandsEXT","vkCmdNextSubpass","vkCmdNextSubpass2","vkCmdNextSubpass2KHR"};
    for(size_t i=0;i<sizeof strange/sizeof *strange;i++)if(!strcmp(name,strange[i]))return p111_front(name,p111_strange,next);
    if(!p120_on())return next;
    if(!strcmp(name,"vkCmdClearAttachments"))return p111_front(name,p120_clear,next);
    /* State goes into the open pass as it goes between two; every other command after the end that was kept. */
    if(!strncmp(name,"vkCmdBind",9)||!strncmp(name,"vkCmdPush",9)||(!strncmp(name,"vkCmdSet",8)&&strncmp(name,"vkCmdSetEvent",13)))return next;
    return p111_front(name,p120_flush,next);
}
