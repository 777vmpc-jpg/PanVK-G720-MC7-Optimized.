/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <vulkan/vulkan_core.h>
#include "mc7_p1_host.h"

/* Native 0.2.0 / 0.2.1 vka_draw.c: fb_obtain always requests IMAGELESS,
 * even with zero attachments. In that case begin_pass provides no
 * VkRenderPassAttachmentBeginInfo. Mali crashed at vkCmdBeginRenderPass
 * with this shape. With no views to supply, a regular empty framebuffer
 * describes the same pass. Leave render pass, draws and encoder untouched. */
static inline bool mc7_witcher_plain_fb(const VkFramebufferCreateInfo *ci,
                                        VkFramebufferCreateInfo *plain){
    if(!ci||!plain||ci->sType!=VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO||
       ci->flags!=VK_FRAMEBUFFER_CREATE_IMAGELESS_BIT||ci->attachmentCount||
       ci->pAttachments||!ci->pNext)return false;
    const VkFramebufferAttachmentsCreateInfo *fa=ci->pNext;
    if(fa->sType!=VK_STRUCTURE_TYPE_FRAMEBUFFER_ATTACHMENTS_CREATE_INFO||
       fa->pNext||fa->attachmentImageInfoCount)return false;
    const char *build=getenv("DM_BUILD_COMMIT"),*pack=getenv("PN_BUILD_ID");
    const char *opt=getenv("MC7_WITCHER_EMPTY_FB");
    if((!p1_host_20(build)&&!p1_host_portable(build))||!p1_title("/01003D100E9C6000")||
       (opt&&!strcmp(opt,"0"))||!pack||
       (strcasecmp(pack,"4bc4a8a814fd46a4831b3aa8e689886b")&&
        strcasecmp(pack,"4bc4a8a814fd46a4831b3aa8e689886b0104c339000000000000000000000000")))
        return false;
    *plain=*ci;
    plain->pNext=NULL;
    plain->flags=0;
    return true;
}
