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
/* P63 (118.40.115): a transfer the ETC2/EAC copy of a BC texture cannot
 * take is left out on its own. Until 114 it failed the whole command
 * buffer (vkEndCommandBuffer error): NXNative 0.1.11 then drops that part
 * of the frame and its fence never comes. MC7_ETC_STRICT=1 restores it. */
static bool p63_etc_strict(void){
    static atomic_int on=-1;
    int o=atomic_load_explicit(&on,memory_order_relaxed);
    if(o<0){const char *e=getenv("MC7_ETC_STRICT");o=e&&!strcmp(e,"1");atomic_store(&on,o);}
    return o!=0;
}
static uint64_t r32_reject(VkCommandBuffer cb,const char *op,VkImage src,VkImage dst){
    uint64_t n=atomic_fetch_add(&r32_etc_rejected,1)+1;
    VkFormat fmt=dst?bc_find_image(dst):VK_FORMAT_UNDEFINED;
    if(!fmt&&src)fmt=bc_find_image(src);
    const bool strict=p63_etc_strict();
    if(n<=32||!(n&1023u))LOGE("R42 ETC incompatible %s src=%p dst=%p fmt=%d rejected=%llu: %s",op,
      (void *)(uintptr_t)src,(void *)(uintptr_t)dst,fmt,(unsigned long long)n,
      strict?"command buffer failed":"this transfer skipped");
    if(strict)bc_record_error(bc_find_cmd(cb),VK_ERROR_FORMAT_NOT_SUPPORTED,fmt);
    return n;
}
#include "mc7_cv12_copy.h"
static bool cv12_expanded_image(VkImage image){
    return cv7_astc_only()&&cv12_active_compat_format(bc_find_image(image))!=VK_FORMAT_UNDEFINED;
}
static bool r32_copy_compatible(VkImage src,VkImage dst){
    if(cv12_expanded_image(src)||cv12_expanded_image(dst)){
        /* P89: a decoded BC7 texture and its sRGB twin hold the same R8G8B8A8 bytes */
        const VkFormat a=bc_find_image(src),b=bc_find_image(dst);
        return a==b||(cv12_active_compat_format(a)&&cv12_active_compat_format(b)&&cv12_compat_mode(a)==cv12_compat_mode(b));
    }
    VkFormat a=r32_image_etc(src),b=r32_image_etc(dst);
    unsigned am=9u,bm=9u;
    if(r44_is_astc(a)&&r44_is_astc(b)){
        am=r45_astc_codec(bc_find_image(src));bm=r45_astc_codec(bc_find_image(dst));
    }
    if(!cv12_copy_compatible(a,b,am,bm))return false;
    if(a!=b){
        static atomic_uint reports;
        if(atomic_fetch_add_explicit(&reports,1,memory_order_relaxed)<8)
            LOGI("CV2P12 compatible encoded block copy src_native=%d dst_native=%d",a,b);
    }
    return true;
}
static struct bc_image r32_copy_image_info(VkDevice dev,VkImage image){
    const struct bc_image *i=bc_images[bc_image_bucket(image)];
    while(i&&(i->dev!=dev||i->image!=image))i=i->next;
    return i?*i:(struct bc_image){0};
}
static bool p40_fc_blit_end(const struct bc_image *image,VkImageSubresourceLayers sub,
    VkOffset3D offset,VkExtent3D extent,VkOffset3D *end){
    if(sub.aspectMask!=VK_IMAGE_ASPECT_COLOR_BIT||sub.mipLevel>=image->mip_levels||sub.mipLevel>=32||
       !sub.layerCount||sub.baseArrayLayer>=image->array_layers||
       sub.layerCount>image->array_layers-sub.baseArrayLayer||offset.x<0||offset.y<0||offset.z||
       !extent.width||!extent.height||extent.depth!=1)return false;
    uint32_t w=image->extent.width>>sub.mipLevel,h=image->extent.height>>sub.mipLevel;
    uint64_t x=(uint64_t)offset.x+extent.width,y=(uint64_t)offset.y+extent.height;
    if(x>(w?w:1)||y>(h?h:1)||x>INT32_MAX||y>INT32_MAX)return false;
    *end=(VkOffset3D){(int32_t)x,(int32_t)y,1};
    return true;
}
static bool p40_fc_decode_blit(VkCommandBuffer cb,VkImage src,VkImageLayout sl,
    VkImage dst,VkImageLayout dl,uint32_t count,const VkImageCopy *regions){
    if(!count||count>64||!regions||src==dst||
       (sl!=VK_IMAGE_LAYOUT_GENERAL&&sl!=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL)||
       (dl!=VK_IMAGE_LAYOUT_GENERAL&&dl!=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL))return false;
    const struct bc_cmd *cmd=bc_find_cmd(cb);
    if(!cmd||(atomic_load_explicit(&p40_fc_etc_device,memory_order_acquire)!=cmd->dev&&
              atomic_load_explicit(&p63_blit_device,memory_order_acquire)!=cmd->dev))return false;
    pthread_mutex_lock(&r47_image_mu);
    struct bc_image a=r32_copy_image_info(cmd->dev,src),b=r32_copy_image_info(cmd->dev,dst);
    pthread_mutex_unlock(&r47_image_mu);
    unsigned modes=atomic_load_explicit(&p40_fc_etc_blit_modes,memory_order_relaxed);
    if(!(modes&p40_fc_etc_blit_mode(a.format))||a.format!=b.format||!a.etc_format||
       a.native_format!=r32_etc_format(a.format)||b.etc_format||b.native_format!=VK_FORMAT_R8G8B8A8_UNORM||
       a.type!=VK_IMAGE_TYPE_2D||b.type!=VK_IMAGE_TYPE_2D||
       !(a.usage&VK_IMAGE_USAGE_TRANSFER_SRC_BIT)||!(b.usage&VK_IMAGE_USAGE_TRANSFER_DST_BIT))return false;
    VkImageBlit blits[64];
    for(uint32_t i=0;i<count;i++){
        const VkImageCopy *p=regions+i;
        VkOffset3D src_end,dst_end;
        if(p->srcSubresource.layerCount!=p->dstSubresource.layerCount||
           !p40_fc_blit_end(&a,p->srcSubresource,p->srcOffset,p->extent,&src_end)||
           !p40_fc_blit_end(&b,p->dstSubresource,p->dstOffset,p->extent,&dst_end))return false;
        blits[i]=(VkImageBlit){p->srcSubresource,{p->srcOffset,src_end},p->dstSubresource,{p->dstOffset,dst_end}};
    }
    /* NXNative 0.1.11 orders these image transfers with the broad transfer
     * or all-commands scopes, which cover both copy and blit. */
    PFN_vkCmdBlitImage fn=(PFN_vkCmdBlitImage)r56_cached_proc(cmd->dev,"vkCmdBlitImage");
    if(!fn)return false;
    fn(cb,src,sl,dst,dl,count,blits,VK_FILTER_NEAREST);
    atomic_fetch_add_explicit(&p40_fc_etc_decode_blits,count,memory_order_relaxed);
    return true;
}
static void r32_reject_copy(VkCommandBuffer cb,const char *op,VkImage src,VkImage dst,
    VkImageLayout sl,VkImageLayout dl,uint32_t count,const VkImageCopy *first){
    uint64_t rejected=r32_reject(cb,op,src,dst);
    const struct bc_cmd *cmd=bc_find_cmd(cb);
    if(rejected>256||!cmd||(atomic_load_explicit(&p40_fc_etc_device,memory_order_relaxed)!=cmd->dev&&
                            atomic_load_explicit(&p63_blit_device,memory_order_relaxed)!=cmd->dev))return;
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
    if(cv12_expanded_image(src)){bc_record_error(bc_find_cmd(cb),VK_ERROR_FORMAT_NOT_SUPPORTED,bc_find_image(src));return;}
    if(r32_image_etc(src)){r32_reject(cb,"readback",src,VK_NULL_HANDLE);return;}
    PFN_vkCmdCopyImageToBuffer fn=atomic_load(&r32_native_readback);if(fn)fn(cb,src,layout,dst,n,regions);
}
/* P42 (118.40.80): Unreal's runtime virtual textures (Sparking! ZERO's
 * ground and rocks) compress their pages on the GPU into a 32-bit integer
 * image, and the host copies that into the block-compressed texture (its
 * "bc alias sync"). Here a BC texture is held decoded (RGBA8, RG8 or R8),
 * so the plain image copy wrote raw block bits into it: black ground with
 * blue noise and yellow squares. The blocks are read back into scratch and
 * go through the same GPU decoder as a buffer upload. */
static atomic_uint_fast64_t mc7_bcimg_copies,mc7_bcimg_parts,p63_bcimg_etc;
/* P56 (118.40.107): DRAGON BALL Sparking! ZERO's 4488x4488 virtual texture
 * went through P42 in ten 2 MiB parts, each behind a drain of all commands,
 * and its decoder's source barriers drained all commands again (about 4 s
 * of GPU time once per session in 105 and 106). After MaliPeanutGPT's
 * scoped transfer barriers (DM_VK_MALI_BAR_OPT): an 8 MiB stage (three
 * parts) and barriers scoped to the transfers and decodes that touch the
 * private scratch. The host's own barrier before its copy still orders the
 * game's writes. MC7_P42_FAST=0 restores the 106 recording. */
static bool p56_p42_fast(void){
    static atomic_int on=-1;
    int o=atomic_load(&on);
    if(o<0){
        const char *e=getenv("MC7_P42_FAST");
        o=!e||strcmp(e,"0");
        atomic_store(&on,o);
        LOGI("P56 P42 scoped barriers and 8 MiB stage: %s (MC7_P42_FAST=0 off)",o?"on":"off");
    }
    return o!=0;
}
static bool mc7_bc_copy_from_image(VkCommandBuffer cb,VkImage src,VkImageLayout sl,VkImage dst,VkImageLayout dl,uint32_t n,const VkImageCopy *regions){
    /* P63 (118.40.115): into an ETC2/EAC (or ASTC) texture too. The blocks
     * read back are guest BC blocks either way; bc_copy then transcodes
     * them on the GPU exactly as for a buffer upload into that texture. */
    VkFormat etc=VK_FORMAT_UNDEFINED,fmt=bc_find_image_pair(dst,&etc);
    if(!panvk_format_is_bc(fmt))return false;
    if(panvk_format_is_bc(bc_find_image(src))||r32_image_etc(src)!=VK_FORMAT_UNDEFINED)return false;
    struct bc_cmd *c=bc_find_cmd(cb);
    if(!c||!n||!regions)return false;
    if(c->overflow||c->simultaneous||c->error)return true;   /* raw block bits are worse than no copy */
    PFN_vkCmdCopyImageToBuffer rb=atomic_load(&r32_native_readback);
    if(!rb)rb=(PFN_vkCmdCopyImageToBuffer)r56_cached_proc(c->dev,"vkCmdCopyImageToBuffer");
    struct bc_device *d=c->decoder;if(!d)c->decoder=d=bc_init(c->dev);
    if(!rb||!d||!d->bar){bc_record_error(c,VK_ERROR_FEATURE_NOT_PRESENT,fmt);return true;}
    pthread_mutex_lock(&r47_image_mu);
    struct bc_image si=r32_copy_image_info(c->dev,src),di=r32_copy_image_info(c->dev,dst);
    pthread_mutex_unlock(&r47_image_mu);
    const bool fast=p56_p42_fast();
    const uint64_t blk=panvk_bc_block_size(fmt),limit=fast?BC_MAX_BYTES:2ull<<20;
    uint64_t stage=limit;
    if(cv7_astc_only()){
        if(cv12_alias_block_bytes(si.native_format)!=blk||
           !(si.usage&VK_IMAGE_USAGE_TRANSFER_SRC_BIT)||
           !(di.usage&VK_IMAGE_USAGE_TRANSFER_DST_BIT)){
            bc_record_error(c,VK_ERROR_FORMAT_NOT_SUPPORTED,fmt);return true;
        }
        stage=0;
        for(uint32_t i=0;i<n;i++){
            const VkImageCopy *g=regions+i;
            uint32_t sm=g->srcSubresource.mipLevel,dm=g->dstSubresource.mipLevel;
            uint32_t layers=g->srcSubresource.layerCount;
            uint32_t sa=g->srcSubresource.baseArrayLayer,da=g->dstSubresource.baseArrayLayer;
            uint64_t need=cv12_alias_stage((uint64_t)g->extent.width*blk,g->extent.height,limit);
            if(!need||sm>=si.mip_levels||dm>=di.mip_levels||!layers||
               layers!=g->dstSubresource.layerCount||
               sa>=si.array_layers||layers>si.array_layers-sa||
               da>=di.array_layers||layers>di.array_layers-da||
               (g->extent.depth>1&&layers>1)||
               si.type!=di.type||
               !cv12_alias_shape(si.type,g->srcSubresource,g->srcOffset,g->extent.depth)||
               !cv12_alias_shape(di.type,g->dstSubresource,g->dstOffset,g->extent.depth)||
               !cv12_alias_offsets_fit(g->srcOffset,g->extent,false)||
               !cv12_alias_offsets_fit(g->dstOffset,g->extent,true)||
               g->srcSubresource.aspectMask!=VK_IMAGE_ASPECT_COLOR_BIT||
               g->dstSubresource.aspectMask!=VK_IMAGE_ASPECT_COLOR_BIT||
               !cv12_alias_axis(si.extent.width,sm,g->srcOffset.x,g->extent.width)||
               !cv12_alias_axis(si.extent.height,sm,g->srcOffset.y,g->extent.height)||
               !cv12_alias_axis(si.extent.depth,sm,g->srcOffset.z,g->extent.depth)||
               !cv12_alias_dst_axis(di.extent.width,dm,g->dstOffset.x,g->extent.width)||
               !cv12_alias_dst_axis(di.extent.height,dm,g->dstOffset.y,g->extent.height)||
               !cv12_alias_axis(di.extent.depth,dm,g->dstOffset.z,g->extent.depth)){
                bc_record_error(c,VK_ERROR_FORMAT_NOT_SUPPORTED,fmt);return true;
            }
            if(need>stage)stage=need;
        }
        if(fast&&mc7_db114()&&p1_host_0221(getenv("DM_BUILD_COMMIT"))&&
           si.type==VK_IMAGE_TYPE_2D&&si.native_format==VK_FORMAT_R32G32B32A32_UINT&&
           (fmt==VK_FORMAT_BC3_UNORM_BLOCK||fmt==VK_FORMAT_BC3_SRGB_BLOCK)&&
           r44_is_astc(etc)&&r45_astc_pipe(fmt)&&d->pipe[r45_astc_pipe(fmt)]&&
           atomic_load(&bc_native_copy)&&!p56_own_src){
            struct mc7_rvt_read raw={.read=rb,.src=src,.layout=sl};
            VkBufferImageCopy out[32];
            if(mc7_rvt_tiles(regions,n,di.extent,BC_MAX_BYTES,raw.in,out)){
                /* Same decoder and transfer-to-compute dependency. Read the
                 * block image directly into the command-local decoder buffer. */
                bc_copy_batch_impl(cb,VK_NULL_HANDLE,dst,dl,n,out,fmt,c,true,true,&raw);
                static atomic_uint reports;
                if(!c->error&&atomic_fetch_add(&reports,1)<4)
                    LOGI("MC7 151 direct RVT BC3 to ASTC regions=%u",n);
                return true;
            }
        }
    }
    struct bc_temp *t=NULL;
    VkResult r=bc_temp_alloc(c,d,stage,&t);
    if(r){bc_record_error(c,r,fmt);return true;}
    /* out of the scratch list while in use: the decoder picks its own */
    for(struct bc_temp **pp=&c->temps;*pp;pp=&(*pp)->next)if(*pp==t){*pp=t->next;t->next=NULL;break;}
    uint64_t parts=0;
    for(uint32_t i=0;i<n&&!c->error;i++){
        const VkImageCopy *g=&regions[i];
        uint32_t bw=g->extent.width,bh=g->extent.height,bd=g->extent.depth,layers=g->srcSubresource.layerCount;
        if(!bw||!bh||!bd||!layers||g->dstSubresource.layerCount!=layers||(bd>1&&layers>1)||
           g->srcSubresource.aspectMask!=VK_IMAGE_ASPECT_COLOR_BIT||g->dstSubresource.aspectMask!=VK_IMAGE_ASPECT_COLOR_BIT||
           g->dstOffset.x<0||g->dstOffset.y<0||g->dstOffset.x%4||g->dstOffset.y%4||(uint64_t)bw*blk>stage){
            bc_record_error(c,VK_ERROR_FORMAT_NOT_SUPPORTED,fmt);break;}
        uint32_t mip=g->dstSubresource.mipLevel;
        if(mip>=32u||(di.mip_levels&&mip>=di.mip_levels)){
            bc_record_error(c,VK_ERROR_FORMAT_NOT_SUPPORTED,fmt);break;
        }
        uint64_t mw=di.extent.width?cv12_mip_dim(di.extent.width,mip):(uint64_t)bw*4;
        uint64_t mh=di.extent.height?cv12_mip_dim(di.extent.height,mip):(uint64_t)bh*4;
        uint64_t row=(uint64_t)bw*blk,step=stage/row;
        for(uint32_t l=0;l<layers&&!c->error;l++)for(uint32_t z=0;z<bd&&!c->error;z++)for(uint64_t y=0;y<bh&&!c->error;y+=step){
            uint32_t h=(uint32_t)(bh-y<step?bh-y:step);
            if(t->used){
                VkBufferMemoryBarrier b={.sType=VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER,.srcAccessMask=VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT,
                    .dstAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT,.srcQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED,.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED,
                    .buffer=t->buf,.offset=0,.size=VK_WHOLE_SIZE};
                /* P56: only transfers (readback, the decoder's copy) and the
                 * decoder's compute touch this scratch: no drain of all commands */
                d->bar(cb,fast?VK_PIPELINE_STAGE_TRANSFER_BIT|VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT:VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                    VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,NULL,1,&b,0,NULL);
            }
            VkBufferImageCopy in={.bufferOffset=0,
                .imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,g->srcSubresource.mipLevel,g->srcSubresource.baseArrayLayer+(layers>1?l:0),1},
                .imageOffset={g->srcOffset.x,g->srcOffset.y+(int32_t)y,g->srcOffset.z+(int32_t)z},.imageExtent={bw,h,1}};
            rb(cb,src,sl,t->buf,1,&in);
            t->used=true;
            int64_t dx=g->dstOffset.x,dy=g->dstOffset.y+4*(int64_t)y;
            uint64_t tw=(uint64_t)bw*4,th=(uint64_t)h*4;
            if((uint64_t)dx>=mw||(uint64_t)dy>=mh)continue;
            if(dx+tw>mw)tw=mw-dx;
            if(dy+th>mh)th=mh-dy;
            VkBufferImageCopy out={.bufferOffset=0,.bufferRowLength=bw*4,.bufferImageHeight=h*4,
                .imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,mip,g->dstSubresource.baseArrayLayer+(layers>1?l:0),1},
                .imageOffset={(int32_t)dx,(int32_t)dy,g->dstOffset.z+(int32_t)z},.imageExtent={(uint32_t)tw,(uint32_t)th,1}};
            p56_own_src=fast;
            bc_copy(cb,t->buf,dst,dl,1,&out);
            p56_own_src=false;
            parts++;
        }
    }
    t->next=c->temps;c->temps=t;
    uint64_t k=atomic_fetch_add_explicit(&mc7_bcimg_copies,1,memory_order_relaxed)+1;
    uint64_t pt=atomic_fetch_add_explicit(&mc7_bcimg_parts,parts,memory_order_relaxed)+parts;
    uint64_t ke=etc?atomic_fetch_add_explicit(&p63_bcimg_etc,1,memory_order_relaxed)+1:atomic_load_explicit(&p63_bcimg_etc,memory_order_relaxed);
    if(k<=4||!(k&255u))LOGI("P42 integer image into a BC texture decoded on the GPU: %llu copies (%llu into ETC2/EAC), %llu parts (fmt %d, last %u regions)",
        (unsigned long long)k,(unsigned long long)ke,(unsigned long long)pt,fmt,n);
    return true;
}
static VKAPI_ATTR void VKAPI_CALL r32_copy_image(VkCommandBuffer cb,VkImage src,VkImageLayout sl,VkImage dst,VkImageLayout dl,uint32_t n,const VkImageCopy *regions){
    if(mc7_bc_copy_from_image(cb,src,sl,dst,dl,n,regions))return;
    if(!r32_copy_compatible(src,dst)){
        if(!p40_fc_decode_blit(cb,src,sl,dst,dl,n,regions))r32_reject_copy(cb,"copy image",src,dst,sl,dl,n,regions);
        return;
    }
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
    if(cv12_expanded_image(info->srcImage)){bc_record_error(bc_find_cmd(cb),VK_ERROR_FORMAT_NOT_SUPPORTED,bc_find_image(info->srcImage));return;}
    if(r32_image_etc(info->srcImage)){r32_reject(cb,"readback2",info->srcImage,VK_NULL_HANDLE);return;}
    PFN_vkCmdCopyImageToBuffer2 fn=atomic_load(&r32_native_readback2);if(fn)fn(cb,info);
}
static VKAPI_ATTR void VKAPI_CALL r32_copy_image2(VkCommandBuffer cb,const VkCopyImageInfo2 *info){
    if(!info)return;
    if(!info->pNext&&info->pRegions&&info->regionCount&&info->regionCount<=64){
        VkImageCopy rg[64];uint32_t m=0;
        for(;m<info->regionCount;m++){const VkImageCopy2 *q=info->pRegions+m;if(q->pNext)break;
            rg[m]=(VkImageCopy){q->srcSubresource,q->srcOffset,q->dstSubresource,q->dstOffset,q->extent};}
        if(m==info->regionCount&&mc7_bc_copy_from_image(cb,info->srcImage,info->srcImageLayout,info->dstImage,info->dstImageLayout,m,rg))return;
    }
    if(!r32_copy_compatible(info->srcImage,info->dstImage)){
        VkImageCopy first={0};
        const VkImageCopy2 *p=info->regionCount?info->pRegions:NULL;
        if(p)first=(VkImageCopy){p->srcSubresource,p->srcOffset,p->dstSubresource,p->dstOffset,p->extent};
        if(p&&!info->pNext&&info->regionCount<=64){
            VkImageCopy regions[64];
            uint32_t n=0;
            for(;n<info->regionCount;n++){
                const VkImageCopy2 *r=p+n;
                if(r->pNext)break;
                regions[n]=(VkImageCopy){r->srcSubresource,r->srcOffset,r->dstSubresource,r->dstOffset,r->extent};
            }
            if(n==info->regionCount&&p40_fc_decode_blit(cb,info->srcImage,info->srcImageLayout,
                info->dstImage,info->dstImageLayout,n,regions))return;
        }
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
