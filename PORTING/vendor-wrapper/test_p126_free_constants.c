/* SPDX-License-Identifier: GPL-3.0-or-later
 * P126 (118.40.200): the pixel stage alone gets the rule, whatever hung on it stays behind it, and the caller's structures are not written to.
 * Then on a real Vulkan implementation, when it has the extension: a pipeline made so is accepted. argv: vertex.spv fragment.spv */
#include <assert.h>
#include <stdio.h>
#define P126_LOG(...) (void)snprintf(line,sizeof line,__VA_ARGS__)
static char line[256];
#include "mc7_p126_free_constants.h"
static int calls;static bool plain;
static const VkPipelineShaderStageRequiredSubgroupSizeCreateInfo rs={.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_REQUIRED_SUBGROUP_SIZE_CREATE_INFO,.requiredSubgroupSize=16};
static VKAPI_ATTR VkResult VKAPI_CALL made(VkDevice d,VkPipelineCache c,uint32_t n,const VkGraphicsPipelineCreateInfo *ci,const VkAllocationCallbacks *a,VkPipeline *o){
    (void)d;(void)c;(void)a;(void)o;calls++;
    for(uint32_t i=0;i<n;i++)for(uint32_t j=0;j<ci[i].stageCount;j++){
        const VkPipelineShaderStageCreateInfo *s=&ci[i].pStages[j];const VkPipelineRobustnessCreateInfoEXT *r=s->pNext;
        if(plain||s->stage!=VK_SHADER_STAGE_FRAGMENT_BIT){assert(!r||r->sType!=VK_STRUCTURE_TYPE_PIPELINE_ROBUSTNESS_CREATE_INFO_EXT);continue;}
        assert(r&&r->sType==VK_STRUCTURE_TYPE_PIPELINE_ROBUSTNESS_CREATE_INFO_EXT&&r->uniformBuffers==VK_PIPELINE_ROBUSTNESS_BUFFER_BEHAVIOR_DISABLED_EXT);
        assert(!r->storageBuffers&&!r->vertexInputs&&!r->images&&r->pNext==(i?NULL:(const void *)&rs));
    }
    return VK_SUCCESS;
}
static VkBool32 has;static VKAPI_ATTR void VKAPI_CALL feats(VkPhysicalDevice p,VkPhysicalDeviceFeatures2 *f){(void)p;((VkPhysicalDevicePipelineRobustnessFeaturesEXT *)f->pNext)->pipelineRobustness=has;}
static uint32_t *load(const char *p,size_t *n){FILE *f=fopen(p,"rb");assert(f);fseek(f,0,SEEK_END);*n=(size_t)ftell(f);rewind(f);uint32_t *w=malloc(*n);assert(fread(w,1,*n,f)==*n);fclose(f);return w;}
#define CK(x) assert((x)==VK_SUCCESS)
static void real(const char *vp,const char *fp){
    VkInstance in;const VkApplicationInfo app={.sType=VK_STRUCTURE_TYPE_APPLICATION_INFO,.apiVersion=VK_API_VERSION_1_3};
    CK(vkCreateInstance(&(VkInstanceCreateInfo){.sType=VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,.pApplicationInfo=&app},NULL,&in));
    VkPhysicalDevice pd;uint32_t one=1;vkEnumeratePhysicalDevices(in,&one,&pd);assert(one);
    uint32_t n=0;vkEnumerateDeviceExtensionProperties(pd,NULL,&n,NULL);VkExtensionProperties *e=calloc(n,sizeof *e);vkEnumerateDeviceExtensionProperties(pd,NULL,&n,e);
    bool listed=false;for(uint32_t i=0;i<n;i++)listed=listed||!strcmp(e[i].extensionName,P126_EXT);
    free(e);
    if(!p126_ask(pd,true,listed,vkGetPhysicalDeviceFeatures2,NULL)){puts("P126: this Vulkan has no "P126_EXT", the real part is left out");return;}
    const char *const ext[]={P126_EXT};const float pr=1;const VkDeviceQueueCreateInfo q={.sType=VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,.queueCount=1,.pQueuePriorities=&pr};
    VkPhysicalDevicePipelineRobustnessFeaturesEXT r={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PIPELINE_ROBUSTNESS_FEATURES_EXT,.pipelineRobustness=VK_TRUE};
    VkPhysicalDeviceVulkan13Features f13={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES,.pNext=&r,.dynamicRendering=VK_TRUE};
    VkPhysicalDeviceFeatures2 f={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2,.pNext=&f13,.features.robustBufferAccess=VK_TRUE};VkDevice d;
    CK(vkCreateDevice(pd,&(VkDeviceCreateInfo){.sType=VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,.pNext=&f,.queueCreateInfoCount=1,.pQueueCreateInfos=&q,.enabledExtensionCount=1,.ppEnabledExtensionNames=ext},NULL,&d));
    size_t vn,fn;uint32_t *vw=load(vp,&vn),*fw=load(fp,&fn);VkShaderModule vm,fm;
    CK(vkCreateShaderModule(d,&(VkShaderModuleCreateInfo){.sType=VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,.codeSize=vn,.pCode=vw},NULL,&vm));
    CK(vkCreateShaderModule(d,&(VkShaderModuleCreateInfo){.sType=VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,.codeSize=fn,.pCode=fw},NULL,&fm));free(vw);free(fw);
    const VkDescriptorSetLayoutBinding b={.descriptorType=VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,.descriptorCount=1,.stageFlags=VK_SHADER_STAGE_FRAGMENT_BIT};VkDescriptorSetLayout sl;VkPipelineLayout pl;
    CK(vkCreateDescriptorSetLayout(d,&(VkDescriptorSetLayoutCreateInfo){.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,.bindingCount=1,.pBindings=&b},NULL,&sl));
    CK(vkCreatePipelineLayout(d,&(VkPipelineLayoutCreateInfo){.sType=VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,.setLayoutCount=1,.pSetLayouts=&sl},NULL,&pl));
    const VkPipelineShaderStageCreateInfo st[2]={{.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,.stage=VK_SHADER_STAGE_VERTEX_BIT,.module=vm,.pName="main"},{.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,.stage=VK_SHADER_STAGE_FRAGMENT_BIT,.module=fm,.pName="main"}};
    const VkFormat cf=VK_FORMAT_R8G8B8A8_UNORM;const VkPipelineRenderingCreateInfo ri={.sType=VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO,.colorAttachmentCount=1,.pColorAttachmentFormats=&cf};
    const VkPipelineVertexInputStateCreateInfo vi={.sType=VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};const VkPipelineInputAssemblyStateCreateInfo ia={.sType=VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,.topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST};
    const VkViewport v={0,0,8,8,0,1};const VkRect2D sc={{0,0},{8,8}};const VkPipelineViewportStateCreateInfo vs={.sType=VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,.viewportCount=1,.pViewports=&v,.scissorCount=1,.pScissors=&sc};
    const VkPipelineRasterizationStateCreateInfo rz={.sType=VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,.lineWidth=1};const VkPipelineMultisampleStateCreateInfo ms={.sType=VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,.rasterizationSamples=1};
    const VkPipelineColorBlendAttachmentState ba={.colorWriteMask=15};const VkPipelineColorBlendStateCreateInfo cb={.sType=VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,.attachmentCount=1,.pAttachments=&ba};
    const VkGraphicsPipelineCreateInfo gi={.sType=VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,.pNext=&ri,.stageCount=2,.pStages=st,.pVertexInputState=&vi,.pInputAssemblyState=&ia,.pViewportState=&vs,.pRasterizationState=&rz,.pMultisampleState=&ms,.pColorBlendState=&cb,.layout=pl};
    atomic_store(&p126_next,vkCreateGraphicsPipelines);VkPipeline p;CK(p126_pipelines(d,VK_NULL_HANDLE,1,&gi,NULL,&p));assert(p);
    vkDestroyPipeline(d,p,NULL);vkDestroyPipelineLayout(d,pl,NULL);vkDestroyDescriptorSetLayout(d,sl,NULL);vkDestroyShaderModule(d,vm,NULL);vkDestroyShaderModule(d,fm,NULL);vkDestroyDevice(d,NULL);vkDestroyInstance(in,NULL);
    puts("P126: a pipeline made so on a real Vulkan");
}
int main(int c,char **v){
    has=1;assert(p126_ask(NULL,true,true,feats,NULL)&&!p126_ask(NULL,false,true,feats,NULL)&&!p126_ask(NULL,true,false,feats,NULL)&&!p126_ask(NULL,true,true,feats,"0")&&p126_ask(NULL,true,true,feats,"1"));
    has=0;assert(!p126_ask(NULL,true,true,feats,NULL));
    const PFN_vkVoidFunction m=(PFN_vkVoidFunction)made;assert(p126_route("vkCreateGraphicsPipelines",m)==m);p126_result(true);
    assert(p126_route("vkCreateComputePipelines",m)==m&&!p126_route("vkCreateGraphicsPipelines",NULL)&&p126_route("vkCreateGraphicsPipelines",m)==(PFN_vkVoidFunction)p126_pipelines&&p126_route("vkCreateGraphicsPipelines",m)!=m);
    VkPipelineShaderStageCreateInfo a[2]={{.stage=VK_SHADER_STAGE_VERTEX_BIT,.pNext=&rs},{.stage=VK_SHADER_STAGE_FRAGMENT_BIT,.pNext=&rs}},b[2]={{.stage=VK_SHADER_STAGE_VERTEX_BIT},{.stage=VK_SHADER_STAGE_FRAGMENT_BIT}},was[2];memcpy(was,a,sizeof was);
    const VkGraphicsPipelineCreateInfo ci[3]={{.stageCount=2,.pStages=a},{.stageCount=2,.pStages=b},{.stageCount=1,.pStages=b}};VkPipeline o[3];
    assert(!p126_pipelines(NULL,VK_NULL_HANDLE,3,ci,NULL,o)&&calls==1&&!memcmp(was,a,sizeof was)&&atomic_load(&p126_done)==2);
    p126_result(false);plain=true;assert(!p126_pipelines(NULL,VK_NULL_HANDLE,3,ci,NULL,o)&&calls==2);p126_result(true);plain=false;
    if(c==3)real(v[1],v[2]);
    puts("P126 PASS");return 0;
}
