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
enum { P111_WRITES=1,P111_POOL=2,P111_ANY=3 };   /* what a pipeline's shaders before the rasterizer do */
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
static struct p111_map p111_views=P111_MAP,p111_layouts=P111_MAP,p111_playouts=P111_MAP,p111_sets=P111_MAP,p111_modules=P111_MAP,p111_pipes=P111_MAP,p111_passes=P111_MAP,p111_cbs=P111_MAP;

/* ---------- Shaders ---------- what the words of a module say of its entry points before the rasterizer. */
static uint32_t p111_module(const uint32_t *w,size_t n){
    if(!w||n<5||w[0]!=0x07230203u||w[3]>1u<<22)return P111_ANY;
    const uint32_t bound=w[3];uint8_t *cls=calloc(bound,2);if(!cls)return P111_ANY;
    uint8_t *typ=cls+bound;                       /* a pointer type's storage class +1; cls: the class +1 of what a pointer points into */
    uint32_t f=0;bool pre=false;
    static const uint8_t map[]={1,2,3,4,5,6,7,8,9,10,11,12,13};
    for(size_t i=5;i<n;){
        const uint32_t op=w[i]&0xffffu,len=w[i]>>16;const uint32_t *a=w+i+1;
        if(!len||i+len>n){f=P111_ANY;pre=true;break;}
#define P111_ID(x) ((x)<bound?(x):0)
        switch(op){
        case 15:if(len>2){const uint32_t m=a[0];pre|=m<=3||m==5267||m==5268||m==5364||m==5365;}break;                       /* OpEntryPoint */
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
    return pre?f:0;
}
static uint32_t p111_stage(const VkPipelineShaderStageCreateInfo *s){
    if(!(s->stage&P111_PRE))return 0;
    if(s->module){uint64_t v;return p111_get(&p111_modules,P111_U(s->module),&v)?(uint32_t)v:P111_ANY;}
    for(const VkBaseInStructure *p=s->pNext;p;p=p->pNext)if(p->sType==VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO){
        const VkShaderModuleCreateInfo *m=(const void *)p;return p111_module(m->pCode,m->codeSize/4);}
    return P111_ANY;
}
static uint32_t p111_pipeline(const VkGraphicsPipelineCreateInfo *c){
    uint32_t f=0;
    for(uint32_t i=0;i<c->stageCount;i++)f|=p111_stage(&c->pStages[i]);
    for(const VkBaseInStructure *p=c->pNext;p;p=p->pNext)if(p->sType==VK_STRUCTURE_TYPE_PIPELINE_LIBRARY_CREATE_INFO_KHR){
        const VkPipelineLibraryCreateInfoKHR *l=(const void *)p;
        for(uint32_t i=0;i<l->libraryCount;i++){uint64_t v;f|=p111_get(&p111_pipes,P111_U(l->pLibraries[i]),&v)?(uint32_t)v:P111_ANY;}}
    return f;
}

/* ---------- Descriptor sets ---------- the images at bindings a stage before the rasterizer sees. */
struct p111_layout { uint32_t n;struct {uint32_t binding,count;bool pre;} b[]; };
struct p111_set { pthread_mutex_t mu;const struct p111_layout *l;uint32_t n;bool any;VkImage img[P111_SET_IMG]; };
static bool p111_image_type(VkDescriptorType t){
    return t==VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER||t==VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE||t==VK_DESCRIPTOR_TYPE_STORAGE_IMAGE||t==VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT;
}
static bool p111_plain_type(VkDescriptorType t){return t==VK_DESCRIPTOR_TYPE_SAMPLER||(t>=VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER&&t<=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC)||t==VK_DESCRIPTOR_TYPE_INLINE_UNIFORM_BLOCK;}
static const struct p111_layout *p111_layout_of(const VkDescriptorSetLayoutCreateInfo *c){   /* NULL: no image before the rasterizer */
    bool any=false;
    for(uint32_t i=0;i<c->bindingCount;i++)any|=(c->pBindings[i].stageFlags&P111_PRE)&&c->pBindings[i].descriptorCount&&!p111_plain_type(c->pBindings[i].descriptorType);
    if(!any)return NULL;
    struct p111_layout *l=malloc(sizeof *l+c->bindingCount*sizeof *l->b);
    if(!l){atomic_store(&p111_off,true);return NULL;}
    l->n=c->bindingCount;
    for(uint32_t i=0;i<l->n;i++){const VkDescriptorSetLayoutBinding *b=&c->pBindings[i];
        l->b[i].binding=b->binding;l->b[i].count=b->descriptorCount;l->b[i].pre=(b->stageFlags&P111_PRE)&&!p111_plain_type(b->descriptorType);}
    return l;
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
    pthread_mutex_lock(&r->mu);r->l=(const struct p111_layout *)(uintptr_t)l;r->n=0;r->any=false;pthread_mutex_unlock(&r->mu);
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
    if(l){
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
struct p111_pushed { const struct p111_layout *l;uint32_t n;bool any;struct {uint32_t binding,at;VkImage img;} i[P111_SET_IMG]; };
static bool p111_layout_same(const struct p111_layout *a,const struct p111_layout *b){
    if(a==b)return true;
    if(!a||!b||a->n!=b->n)return false;
    for(uint32_t i=0;i<a->n;i++)if(a->b[i].binding!=b->b[i].binding||a->b[i].count!=b->b[i].count||a->b[i].pre!=b->b[i].pre)return false;
    return true;
}
static void p111_pushed_write(struct p111_pushed *p,VkPipelineLayout pl,uint32_t n,const VkWriteDescriptorSet *w){
    uint64_t v;
    if(!p111_get(&p111_playouts,P111_U(pl),&v)){p->any=true;return;}
    const struct p111_layout *l=(const struct p111_layout *)(uintptr_t)v;
    if(!p111_layout_same(p->l,l)){p->n=0;p->any=false;}
    p->l=l;
    if(l)for(uint32_t k=0;k<n;k++,w++){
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
static void p111_set_unknown(VkDescriptorSet s){struct p111_set *r=p111_set_of(s);if(r){pthread_mutex_lock(&r->mu);if(r->l)r->any=true;pthread_mutex_unlock(&r->mu);}}

/* ---------- Command buffers ---------- */
struct p111_rp { bool again;VkRenderPass load; };       /* load: the same pass with every loadOp LOAD (made at its first use) */
struct p111_cb {
    VkImage owed[P111_OWED],ended[P111_ATT];uint32_t nowed,nended;bool owed_any,ended_any,wide;   /* wide: this command buffer keeps the host's barriers */
    bool in,known,asked;uint32_t queries;bool cond,hinted;                                        /* in a pass; its targets are known; a barrier was needed */
    VkDescriptorSet set;VkPipeline pipe;uint32_t flags;bool pushed,sure,late;struct p111_pushed push;   /* sure: the bound state needs nothing owed */
    uint32_t natt,kind;VkImage att[P111_ATT];uint64_t key;                                        /* kind 1 a render pass, 2 dynamic rendering, 0 not to be begun again */
    VkRenderPassBeginInfo rb;VkRenderPassAttachmentBeginInfo ab;VkImageView views[P111_ATT];VkSubpassContents sc;VkRenderPass rp;
    VkRenderingInfo ri;VkRenderingAttachmentInfo ra[P111_ATT];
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

static void p111_say(void){
    static _Atomic uint64_t next;struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);
    const uint64_t now=(uint64_t)t.tv_sec;uint64_t was=atomic_load_explicit(&next,memory_order_relaxed);
    if(now<was||!atomic_compare_exchange_strong(&next,&was,now+(was?30:5)))return;
    P111_LOG("P111 passes whose pixels the next pass's geometry no longer waits for: %llu; full barriers left: %llu at the end of a command buffer, %llu before a pass that reads "
        "what was drawn in its geometry, %llu in the middle of one (late: %llu)%s",(unsigned long long)atomic_load(&p111_narrowed),(unsigned long long)atomic_load(&p111_ended),
        (unsigned long long)atomic_load(&p111_first),(unsigned long long)atomic_load(&p111_again),(unsigned long long)atomic_load(&p111_late),atomic_load(&p111_off)?"; now off":"");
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
static VKAPI_ATTR void VKAPI_CALL p111_bar(VkCommandBuffer cb,VkPipelineStageFlags src,VkPipelineStageFlags dst,VkDependencyFlags dep,uint32_t nm,const VkMemoryBarrier *m,
        uint32_t nb,const VkBufferMemoryBarrier *b,uint32_t ni,const VkImageMemoryBarrier *im){
    struct p111_cb *r=p111_of(cb);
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
    r->att[r->natt++]=(VkImage)i;r->key=(r->key^i)*1099511628211ull;
}
static void p111_enter(VkCommandBuffer cb,struct p111_cb *r,const VkRect2D *area){
    r->key=(r->key^((uint64_t)area->extent.width<<32|area->extent.height))*1099511628211ull;if(!r->key)r->key=1;
    r->in=true;r->asked=r->late=false;r->hinted=false;r->queries=0;r->cond=false;r->sure=false;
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
    r->in=false;
}
static VKAPI_ATTR void VKAPI_CALL p111_begin_rp(VkCommandBuffer cb,const VkRenderPassBeginInfo *i,VkSubpassContents sc){
    struct p111_cb *r=p111_of(cb);
    if(r){
        const VkRenderPassAttachmentBeginInfo *ab=NULL;uint32_t others=0;
        for(const VkBaseInStructure *p=i->pNext;p;p=p->pNext)if(p->sType==VK_STRUCTURE_TYPE_RENDER_PASS_ATTACHMENT_BEGIN_INFO)ab=(const void *)p;else others++;
        r->natt=0;r->kind=0;r->key=1469598103934665603ull;r->known=ab!=NULL;
        if(ab)for(uint32_t k=0;k<ab->attachmentCount;k++)p111_target(r,ab->pAttachments[k]);
        if(r->known&&!others&&ab->attachmentCount<=P111_ATT&&sc==VK_SUBPASS_CONTENTS_INLINE){
            r->kind=1;r->rb=*i;r->ab=*ab;memcpy(r->views,ab->pAttachments,ab->attachmentCount*sizeof *r->views);
            r->ab.pNext=NULL;r->rp=i->renderPass;r->sc=sc;
        }
        p111_enter(cb,r,&i->renderArea);
    }
    atomic_load_explicit(&p111_n_brp,memory_order_relaxed)(cb,i,sc);
}
static VKAPI_ATTR void VKAPI_CALL p111_begin(VkCommandBuffer cb,const VkRenderingInfo *i){
    struct p111_cb *r=p111_of(cb);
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
        p111_enter(cb,r,&i->renderArea);
    }
    atomic_load_explicit(&p111_n_br,memory_order_relaxed)(cb,i);
}
static VKAPI_ATTR void VKAPI_CALL p111_end_rp(VkCommandBuffer cb){
    struct p111_cb *r=p111_of(cb);if(r&&r->in)p111_leave(r);
    atomic_load_explicit(&p111_n_erp,memory_order_relaxed)(cb);
}
static VKAPI_ATTR void VKAPI_CALL p111_end(VkCommandBuffer cb){
    struct p111_cb *r=p111_of(cb);if(r&&r->in)p111_leave(r);
    atomic_load_explicit(&p111_n_er,memory_order_relaxed)(cb);
}
/* Does the draw about to be recorded read, before the rasterizer, something that is owed? */
static bool p111_reads(struct p111_cb *r){
    if(r->flags||r->owed_any||atomic_load_explicit(&p111_off,memory_order_relaxed))return true;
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
static VkRenderPass p111_load_pass(VkRenderPass rp){
    uint64_t v;if(!p111_get(&p111_passes,P111_U(rp),&v)||!v)return VK_NULL_HANDLE;
    const struct p111_rp *p=(const struct p111_rp *)(uintptr_t)v;return p->again?p->load:VK_NULL_HANDLE;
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
static void p111_draw(VkCommandBuffer cb){                             /* in front of every draw */
    struct p111_cb *r=p111_of(cb);
    if(!r||r->sure||r->late||!p111_owes(r))return;
    if(p111_reads(r))p111_need(cb,r);
    r->sure=true;
}
static void p111_feedback(VkCommandBuffer cb){                         /* transform feedback writes memory before the rasterizer */
    struct p111_cb *r=p111_of(cb);if(!r)return;
    if(p111_owes(r)){if(r->in)p111_need(cb,r);else p111_full(cb,r);}
    r->wide=true;
}
static void p111_strange(VkCommandBuffer cb){                          /* a command whose needs are not known: as the host records it from here on */
    p111_feedback(cb);
}
static _Atomic(PFN_vkCmdBindDescriptorSets) p111_n_sets;static _Atomic(PFN_vkCmdBindPipeline) p111_n_pipe;static _Atomic(PFN_vkCmdBeginQuery) p111_n_bq;
static _Atomic(PFN_vkCmdEndQuery) p111_n_eq;static _Atomic(PFN_vkCmdDraw) p111_n_draw;static _Atomic(PFN_vkCmdDrawIndexed) p111_n_drawi;
static VKAPI_ATTR void VKAPI_CALL p111_bind_sets(VkCommandBuffer cb,VkPipelineBindPoint bp,VkPipelineLayout l,uint32_t first,uint32_t n,const VkDescriptorSet *s,uint32_t nd,const uint32_t *o){
    if(bp==VK_PIPELINE_BIND_POINT_GRAPHICS&&!first&&n){struct p111_cb *r=p111_of(cb);if(r){r->set=s[0];r->pushed=false;r->push.l=NULL;r->push.n=0;r->push.any=false;r->sure=false;}}   /* the sets past 0: p111_module, P111_POOL */
    atomic_load_explicit(&p111_n_sets,memory_order_relaxed)(cb,bp,l,first,n,s,nd,o);
}
static VKAPI_ATTR void VKAPI_CALL p111_bind_pipe(VkCommandBuffer cb,VkPipelineBindPoint bp,VkPipeline p){
    if(bp==VK_PIPELINE_BIND_POINT_GRAPHICS){struct p111_cb *r=p111_of(cb);
        if(r&&r->pipe!=p){uint64_t v;r->pipe=p;r->flags=p111_get(&p111_pipes,P111_U(p),&v)?(uint32_t)v:P111_ANY;r->sure=false;}}
    atomic_load_explicit(&p111_n_pipe,memory_order_relaxed)(cb,bp,p);
}
static VKAPI_ATTR void VKAPI_CALL p111_begin_query(VkCommandBuffer cb,VkQueryPool q,uint32_t i,VkQueryControlFlags f){
    struct p111_cb *r=p111_of(cb);if(r&&r->in)r->queries++;
    atomic_load_explicit(&p111_n_bq,memory_order_relaxed)(cb,q,i,f);
}
static VKAPI_ATTR void VKAPI_CALL p111_end_query(VkCommandBuffer cb,VkQueryPool q,uint32_t i){
    struct p111_cb *r=p111_of(cb);if(r&&r->in&&r->queries)r->queries--;
    atomic_load_explicit(&p111_n_eq,memory_order_relaxed)(cb,q,i);
}
static void p111_push(VkCommandBuffer cb){struct p111_cb *r=p111_of(cb);if(r){r->pushed=r->push.any=true;r->sure=false;}}   /* (the ways to push that are not looked into) */
static _Atomic(PFN_vkCmdPushDescriptorSetKHR) p111_n_push,p111_n_pushk;
static void p111_pushes(VkCommandBuffer cb,VkPipelineBindPoint bp,VkPipelineLayout l,uint32_t set,uint32_t n,const VkWriteDescriptorSet *w){
    if(bp!=VK_PIPELINE_BIND_POINT_GRAPHICS||set)return;                /* (past set 0: p111_module, P111_POOL) */
    struct p111_cb *r=p111_of(cb);if(r){p111_pushed_write(&r->push,l,n,w);r->pushed=true;r->set=VK_NULL_HANDLE;r->sure=false;}
}
static VKAPI_ATTR void VKAPI_CALL p111_cmd_push(VkCommandBuffer cb,VkPipelineBindPoint bp,VkPipelineLayout l,uint32_t set,uint32_t n,const VkWriteDescriptorSet *w){
    p111_pushes(cb,bp,l,set,n,w);atomic_load_explicit(&p111_n_push,memory_order_relaxed)(cb,bp,l,set,n,w);}
static VKAPI_ATTR void VKAPI_CALL p111_cmd_pushk(VkCommandBuffer cb,VkPipelineBindPoint bp,VkPipelineLayout l,uint32_t set,uint32_t n,const VkWriteDescriptorSet *w){
    p111_pushes(cb,bp,l,set,n,w);atomic_load_explicit(&p111_n_pushk,memory_order_relaxed)(cb,bp,l,set,n,w);}
static void p111_objects(VkCommandBuffer cb){struct p111_cb *r=p111_of(cb);if(r){r->flags=P111_ANY;r->pipe=VK_NULL_HANDLE;r->sure=false;}}
static void p111_cond(VkCommandBuffer cb){struct p111_cb *r=p111_of(cb);if(r)r->cond=true;}
static void p111_cond_end(VkCommandBuffer cb){struct p111_cb *r=p111_of(cb);if(r)r->cond=false;}
static VKAPI_ATTR void VKAPI_CALL p111_cmd_draw(VkCommandBuffer cb,uint32_t a,uint32_t b,uint32_t c,uint32_t d){p111_draw(cb);atomic_load_explicit(&p111_n_draw,memory_order_relaxed)(cb,a,b,c,d);}
static VKAPI_ATTR void VKAPI_CALL p111_cmd_drawi(VkCommandBuffer cb,uint32_t a,uint32_t b,uint32_t c,int32_t d,uint32_t e){p111_draw(cb);atomic_load_explicit(&p111_n_drawi,memory_order_relaxed)(cb,a,b,c,d,e);}

static _Atomic(PFN_vkBeginCommandBuffer) p111_n_bcb;static _Atomic(PFN_vkEndCommandBuffer) p111_n_ecb;
static VKAPI_ATTR VkResult VKAPI_CALL p111_begin_cb(VkCommandBuffer cb,const VkCommandBufferBeginInfo *i){
    uint64_t v=0;struct p111_cb *r;
    if(p111_get(&p111_cbs,P111_U((uintptr_t)cb),&v)&&v)r=(struct p111_cb *)(uintptr_t)v;
    else if((r=calloc(1,sizeof *r)))p111_put(&p111_cbs,P111_U((uintptr_t)cb),(uint64_t)(uintptr_t)r);
    if(r){memset(r,0,offsetof(struct p111_cb,rb));r->wide=i&&(i->flags&VK_COMMAND_BUFFER_USAGE_RENDER_PASS_CONTINUE_BIT);}
    return atomic_load_explicit(&p111_n_bcb,memory_order_relaxed)(cb,i);
}
static VKAPI_ATTR VkResult VKAPI_CALL p111_end_cb(VkCommandBuffer cb){
    struct p111_cb *r=p111_of(cb);
    if(r&&!r->in&&p111_owes(r)){p111_count(&p111_ended);p111_full(cb,r);p111_say();}
    return atomic_load_explicit(&p111_n_ecb,memory_order_relaxed)(cb);
}

/* ---------- Objects ---------- */
static _Atomic(PFN_vkCreateImageView) p111_n_civ;static _Atomic(PFN_vkCreateDescriptorSetLayout) p111_n_dsl;static _Atomic(PFN_vkAllocateDescriptorSets) p111_n_ads;
static _Atomic(PFN_vkUpdateDescriptorSets) p111_n_uds;static _Atomic(PFN_vkUpdateDescriptorSetWithTemplate) p111_n_udt;static _Atomic(PFN_vkCreateShaderModule) p111_n_csm;
static _Atomic(PFN_vkCreateGraphicsPipelines) p111_n_cgp;static _Atomic(PFN_vkDestroyRenderPass) p111_n_drp;
static VKAPI_ATTR VkResult VKAPI_CALL p111_create_view(VkDevice d,const VkImageViewCreateInfo *i,const VkAllocationCallbacks *a,VkImageView *o){
    VkResult r=atomic_load(&p111_n_civ)(d,i,a,o);if(!r)p111_put(&p111_views,P111_U(*o),P111_U(i->image));return r;}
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
    VkDescriptorSet last=VK_NULL_HANDLE;struct p111_set *r=NULL;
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
    if(ok){VkRenderPassCreateInfo c=*i;c.pAttachments=at;p->again=!next(d,&c,NULL,&p->load);}
    if(p)p111_put(&p111_passes,P111_U(*o),(uint64_t)(uintptr_t)p);
    return r;
}
static VKAPI_ATTR void VKAPI_CALL p111_destroy_rp(VkDevice d,VkRenderPass rp,const VkAllocationCallbacks *a){
    uint64_t v;if(rp&&p111_get(&p111_passes,P111_U(rp),&v)&&v){struct p111_rp *p=(struct p111_rp *)(uintptr_t)v;p111_put(&p111_passes,P111_U(rp),0);
        if(p->again)atomic_load(&p111_n_drp)(d,p->load,NULL);free(p);}
    atomic_load(&p111_n_drp)(d,rp,a);
}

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
    return next;
}
