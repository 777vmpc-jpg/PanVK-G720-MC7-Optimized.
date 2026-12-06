#pragma once
#include "mc7_sgsr_crop_math.h"
#define P46_SGSR_HASH UINT64_C(0x8c5793e6a2a2d02a)
static pthread_mutex_t p46_mu=PTHREAD_MUTEX_INITIALIZER;
static struct {VkDevice dev;VkPipelineLayout layout;} p46_layouts[32];
static bool p46_title(void){const char *b=getenv("DM_BUILD_COMMIT");return p40_hogwarts_host(b)||p40_fc_etc_host(b);}
static void p46_note(VkDevice dev,uint32_t n,const VkGraphicsPipelineCreateInfo *ci,const VkPipeline *out){
    if(!p46_title()||!ci||!out)return;
    for(uint32_t i=0;i<n;i++){
        if(!out[i]||!ci[i].layout||!ci[i].pStages)continue;
        bool match=false;
        for(uint32_t k=0;k<ci[i].stageCount;k++)
            if(ci[i].pStages[k].stage==VK_SHADER_STAGE_FRAGMENT_BIT&&mc7_mod_hash(ci[i].pStages[k].module)==P46_SGSR_HASH)match=true;
        if(!match)continue;
        pthread_mutex_lock(&p46_mu);
        unsigned j=0;for(;j<32;j++)if(p46_layouts[j].dev==dev&&p46_layouts[j].layout==ci[i].layout)break;
        if(j==32)for(j=0;j<32;j++)if(!p46_layouts[j].layout){p46_layouts[j].dev=dev;p46_layouts[j].layout=ci[i].layout;LOGI("P46 exact SGSR presentation layout registered");break;}
        pthread_mutex_unlock(&p46_mu);
    }
}
static void p46_forget(VkDevice dev,VkPipelineLayout layout){
    pthread_mutex_lock(&p46_mu);
    for(unsigned j=0;j<32;j++)if(p46_layouts[j].dev==dev&&(!layout||p46_layouts[j].layout==layout))memset(&p46_layouts[j],0,sizeof p46_layouts[j]);
    pthread_mutex_unlock(&p46_mu);
}
static VKAPI_ATTR void VKAPI_CALL p46_destroy_layout(VkDevice dev,VkPipelineLayout layout,const VkAllocationCallbacks *a){
    p46_forget(dev,layout);
    if(p40_push_emu()){p40e_destroy_pl(dev,layout,a);return;}
    PFN_vkDestroyPipelineLayout fn=(PFN_vkDestroyPipelineLayout)r56_cached_proc(dev,"vkDestroyPipelineLayout");if(fn)fn(dev,layout,a);
}
static VKAPI_ATTR void VKAPI_CALL p46_push(VkCommandBuffer cb,VkPipelineLayout layout,VkShaderStageFlags stage,uint32_t off,uint32_t size,const void *data){
    uint32_t copy[20];
    if(stage==VK_SHADER_STAGE_FRAGMENT_BIT&&off==0&&size==sizeof copy&&data&&(p43_cover_enabled()||p46_title())){
        struct bc_cmd *c=bc_find_cmd(cb);bool found=false;
        if(c){pthread_mutex_lock(&p46_mu);for(unsigned j=0;j<32;j++)if(p46_layouts[j].dev==c->dev&&p46_layouts[j].layout==layout){found=true;break;}pthread_mutex_unlock(&p46_mu);}
        if(found){memcpy(copy,data,sizeof copy);
            float geom[14];memcpy(geom,copy+6,sizeof geom);
            static atomic_uint audit;unsigned n=atomic_fetch_add(&audit,1)+1;
            if(n<=4||!(n&4095u))LOGI("P53 SGSR geometry: source=%.1fx%.1f destination=%.0fx%.0f (crop=%u)",fabsf(geom[4])*geom[8],fabsf(geom[5])*geom[9],geom[0],geom[1],(unsigned)p43_cover_enabled());
            if(p43_cover_enabled()&&p46_crop_sgsr(copy)){
            static atomic_uint count;unsigned k=atomic_fetch_add(&count,1)+1;
            if(k<=4||!(k&4095u)){float f[14];memcpy(f,copy+6,sizeof f);LOGI("P47 SGSR balanced cover: %.0fx%.0f UV %.4f %.4f %.4f %.4f (max stretch 1.08; %u)",f[0],f[1],f[2],f[3],f[4],f[5],k);}
            data=copy;
        }}
    }
    bc_push(cb,layout,stage,off,size,data);
}
static VKAPI_ATTR VkResult VKAPI_CALL p46_fbl_pipelines(VkDevice dev,VkPipelineCache cache,uint32_t n,const VkGraphicsPipelineCreateInfo *ci,const VkAllocationCallbacks *a,VkPipeline *out){
    VkResult r=p40_fbl_pipelines(dev,cache,n,ci,a,out);if(r==VK_SUCCESS)p46_note(dev,n,ci,out);return r;
}
