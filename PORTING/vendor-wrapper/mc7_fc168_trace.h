/* SPDX-License-Identifier: GPL-3.0-or-later
 * FC168: bounded diagnosis of the float exposure pipeline. This never changes
 * shaders, image formats, viewports, load/store operations or submissions.
 * The retained SPIR-V is the module used by the pipeline construction hook.
 */
#pragma once
static pthread_mutex_t fc168_trace_mu=PTHREAD_MUTEX_INITIALIZER;
static size_t fc168_trace_bytes;
static unsigned fc168_trace_files;
static atomic_uint fc168_trace_notes,fc168_trace_rps;
static void fc168_trace_module(uint64_t h,const uint32_t *w,size_t bytes){
    if(!h||!w||bytes<20||bytes%4||bytes>(1u<<20))return;
    pthread_mutex_lock(&fc168_trace_mu);
    if(fc168_trace_files>=128||bytes>8u*1024u*1024u-fc168_trace_bytes)goto done;
    const char *dir=MC7_IO_DIR "/fc168";
    if(mkdir(MC7_IO_DIR,0775)&&errno!=EEXIST)goto done;
    if(mkdir(dir,0775)&&errno!=EEXIST)goto done;
    int d=open(dir,O_RDONLY|O_DIRECTORY|O_CLOEXEC|O_NOFOLLOW);
    if(d<0)goto done;
    char name[64];
    snprintf(name,sizeof name,"%016llx-%016llx.spv",
        (unsigned long long)h,(unsigned long long)mc7_spv_hash(w,bytes));
    int fd=openat(d,name,O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC|O_NOFOLLOW,0644);
    if(fd>=0){
        const unsigned char *p=(const unsigned char *)w;
        size_t n=0;
        while(n<bytes){
            ssize_t k=write(fd,p+n,bytes-n);
            if(k<0&&errno==EINTR)continue;
            if(k<=0)break;
            n+=(size_t)k;
        }
        close(fd);
        if(n==bytes){fc168_trace_files++;fc168_trace_bytes+=n;}
        else unlinkat(d,name,0);
    }
    close(d);
done:
    pthread_mutex_unlock(&fc168_trace_mu);
}
static void fc168_trace_pipeline(const VkGraphicsPipelineCreateInfo *ci,int kinds,
                                 bool hold,bool twin,bool inf){
    if(!p1_title("/0100C49025D3E000")||!ci||!kinds)return;
    unsigned ix=atomic_fetch_add_explicit(&fc168_trace_notes,1,memory_order_relaxed);
    if(ix>=128)return;
    uint64_t h=0;VkShaderModule mod=VK_NULL_HANDLE;
    for(uint32_t k=0;k<ci->stageCount;k++)if(ci->pStages[k].stage==VK_SHADER_STAGE_FRAGMENT_BIT){
        mod=ci->pStages[k].module;h=mc7_mod_hash(mod);break;
    }
    const VkPipelineColorBlendStateCreateInfo *b=ci->pColorBlendState;
    const unsigned count=b?b->attachmentCount:0;
    const VkPipelineDepthStencilStateCreateInfo *ds=ci->pDepthStencilState;
    LOGI("FC168 pipeline n=%u fs=%016llx rp=%p sub=%u kinds=%d hold=%u twin=%u inf=%u colors=%u depth=%u write=%u",
        ix,(unsigned long long)h,(void *)ci->renderPass,ci->subpass,kinds,
        (unsigned)hold,(unsigned)twin,(unsigned)inf,count,
        ds?(unsigned)ds->depthTestEnable:0,ds?(unsigned)ds->depthWriteEnable:0);
    if(b&&b->pAttachments)for(unsigned i=0;i<count&&i<8;i++)
        LOGI("FC168 pipeline n=%u color=%u writeMask=0x%x blend=%u",ix,i,
            (unsigned)b->pAttachments[i].colorWriteMask,(unsigned)b->pAttachments[i].blendEnable);
    for(const VkBaseInStructure *p=(const VkBaseInStructure *)ci->pNext;p;p=p->pNext)
        if(p->sType==VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO){
            const VkPipelineRenderingCreateInfo *r=(const VkPipelineRenderingCreateInfo *)p;
            if(r->pColorAttachmentFormats)for(uint32_t i=0;i<r->colorAttachmentCount&&i<8;i++)
                LOGI("FC168 pipeline n=%u dynamic color=%u format=%u",ix,i,(unsigned)r->pColorAttachmentFormats[i]);
        }
    if(h&&(hold||twin)){
        size_t bytes=0;uint32_t *w=mc7_nr_words(mod,&bytes);
        if(w){fc168_trace_module(h,w,bytes);free(w);}
    }
}
static void fc168_trace_rp_color(VkRenderPass rp,unsigned sub,unsigned c,VkFormat format,
    VkAttachmentLoadOp load,VkAttachmentStoreOp store){
    if(!p1_title("/0100C49025D3E000")||!mc7_nr_f32(&format,1))return;
    unsigned ix=atomic_fetch_add_explicit(&fc168_trace_rps,1,memory_order_relaxed);
    if(ix<128)LOGI("FC168 renderpass rp=%p sub=%u color=%u format=%u load=%u store=%u",
        (void *)rp,sub,c,(unsigned)format,(unsigned)load,(unsigned)store);
}
#define FC168_RP_FN(SUFFIX,TYPE) \
static void fc168_trace_rp##SUFFIX(VkRenderPass rp,const TYPE *ci){ \
    if(!ci||!ci->pSubpasses||!ci->pAttachments||!p1_title("/0100C49025D3E000"))return; \
    for(uint32_t s=0;s<ci->subpassCount&&s<8;s++){ \
        if(!ci->pSubpasses[s].pColorAttachments)continue; \
        for(uint32_t c=0;c<ci->pSubpasses[s].colorAttachmentCount&&c<8;c++){ \
            uint32_t a=ci->pSubpasses[s].pColorAttachments[c].attachment; \
            if(a>=ci->attachmentCount)continue; \
            fc168_trace_rp_color(rp,s,c,ci->pAttachments[a].format,ci->pAttachments[a].loadOp,ci->pAttachments[a].storeOp); \
        } \
    } \
}
FC168_RP_FN(1,VkRenderPassCreateInfo)
FC168_RP_FN(2,VkRenderPassCreateInfo2)
#undef FC168_RP_FN
static atomic_uint fc168_trace_area_count;
static void fc168_trace_area(VkCommandBuffer cb,VkRenderPass rp,VkRect2D area){
    if(!area.extent.width||area.extent.width>256||area.extent.height!=1)return;
    unsigned n=atomic_fetch_add_explicit(&fc168_trace_area_count,1,memory_order_relaxed);
    if(n<64)LOGI("FC168 actual exposure area n=%u cb=%p rp=%p x=%d y=%d w=%u h=%u",
        n,(void *)cb,(void *)rp,area.offset.x,area.offset.y,area.extent.width,area.extent.height);
}
