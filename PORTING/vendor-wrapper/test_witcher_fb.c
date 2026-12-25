/* SPDX-License-Identifier: GPL-3.0-or-later
 * Recreate Peanuts' empty render pass on a software Vulkan implementation.
 * No game files or device traces needed. */
#include <assert.h>
#include <stdio.h>
#include "mc7_witcher_fb.h"

#define OK(expr) do { VkResult err=(expr); if(err!=VK_SUCCESS){ \
    fprintf(stderr,"%s failed (%d)\n",#expr,err); abort(); } } while(0)

static void scope(void){
    const char *pack="4BC4A8A814FD46A4831B3AA8E689886B0104C339000000000000000000000000";
    VkFramebufferAttachmentsCreateInfo fa={.sType=VK_STRUCTURE_TYPE_FRAMEBUFFER_ATTACHMENTS_CREATE_INFO};
    VkFramebufferCreateInfo ci={.sType=VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO,.flags=VK_FRAMEBUFFER_CREATE_IMAGELESS_BIT,
        .pNext=&fa,.width=1,.height=1,.layers=1};
    VkFramebufferCreateInfo out;
    unsetenv("MC7_WITCHER_EMPTY_FB");
    setenv("DM_TEMP","/temp/01003D100E9C6000",1);
    setenv("DM_BUILD_COMMIT","24f42e1b109d",1);
    setenv("PN_BUILD_ID",pack,1);
    assert(mc7_witcher_plain_fb(&ci,&out)&&!out.flags&&!out.pNext);
    assert(ci.flags==VK_FRAMEBUFFER_CREATE_IMAGELESS_BIT&&ci.pNext==&fa);
    assert(!mc7_witcher_plain_fb(&out,&ci));
    setenv("DM_BUILD_COMMIT","8d8214e74b61",1);setenv("MC7_HOST_NEW","0",1);
    assert(!mc7_witcher_plain_fb(&ci,&out));
    setenv("DM_BUILD_COMMIT","8d8214e74b60",1);
    assert(mc7_witcher_plain_fb(&ci,&out));
    setenv("DM_BUILD_COMMIT","7ee9f0c957e9",1);
    assert(mc7_witcher_plain_fb(&ci,&out));
    setenv("DM_BUILD_COMMIT","7ee9f0c957e8",1);
    assert(!mc7_witcher_plain_fb(&ci,&out));
    unsetenv("MC7_HOST_NEW");   /* 210: a revision not known is a later version */
    assert(mc7_witcher_plain_fb(&ci,&out));
    setenv("DM_BUILD_COMMIT","7ee9f0c957e9",1);
    setenv("DM_TEMP","/temp/0100C49025D3E000",1);
    assert(!mc7_witcher_plain_fb(&ci,&out));
    setenv("DM_TEMP","/temp/01003D100E9C6000",1);
    unsetenv("PN_BUILD_ID");
    assert(!mc7_witcher_plain_fb(&ci,&out));
    setenv("PN_BUILD_ID","4bc4a8a814fd46a4831b3aa8e689886b0000",1);
    assert(!mc7_witcher_plain_fb(&ci,&out));
    setenv("PN_BUILD_ID","4bc4a8a814fd46a4831b3aa8e689886b",1);
    assert(mc7_witcher_plain_fb(&ci,&out));
    setenv("PN_BUILD_ID",pack,1);
    setenv("MC7_WITCHER_EMPTY_FB","0",1);
    assert(!mc7_witcher_plain_fb(&ci,&out));
    unsetenv("MC7_WITCHER_EMPTY_FB");
    ci.attachmentCount=1;
    assert(!mc7_witcher_plain_fb(&ci,&out));
    ci.attachmentCount=0;
    fa.attachmentImageInfoCount=1;
    assert(!mc7_witcher_plain_fb(&ci,&out));
    fa.attachmentImageInfoCount=0;
    fa.pNext=&out;
    assert(!mc7_witcher_plain_fb(&ci,&out));
    fa.pNext=NULL;
    ci.pNext=NULL;
    assert(!mc7_witcher_plain_fb(&ci,&out));
}

int main(int argc,char **argv){
    assert(argc==2);
    scope();
    VkApplicationInfo app={.sType=VK_STRUCTURE_TYPE_APPLICATION_INFO,.apiVersion=VK_API_VERSION_1_2};
    VkInstanceCreateInfo i={.sType=VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,.pApplicationInfo=&app};
    VkInstance inst;
    OK(vkCreateInstance(&i,NULL,&inst));
    VkPhysicalDevice pd;
    uint32_t n=1;
    OK(vkEnumeratePhysicalDevices(inst,&n,&pd));
    assert(n==1);
    VkQueueFamilyProperties fam[32];
    n=32;
    vkGetPhysicalDeviceQueueFamilyProperties(pd,&n,fam);
    uint32_t q=0;
    while(q<n&&!(fam[q].queueFlags&VK_QUEUE_GRAPHICS_BIT))q++;
    assert(q<n);
    float priority=1;
    VkDeviceQueueCreateInfo qc={.sType=VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,.queueFamilyIndex=q,.queueCount=1,.pQueuePriorities=&priority};
    VkDeviceCreateInfo dc={.sType=VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,.queueCreateInfoCount=1,.pQueueCreateInfos=&qc};
    VkDevice d;
    OK(vkCreateDevice(pd,&dc,NULL,&d));
    VkQueue queue;
    vkGetDeviceQueue(d,q,0,&queue);
    VkCommandPool pool;
    VkCommandPoolCreateInfo pc={.sType=VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,.queueFamilyIndex=q};
    OK(vkCreateCommandPool(d,&pc,NULL,&pool));
    VkCommandBuffer cb;
    VkCommandBufferAllocateInfo alloc={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,.commandPool=pool,.commandBufferCount=1};
    OK(vkAllocateCommandBuffers(d,&alloc,&cb));
    VkSubpassDescription sub={.pipelineBindPoint=VK_PIPELINE_BIND_POINT_GRAPHICS};
    VkRenderPassCreateInfo rpci={.sType=VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO,.subpassCount=1,.pSubpasses=&sub};
    VkRenderPass rp;
    OK(vkCreateRenderPass(d,&rpci,NULL,&rp));
    VkFramebufferAttachmentsCreateInfo fa={.sType=VK_STRUCTURE_TYPE_FRAMEBUFFER_ATTACHMENTS_CREATE_INFO};
    VkFramebufferCreateInfo ci={.sType=VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO,.pNext=&fa,
        .flags=VK_FRAMEBUFFER_CREATE_IMAGELESS_BIT,.renderPass=rp,.width=1,.height=1,.layers=1};
    VkFramebufferCreateInfo plain;
    assert(mc7_witcher_plain_fb(&ci,&plain)&&plain.renderPass==rp);
    assert(plain.width==1&&plain.height==1&&plain.layers==1&&!plain.attachmentCount&&!plain.flags&&!plain.pNext);
    VkFramebuffer fb;
    OK(vkCreateFramebuffer(d,&plain,NULL,&fb));
    FILE *f=fopen(argv[1],"rb");
    assert(f);
    uint32_t code[4096];
    size_t len=fread(code,1,sizeof code,f);
    assert(feof(f)&&len&&len%4==0);
    fclose(f);
    VkShaderModuleCreateInfo sm={.sType=VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,.codeSize=len,.pCode=code};
    VkShaderModule vs;
    OK(vkCreateShaderModule(d,&sm,NULL,&vs));
    VkPipelineLayoutCreateInfo plci={.sType=VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    VkPipelineLayout layout;
    OK(vkCreatePipelineLayout(d,&plci,NULL,&layout));
    VkPipelineShaderStageCreateInfo stage={.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
        .stage=VK_SHADER_STAGE_VERTEX_BIT,.module=vs,.pName="main"};
    VkPipelineRasterizationStateCreateInfo rs={.sType=VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
        .rasterizerDiscardEnable=VK_TRUE,.lineWidth=1};
    VkPipelineVertexInputStateCreateInfo vi={.sType=VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    VkPipelineInputAssemblyStateCreateInfo ia={.sType=VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
        .topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST};
    VkGraphicsPipelineCreateInfo pi={.sType=VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
        .stageCount=1,.pStages=&stage,.pVertexInputState=&vi,.pInputAssemblyState=&ia,.pRasterizationState=&rs,
        .layout=layout,.renderPass=rp};
    VkPipeline pipe;
    OK(vkCreateGraphicsPipelines(d,VK_NULL_HANDLE,1,&pi,NULL,&pipe));
    VkRenderPassBeginInfo begin={.sType=VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,.renderPass=rp,
        .framebuffer=fb,.renderArea={{0,0},{1,1}}};
    VkCommandBufferBeginInfo rec={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    OK(vkBeginCommandBuffer(cb,&rec));
    for(unsigned j=0;j<16;j++){
        vkCmdBeginRenderPass(cb,&begin,VK_SUBPASS_CONTENTS_INLINE);
        vkCmdBindPipeline(cb,VK_PIPELINE_BIND_POINT_GRAPHICS,pipe);
        vkCmdDraw(cb,3,1,0,0);
        vkCmdEndRenderPass(cb);
    }
    OK(vkEndCommandBuffer(cb));
    VkSubmitInfo submit={.sType=VK_STRUCTURE_TYPE_SUBMIT_INFO,.commandBufferCount=1,.pCommandBuffers=&cb};
    OK(vkQueueSubmit(queue,1,&submit,VK_NULL_HANDLE));
    OK(vkQueueWaitIdle(queue));
    vkDestroyCommandPool(d,pool,NULL);
    vkDestroyPipeline(d,pipe,NULL);
    vkDestroyPipelineLayout(d,layout,NULL);
    vkDestroyShaderModule(d,vs,NULL);
    vkDestroyFramebuffer(d,fb,NULL);
    vkDestroyRenderPass(d,rp,NULL);
    vkDestroyDevice(d,NULL);
    vkDestroyInstance(inst,NULL);
    puts("W2 scope, empty framebuffer, 16 vertex-only passes submitted PASS");
    return 0;
}
