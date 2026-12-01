/* SPDX-License-Identifier: GPL-3.0-or-later
 * R120: NXNative 21d8242068b9 rotated presentation only.
 * The existing overlay uses the same modules, but has blending enabled:
 * never replace that pipeline. No game shader, image format or WSI changes.
 */
#include "mc7_cover_spv.h"

static atomic_uint r120_cover_live;
static pthread_mutex_t r120_cover_mu = PTHREAD_MUTEX_INITIALIZER;
static struct { VkDevice dev; VkShaderModule module; unsigned kind; } r120_cover_modules[32];

/* R122: no Extra Environment setup required. Activate only for the
 * known rotated-copy path; never force stretch before its pipeline works.
 * Keep custom aspect profiles and alternative upscalers under host control. */
static bool r122_cover_already_full(void)
{
    const char *stretch=getenv("DM_VK_STRETCH"), *size=getenv("DM_VK_PICTURE_SIZE");
    return stretch && !strcmp(stretch,"1") &&
           (!size || !strcmp(size,"100") || !strcmp(size,"0"));
}
static bool r120_cover_enabled(void)
{
    const char *host=getenv("DM_BUILD_COMMIT"), *opt=getenv("MC7_PROPORTIONAL_COVER");
    const char *aspect=getenv("DM_VK_PICTURE_ASPECT");
    if(!nx_compat_mode() || !host || strcmp(host,"21d8242068b9") ||
       (opt && !strcmp(opt,"0")) || (aspect && *aspect))return false;
    if(r122_cover_already_full())return true;
    const char *fsr=getenv("DM_VK_FSR"), *crt=getenv("DM_VK_CRT");
    return (!fsr||!strcmp(fsr,"0"))&&(!crt||!strcmp(crt,"0"));
}
static void r122_cover_activate(void)
{
    if(r122_cover_already_full()){
        LOGI("R122 proportional cover active; host already full screen");
        return;
    }
    /* The current frame may have calculated Fit before creating this
     * pipeline; present_one reads these values again on the next frame.
     * Do not touch persistent preferences or game resolution. */
    if(setenv("DM_VK_PICTURE_SIZE","100",1)==0 &&
       setenv("DM_VK_STRETCH","1",1)==0)
        LOGI("R122 automatic proportional cover active; no Extra Environment needed");
    else
        LOGI("R122 automatic cover environment failed; host sizing may remain unchanged");
}

static unsigned r120_cover_kind(const VkShaderModuleCreateInfo *ci)
{
    if (!ci || !ci->pCode || ci->pNext || ci->flags ||
        (ci->codeSize != 314u*4u && ci->codeSize != 119u*4u) ||
        ci->pCode[0] != 0x07230203u) return 0;
    /* Fingerprints of vka_rot_vert/frag in pinned host's vka_present_rot.h.
     * Check all words in addition to length and magic. */
    uint64_t h=UINT64_C(14695981039346656037);
    for (size_t i=0;i<ci->codeSize/4;i++)
        for (unsigned j=0;j<4;j++) {
            h ^= (ci->pCode[i] >> (j*8)) & 255u;
            h *= UINT64_C(1099511628211);
        }
    if (ci->codeSize==314u*4u && h==UINT64_C(0x55695bb221b6cafe)) return 1;
    if (ci->codeSize==119u*4u && h==UINT64_C(0xd15896ae1c2fbb39)) return 2;
    return 0;
}

static void r120_cover_record(VkDevice d,VkShaderModule m,unsigned kind)
{
    pthread_mutex_lock(&r120_cover_mu);
    for (unsigned i=0;i<32;i++)
        if (r120_cover_modules[i].dev==d && r120_cover_modules[i].module==m) {
            r120_cover_modules[i].kind=kind;
            pthread_mutex_unlock(&r120_cover_mu);return;
        }
    if(kind) for(unsigned i=0;i<32;i++) if(!r120_cover_modules[i].module) {
        r120_cover_modules[i].dev=d;r120_cover_modules[i].module=m;
        r120_cover_modules[i].kind=kind;
        atomic_fetch_add_explicit(&r120_cover_live,1,memory_order_relaxed);break;
    }
    pthread_mutex_unlock(&r120_cover_mu);
}
static unsigned r120_cover_lookup(VkDevice d,VkShaderModule m)
{
    unsigned k=0;
    pthread_mutex_lock(&r120_cover_mu);
    for(unsigned i=0;i<32;i++) if(r120_cover_modules[i].dev==d &&
            r120_cover_modules[i].module==m){k=r120_cover_modules[i].kind;break;}
    pthread_mutex_unlock(&r120_cover_mu);
    return k;
}
static void r120_cover_forget(VkDevice d,VkShaderModule m)
{
    if(!atomic_load_explicit(&r120_cover_live,memory_order_relaxed))return;
    pthread_mutex_lock(&r120_cover_mu);
    for(unsigned i=0;i<32;i++) if(r120_cover_modules[i].module && r120_cover_modules[i].dev==d &&
        (!m||r120_cover_modules[i].module==m)) {
        memset(&r120_cover_modules[i],0,sizeof(r120_cover_modules[i]));
        atomic_fetch_sub_explicit(&r120_cover_live,1,memory_order_relaxed);
    }
    pthread_mutex_unlock(&r120_cover_mu);
}

static VKAPI_ATTR VkResult VKAPI_CALL r120_cover_create_shader(
    VkDevice d,const VkShaderModuleCreateInfo *ci,const VkAllocationCallbacks *a,VkShaderModule *out)
{
    unsigned k=!a?r120_cover_kind(ci):0;
    if(k && !r120_cover_enabled())k=0;
    VkResult r=r63_create_shader(d,ci,a,out);
    if(r==VK_SUCCESS && k && out && *out) r120_cover_record(d,*out,k);
    return r;
}
static VKAPI_ATTR void VKAPI_CALL r120_cover_destroy_shader(
    VkDevice d,VkShaderModule m,const VkAllocationCallbacks *a)
{
    PFN_vkDestroyShaderModule fn=(PFN_vkDestroyShaderModule)r56_cached_proc(d,"vkDestroyShaderModule");
    if(m)r120_cover_forget(d,m);
    if(fn)fn(d,m,a);
}

static VKAPI_ATTR VkResult VKAPI_CALL r120_cover_create_graphics(
    VkDevice d,VkPipelineCache cache,uint32_t count,const VkGraphicsPipelineCreateInfo *infos,
    const VkAllocationCallbacks *a,VkPipeline *out)
{
    PFN_vkCreateGraphicsPipelines fn=(PFN_vkCreateGraphicsPipelines)r56_cached_proc(d,"vkCreateGraphicsPipelines");
    if(!fn)return VK_ERROR_INITIALIZATION_FAILED;
    if(count!=1 || !infos || a || !out ||
       !atomic_load_explicit(&r120_cover_live,memory_order_relaxed))
        return fn(d,cache,count,infos,a,out);
    const VkGraphicsPipelineCreateInfo *p=infos;
    const VkPipelineColorBlendStateCreateInfo *b=p->pColorBlendState;
    if(p->flags || p->stageCount!=2 || !p->pStages || !b ||
       b->logicOpEnable || b->attachmentCount!=1 || !b->pAttachments ||
       b->pAttachments[0].blendEnable || b->pAttachments[0].colorWriteMask!=15 ||
       !p->pInputAssemblyState || p->pInputAssemblyState->topology!=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST ||
       !p->pMultisampleState || p->pMultisampleState->rasterizationSamples!=VK_SAMPLE_COUNT_1_BIT ||
       p->renderPass!=VK_NULL_HANDLE || !p->pNext ||
       ((const VkBaseInStructure*)p->pNext)->sType!=VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO ||
       ((const VkBaseInStructure*)p->pNext)->pNext)
        return fn(d,cache,count,infos,a,out);
    VkPipelineShaderStageCreateInfo stages[2]={p->pStages[0],p->pStages[1]};
    unsigned kinds[2]={0,0},mask=0;
    for(unsigned i=0;i<2;i++){
        if(stages[i].flags||stages[i].pNext||stages[i].pSpecializationInfo||
           !stages[i].pName||strcmp(stages[i].pName,"main"))
            return fn(d,cache,count,infos,a,out);
        kinds[i]=r120_cover_lookup(d,stages[i].module);
        if((kinds[i]!=1||stages[i].stage!=VK_SHADER_STAGE_VERTEX_BIT) &&
           (kinds[i]!=2||stages[i].stage!=VK_SHADER_STAGE_FRAGMENT_BIT))
            return fn(d,cache,count,infos,a,out);
        mask|=1u<<kinds[i];
    }
    if(mask!=6 || !r120_cover_enabled())return fn(d,cache,count,infos,a,out);
    PFN_vkCreateShaderModule mk=(PFN_vkCreateShaderModule)r56_cached_proc(d,"vkCreateShaderModule");
    PFN_vkDestroyShaderModule rm=(PFN_vkDestroyShaderModule)r56_cached_proc(d,"vkDestroyShaderModule");
    if(!mk||!rm)return fn(d,cache,count,infos,a,out);
    VkShaderModule mod[2]={VK_NULL_HANDLE,VK_NULL_HANDLE};
    VkResult r=VK_SUCCESS;
    for(unsigned i=0;i<2;i++){
        VkShaderModuleCreateInfo ci={.sType=VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
            .codeSize=kinds[i]==1?sizeof(mc7_cover_vert):sizeof(mc7_cover_frag),
            .pCode=kinds[i]==1?mc7_cover_vert:mc7_cover_frag};
        r=mk(d,&ci,NULL,&mod[i]); if(r!=VK_SUCCESS)break;
        stages[i].module=mod[i];
    }
    if(r==VK_SUCCESS){
        VkGraphicsPipelineCreateInfo local=*p;local.pStages=stages;
        *out=VK_NULL_HANDLE;
        r=fn(d,cache,1,&local,NULL,out);
        for(unsigned i=0;i<2;i++)if(mod[i])rm(d,mod[i],NULL);
        if(r==VK_SUCCESS){r122_cover_activate();LOGI("R122 proportional cover pipeline active (pinned rotated present; overlay untouched)");return r;}
        if(*out || r==VK_ERROR_DEVICE_LOST || r==VK_ERROR_OUT_OF_HOST_MEMORY ||
           r==VK_ERROR_OUT_OF_DEVICE_MEMORY)return r;
    }else{
        for(unsigned i=0;i<2;i++)if(mod[i])rm(d,mod[i],NULL);
        if(r==VK_ERROR_DEVICE_LOST || r==VK_ERROR_OUT_OF_HOST_MEMORY ||
           r==VK_ERROR_OUT_OF_DEVICE_MEMORY){*out=VK_NULL_HANDLE;return r;}
    }
    LOGI("R120 cover pipeline unavailable (%d); using original presentation",r);
    return fn(d,cache,count,infos,a,out);
}
