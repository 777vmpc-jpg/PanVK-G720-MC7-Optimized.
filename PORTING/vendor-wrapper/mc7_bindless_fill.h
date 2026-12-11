/* SPDX-License-Identifier: GPL-3.0-or-later
 * P40: every slot of the host's bindless tables holds a valid zero texture
 * (118.40.44).
 *
 * The host keeps the Switch texture, sampler and image pools in one
 * update-after-bind set (vka_tex.c bindless_init_once: binding 0 sampled
 * images, about 500,000; 1 samplers; 2 storage images), partially bound,
 * and writes a slot only when it makes that texture. A shader can read a
 * slot the host has not written yet (its own note on Hogwarts: textures
 * made a frame late). On PanVK and Turnip the set's descriptor memory comes
 * zeroed and robustness2 null descriptors read zero; the vendor driver has
 * no robustness2 (P5 audit: native=0, nullDescriptor=0) and an unwritten
 * descriptor is whatever its pool memory held. Here the set is filled, when
 * it is allocated, with a 1x1 zero RGBA8 image (2D view), a nearest clamp
 * sampler and the same image as storage; the host's own writes replace
 * them. Hogwarts by default; MC7_BINDLESS_FILL=0 off, 1 every title.
 */
#pragma once

static _Atomic(uintptr_t) p40_bl_layout;
static _Atomic(uintptr_t) p40_bl_set_h,p40_bl_zero_view,p40_bl_zero_img;   /* 118.40.93: the filled set, its zero view and image (mc7_bindless_guard.h) */
static uint32_t p40_bl_count[3];
static VkDescriptorType p40_bl_type[3];

static int p40_bl_on(void){
    static atomic_int on=-1;
    int o=atomic_load(&on);
    if(o>=0)return o;
    if(!nx_compat_mode())return 0;
    const char *e=getenv("MC7_BINDLESS_FILL");
    if(!e&&!getenv("DM_TEMP"))return 0;
    /* 118.40.93: FC 27 too (its crowd flickered where a pool slot held a stale or unwritten descriptor) */
    /* 118.40.112 (P60): Sparking! ZERO too. Its 111 screenshot has the World
     * Tournament stands without their crowd; without these two it had no
     * bindless fill and no guard, the FC 27 crowd's old fault (slots holding
     * an unwritten or destroyed view: no nullDescriptor on this Mali). */
    o=e?strcmp(e,"0")!=0:(p40_hogwarts_host(getenv("DM_BUILD_COMMIT"))||p1_title("/0100C49025D3E000")||
        (p1_host_recognized(getenv("DM_BUILD_COMMIT"))&&p1_title("/010035F022078000")));
    atomic_store(&on,o);
    LOGI("P40 bindless fill: %s (MC7_BINDLESS_FILL=0/1)",o?"on":"off");
    return o;
}
/* From vkCreateDescriptorSetLayout: is this the host's bindless layout? */
static void p40_bl_note(const VkDescriptorSetLayoutCreateInfo *ci,VkDescriptorSetLayout l){
    if(!ci||!(ci->flags&VK_DESCRIPTOR_SET_LAYOUT_CREATE_UPDATE_AFTER_BIND_POOL_BIT)||ci->bindingCount<2||ci->bindingCount>3)return;
    uint32_t cnt[3]={0};VkDescriptorType ty[3]={0};
    for(uint32_t i=0;i<ci->bindingCount;i++){
        const VkDescriptorSetLayoutBinding *b=&ci->pBindings[i];
        if(b->binding>2)return;
        cnt[b->binding]=b->descriptorCount;ty[b->binding]=b->descriptorType;
    }
    if(ty[0]!=VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE||cnt[0]<65536||ty[1]!=VK_DESCRIPTOR_TYPE_SAMPLER)return;
    if(!p40_bl_on())return;
    for(int i=0;i<3;i++){p40_bl_count[i]=cnt[i];p40_bl_type[i]=ty[i];}
    atomic_store(&p40_bl_layout,(uintptr_t)l);
    LOGI("P40 bindless fill: host tables found (%u textures, %u samplers, %u images)",cnt[0],cnt[1],cnt[2]);
}
/* P60 (118.40.112): where the push-descriptor emulation (mc7_push_emu.h, FC 27
 * and Hogwarts) does not sit over vkCreateDescriptorSetLayout, this does, so
 * the host's bindless layout is found there too (Sparking! ZERO). */
static VKAPI_ATTR VkResult VKAPI_CALL p60_create_dsl(VkDevice dev,const VkDescriptorSetLayoutCreateInfo *ci,
    const VkAllocationCallbacks *a,VkDescriptorSetLayout *out){
    PFN_vkCreateDescriptorSetLayout fn=(PFN_vkCreateDescriptorSetLayout)r56_cached_proc(dev,"vkCreateDescriptorSetLayout");
    if(!fn)return VK_ERROR_INITIALIZATION_FAILED;
    VkResult r=fn(dev,ci,a,out);
    if(r==VK_SUCCESS&&ci&&out)p40_bl_note(ci,*out);
    return r;
}
static bool p40_bl_memtype(VkDevice dev,uint32_t bits,uint32_t *out){
    bool ok=false;
    pthread_mutex_lock(&memory_lock);
    struct tracked_device *d=devices;
    while(d&&d->device!=dev)d=d->next;
    for(uint32_t i=0;d&&i<d->memory.memoryTypeCount&&!ok;i++)
        if((bits&(1u<<i))&&(d->memory.memoryTypes[i].propertyFlags&VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT)){*out=i;ok=true;}
    pthread_mutex_unlock(&memory_lock);
    return ok;
}
static void p40_bl_fill(VkDevice dev,VkDescriptorSet set){
    #define P40_BL_PROC(n) PFN_##n n##_=(PFN_##n)r56_cached_proc(dev,#n)
    P40_BL_PROC(vkCreateImage);P40_BL_PROC(vkGetImageMemoryRequirements);P40_BL_PROC(vkAllocateMemory);
    P40_BL_PROC(vkBindImageMemory);P40_BL_PROC(vkMapMemory);P40_BL_PROC(vkUnmapMemory);
    P40_BL_PROC(vkCreateImageView);P40_BL_PROC(vkCreateSampler);P40_BL_PROC(vkUpdateDescriptorSets);
    #undef P40_BL_PROC
    if(!vkCreateImage_||!vkGetImageMemoryRequirements_||!vkAllocateMemory_||!vkBindImageMemory_||!vkMapMemory_||
       !vkUnmapMemory_||!vkCreateImageView_||!vkCreateSampler_||!vkUpdateDescriptorSets_)return;
    /* The zero texture: kept for the device's lifetime (one per process). */
    static VkImage img;static VkImageView view;static VkSampler samp;static VkDeviceMemory mem;
    if(!view){
        VkImageCreateInfo ic={.sType=VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,.imageType=VK_IMAGE_TYPE_2D,
            .format=VK_FORMAT_R8G8B8A8_UNORM,.extent={1,1,1},.mipLevels=1,.arrayLayers=1,.samples=VK_SAMPLE_COUNT_1_BIT,
            .tiling=VK_IMAGE_TILING_OPTIMAL,.usage=VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_STORAGE_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT,
            .sharingMode=VK_SHARING_MODE_EXCLUSIVE,.initialLayout=VK_IMAGE_LAYOUT_UNDEFINED};
        if(vkCreateImage_(dev,&ic,NULL,&img)!=VK_SUCCESS){LOGI("P40 bindless fill: zero image not made");return;}
        VkMemoryRequirements rq;vkGetImageMemoryRequirements_(dev,img,&rq);
        uint32_t mt=0;
        if(!p40_bl_memtype(dev,rq.memoryTypeBits,&mt)){LOGI("P40 bindless fill: no host-visible memory for the zero image");return;}
        VkMemoryAllocateInfo ai={.sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,.allocationSize=rq.size,.memoryTypeIndex=mt};
        if(vkAllocateMemory_(dev,&ai,NULL,&mem)!=VK_SUCCESS)return;
        void *p=NULL;
        if(vkMapMemory_(dev,mem,0,VK_WHOLE_SIZE,0,&p)==VK_SUCCESS&&p){memset(p,0,(size_t)rq.size);vkUnmapMemory_(dev,mem);}
        if(vkBindImageMemory_(dev,img,mem,0)!=VK_SUCCESS)return;
        VkImageViewCreateInfo vc={.sType=VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,.image=img,.viewType=VK_IMAGE_VIEW_TYPE_2D,
            .format=VK_FORMAT_R8G8B8A8_UNORM,.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1}};
        if(vkCreateImageView_(dev,&vc,NULL,&view)!=VK_SUCCESS){view=VK_NULL_HANDLE;return;}
        VkSamplerCreateInfo sc={.sType=VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,.magFilter=VK_FILTER_NEAREST,.minFilter=VK_FILTER_NEAREST,
            .mipmapMode=VK_SAMPLER_MIPMAP_MODE_NEAREST,.addressModeU=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
            .addressModeV=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,.addressModeW=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,.maxLod=0.25f};
        if(vkCreateSampler_(dev,&sc,NULL,&samp)!=VK_SUCCESS)samp=VK_NULL_HANDLE;
    }
    atomic_store(&p40_bl_zero_img,(uintptr_t)img);atomic_store(&p40_bl_zero_view,(uintptr_t)view);atomic_store(&p40_bl_set_h,(uintptr_t)set);
    enum{CH=4096};
    VkDescriptorImageInfo *ii=malloc(CH*sizeof(*ii));
    if(!ii)return;
    uint64_t t0=r101_now_us(),written=0;
    for(uint32_t b=0;b<3;b++){
        uint32_t n=p40_bl_count[b];VkDescriptorType ty=p40_bl_type[b];
        if(!n)continue;
        if(ty==VK_DESCRIPTOR_TYPE_SAMPLER&&!samp)continue;
        if(ty!=VK_DESCRIPTOR_TYPE_SAMPLER&&ty!=VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE&&ty!=VK_DESCRIPTOR_TYPE_STORAGE_IMAGE)continue;
        for(uint32_t k=0;k<CH;k++)ii[k]=(VkDescriptorImageInfo){.sampler=samp,.imageView=ty==VK_DESCRIPTOR_TYPE_SAMPLER?VK_NULL_HANDLE:view,
            .imageLayout=VK_IMAGE_LAYOUT_GENERAL};
        for(uint32_t s=0;s<n;s+=CH){
            uint32_t c=n-s<CH?n-s:CH;
            VkWriteDescriptorSet w={.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,.dstSet=set,.dstBinding=b,.dstArrayElement=s,
                .descriptorCount=c,.descriptorType=ty,.pImageInfo=ii};
            vkUpdateDescriptorSets_(dev,1,&w,0,NULL);
            written+=c;
        }
    }
    free(ii);
    LOGI("P40 bindless fill: %llu slots given the zero texture / sampler (%llu ms); the host's writes replace them",
        (unsigned long long)written,(unsigned long long)((r101_now_us()-t0)/1000));
}
