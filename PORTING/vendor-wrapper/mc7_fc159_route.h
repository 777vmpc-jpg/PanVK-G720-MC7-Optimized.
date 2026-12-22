/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
/* FC 655360 exposure shared by Core 24ce and official b208.
 * The Core-only screen trace stores hashes of
 * projected vertex programs. No guest buffer reads or shader dumps. */
struct fc159_program { VkPipeline pipe; uint64_t vs,fs; };
static struct fc159_program fc159_programs[4096];
static atomic_uint fc159_pass_count,fc159_load_count,fc159_swaps,fc159_views;
static void fc159_note_pipeline(const VkGraphicsPipelineCreateInfo *p,VkPipeline pipe){
    if(!pipe||!p||!p->pStages||p->stageCount!=2)return;
    VkShaderModule vs=VK_NULL_HANDLE,fs=VK_NULL_HANDLE;
    for(unsigned i=0;i<2;i++){
        if(p->pStages[i].stage==VK_SHADER_STAGE_VERTEX_BIT)vs=p->pStages[i].module;
        if(p->pStages[i].stage==VK_SHADER_STAGE_FRAGMENT_BIT)fs=p->pStages[i].module;
    }
    if(!vs||!fs||mc7_uw_class(vs)!=1)return;
    struct fc159_program rec={pipe,mc7_mod_hash(vs),mc7_mod_hash(fs)};
    if(!rec.vs)return;
    unsigned k=p68_ptr_hash((uintptr_t)pipe,4095);
    pthread_mutex_lock(&p68_mu);
    fc159_programs[k]=rec;
    pthread_mutex_unlock(&p68_mu);
}
static void fc159_forget_pipeline(VkPipeline pipe){
    unsigned k=p68_ptr_hash((uintptr_t)pipe,4095);
    pthread_mutex_lock(&p68_mu);
    if(fc159_programs[k].pipe==pipe)fc159_programs[k]=(struct fc159_program){0};
    pthread_mutex_unlock(&p68_mu);
}
static void fc159_trace(struct fc159_record *s,VkPipeline pipe){
    if(!s->screen||!pipe||s->probes>=8)return;
    s->probes++;
    const unsigned k=p68_ptr_hash((uintptr_t)pipe,4095);
    pthread_mutex_lock(&p68_mu);
    const struct fc159_program rec=fc159_programs[k];
    pthread_mutex_unlock(&p68_mu);
    if(rec.pipe!=pipe)return;
    s->screen=false;
    unsigned sample=atomic_fetch_add_explicit(&fc159_views,1,memory_order_relaxed)+1;
    if(sample<=6||!(sample%180)){
        LOGI("MC7 159 FC camera candidate=%u extent=%ux%u VS=%016llx FS=%016llx crowd_refresh=%llu exposure=%u/%u switches=%u",
            sample,s->extent.width,s->extent.height,(unsigned long long)rec.vs,
            (unsigned long long)rec.fs,p65_crowd_refreshes(),atomic_load(&fc159_load_count),
            atomic_load(&fc159_pass_count),atomic_load(&fc159_swaps));
    }
}
static VkPipeline fc159_variant(VkPipeline original){
    VkPipeline twin=p68_twin_find(original);
    if(twin){
        unsigned swaps=atomic_fetch_add_explicit(&fc159_swaps,1,memory_order_relaxed)+1;
        if(swaps<=4||!(swaps%1024)){
            if(mc7_fc161())LOGI("MC7 161 FC b208 exposure selected #%u",swaps);
            else LOGI("MC7 159 FC exposure protection selected #%u",swaps);
        }
    }
    return twin;
}
static void fc159_scope(VkCommandBuffer cb,bool exposure,bool screen,VkRect2D area){
    struct bc_cmd *c=bc_find_cmd(cb);
    if(!c)return;
    struct fc159_record *s=&c->fc159;
    if(fc159_area(area)){
        unsigned seen=atomic_fetch_add_explicit(&fc159_pass_count,1,memory_order_relaxed)+1;
        if(exposure)atomic_fetch_add_explicit(&fc159_load_count,1,memory_order_relaxed);
        if(seen<=6||!(seen%1024))LOGI("MC7 159 FC 256x1 passes=%u eligible=%u selected=%u",seen,
            atomic_load(&fc159_load_count),atomic_load(&fc159_swaps));
    }
    s->screen=screen&&!mc7_fc161();s->probes=0;s->extent=area.extent;
    if(!s->exposure&&!exposure)return;
    s->exposure=exposure;
    PFN_vkCmdBindPipeline bind=atomic_load(&p68_n_bind);
    if(!bind||!s->requested)return;
    VkPipeline p=fc159_select(s,exposure?fc159_variant(s->requested):VK_NULL_HANDLE);
    if(p)bind(cb,VK_PIPELINE_BIND_POINT_GRAPHICS,p);
}
static void fc159_classic(VkCommandBuffer cb,const VkRenderPassBeginInfo *bi,bool inline_draw){
    VkRect2D r=bi?bi->renderArea:(VkRect2D){0};
    unsigned target=bi&&inline_draw&&(fc159_area(r)||(!mc7_fc161()&&fc159_screen(r)))?fc159_rp_target(bi->renderPass):0;
    fc159_scope(cb,fc159_area(r)&&(target&FC159_LOAD_STORE),fc159_screen(r)&&(target&FC159_DEPTH),r);
}
static void fc159_dynamic(VkCommandBuffer cb,const VkRenderingInfo *ri){
    VkRect2D r=ri?ri->renderArea:(VkRect2D){0};
    fc159_scope(cb,fc159_dynamic_load(ri),ri&&fc159_screen(r)&&ri->pDepthAttachment&&ri->pDepthAttachment->imageView,r);
}
static VkPipeline fc159_binding(VkCommandBuffer cb,VkPipeline pipe){
    struct bc_cmd *c=bc_find_cmd(cb);
    if(!c)return pipe;
    struct fc159_record *s=&c->fc159;
    fc159_trace(s,pipe);
    s->requested=pipe;
    VkPipeline twin=s->exposure?fc159_variant(pipe):VK_NULL_HANDLE;
    s->bound=twin?twin:pipe;
    return s->bound;
}
