/* SPDX-License-Identifier: GPL-3.0-or-later
 * MC7 152, Hogwarts on stock b208. Append a private descriptor set to a
 * compatible pipeline layout. The guest sees its original pipeline, set
 * layouts, texel views and descriptor updates. Every miss takes the old path.
 * Metadata is bounded, owned by one selected device and never accessed
 * after device teardown. Vulkan calls are made outside the map lock.
 */
#pragma once
#include "mc7_grid_spv.h"
extern int mc7_spv_validate(const uint32_t *,size_t,char *,size_t);
enum { GRID_N=1024,GRID_S=64,GRID_PL=128 };
struct grid_buffer {VkBuffer buf;VkDeviceSize size;};
struct grid_view {VkBufferView view;VkDescriptorBufferInfo info;uint64_t gen;};
struct grid_set {VkDescriptorSet set;VkBufferView view;uint64_t gen;uint32_t binding;};
struct grid_dsl {VkDescriptorSetLayout dsl;uint32_t mask;};
struct grid_pl {VkPipelineLayout src,alt;uint32_t extra,mask;};
struct grid_mod {VkShaderModule src;struct grid_code code;};
struct grid_pipe {VkPipeline src,alt;struct grid_pl pl;uint32_t binding;};
static struct {
    VkDescriptorSetLayout extra;
    VkDeviceSize alignment;
    uint64_t generation;
    struct grid_buffer buffers[GRID_N];
    struct grid_view views[GRID_N];
    struct grid_set sets[GRID_N];
    struct grid_dsl layouts[GRID_N];
    struct grid_pl pl[GRID_PL];
    struct grid_mod shaders[GRID_S];
    struct grid_pipe pipes[GRID_S];
} grid;
static pthread_mutex_t grid_mu=PTHREAD_MUTEX_INITIALIZER;
static _Atomic(VkDevice) grid_device;
static atomic_uint grid_live;
static bool grid_enabled(VkDevice d){return d&&d==atomic_load(&grid_device);}
static unsigned grid_idx(uint64_t x){
    x^=x>>33;x*=UINT64_C(0xff51afd7ed558ccd);return (unsigned)(x>>54);
}
#define GRID_IDX(x) grid_idx((uint64_t)(uintptr_t)(x))
#define GRID_FN(f) ((PFN_##f)r56_cached_proc(dev,#f))
static void grid_start(VkDevice dev,const VkPhysicalDeviceProperties *hp){
    const char *push=getenv("DM_VK_PUSH_DESC"),*ta=getenv("MC7_TBUF_ATOMIC");
    const char *mpg=getenv("DM_VK_MALI_TBUF_ATOMIC_SSBO");
    if(!dev||!push||strcmp(push,"0")||(ta&&!strcmp(ta,"0"))||(mpg&&*mpg=='0')||
       hp->vendorID!=0x13b5u||!strstr(hp->deviceName,"G720")||
       hp->limits.maxStorageBufferRange<MC7_GRID_BYTES||hp->limits.maxBoundDescriptorSets<4||
       !hp->limits.minStorageBufferOffsetAlignment||atomic_load(&grid_device))return;
    PFN_vkCreateDescriptorSetLayout create=GRID_FN(vkCreateDescriptorSetLayout);
    PFN_vkDestroyDescriptorSetLayout drop=GRID_FN(vkDestroyDescriptorSetLayout);
    if(!create||!drop||!GRID_FN(vkDestroyPipelineLayout)||!GRID_FN(vkDestroyPipeline)||
       !GRID_FN(vkDestroyShaderModule)||!GRID_FN(vkDestroyDescriptorPool))return;
    VkDescriptorSetLayoutBinding b={.descriptorCount=1,.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
        .stageFlags=VK_SHADER_STAGE_COMPUTE_BIT};
    VkDescriptorSetLayoutCreateInfo ci={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
        .bindingCount=1,.pBindings=&b};
    VkDescriptorSetLayout layout=VK_NULL_HANDLE;
    if(create(dev,&ci,NULL,&layout)!=VK_SUCCESS)return;
    pthread_mutex_lock(&grid_mu);
    if(!atomic_load(&grid_device)){
        grid.alignment=hp->limits.minStorageBufferOffsetAlignment;
        grid.extra=layout;layout=VK_NULL_HANDLE;
        atomic_store(&grid_device,dev);
    }
    pthread_mutex_unlock(&grid_mu);
    if(layout)drop(dev,layout,NULL);
    else LOGI("MC7 152 grid SSBO guard ready");
}
static void grid_stop(VkDevice dev){
    if(!grid_enabled(dev))return;
    /* Vulkan host synchronization excludes all users of dev here. */
    for(unsigned i=0;i<GRID_S;i++){
        free(grid.shaders[i].code.w);
        if(grid.pipes[i].alt)GRID_FN(vkDestroyPipeline)(dev,grid.pipes[i].alt,NULL);
    }
    for(unsigned i=0;i<GRID_PL;i++)if(grid.pl[i].alt)
        GRID_FN(vkDestroyPipelineLayout)(dev,grid.pl[i].alt,NULL);
    GRID_FN(vkDestroyDescriptorSetLayout)(dev,grid.extra,NULL);
    pthread_mutex_lock(&grid_mu);
    memset(&grid,0,sizeof grid);atomic_store(&grid_live,0);atomic_store(&grid_device,VK_NULL_HANDLE);
    pthread_mutex_unlock(&grid_mu);
}
static void grid_buffer_note(VkDevice dev,VkBuffer b,const VkBufferCreateInfo *ci){
    if(!grid_enabled(dev)||!b)return;
    const VkBufferUsageFlags mask=VK_BUFFER_USAGE_STORAGE_BUFFER_BIT|VK_BUFFER_USAGE_STORAGE_TEXEL_BUFFER_BIT;
    pthread_mutex_lock(&grid_mu);
    struct grid_buffer *p=grid.buffers+GRID_IDX(b);
    if(p->buf==b)p->buf=VK_NULL_HANDLE;
    if(ci&&ci->size>=MC7_GRID_BYTES&&(ci->usage&mask)==mask)*p=(struct grid_buffer){b,ci->size};
    pthread_mutex_unlock(&grid_mu);
}
static void grid_view_note(VkDevice dev,VkBufferView v,const VkBufferViewCreateInfo *ci){
    if(!grid_enabled(dev)||!v)return;
    pthread_mutex_lock(&grid_mu);
    struct grid_view *p=grid.views+GRID_IDX(v);
    if(p->view==v)p->view=VK_NULL_HANDLE;
    if(ci&&ci->format==VK_FORMAT_R32_UINT&&ci->range==MC7_GRID_BYTES){
        struct grid_buffer b=grid.buffers[GRID_IDX(ci->buffer)];
        if(b.buf==ci->buffer&&grid_range(b.size,ci->offset,ci->range,grid.alignment))
            *p=(struct grid_view){v,{b.buf,ci->offset,ci->range},++grid.generation};
    }
    pthread_mutex_unlock(&grid_mu);
}
static void grid_invalidate(VkDescriptorSet s){
    struct grid_set *p=grid.sets+GRID_IDX(s);
    if(p->set==s)p->set=VK_NULL_HANDLE;
}
static void grid_writes(VkDevice dev,uint32_t n,const VkWriteDescriptorSet *w,uint32_t m,const VkCopyDescriptorSet *c){
    if(!grid_enabled(dev))return;
    bool locked=false;
    for(unsigned i=0;i<n;i++){
        if(w[i].descriptorType!=VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER)continue;
        VkDescriptorSet s=w[i].dstSet;
        if(!locked){pthread_mutex_lock(&grid_mu);locked=true;}
        struct grid_set *p=grid.sets+GRID_IDX(s);
        if(w[i].descriptorCount!=1||w[i].dstArrayElement||!w[i].pTexelBufferView||w[i].pNext)grid_invalidate(s);
        else if(grid_binding(w[i].dstBinding)){
            if(p->set==s&&p->binding==w[i].dstBinding)grid_invalidate(s);
            VkBufferView v=*w[i].pTexelBufferView;
            struct grid_view t=grid.views[GRID_IDX(v)];
            if(v&&t.view==v)*p=(struct grid_set){s,v,t.gen,w[i].dstBinding};
        }
    }
    if(m){
        if(!locked){pthread_mutex_lock(&grid_mu);locked=true;}
        for(unsigned i=0;i<m;i++)grid_invalidate(c[i].dstSet);
    }
    if(locked)pthread_mutex_unlock(&grid_mu);
}
static void grid_layout(VkDevice dev,VkDescriptorSetLayout l,const VkDescriptorSetLayoutCreateInfo *ci){
    if(!grid_enabled(dev)||!l)return;
    uint32_t mask=0;
    if(ci&&!ci->flags&&!ci->pNext)for(unsigned i=0;i<ci->bindingCount;i++){
        const VkDescriptorSetLayoutBinding *b=ci->pBindings+i;
        if(b->descriptorType==VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER&&grid_binding(b->binding)&&
           b->descriptorCount==1&&b->stageFlags==VK_SHADER_STAGE_COMPUTE_BIT)mask|=1u<<b->binding;
    }
    pthread_mutex_lock(&grid_mu);
    struct grid_dsl *p=grid.layouts+GRID_IDX(l);
    if(p->dsl==l||mask)*p=(struct grid_dsl){l,mask};
    pthread_mutex_unlock(&grid_mu);
}
static void grid_layout_pair(VkDevice dev,VkPipelineLayout l,const VkPipelineLayoutCreateInfo *ci){
    if(!grid_enabled(dev)||!l)return;
    pthread_mutex_lock(&grid_mu);
    if(!ci){
        /* Alternate layouts can still be in use by recorded commands. */
        for(unsigned i=0;i<GRID_PL;i++)if(grid.pl[i].src==l)grid.pl[i].src=VK_NULL_HANDLE;
        pthread_mutex_unlock(&grid_mu);return;
    }
    uint32_t n=ci->setLayoutCount;
    if(!n||n>3||ci->flags||ci->pNext){pthread_mutex_unlock(&grid_mu);return;}
    struct grid_dsl d=grid.layouts[GRID_IDX(ci->pSetLayouts[0])];
    pthread_mutex_unlock(&grid_mu);
    if(!d.mask||d.dsl!=ci->pSetLayouts[0])return;
    VkPipelineLayoutCreateInfo info=*ci;
    VkDescriptorSetLayout a[4];
    memcpy(a,ci->pSetLayouts,n*sizeof(*a));a[n]=grid.extra;
    info.setLayoutCount=n+1;info.pSetLayouts=a;
    VkPipelineLayout alt=VK_NULL_HANDLE;
    if(GRID_FN(vkCreatePipelineLayout)(dev,&info,NULL,&alt)!=VK_SUCCESS)return;
    pthread_mutex_lock(&grid_mu);
    for(unsigned i=0;i<GRID_PL;i++)if(!grid.pl[i].alt){
        grid.pl[i]=(struct grid_pl){l,alt,n,d.mask};alt=VK_NULL_HANDLE;break;
    }
    pthread_mutex_unlock(&grid_mu);
    if(alt)GRID_FN(vkDestroyPipelineLayout)(dev,alt,NULL);
}
static void grid_module(VkDevice dev,VkShaderModule m,const VkShaderModuleCreateInfo *ci){
    if(!grid_enabled(dev)||!m)return;
    struct grid_code code={0};
    if(ci&&(!ci->pCode||ci->codeSize%4||!grid_lower(ci->pCode,ci->codeSize/4,&code)))return;
    pthread_mutex_lock(&grid_mu);
    for(unsigned i=0;i<GRID_S;i++){
        struct grid_mod *p=grid.shaders+i;
        if(ci&&!p->src){*p=(struct grid_mod){m,code};code.w=NULL;break;}
        if(!ci&&p->src==m){code=p->code;*p=(struct grid_mod){0};break;}
    }
    pthread_mutex_unlock(&grid_mu);
    free(code.w);
}
static void grid_variant(VkDevice dev,VkPipelineCache cache,const VkComputePipelineCreateInfo *ci,VkPipeline src){
    if(!src||!ci||ci->pNext||ci->stage.stage!=VK_SHADER_STAGE_COMPUTE_BIT||
       (ci->flags&~(VkPipelineCreateFlags)VK_PIPELINE_CREATE_FAIL_ON_PIPELINE_COMPILE_REQUIRED_BIT))return;
    struct grid_pl pl={0};struct grid_code code={0};
    pthread_mutex_lock(&grid_mu);
    for(unsigned i=0;i<GRID_S;i++)if(grid.shaders[i].src==ci->stage.module){code=grid.shaders[i].code;break;}
    if(code.w)for(unsigned i=0;i<GRID_PL;i++)if(grid.pl[i].src==ci->layout){pl=grid.pl[i];break;}
    pthread_mutex_unlock(&grid_mu);
    if(!pl.alt||!(pl.mask&(1u<<code.binding)))return;
    /* The source module and the layout must remain live throughout this
     * host call. Keep a local copy for concurrent specialization. */
    uint32_t *words=malloc(code.n*4);if(!words)return;
    memcpy(words,code.w,code.n*4);words[code.set_word]=pl.extra;
    char error[256]={0};
    if(mc7_spv_validate(words,code.n,error,sizeof error)!=1){
        LOGI("MC7 152 grid rejected binding=%u: %.200s",code.binding,error);free(words);return;
    }
    VkShaderModuleCreateInfo sm={.sType=VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,.codeSize=code.n*4,.pCode=words};
    VkShaderModule tmp=VK_NULL_HANDLE;
    PFN_vkCreateShaderModule make=GRID_FN(vkCreateShaderModule);
    PFN_vkCreateComputePipelines run=GRID_FN(vkCreateComputePipelines);
    if(!run||!make||make(dev,&sm,NULL,&tmp)!=VK_SUCCESS){free(words);return;}
    free(words);
    VkComputePipelineCreateInfo info=*ci;info.stage.module=tmp;info.layout=pl.alt;
    VkPipeline alt=VK_NULL_HANDLE;
    VkResult r=run(dev,cache,1,&info,NULL,&alt);
    GRID_FN(vkDestroyShaderModule)(dev,tmp,NULL);
    if(r!=VK_SUCCESS||!alt)return;
    pthread_mutex_lock(&grid_mu);
    for(unsigned i=0;i<GRID_S;i++)if(!grid.pipes[i].src){
        grid.pipes[i]=(struct grid_pipe){src,alt,pl,code.binding};alt=VK_NULL_HANDLE;
        atomic_fetch_add(&grid_live,1);break;
    }
    pthread_mutex_unlock(&grid_mu);
    if(alt)GRID_FN(vkDestroyPipeline)(dev,alt,NULL);
    else LOGI("MC7 152 grid SSBO pipeline ready binding=%u set=%u",code.binding,pl.extra);
}
static void grid_forget_pipe(VkDevice dev,VkPipeline src){
    if(!src||!grid_enabled(dev)||!atomic_load(&grid_live))return;
    VkPipeline alt=VK_NULL_HANDLE;
    pthread_mutex_lock(&grid_mu);
    for(unsigned i=0;i<GRID_S;i++)if(grid.pipes[i].src==src){
        alt=grid.pipes[i].alt;grid.pipes[i]=(struct grid_pipe){0};
        atomic_fetch_sub(&grid_live,1);break;
    }
    pthread_mutex_unlock(&grid_mu);
    if(alt)GRID_FN(vkDestroyPipeline)(dev,alt,NULL);
}
