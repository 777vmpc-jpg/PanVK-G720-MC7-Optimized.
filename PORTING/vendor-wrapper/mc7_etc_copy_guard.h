/* SPDX-License-Identifier: GPL-3.0-or-later
 * Do not return ETC2 bytes as guest BC1 bytes.
 */
static _Atomic(PFN_vkCmdCopyImageToBuffer) r32_native_readback;
static _Atomic(PFN_vkCmdCopyImage) r32_native_copy_image;
static _Atomic(PFN_vkCmdBlitImage) r32_native_blit;
static _Atomic(PFN_vkCmdClearColorImage) r32_native_clear;
static _Atomic(PFN_vkCmdCopyBufferToImage2) r32_native_upload2;
static _Atomic(PFN_vkCmdCopyImageToBuffer2) r32_native_readback2;
static _Atomic(PFN_vkCmdCopyImage2) r32_native_copy_image2;
static _Atomic(PFN_vkCmdBlitImage2) r32_native_blit2;
static void r32_reject(VkCommandBuffer cb,const char *op,VkImage src,VkImage dst){
    uint64_t n=atomic_fetch_add(&r32_etc_rejected,1)+1;
    if(n<=32)LOGE("R42 ETC incompatible %s src=%p dst=%p rejected=%llu",op,
      (void *)(uintptr_t)src,(void *)(uintptr_t)dst,(unsigned long long)n);
    bc_record_error(bc_find_cmd(cb),VK_ERROR_FORMAT_NOT_SUPPORTED,VK_FORMAT_BC1_RGBA_UNORM_BLOCK);
}
static bool r32_copy_compatible(VkImage src,VkImage dst){
    VkFormat a=r32_image_etc(src),b=r32_image_etc(dst);
    if(a!=b)return false;
    if(r44_is_astc(a))return r42_etc_mode(bc_find_image(src))==r42_etc_mode(bc_find_image(dst));
    return true;
}
static VKAPI_ATTR void VKAPI_CALL r32_readback(VkCommandBuffer cb,VkImage src,VkImageLayout layout,VkBuffer dst,uint32_t n,const VkBufferImageCopy *regions){
    if(r32_image_etc(src)){r32_reject(cb,"readback",src,VK_NULL_HANDLE);return;}
    PFN_vkCmdCopyImageToBuffer fn=atomic_load(&r32_native_readback);if(fn)fn(cb,src,layout,dst,n,regions);
}
static VKAPI_ATTR void VKAPI_CALL r32_copy_image(VkCommandBuffer cb,VkImage src,VkImageLayout sl,VkImage dst,VkImageLayout dl,uint32_t n,const VkImageCopy *regions){
    if(!r32_copy_compatible(src,dst)){r32_reject(cb,"copy image",src,dst);return;}
    PFN_vkCmdCopyImage fn=atomic_load(&r32_native_copy_image);if(fn)fn(cb,src,sl,dst,dl,n,regions);
}
static VKAPI_ATTR void VKAPI_CALL r32_blit(VkCommandBuffer cb,VkImage src,VkImageLayout sl,VkImage dst,VkImageLayout dl,uint32_t n,const VkImageBlit *regions,VkFilter filter){
    if(r32_image_etc(src)||r32_image_etc(dst)){r32_reject(cb,"blit",src,dst);return;}
    PFN_vkCmdBlitImage fn=atomic_load(&r32_native_blit);if(fn)fn(cb,src,sl,dst,dl,n,regions,filter);
}
static VKAPI_ATTR void VKAPI_CALL r32_clear(VkCommandBuffer cb,VkImage img,VkImageLayout layout,const VkClearColorValue *color,uint32_t n,const VkImageSubresourceRange *ranges){
    if(r32_image_etc(img)){r32_reject(cb,"clear",VK_NULL_HANDLE,img);return;}
    PFN_vkCmdClearColorImage fn=atomic_load(&r32_native_clear);if(fn)fn(cb,img,layout,color,n,ranges);
}
static VKAPI_ATTR void VKAPI_CALL r32_upload2(VkCommandBuffer cb,const VkCopyBufferToImageInfo2 *info){
    if(!info)return;
    VkFormat fmt=bc_find_image(info->dstImage);
    if(!fmt){
        PFN_vkCmdCopyBufferToImage2 fn=atomic_load(&r32_native_upload2);if(fn)fn(cb,info);return;
    }
    if(info->pNext||!info->pRegions||!info->regionCount||info->regionCount>256||!atomic_load(&bc_native_copy)){
        r32_reject(cb,"upload2 parameters",VK_NULL_HANDLE,info->dstImage);return;
    }
    VkBufferImageCopy regions[256];
    for(uint32_t i=0;i<info->regionCount;i++){
        const VkBufferImageCopy2 *p=&info->pRegions[i];
        if(p->pNext){r32_reject(cb,"upload2 extension",VK_NULL_HANDLE,info->dstImage);return;}
        regions[i]=(VkBufferImageCopy){.bufferOffset=p->bufferOffset,.bufferRowLength=p->bufferRowLength,.bufferImageHeight=p->bufferImageHeight,.imageSubresource=p->imageSubresource,.imageOffset=p->imageOffset,.imageExtent=p->imageExtent};
    }
    bc_copy(cb,info->srcBuffer,info->dstImage,info->dstImageLayout,info->regionCount,regions);
}
static VKAPI_ATTR void VKAPI_CALL r32_readback2(VkCommandBuffer cb,const VkCopyImageToBufferInfo2 *info){
    if(!info)return;
    if(r32_image_etc(info->srcImage)){r32_reject(cb,"readback2",info->srcImage,VK_NULL_HANDLE);return;}
    PFN_vkCmdCopyImageToBuffer2 fn=atomic_load(&r32_native_readback2);if(fn)fn(cb,info);
}
static VKAPI_ATTR void VKAPI_CALL r32_copy_image2(VkCommandBuffer cb,const VkCopyImageInfo2 *info){
    if(!info)return;
    if(!r32_copy_compatible(info->srcImage,info->dstImage)){r32_reject(cb,"copy image2",info->srcImage,info->dstImage);return;}
    PFN_vkCmdCopyImage2 fn=atomic_load(&r32_native_copy_image2);if(fn)fn(cb,info);
}
static VKAPI_ATTR void VKAPI_CALL r32_blit2(VkCommandBuffer cb,const VkBlitImageInfo2 *info){
    if(!info)return;
    if(r32_image_etc(info->srcImage)||r32_image_etc(info->dstImage)){r32_reject(cb,"blit2",info->srcImage,info->dstImage);return;}
    PFN_vkCmdBlitImage2 fn=atomic_load(&r32_native_blit2);if(fn)fn(cb,info);
}
