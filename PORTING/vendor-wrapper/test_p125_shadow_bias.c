/* SPDX-License-Identifier: GPL-3.0-or-later
 * P125 (118.40.200): what reaches the driver when the host sets its depth bias before, in and after the shadow map's pass. */
#include <assert.h>
#include <stdio.h>
static char said[8][256];static int nsaid;
#define P125_LOG(...) (void)(nsaid<8&&snprintf(said[nsaid++],256,__VA_ARGS__))
#include "mc7_p125_shadow_bias.h"
static float db[3];static VkBool32 on;static int sets;static uintptr_t nrp=0x100;
static VKAPI_ATTR void VKAPI_CALL f_db(VkCommandBuffer c,float a,float b,float s){(void)c;db[0]=a;db[1]=b;db[2]=s;sets++;}
static VKAPI_ATTR void VKAPI_CALL f_dbe(VkCommandBuffer c,VkBool32 o){(void)c;on=o;}
static VKAPI_ATTR void VKAPI_CALL f_brp(VkCommandBuffer c,const VkRenderPassBeginInfo *b,VkSubpassContents s){(void)c;(void)b;(void)s;}
static VKAPI_ATTR void VKAPI_CALL f_erp(VkCommandBuffer c){(void)c;}
static VKAPI_ATTR VkResult VKAPI_CALL f_crp(VkDevice d,const VkRenderPassCreateInfo *c,const VkAllocationCallbacks *a,VkRenderPass *o){(void)d;(void)c;(void)a;*o=(VkRenderPass)nrp++;return VK_SUCCESS;}
#define IS(o,u,c,s) assert(on==(o)&&db[0]==(float)(u)&&db[1]==(float)(c)&&db[2]==(float)(s))
int main(void){
    assert(p125_percent(NULL)==200&&p125_percent("0")==0&&p125_percent("5")==25&&p125_percent("9999")==800&&p125_percent("x")==200&&p125_percent("150")==150);
    assert(p125_route("vkCmdSetDepthBias",(PFN_vkVoidFunction)f_db,false)==(PFN_vkVoidFunction)f_db&&!p125_route("vkCmdSetDepthBias",NULL,true));
#define R(n,f) PFN_##n n##_=(PFN_##n)p125_route(#n,(PFN_vkVoidFunction)f,true);assert((PFN_vkVoidFunction)n##_!=(PFN_vkVoidFunction)f)
    R(vkCreateRenderPass,f_crp);R(vkCmdBeginRenderPass,f_brp);R(vkCmdEndRenderPass,f_erp);R(vkCmdSetDepthBias,f_db);R(vkCmdSetDepthBiasEnable,f_dbe);
    assert(p125_route("vkCmdDraw",(PFN_vkVoidFunction)f_db,true)==(PFN_vkVoidFunction)f_db);
    VkAttachmentDescription a[2]={{.format=VK_FORMAT_D16_UNORM,.loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR},{.format=VK_FORMAT_R8G8B8A8_UNORM}};
    VkAttachmentReference z={0,VK_IMAGE_LAYOUT_GENERAL},c={1,VK_IMAGE_LAYOUT_GENERAL},none={VK_ATTACHMENT_UNUSED,VK_IMAGE_LAYOUT_UNDEFINED};
    VkSubpassDescription s={.colorAttachmentCount=1,.pColorAttachments=&none,.pDepthStencilAttachment=&z};
    VkRenderPassCreateInfo ci={.sType=VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO,.attachmentCount=1,.pAttachments=a,.subpassCount=1,.pSubpasses=&s};
    VkRenderPass shadow,goes_on,d32,colour;
    vkCreateRenderPass_(NULL,&ci,NULL,&shadow);a[0].loadOp=VK_ATTACHMENT_LOAD_OP_LOAD;vkCreateRenderPass_(NULL,&ci,NULL,&goes_on);
    a[0].format=VK_FORMAT_D32_SFLOAT;vkCreateRenderPass_(NULL,&ci,NULL,&d32);a[0].format=VK_FORMAT_D16_UNORM;
    s.pColorAttachments=&c;ci.attachmentCount=2;vkCreateRenderPass_(NULL,&ci,NULL,&colour);
    VkCommandBuffer cb=(VkCommandBuffer)(uintptr_t)0x10,cb2=(VkCommandBuffer)(uintptr_t)0x20;VkClearValue cv={.depthStencil={1,0}};
    VkRenderPassBeginInfo b={.renderPass=shadow,.renderArea={{0,0},{1024,1024}},.clearValueCount=1,.pClearValues=&cv};
#define BEGIN(c_) vkCmdBeginRenderPass_(c_,&b,VK_SUBPASS_CONTENTS_INLINE)
    /* set before the pass */
    vkCmdSetDepthBiasEnable_(cb,1);vkCmdSetDepthBias_(cb,3,.5f,1.5f);IS(1,3,.5,1.5);
    BEGIN(cb);IS(1,5,.5,3.5);vkCmdEndRenderPass_(cb);IS(1,3,.5,1.5);
    /* set in it, the other way round, and off */
    BEGIN(cb);vkCmdSetDepthBias_(cb,-4,0,-1);IS(1,-6,0,-3);vkCmdSetDepthBiasEnable_(cb,0);IS(1,2,0,2);vkCmdEndRenderPass_(cb);IS(0,-4,0,-1);
    vkCmdSetDepthBias_(cb,0,0,0);cv.depthStencil.depth=0;BEGIN(cb);IS(1,-2,0,-2);vkCmdEndRenderPass_(cb);IS(0,0,0,0);
    /* one that goes on keeps the way of the last cleared one */
    b.renderPass=goes_on;cv.depthStencil.depth=1;BEGIN(cb);IS(1,-2,0,-2);vkCmdEndRenderPass_(cb);IS(0,0,0,0);
    /* other passes: nothing of ours */
    sets=0;b.renderPass=d32;BEGIN(cb);vkCmdEndRenderPass_(cb);b.renderPass=colour;BEGIN(cb);vkCmdEndRenderPass_(cb);
    b.renderPass=shadow;b.renderArea.extent.width=2048;BEGIN(cb);vkCmdEndRenderPass_(cb);assert(!sets);b.renderArea.extent.width=1024;
    vkCmdSetDepthBias_(cb,7,0,1);assert(sets==1);IS(0,7,0,1);
    /* a command buffer the host has set nothing on yet */
    on=0;BEGIN(cb2);IS(1,2,0,2);vkCmdSetDepthBiasEnable_(cb2,1);vkCmdSetDepthBias_(cb2,1,0,1);IS(1,3,0,3);vkCmdEndRenderPass_(cb2);IS(1,1,0,1);
    assert(nsaid==2&&strstr(said[0],"units -4")&&atomic_load(&p125_passes)==5);
    puts("P125 PASS");return 0;
}
