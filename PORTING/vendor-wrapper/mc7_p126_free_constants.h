/* SPDX-License-Identifier: GPL-3.0-or-later */
/* P126 (118.40.200): FC 27's pixel shaders read their constants without bounds checks.
 *
 * The host asks for a device without robust buffer access; since 118.40.123 the driver turns it on for FC 27, because the crowd's vertices read past the end of their
 * buffers and broke without. It holds for the whole device: a match's material shaders read 290 to 400 values from constant buffers for every pixel, and with the checks
 * the compiler may not load them ahead of the shader. VK_EXT_pipeline_robustness gives a pipeline's stages their own rule: here the pixel stage's uniform buffers go back to
 * what the host asked for. Vertex shaders, storage buffers, vertex input, compute and images stay as they were.
 * 201: Sparking! ZERO as well. There too the host asks for a device without the checks and the driver adds them, for the whole device.
 * The driver compiles the match's pixel shaders afresh the first time (the cache on disk is by content). MC7_FC_UB_FREE=0 off. */
#pragma once
#include <vulkan/vulkan.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#ifndef P126_LOG
#define P126_LOG LOGI
#endif
#define P126_EXT "VK_EXT_pipeline_robustness"
enum { P126_MAX=32,P126_STAGES=6 };
static atomic_bool p126_on;static _Atomic(PFN_vkCreateGraphicsPipelines) p126_next;static atomic_uint p126_done;
/* May the device be asked for it? The feature is asked of the vendor itself. */
static bool p126_ask(VkPhysicalDevice pd,bool fc,bool listed,PFN_vkGetPhysicalDeviceFeatures2 q,const char *e){
    if(!fc||!listed||!q||(e&&!strcmp(e,"0")))return false;
    VkPhysicalDevicePipelineRobustnessFeaturesEXT r={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PIPELINE_ROBUSTNESS_FEATURES_EXT};
    VkPhysicalDeviceFeatures2 f={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2,.pNext=&r};q(pd,&f);
    return r.pipelineRobustness==VK_TRUE;
}
static void p126_result(bool on){atomic_store(&p126_on,on);P126_LOG("P126 pixel shaders read constants without bounds checks: %s (MC7_FC_UB_FREE=0 off)",on?"on":"off");}
static VKAPI_ATTR VkResult VKAPI_CALL p126_pipelines(VkDevice d,VkPipelineCache c,uint32_t n,const VkGraphicsPipelineCreateInfo *ci,const VkAllocationCallbacks *a,VkPipeline *out){
    const PFN_vkCreateGraphicsPipelines f=atomic_load_explicit(&p126_next,memory_order_acquire);
    if(!f)return VK_ERROR_INITIALIZATION_FAILED;
    if(!atomic_load_explicit(&p126_on,memory_order_relaxed)||!ci||!n||n>P126_MAX)return f(d,c,n,ci,a,out);
    struct one { VkPipelineShaderStageCreateInfo st[P126_STAGES];VkPipelineRobustnessCreateInfoEXT rule; } *s=calloc(n,sizeof *s);
    VkGraphicsPipelineCreateInfo *k=s?malloc(n*sizeof *k):NULL;
    if(!k){free(s);return f(d,c,n,ci,a,out);}
    unsigned did=0;
    for(uint32_t i=0;i<n;i++){
        k[i]=ci[i];
        if(!ci[i].pStages||ci[i].stageCount>P126_STAGES)continue;
        for(uint32_t j=0;j<ci[i].stageCount;j++){
            s[i].st[j]=ci[i].pStages[j];
            if(ci[i].pStages[j].stage!=VK_SHADER_STAGE_FRAGMENT_BIT)continue;
            bool own=false;for(const VkBaseInStructure *p=ci[i].pStages[j].pNext;p;p=p->pNext)own=own||p->sType==VK_STRUCTURE_TYPE_PIPELINE_ROBUSTNESS_CREATE_INFO_EXT;
            if(own)continue;
            s[i].rule=(VkPipelineRobustnessCreateInfoEXT){.sType=VK_STRUCTURE_TYPE_PIPELINE_ROBUSTNESS_CREATE_INFO_EXT,.pNext=(void *)(uintptr_t)ci[i].pStages[j].pNext,
                .uniformBuffers=VK_PIPELINE_ROBUSTNESS_BUFFER_BEHAVIOR_DISABLED_EXT};          /* the others: 0, as the device */
            s[i].st[j].pNext=&s[i].rule;k[i].pStages=s[i].st;did++;
        }
    }
    const VkResult r=f(d,c,n,k,a,out);free(k);free(s);
    if(did){const unsigned t=atomic_fetch_add(&p126_done,did);if(!t||t/500!=(t+did)/500)P126_LOG("P126 %u pipelines made so (result %d)",t+did,(int)r);}
    return r;
}
static PFN_vkVoidFunction p126_route(const char *name,PFN_vkVoidFunction next){
    if(!next||!atomic_load_explicit(&p126_on,memory_order_relaxed)||strcmp(name,"vkCreateGraphicsPipelines"))return next;
    PFN_vkCreateGraphicsPipelines f=NULL,t=(PFN_vkCreateGraphicsPipelines)next;
    return atomic_compare_exchange_strong(&p126_next,&f,t)||f==t?(PFN_vkVoidFunction)p126_pipelines:next;
}
