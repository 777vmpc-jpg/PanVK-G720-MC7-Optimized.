/* SPDX-License-Identifier: GPL-3.0-or-later
 * Keep only exact native shader inputs carrying the verified alpha ABI.
 * Bounded CPU registry; each pipeline-local shader is destroyed on return.
 * A device-local handle key prevents collisions across Vulkan devices. */
#pragma once
#include "mc7_p84_alpha.h"
#include "mc7_p93_nonuniform.h"
#include "mc7_p94_malisx2.h"
enum { P84_BUCKETS=256, P84_MAX=4096, P84_BYTES=16<<20 };
struct p84_entry { VkDevice dev; VkShaderModule mod; size_t n; uint32_t *w; struct p84_entry *next; };
static struct p84_entry *p84_tab[P84_BUCKETS];
static pthread_mutex_t p84_mu=PTHREAD_MUTEX_INITIALIZER;
static size_t p84_bytes,p84_count;
static unsigned p84_key(VkShaderModule m){uintptr_t v=(uintptr_t)m;return (unsigned)((v^(v>>9))&(P84_BUCKETS-1));}
static bool p84_on(void){
    const char *e=getenv("MC7_ALPHA_FREEZE"),*relay=getenv("DM_VK_POOL_RELAY");
    return nx_compat_mode()&&p1_host_022(getenv("DM_BUILD_COMMIT"))&&
      (p1_title("/0100C49025D3E000")||p1_title("/010035F022078000"))&&
      (e&&!strcmp(e,"1"))&&(!relay||!strcmp(relay,"0"));
}
static void p84_forget(VkDevice dev,VkShaderModule mod){
    pthread_mutex_lock(&p84_mu);
    struct p84_entry **p=&p84_tab[p84_key(mod)];
    while(*p){struct p84_entry *x=*p;if(x->dev==dev&&x->mod==mod){*p=x->next;p84_bytes-=x->n*4;p84_count--;free(x->w);free(x);break;}p=&x->next;}
    pthread_mutex_unlock(&p84_mu);
}
static void p84_forget_device(VkDevice dev){
    pthread_mutex_lock(&p84_mu);
    for(unsigned i=0;i<P84_BUCKETS;i++){
        struct p84_entry **p=&p84_tab[i];while(*p){struct p84_entry *x=*p;
            if(x->dev==dev){*p=x->next;p84_bytes-=x->n*4;p84_count--;free(x->w);free(x);}
            else p=&x->next;
        }
    }
    pthread_mutex_unlock(&p84_mu);
}
static void p84_note(VkDevice dev,VkShaderModule mod,const VkShaderModuleCreateInfo *ci){
    if(!mod||!ci||!ci->pCode||ci->pNext||ci->flags||ci->codeSize%4||!p84_on())return;
    size_t n=ci->codeSize/4,test_n=0;
    uint32_t *test=p84_fold(ci->pCode,n,1,&test_n);
    if(!test)return;
    free(test);
    struct p84_entry *x=malloc(sizeof(*x));uint32_t *w=malloc(ci->codeSize);
    if(!x||!w){free(x);free(w);return;}
    memcpy(w,ci->pCode,ci->codeSize);
    p84_forget(dev,mod);
    pthread_mutex_lock(&p84_mu);
    if(p84_count>=P84_MAX||ci->codeSize>P84_BYTES-p84_bytes){
        pthread_mutex_unlock(&p84_mu);free(w);free(x);
        static atomic_bool said;if(!atomic_exchange(&said,true))LOGI("P84 alpha registry full; later shaders keep native specialization");return;
    }
    unsigned k=p84_key(mod);*x=(struct p84_entry){dev,mod,n,w,p84_tab[k]};p84_tab[k]=x;
    p84_count++;p84_bytes+=ci->codeSize;
    pthread_mutex_unlock(&p84_mu);
}
static VkResult p84_native_shader_p93(PFN_vkCreateShaderModule fn,VkDevice dev,const VkShaderModuleCreateInfo *ci,
    const VkAllocationCallbacks *a,VkShaderModule *out){
    /* Only exact FC/DB host; preserve module and all caller state if
     * the narrow data-flow repair cannot be proved valid. This boundary
     * also covers the existing pipeline-local dual-source shader variants. */
    const char *nu=getenv("MC7_NONUNIFORM");
    if(nx_compat_mode()&&p1_host_0221(getenv("DM_BUILD_COMMIT"))&&
       (p1_title("/0100C49025D3E000")||p1_title("/010035F022078000"))&&
       mc7_p95_shader_opt(false,nu)&&ci&&ci->pCode&&!a&&!ci->pNext&&!ci->flags&&!(ci->codeSize%4)){
        size_t n=0;unsigned added=0;uint32_t *w=p93_nonuniform(ci->pCode,ci->codeSize/4,&n,&added);
        if(w){
            char err[128]="";
            if(mc7_spv_validate(w,n,err,sizeof err)==1){
                VkShaderModuleCreateInfo fixed=*ci;fixed.pCode=w;fixed.codeSize=n*4;
                VkResult r=fn(dev,&fixed,a,out);
                if(r==VK_SUCCESS){
                    if(out)p84_note(dev,*out,&fixed);
                    static atomic_uint count;unsigned k=atomic_fetch_add(&count,1)+1;
                    if(k<=8||!(k&127u))LOGI("P93 NonUniform: %u modules, last %u OpImage results",k,added);
                    free(w);return r;
                }
                if(r==VK_ERROR_DEVICE_LOST||r==VK_ERROR_OUT_OF_DEVICE_MEMORY||r==VK_ERROR_OUT_OF_HOST_MEMORY){free(w);return r;}
            }
            static atomic_uint refused;unsigned k=atomic_fetch_add(&refused,1)+1;
            if(k<=4)LOGI("P93 NonUniform variant rejected, original module preserved: %s",err);
            free(w);
        }
    }
    VkResult r=fn(dev,ci,a,out);
    if(r==VK_SUCCESS&&out&&!a)p84_note(dev,*out,ci);
    return r;
}
/* P94: exact Native 0.2.2.1, strict single-use fragment/compute
 * truncation. Combine with P93 only after SPIR-V validation. Keep the
 * original module (and the existing P93 path) if native rejects it. */
static VkResult p84_native_shader(PFN_vkCreateShaderModule fn,VkDevice dev,const VkShaderModuleCreateInfo *ci,
    const VkAllocationCallbacks *a,VkShaderModule *out){
    const char *opt=getenv("MC7_TRUNC_OPT");
    if(nx_compat_mode()&&p1_host_0221(getenv("DM_BUILD_COMMIT"))&&getenv("DM_TEMP")&&
       mc7_p95_shader_opt(true,opt)&&ci&&ci->pCode&&!a&&!ci->pNext&&!ci->flags&&!(ci->codeSize%4)){
        size_t n=0;unsigned removed=0;
        uint32_t *w=p94_trunc_apply(ci->pCode,ci->codeSize/4,&n,&removed);
        if(w){
            char err[128]="";
            if(mc7_spv_validate(w,n,err,sizeof err)==1){
                VkShaderModuleCreateInfo fixed=*ci;fixed.pCode=w;fixed.codeSize=n*4;
                VkResult r=p84_native_shader_p93(fn,dev,&fixed,a,out);
                if(r==VK_SUCCESS){
                    static atomic_uint modules,ops;
                    unsigned k=atomic_fetch_add(&modules,1)+1,t=atomic_fetch_add(&ops,removed)+removed;
                    if(k<=8||!(k&127u))LOGI("P94 trunc: %u modules, %u redundant FP32 truncations removed",k,t);
                    free(w);return r;
                }
                if(r==VK_ERROR_DEVICE_LOST||r==VK_ERROR_OUT_OF_DEVICE_MEMORY||r==VK_ERROR_OUT_OF_HOST_MEMORY){free(w);return r;}
            }
            static atomic_uint refused;unsigned k=atomic_fetch_add(&refused,1)+1;
            if(k<=4)LOGI("P94 trunc variant rejected: %s; original preserved",err);
            free(w);
        }
    }
    return p84_native_shader_p93(fn,dev,ci,a,out);
}
static uint32_t p84_func(const VkPipelineShaderStageCreateInfo *s){
    const VkSpecializationInfo *z=s->pSpecializationInfo;
    if(s->stage!=VK_SHADER_STAGE_FRAGMENT_BIT||s->pNext||!z||z->mapEntryCount!=1||!z->pMapEntries||!z->pData)return 0;
    const VkSpecializationMapEntry *e=z->pMapEntries;
    if(e->constantID!=1||e->size!=sizeof(uint32_t)||e->offset>z->dataSize||z->dataSize-e->offset<4)return 0;
    uint32_t v;memcpy(&v,(const char *)z->pData+e->offset,4);return v>=1&&v<=8?v:0;
}
static uint32_t *p84_words(VkDevice dev,VkShaderModule mod,size_t *n){
    uint32_t *w=NULL;*n=0;
    pthread_mutex_lock(&p84_mu);
    for(struct p84_entry *x=p84_tab[p84_key(mod)];x;x=x->next)
        if(x->dev==dev&&x->mod==mod){w=malloc(x->n*4);if(w){*n=x->n;memcpy(w,x->w,x->n*4);}break;}
    pthread_mutex_unlock(&p84_mu);return w;
}
static VkShaderModule p84_variant(VkDevice dev,const VkPipelineShaderStageCreateInfo *s,const uint32_t *w,size_t n,
    PFN_vkCreateShaderModule mk){
    uint32_t v=p84_func(s);if(!v||!p84_on())return VK_NULL_HANDLE;
    size_t k=0;uint32_t *r=p84_fold(w,n,v,&k);if(!r)return VK_NULL_HANDLE;
    VkShaderModule m=VK_NULL_HANDLE;char msg[160]={0};
    if(mc7_spv_validate(r,k,msg,sizeof(msg))==1){
        VkShaderModuleCreateInfo ci={VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,NULL,0,k*4,r};
        VkResult z=mk(dev,&ci,NULL,&m);if(z!=VK_SUCCESS)m=VK_NULL_HANDLE;
    }
    free(r);
    return m;
}
/* Only single-pipeline calls. A failed speculative compile falls back to
 * the original request, never hides OOM/device loss nor retries a batch. */
static VkResult p84_graphics(PFN_vkCreateGraphicsPipelines fn,VkDevice dev,VkPipelineCache cache,uint32_t n,
    const VkGraphicsPipelineCreateInfo *ci,const VkAllocationCallbacks *a,VkPipeline *out){
    if(n!=1||!ci||!out||!ci->pStages||ci->stageCount>6||a||!p84_on())return fn(dev,cache,n,ci,a,out);
    PFN_vkCreateShaderModule mk=(PFN_vkCreateShaderModule)r56_cached_proc(dev,"vkCreateShaderModule");
    PFN_vkDestroyShaderModule rm=(PFN_vkDestroyShaderModule)r56_cached_proc(dev,"vkDestroyShaderModule");
    PFN_vkDestroyPipeline dp=(PFN_vkDestroyPipeline)r56_cached_proc(dev,"vkDestroyPipeline");
    if(!mk||!rm||!dp)return fn(dev,cache,n,ci,a,out);
    for(uint32_t j=0;j<ci->stageCount;j++){
        const VkPipelineShaderStageCreateInfo *s=ci->pStages+j;
        if(!p84_func(s))continue;
        size_t wn=0;uint32_t *w=p84_words(dev,s->module,&wn);
        if(!w)break;
        VkShaderModule m=p84_variant(dev,s,w,wn,mk);free(w);if(!m)break;
        VkPipelineShaderStageCreateInfo st[6];memcpy(st,ci->pStages,ci->stageCount*sizeof(*st));
        st[j].module=m;st[j].pSpecializationInfo=NULL;
        VkGraphicsPipelineCreateInfo c=*ci;c.pStages=st;VkPipeline p=VK_NULL_HANDLE;
        VkResult r=fn(dev,cache,1,&c,a,&p);rm(dev,m,NULL);
        if(r==VK_SUCCESS){*out=p;static atomic_uint num;unsigned k=atomic_fetch_add(&num,1)+1;
            if(k<=8||!(k&127u))LOGI("P84 alpha specialization fixed: %u pipelines, last function %u",k,p84_func(s));
            return r;
        }
        if(p)dp(dev,p,a);
        if(r==VK_ERROR_DEVICE_LOST||r==VK_ERROR_OUT_OF_DEVICE_MEMORY||r==VK_ERROR_OUT_OF_HOST_MEMORY){*out=VK_NULL_HANDLE;return r;}
        static atomic_bool warned;if(!atomic_exchange(&warned,true))LOGI("P84 alpha specialization variant refused (%d), native fallback",r);
        break;
    }
    return fn(dev,cache,n,ci,a,out);
}
