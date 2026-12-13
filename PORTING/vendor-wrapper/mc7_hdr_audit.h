/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
/* Bounded creation-time diagnostics only. Never map, serialize or sample
 * GPU memory to infer that a binding was read. */
static inline int mc7_hdr_audit_on(void){
    static atomic_int state=-1;
    int s=atomic_load_explicit(&state,memory_order_relaxed);
    if(s<0){
        if(!getenv("DM_TEMP"))return 0;
        const char *o=getenv("MC7_TEXTURE_AUDIT");
        s=o&&!strcmp(o,"1");
        atomic_store_explicit(&state,s,memory_order_relaxed);
    }
    return s;
}
static void mc7_hdr_image(VkDevice dev,const VkImageCreateInfo *ci,VkFormat physical,VkResult result){
    if(!ci||!mc7_hdr_audit_on())return;
    /* Reserve a separate bucket for HDR sizes, so an earlier 2D texture
     * cannot suppress the 256x1 data targets in the same format. */
    enum { LIMIT=96 };
    struct key { VkFormat input,output;VkImageUsageFlags usage;VkImageType type;VkResult result;
        uint32_t width,height,depth,layers,mips;VkImageTiling tiling; };
    static pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
    static struct key seen[2][LIMIT];
    static unsigned count[2];
    const unsigned hdr=mc7_hdr_width(ci->format)!=0;
    const struct key k={ci->format,physical,ci->usage,ci->imageType,result,
        ci->extent.width,ci->extent.height,ci->extent.depth,ci->arrayLayers,ci->mipLevels,ci->tiling};
    pthread_mutex_lock(&lock);
    unsigned i=0;
    for(;i<count[hdr];i++){
        const struct key *e=&seen[hdr][i];
        if(e->input==k.input&&e->output==k.output&&e->usage==k.usage&&e->type==k.type&&
           e->result==k.result&&e->tiling==k.tiling&&(!hdr||(e->width==k.width&&e->height==k.height&&
           e->depth==k.depth&&e->layers==k.layers&&e->mips==k.mips)))break;
    }
    bool fresh=i==count[hdr]&&count[hdr]<LIMIT;
    if(fresh)seen[hdr][count[hdr]++]=k;
    pthread_mutex_unlock(&lock);
    if(!fresh)return;
    int linear=-1;
    PFN_vkGetPhysicalDeviceFormatProperties q=atomic_load(&bc_native_format);
    if(q&&physical!=VK_FORMAT_UNDEFINED&&(ci->tiling==VK_IMAGE_TILING_LINEAR||ci->tiling==VK_IMAGE_TILING_OPTIMAL)){
        VkPhysicalDevice pd=VK_NULL_HANDLE;
        (void)r32_etc_device(dev,&pd);
        if(pd){
            VkFormatProperties props={0};q(pd,physical,&props);
            VkFormatFeatureFlags f=ci->tiling==VK_IMAGE_TILING_LINEAR?props.linearTilingFeatures:props.optimalTilingFeatures;
            linear=!!(f&VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT);
        }
    }
    LOGI("P78 image VkFormat=%d native=%d size=%ux%ux%u dim=%u layers=%u mips=%u usage=0x%x sampled=%d storage=%d color=%d depth=%d linear_cap=%d create=%d",
        ci->format,physical,ci->extent.width,ci->extent.height,ci->extent.depth,(unsigned)ci->imageType+1,
        ci->arrayLayers,ci->mipLevels,ci->usage,!!(ci->usage&VK_IMAGE_USAGE_SAMPLED_BIT),
        !!(ci->usage&VK_IMAGE_USAGE_STORAGE_BIT),!!(ci->usage&VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT),
        !!(ci->usage&VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT),linear,result);
}
/* Report the actual declared Output type, not the precision of the
 * attachment or an unrelated arithmetic capability. */
static unsigned mc7_hdr_output_widths(const uint32_t *w,size_t n){
    if(!w||n<5||!w[3]||w[3]>(1u<<22))return 0;
    uint8_t *ty=calloc(w[3],1);if(!ty)return 0;
    unsigned flags=0;
    for(size_t i=5;i<n;){
        unsigned wc=w[i]>>16,op=w[i]&65535u;
        if(!wc||wc>n-i||op==54)break;
        if(wc>=3&&w[i+1]<w[3]){
            if(op==71&&wc>=4&&w[i+2]==30)ty[w[i+1]]|=4; /* Location */
            if(op==71&&wc>=4&&w[i+2]==11)ty[w[i+1]]|=8; /* BuiltIn */
            if(op==22)ty[w[i+1]]=w[i+2]==16?1:w[i+2]==32?2:0;
            if(op==23&&w[i+2]<w[3])ty[w[i+1]]=ty[w[i+2]];
            if(op==32&&wc==4&&w[i+2]==3&&w[i+3]<w[3])ty[w[i+1]]=ty[w[i+3]];
            if(op==59&&wc>=4&&w[i+3]==3&&w[i+2]<w[3]&&ty[w[i+2]]==4)flags|=ty[w[i+1]]&3u;
        }
        i+=wc;
    }
    free(ty);return flags;
}
