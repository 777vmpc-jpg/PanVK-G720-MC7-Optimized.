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
static uint64_t r32_reject(VkCommandBuffer cb,const char *op,VkImage src,VkImage dst){
    uint64_t n=atomic_fetch_add(&r32_etc_rejected,1)+1;
    if(n<=32)LOGE("R42 ETC incompatible %s src=%p dst=%p rejected=%llu",op,
      (void *)(uintptr_t)src,(void *)(uintptr_t)dst,(unsigned long long)n);
    VkFormat fmt=dst?bc_find_image(dst):VK_FORMAT_UNDEFINED;
    if(!fmt&&src)fmt=bc_find_image(src);
    bc_record_error(bc_find_cmd(cb),VK_ERROR_FORMAT_NOT_SUPPORTED,fmt);
    return n;
}
static VkFormat r32_etc_copy_format(VkFormat format){
    /* Image copies transfer encoded blocks, so the sRGB twin has the
     * same bytes and block extent as the corresponding UNORM format. */
    switch(format){
    case VK_FORMAT_ETC2_R8G8B8A1_SRGB_BLOCK:return VK_FORMAT_ETC2_R8G8B8A1_UNORM_BLOCK;
    case VK_FORMAT_ETC2_R8G8B8A8_SRGB_BLOCK:return VK_FORMAT_ETC2_R8G8B8A8_UNORM_BLOCK;
    default:return format;
    }
}
static bool r32_copy_compatible(VkImage src,VkImage dst){
    VkFormat a=r32_image_etc(src),b=r32_image_etc(dst);
    if(r32_etc_copy_format(a)!=r32_etc_copy_format(b))return false;
    if(a!=b){
        static atomic_uint reports;
        if(atomic_fetch_add_explicit(&reports,1,memory_order_relaxed)<8)
            LOGI("P40 ETC2 compatible block copy src_native=%d dst_native=%d",a,b);
    }
    if(r44_is_astc(a))return r42_etc_mode(bc_find_image(src))==r42_etc_mode(bc_find_image(dst));
    return true;
}
static struct bc_image r32_copy_image_info(VkDevice dev,VkImage image){
    const struct bc_image *i=bc_images[bc_image_bucket(image)];
    while(i&&(i->dev!=dev||i->image!=image))i=i->next;
    return i?*i:(struct bc_image){0};
}
static void r32_reject_copy(VkCommandBuffer cb,const char *op,VkImage src,VkImage dst,
    VkImageLayout sl,VkImageLayout dl,uint32_t count,const VkImageCopy *first){
    uint64_t rejected=r32_reject(cb,op,src,dst);
    const struct bc_cmd *cmd=bc_find_cmd(cb);
    if(rejected>256||!cmd||atomic_load_explicit(&p40_fc_copy_trace_device,memory_order_relaxed)!=cmd->dev)return;
    pthread_mutex_lock(&r47_image_mu);
    struct bc_image a=r32_copy_image_info(cmd->dev,src),b=r32_copy_image_info(cmd->dev,dst);
    pthread_mutex_unlock(&r47_image_mu);
    LOGI("P40 FC ETC copy rejected=%llu op=%s regions=%u src=%p guest=%d native=%d image=%ux%ux%u mips=%u layers=%u usage=0x%x flags=0x%x layout=%d dst=%p guest=%d native=%d image=%ux%ux%u mips=%u layers=%u usage=0x%x flags=0x%x layout=%d",
        (unsigned long long)rejected,op,count,(void *)(uintptr_t)src,a.format?a.format:a.native_format,a.native_format,
        a.extent.width,a.extent.height,a.extent.depth,a.mip_levels,a.array_layers,a.usage,a.flags,sl,
        (void *)(uintptr_t)dst,b.format?b.format:b.native_format,b.native_format,
        b.extent.width,b.extent.height,b.extent.depth,b.mip_levels,b.array_layers,b.usage,b.flags,dl);
    if(count&&first)LOGI("P40 FC ETC copy region rejected=%llu extent=%ux%ux%u src_offset=%d,%d,%d src_mip=%u src_layers=%u+%u src_aspect=0x%x dst_offset=%d,%d,%d dst_mip=%u dst_layers=%u+%u dst_aspect=0x%x",
        (unsigned long long)rejected,first->extent.width,first->extent.height,first->extent.depth,
        first->srcOffset.x,first->srcOffset.y,first->srcOffset.z,first->srcSubresource.mipLevel,
        first->srcSubresource.baseArrayLayer,first->srcSubresource.layerCount,first->srcSubresource.aspectMask,
        first->dstOffset.x,first->dstOffset.y,first->dstOffset.z,first->dstSubresource.mipLevel,
        first->dstSubresource.baseArrayLayer,first->dstSubresource.layerCount,first->dstSubresource.aspectMask);
}
static VKAPI_ATTR void VKAPI_CALL r32_readback(VkCommandBuffer cb,VkImage src,VkImageLayout layout,VkBuffer dst,uint32_t n,const VkBufferImageCopy *regions){
    if(r32_image_etc(src)){r32_reject(cb,"readback",src,VK_NULL_HANDLE);return;}
    PFN_vkCmdCopyImageToBuffer fn=atomic_load(&r32_native_readback);if(fn)fn(cb,src,layout,dst,n,regions);
}
static VKAPI_ATTR void VKAPI_CALL r32_copy_image(VkCommandBuffer cb,VkImage src,VkImageLayout sl,VkImage dst,VkImageLayout dl,uint32_t n,const VkImageCopy *regions){
    if(!r32_copy_compatible(src,dst)){r32_reject_copy(cb,"copy image",src,dst,sl,dl,n,regions);return;}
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
    if(!r32_copy_compatible(info->srcImage,info->dstImage)){
        VkImageCopy first={0};
        const VkImageCopy2 *p=info->regionCount?info->pRegions:NULL;
        if(p)first=(VkImageCopy){p->srcSubresource,p->srcOffset,p->dstSubresource,p->dstOffset,p->extent};
        r32_reject_copy(cb,"copy image2",info->srcImage,info->dstImage,info->srcImageLayout,
            info->dstImageLayout,info->regionCount,p?&first:NULL);
        return;
    }
    PFN_vkCmdCopyImage2 fn=atomic_load(&r32_native_copy_image2);if(fn)fn(cb,info);
}
static VKAPI_ATTR void VKAPI_CALL r32_blit2(VkCommandBuffer cb,const VkBlitImageInfo2 *info){
    if(!info)return;
    if(r32_image_etc(info->srcImage)||r32_image_etc(info->dstImage)){r32_reject(cb,"blit2",info->srcImage,info->dstImage);return;}
    PFN_vkCmdBlitImage2 fn=atomic_load(&r32_native_blit2);if(fn)fn(cb,info);
}
