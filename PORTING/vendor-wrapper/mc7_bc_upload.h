/* SPDX-License-Identifier: GPL-3.0-or-later
 * Experimental NXNative-only BC sampled-image upload path.
 * Shader interface and shader binaries from Blobferry (pinned commit in CI),
 * derived from PanVK. No complete Vulkan textureCompressionBC feature claim.
 * Internal buffers live until the host resets/frees the command buffer.
 */
#include "bc/panvk_bc.h"
#include "bc/mc7_etc_runtime_spv.h"
#include "bc/mc7_astc_spv.h"
#include "mc7_copy_coalesce.h"
#include "mc7_pool_bind.h"
#include "mc7_push_journal.h"
static bool r32_etc_device(VkDevice dev,VkPhysicalDevice *pd);
static VkFormat mc7_bc_format(VkFormat f){
    switch(f){
    case VK_FORMAT_BC4_UNORM_BLOCK:return VK_FORMAT_R8_UNORM;
    case VK_FORMAT_BC4_SNORM_BLOCK:return VK_FORMAT_R8_SNORM;
    case VK_FORMAT_BC5_UNORM_BLOCK:return VK_FORMAT_R8G8_UNORM;
    case VK_FORMAT_BC5_SNORM_BLOCK:return VK_FORMAT_R8G8_SNORM;
    default:return panvk_bc_decoded_format(f);
    }
}
static uint32_t mc7_bc_texel(VkFormat f){
    if(f==VK_FORMAT_BC4_UNORM_BLOCK||f==VK_FORMAT_BC4_SNORM_BLOCK)return 1;
    if(f==VK_FORMAT_BC5_UNORM_BLOCK||f==VK_FORMAT_BC5_SNORM_BLOCK)return 2;
    return panvk_bc_decoded_texel_size(f);
}
static uint64_t mc7_bc_row(uint64_t w,uint32_t tex){return (w*tex+3u)&~3ull;}
#define BC_MAX_BYTES (8ull*1024*1024)
#define BC_LIVE_BYTES (384ull*1024*1024)
struct bc_image { VkDevice dev; VkImage image; VkFormat format,etc_format; struct bc_image *next; };
struct bc_temp { VkBuffer buf; VkDeviceMemory mem; uint64_t bytes,capacity; bool used; VkDescriptorPool descriptor_pool; VkDescriptorSet descriptor_set; struct bc_temp *next; };
struct bc_push { VkPipelineLayout layout; VkShaderStageFlags stages; uint32_t off,size; unsigned char data[256]; };
struct bc_set_bind { VkPipelineLayout layout; uint32_t first,count,ndyn; VkDescriptorSet sets[16]; uint32_t offsets[64]; };
struct bc_device;
struct bc_cmd { struct bc_device *decoder; VkDevice dev; VkCommandPool pool; VkCommandBuffer cb; VkPipeline compute;
    struct bc_push *pushes; struct bc_set_bind *sets; uint32_t np,ns,pcap,scap; bool overflow,simultaneous;
    VkResult error; struct bc_temp *temps; struct bc_cmd *next;
    bool r58_push_tracking; struct r58_journal r58_journal;
    PFN_vkCmdPushDescriptorSetKHR r59_native_push;
    struct mc7_pool_bind_state graphics_pool; bool pool_dedup,pool_keep_pipeline; uint64_t pool_seen,pool_skipped;
    PFN_vkBeginCommandBuffer native_begin; PFN_vkResetCommandBuffer native_reset; };
/* Cache only successful immutable physical-device format queries, scoped
 * to the live decoder device. Extent and mip checks still run per image. */
struct bc_etc_caps {
    VkPhysicalDevice pd;
    VkFormat format;
    VkImageType type;
    VkImageTiling tiling;
    VkImageUsageFlags usage;
    VkImageCreateFlags flags;
    VkImageFormatProperties props;
    bool valid;
};
struct bc_device { struct bc_etc_caps etc_caps[16]; unsigned etc_caps_next; VkDevice dev; VkPhysicalDeviceMemoryProperties memory; VkPipelineLayout layout; VkDescriptorSetLayout set_layout; VkPipeline pipe[9]; PFN_vkCmdCopyBuffer copy; PFN_vkCmdPipelineBarrier bar; PFN_vkCmdBindPipeline bind; PFN_vkCmdPushConstants push; PFN_vkCmdDispatch dispatch; PFN_vkCmdBindDescriptorSets sets; bool ready; struct bc_device *next; };
static pthread_mutex_t bc_mu=PTHREAD_MUTEX_INITIALIZER;
/* Image metadata never needs the decoder/command allocation mutex. */
static pthread_mutex_t r47_image_mu=PTHREAD_MUTEX_INITIALIZER;
#include "mc7_image_memo.h"
#define BC_IMAGE_BUCKETS MC7_IMAGE_MEMO_BUCKETS
static struct bc_image *bc_images[BC_IMAGE_BUCKETS];
static atomic_uint_fast64_t r67_image_epochs[BC_IMAGE_BUCKETS];
static _Thread_local struct mc7_image_memo_entry r67_image_cache[MC7_IMAGE_MEMO_SLOTS];
static _Thread_local uint64_t r67_img_hits,r67_img_misses;
static unsigned bc_image_bucket(VkImage img){return mc7_image_memo_bucket((uint64_t)(uintptr_t)img);}
static struct bc_cmd *bc_cmds[1024];
/* Occupancy mask under bc_mu: pool resets need not walk empty buckets. */
static uint64_t r56_cmd_occupied[16];
static unsigned bc_cmd_bucket(VkCommandBuffer cb){uint64_t h=(uint64_t)(uintptr_t)cb;return (unsigned)((h^(h>>11)^(h>>22))&1023u);}
static struct bc_device *bc_devices;
static atomic_uint_fast64_t r69_decoder_epoch=1;
static _Thread_local struct {VkDevice dev;struct bc_device *d;uint64_t epoch;} r69_decoder_memo;
static atomic_uint_fast64_t bc_bytes,bc_uploads,bc_new,bc_reuse,bc_split;
static atomic_uint bc_errors;
static atomic_uint_fast64_t r52_scratch_retained;
static atomic_uint_fast64_t r32_etc_images,r32_etc_uploads,r32_etc_blocks,r32_etc_rejected;
static _Atomic(PFN_vkGetPhysicalDeviceFormatProperties) bc_native_format;
static _Atomic(PFN_vkGetPhysicalDeviceImageFormatProperties) bc_native_image_format;
static _Atomic(PFN_vkCmdCopyBufferToImage) bc_native_copy;
static _Atomic(PFN_vkCmdBindPipeline) bc_native_bind;
static _Atomic(PFN_vkCmdBindDescriptorSets) bc_native_sets;
static _Atomic(PFN_vkCmdPushConstants) bc_native_push;
static _Atomic(PFN_vkCmdPushDescriptorSetKHR) r58_native_push_desc;
static _Atomic(PFN_vkCmdPushDescriptorSetWithTemplateKHR) r58_native_push_template;
static atomic_uint_fast64_t r58_compute_pushes,r58_compute_restores;
static _Atomic(PFN_vkEndCommandBuffer) bc_native_end;
static _Atomic(PFN_vkCmdExecuteCommands) r48_native_execute;
static atomic_bool r48_other_descriptor_api;
/* R54 measured zero skips in 2.69M binds. Enable only for explicit A/B. */
static atomic_bool r55_graphics_dedup;
static atomic_uint_fast64_t r48_pool_seen,r48_pool_skipped,r48_pool_reports;
#define BC_FN(type,var,name,dev) type var=(type)r56_cached_proc(dev,name)
/* Command buffers are externally synchronized by Vulkan. Cache only a
 * positive lookup on the calling thread; a generation change invalidates
 * only entries in the affected bucket before a tracked command is freed. Never cache misses.
 * This removes the global mutex from repeated compute state recording. */
static atomic_uint_fast64_t r69_cmd_epoch[1024];
/* Keep 64 recent live command buffers instead of eight. Upload and
 * replay recording can alternate buffers on the same thread. The existing
 * deletion epoch and Vulkan external synchronization still govern lifetime. */
static _Thread_local struct { VkCommandBuffer cb; struct bc_cmd *c; uint64_t epoch; } r56_cmd_cache[64];
static struct bc_cmd *bc_find_cmd(VkCommandBuffer cb){
    unsigned bucket=bc_cmd_bucket(cb),slot=bucket&63u;
    uint64_t epoch=atomic_load_explicit(&r69_cmd_epoch[bucket],memory_order_acquire);
    if(r56_cmd_cache[slot].c&&r56_cmd_cache[slot].cb==cb&&r56_cmd_cache[slot].epoch==epoch)
        return r56_cmd_cache[slot].c;
    pthread_mutex_lock(&bc_mu);struct bc_cmd *c=bc_cmds[bc_cmd_bucket(cb)];
    while(c&&c->cb!=cb)c=c->next;
    r56_cmd_cache[slot].cb=cb;r56_cmd_cache[slot].c=c;
    r56_cmd_cache[slot].epoch=atomic_load_explicit(&r69_cmd_epoch[bucket],memory_order_relaxed);
    pthread_mutex_unlock(&bc_mu);return c;
}
static VkFormat bc_find_image_pair(VkImage img,VkFormat *etc){
    uint64_t key=(uint64_t)(uintptr_t)img;
    uint32_t fmt,ef;
    if(mc7_image_memo_get(r67_image_cache,r67_image_epochs,key,&fmt,&ef)){
        ++r67_img_hits;
    }else{
        ++r67_img_misses;
        pthread_mutex_lock(&r47_image_mu);struct bc_image *i=bc_images[bc_image_bucket(img)];
        while(i&&i->image!=img)i=i->next;
        fmt=i?i->format:VK_FORMAT_UNDEFINED;
        ef=i?i->etc_format:VK_FORMAT_UNDEFINED;
        mc7_image_memo_put(r67_image_cache,r67_image_epochs,key,fmt,ef);
        pthread_mutex_unlock(&r47_image_mu);
    }
    uint64_t total=r67_img_hits+r67_img_misses;
    if(total==256||!(total&4095u))LOGI("R68 image metadata TLS hits=%llu misses=%llu (per thread)",
        (unsigned long long)r67_img_hits,(unsigned long long)r67_img_misses);
    if(etc)*etc=(VkFormat)ef;
    return (VkFormat)fmt;
}
static VkFormat bc_find_image(VkImage img){return bc_find_image_pair(img,NULL);}
/* Same-size compressed alternatives, not an ASTC encoder. Only unsigned
 * BC3/4/5 are enabled in this experiment. Existing BC1 is unchanged. */
static unsigned r42_etc_mode(VkFormat fmt){
    switch(fmt){
    case VK_FORMAT_BC1_RGBA_UNORM_BLOCK:case VK_FORMAT_BC1_RGBA_SRGB_BLOCK:return 1;
    case VK_FORMAT_BC3_UNORM_BLOCK:case VK_FORMAT_BC3_SRGB_BLOCK:return 3;
    case VK_FORMAT_BC4_UNORM_BLOCK:return 4;
    case VK_FORMAT_BC5_UNORM_BLOCK:return 6;
    default:return 32;
    }
}
static bool r42_runtime_mode(VkDevice dev,VkFormat fmt){
    unsigned m=r42_etc_mode(fmt);
    return m<8&&atomic_load(&r35_etc_inplace_device)==dev&&
        (atomic_load(&r42_etc_runtime_modes)&(1u<<m));
}
static bool r44_is_astc(VkFormat fmt){
    return fmt==VK_FORMAT_ASTC_4x4_UNORM_BLOCK||fmt==VK_FORMAT_ASTC_4x4_SRGB_BLOCK;
}
static VkFormat r44_astc_format(VkFormat fmt){
    switch(fmt){
    case VK_FORMAT_BC1_RGBA_UNORM_BLOCK:case VK_FORMAT_BC3_UNORM_BLOCK:
    case VK_FORMAT_BC4_UNORM_BLOCK:case VK_FORMAT_BC5_UNORM_BLOCK:return VK_FORMAT_ASTC_4x4_UNORM_BLOCK;
    case VK_FORMAT_BC1_RGBA_SRGB_BLOCK:case VK_FORMAT_BC3_SRGB_BLOCK:return VK_FORMAT_ASTC_4x4_SRGB_BLOCK;
    default:return VK_FORMAT_UNDEFINED;
    }
}
static unsigned r45_astc_pipe(VkFormat fmt){
    switch(r42_etc_mode(fmt)){case 1:return 5;case 3:return 6;case 4:return 7;case 6:return 8;default:return 0;}
}
static bool r45_astc_mode(VkDevice dev,VkFormat fmt,bool inplace){
    unsigned m=r42_etc_mode(fmt);
    return m<8&&atomic_load(&r44_astc_device)==dev&&
      ((inplace?atomic_load(&r45_astc_inplace):atomic_load(&r45_astc_modes))&(1u<<m));
}
static unsigned r47_astc_mask(void){
    const char *v=getenv("MC7_ASTC_MASK");
    /* R50: ETC2/EAC by default; all PR112 modes remain explicit opt-in. */
    return (v?(unsigned)strtoul(v,NULL,0):0u)&0x5au;
}
static bool r45_astc_prefer(VkFormat fmt){
    unsigned m=r42_etc_mode(fmt);
    return m<8&&(r47_astc_mask()&(1u<<m));
}
static VkComponentSwizzle r45_bc_component(VkComponentSwizzle s,unsigned channel,bool bc5){
    if(s==VK_COMPONENT_SWIZZLE_IDENTITY)s=(VkComponentSwizzle)(VK_COMPONENT_SWIZZLE_R+channel);
    if(s==VK_COMPONENT_SWIZZLE_G)return bc5?VK_COMPONENT_SWIZZLE_A:VK_COMPONENT_SWIZZLE_ZERO;
    if(s==VK_COMPONENT_SWIZZLE_B)return VK_COMPONENT_SWIZZLE_ZERO;
    if(s==VK_COMPONENT_SWIZZLE_A)return VK_COMPONENT_SWIZZLE_ONE;
    return s;
}
static bool r44_decode_mode(VkDevice dev){
    bool ok=false;pthread_mutex_lock(&memory_lock);
    for(struct tracked_device *d=devices;d;d=d->next)if(d->device==dev){ok=d->astc_decode_mode;break;}
    pthread_mutex_unlock(&memory_lock);return ok;
}
static VkFormat r32_etc_format(VkFormat fmt){
    switch(fmt){
    case VK_FORMAT_BC1_RGBA_UNORM_BLOCK:return VK_FORMAT_ETC2_R8G8B8A1_UNORM_BLOCK;
    case VK_FORMAT_BC1_RGBA_SRGB_BLOCK:return VK_FORMAT_ETC2_R8G8B8A1_SRGB_BLOCK;
    case VK_FORMAT_BC3_UNORM_BLOCK:return VK_FORMAT_ETC2_R8G8B8A8_UNORM_BLOCK;
    case VK_FORMAT_BC3_SRGB_BLOCK:return VK_FORMAT_ETC2_R8G8B8A8_SRGB_BLOCK;
    case VK_FORMAT_BC4_UNORM_BLOCK:return VK_FORMAT_EAC_R11_UNORM_BLOCK;
    case VK_FORMAT_BC5_UNORM_BLOCK:return VK_FORMAT_EAC_R11G11_UNORM_BLOCK;
    default:return VK_FORMAT_UNDEFINED;
    }
}
static VkFormat r32_image_etc(VkImage img){
    VkFormat fmt=VK_FORMAT_UNDEFINED;
    bc_find_image_pair(img,&fmt);return fmt;
}
static struct bc_temp *bc_detach_temps(struct bc_cmd *c,bool retain){
    struct bc_temp *keep=NULL;
    /* A completed/reset command buffer may keep one scratch allocation.
     * Under 32 MiB aggregate scratch occupancy permit a 2 MiB candidate;
     * otherwise retain the old 1 MiB policy, and above 64 MiB retain none.
     * Never retain on explicit RELEASE_RESOURCES, destruction or free. */
    uint64_t live=atomic_load_explicit(&bc_bytes,memory_order_relaxed);
    uint64_t limit=live<(32ull<<20)?(2ull<<20):(1ull<<20);
    if(retain && live<(64ull<<20)){
        struct bc_temp **best=NULL;
        for(struct bc_temp **p=&c->temps;*p;p=&(*p)->next)
            if((*p)->capacity<=limit&&(!best||(*p)->capacity>(*best)->capacity))best=p;
        if(best){keep=*best;*best=keep->next;keep->next=NULL;
            atomic_fetch_add_explicit(&r52_scratch_retained,1,memory_order_relaxed);}
    }
    struct bc_temp *release=c->temps;c->temps=keep;
    if(keep)keep->used=false;
    r58_journal_clear(&c->r58_journal);
    c->compute=VK_NULL_HANDLE;c->np=0;c->ns=0;c->overflow=false;c->simultaneous=false;c->error=VK_SUCCESS;
    mc7_pool_bind_clear(&c->graphics_pool);c->pool_seen=0;c->pool_skipped=0;
    return release;
}
static void bc_free_temps(VkDevice dev,struct bc_temp *list){
    if(!list)return;
    BC_FN(PFN_vkDestroyBuffer,db,"vkDestroyBuffer",dev);
    BC_FN(PFN_vkFreeMemory,fr,"vkFreeMemory",dev);
    BC_FN(PFN_vkDestroyDescriptorPool,dp,"vkDestroyDescriptorPool",dev);
    while(list){struct bc_temp *t=list;list=t->next;
        if(t->descriptor_pool&&dp)dp(dev,t->descriptor_pool,NULL);
        if(t->buf&&db)db(dev,t->buf,NULL);
        if(t->mem&&fr)fr(dev,t->mem,NULL);
        atomic_fetch_sub(&bc_bytes,t->bytes);free(t);}
}
static void bc_reset_temps(struct bc_cmd *c,bool retain){
    bc_free_temps(c->dev,bc_detach_temps(c,retain));
}
static void bc_release_temps(struct bc_cmd *c){bc_reset_temps(c,false);}
static void bc_free_tracking(struct bc_cmd *c){r58_journal_clear(&c->r58_journal);free(c->pushes);free(c->sets);free(c);}
/* Allocate compute restoration history only when a command buffer uses it. */
static bool bc_grow_pushes(struct bc_cmd *c){
    if(c->np<c->pcap)return true;
    if(c->pcap>=64)return false;
    uint32_t cap=c->pcap?c->pcap*2:4;
    struct bc_push *p=realloc(c->pushes,cap*sizeof(*p));
    if(!p)return false;
    c->pushes=p;c->pcap=cap;return true;
}
static bool bc_grow_sets(struct bc_cmd *c){
    if(c->ns<c->scap)return true;
    if(c->scap>=64)return false;
    uint32_t cap=c->scap?c->scap*2:4;
    struct bc_set_bind *p=realloc(c->sets,cap*sizeof(*p));
    if(!p)return false;
    c->sets=p;c->scap=cap;return true;
}
static void bc_cleanup_cmds(VkDevice dev,VkCommandPool pool,bool all,bool remove,bool retain){
    struct bc_cmd *list=NULL;
    struct bc_temp *release=NULL;
    pthread_mutex_lock(&bc_mu);
    for(unsigned word=0;word<16;word++){
    uint64_t bits=r56_cmd_occupied[word];
    while(bits){
    unsigned k=word*64u+(unsigned)__builtin_ctzll(bits);
    bits&=bits-1;
    struct bc_cmd **p=&bc_cmds[k];
    while(*p){struct bc_cmd *c=*p;
        if(c->dev!=dev||(!all&&c->pool!=pool)){p=&c->next;continue;}
        if(remove){*p=c->next;c->next=list;list=c;atomic_fetch_add_explicit(&r69_cmd_epoch[k],1,memory_order_release);}
        else{
            struct bc_temp *t=bc_detach_temps(c,retain);
            while(t){struct bc_temp *next=t->next;t->next=release;release=t;t=next;}
            p=&c->next;
        }
    }
    if(!bc_cmds[k])r56_cmd_occupied[word]&=~(UINT64_C(1)<<(k&63u));
    }
    }
    pthread_mutex_unlock(&bc_mu);
    /* Reset has already completed in the native driver. These scratch
     * objects are detached, private and no longer referenced by commands.
     * Never hold the global tracking mutex across native resource frees. */
    bc_free_temps(dev,release);
    while(list){struct bc_cmd *c=list;list=c->next;bc_release_temps(c);bc_free_tracking(c);}
}
static void bc_destroy_device(VkDevice dev){
    bc_cleanup_cmds(dev,VK_NULL_HANDLE,true,true,false);
    pthread_mutex_lock(&r47_image_mu);
    for(unsigned k=0;k<BC_IMAGE_BUCKETS;k++){
        struct bc_image **i=&bc_images[k];
        bool changed=false;
        while(*i){if((*i)->dev==dev){struct bc_image *x=*i;*i=x->next;free(x);changed=true;}else i=&(*i)->next;}
        if(changed)mc7_image_memo_invalidate(r67_image_epochs,k);
    }
    pthread_mutex_unlock(&r47_image_mu);
    pthread_mutex_lock(&bc_mu);
    struct bc_device **p=&bc_devices;while(*p&&(*p)->dev!=dev)p=&(*p)->next;
    struct bc_device *d=*p;if(d){*p=d->next;atomic_fetch_add_explicit(&r69_decoder_epoch,1,memory_order_release);}
    pthread_mutex_unlock(&bc_mu);
    if(d){
        BC_FN(PFN_vkDestroyPipeline,dp,"vkDestroyPipeline",dev);
        BC_FN(PFN_vkDestroyPipelineLayout,dl,"vkDestroyPipelineLayout",dev);
        BC_FN(PFN_vkDestroyDescriptorSetLayout,ds,"vkDestroyDescriptorSetLayout",dev);
        for(unsigned j=0;j<9;j++)if(d->pipe[j]&&dp)dp(dev,d->pipe[j],NULL);
        if(d->layout&&dl)dl(dev,d->layout,NULL);
        if(d->set_layout&&ds)ds(dev,d->set_layout,NULL);
        free(d);
    }
}
static struct bc_device *bc_init(VkDevice dev){
    uint64_t epoch=atomic_load_explicit(&r69_decoder_epoch,memory_order_acquire);
    if(r69_decoder_memo.d&&r69_decoder_memo.dev==dev&&r69_decoder_memo.epoch==epoch)return r69_decoder_memo.d;
    pthread_mutex_lock(&bc_mu);
    struct bc_device *d=bc_devices;while(d&&d->dev!=dev)d=d->next;
    if(d){if(d->ready){r69_decoder_memo.dev=dev;r69_decoder_memo.d=d;r69_decoder_memo.epoch=atomic_load_explicit(&r69_decoder_epoch,memory_order_relaxed);}pthread_mutex_unlock(&bc_mu);return d->ready?d:NULL;}
    d=calloc(1,sizeof(*d));if(!d){pthread_mutex_unlock(&bc_mu);return NULL;}
    d->dev=dev;d->next=bc_devices;bc_devices=d;
    struct r68_decode_cache cache={.dir=-1};
    VkPhysicalDevice physical=VK_NULL_HANDLE;
    /* Physical memory types are immutable for the lifetime of this device. */
    pthread_mutex_lock(&memory_lock);
    for(struct tracked_device *td=devices;td;td=td->next)
        if(td->device==dev){d->memory=td->memory;physical=td->physical;break;}
    pthread_mutex_unlock(&memory_lock);
    BC_FN(PFN_vkCreatePipelineLayout,pl,"vkCreatePipelineLayout",dev);
    BC_FN(PFN_vkCreateShaderModule,sm,"vkCreateShaderModule",dev);
    BC_FN(PFN_vkDestroyShaderModule,ds,"vkDestroyShaderModule",dev);
    BC_FN(PFN_vkCreateComputePipelines,cp,"vkCreateComputePipelines",dev);
    VkResult r=VK_ERROR_FEATURE_NOT_PRESENT;
    BC_FN(PFN_vkCreateDescriptorSetLayout,sl,"vkCreateDescriptorSetLayout",dev);
    if(!pl||!sm||!ds||!cp||!sl)goto done;
    VkDescriptorSetLayoutBinding b={.binding=0,.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,.descriptorCount=1,.stageFlags=VK_SHADER_STAGE_COMPUTE_BIT};
    VkDescriptorSetLayoutCreateInfo si={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,.bindingCount=1,.pBindings=&b};
    if((r=sl(dev,&si,NULL,&d->set_layout)))goto done;
    _Static_assert(sizeof(struct panvk_bc_decode_push)==56,"BC/ETC push ABI");
    VkPushConstantRange range={.stageFlags=VK_SHADER_STAGE_COMPUTE_BIT,.size=56};
    VkPipelineLayoutCreateInfo li={.sType=VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,.setLayoutCount=1,.pSetLayouts=&d->set_layout,.pushConstantRangeCount=1,.pPushConstantRanges=&range};
    if((r=pl(dev,&li,NULL,&d->layout)))goto done;
    const struct {const uint32_t *code;size_t size;} shaders[]={
        {panvk_bc_s3tc_spv,sizeof(panvk_bc_s3tc_spv)},{panvk_bc_rgtc_spv,sizeof(panvk_bc_rgtc_spv)},
        {panvk_bc_bc6_spv,sizeof(panvk_bc_bc6_spv)},{panvk_bc_bc7_spv,sizeof(panvk_bc_bc7_spv)},
        {mc7_etc_runtime_spv,sizeof(mc7_etc_runtime_spv)},{mc7_astc_spv,sizeof(mc7_astc_spv)},
        {mc7_astc3_spv,sizeof(mc7_astc3_spv)},{mc7_astc4_spv,sizeof(mc7_astc4_spv)},{mc7_astc6_spv,sizeof(mc7_astc6_spv)}};
    unsigned count=r32_etc_device(dev,NULL)?(atomic_load(&r44_astc_device)==dev?9:5):4;
    cache=r68_decode_cache_open(dev,physical);
    const unsigned astc_modes[]={1,3,4,6};
    for(unsigned i=0;i<count;i++){
        /* BC6H/BC7 are expensive and unnecessary in many titles. */
        if(i==2||i==3)continue;
        if(i>=5&&!(atomic_load(&r45_astc_modes)&r47_astc_mask()&(1u<<astc_modes[i-5])))continue;
        VkShaderModule m=VK_NULL_HANDLE;
        VkShaderModuleCreateInfo mi={.sType=VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,.codeSize=shaders[i].size,.pCode=shaders[i].code};
        if((r=sm(dev,&mi,NULL,&m))){if(i<4)goto done;LOGI("R62 compressed shader unavailable=%d",r);r=VK_SUCCESS;if(i>=5)continue;break;}
        VkComputePipelineCreateInfo ci={.sType=VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO,
          .stage={.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,.stage=VK_SHADER_STAGE_COMPUTE_BIT,.module=m,.pName="main"},.layout=d->layout};
        const uint32_t local[2]={16,4};
        VkSpecializationMapEntry maps[2]={{.constantID=0,.offset=0,.size=4},{.constantID=1,.offset=4,.size=4}};
        VkSpecializationInfo spec={.mapEntryCount=2,.pMapEntries=maps,.dataSize=sizeof(local),.pData=local};
        if(i==4)ci.stage.pSpecializationInfo=&spec;
        r=cp(dev,cache.cache,1,&ci,NULL,&d->pipe[i]);ds(dev,m,NULL);
        if(r){if(i<4)goto done;
            if(d->pipe[i]){BC_FN(PFN_vkDestroyPipeline,dp,"vkDestroyPipeline",dev);if(dp)dp(dev,d->pipe[i],NULL);d->pipe[i]=VK_NULL_HANDLE;}
            LOGI("R62 compressed pipeline unavailable=%d",r);r=VK_SUCCESS;if(i>=5)continue;break;}
        if(i==4)LOGI("R62 ETC runtime pipeline initialized local=16x4 subgroup=16");
        if(i>=5)LOGI("R62 PR112 ASTC pipeline mode=%u local=16x4",astc_modes[i-5]);
    }
    d->copy=(PFN_vkCmdCopyBuffer)r56_cached_proc(dev,"vkCmdCopyBuffer");
    d->bar=(PFN_vkCmdPipelineBarrier)r56_cached_proc(dev,"vkCmdPipelineBarrier");
    d->bind=(PFN_vkCmdBindPipeline)r56_cached_proc(dev,"vkCmdBindPipeline");
    d->push=(PFN_vkCmdPushConstants)r56_cached_proc(dev,"vkCmdPushConstants");
    d->dispatch=(PFN_vkCmdDispatch)r56_cached_proc(dev,"vkCmdDispatch");
    d->sets=(PFN_vkCmdBindDescriptorSets)r56_cached_proc(dev,"vkCmdBindDescriptorSets");
    if(!d->copy||!d->bar||!d->bind||!d->push||!d->dispatch||!d->sets){r=VK_ERROR_FEATURE_NOT_PRESENT;goto done;}
    d->ready=true;
    r69_decoder_memo.dev=dev;r69_decoder_memo.d=d;r69_decoder_memo.epoch=atomic_load_explicit(&r69_decoder_epoch,memory_order_relaxed);
done:
    r68_decode_cache_close(dev,&cache,d->ready);
    pthread_mutex_unlock(&bc_mu);LOGI("R42 BC GPU decoder initialization=%d",r);return d->ready?d:NULL;
}
/* Called before creating a BC6H/BC7 image, so failure is reported at
 * image creation, never after accepting an unsupported upload. Other
 * pipelines and command-buffer state remain unchanged. */
static VkResult r69_require_rare_pipeline(struct bc_device *d,unsigned i){
    if(i!=2&&i!=3)return VK_SUCCESS;
    pthread_mutex_lock(&bc_mu);
    if(d->pipe[i]){pthread_mutex_unlock(&bc_mu);return VK_SUCCESS;}
    VkDevice dev=d->dev;
    BC_FN(PFN_vkCreateShaderModule,sm,"vkCreateShaderModule",dev);
    BC_FN(PFN_vkDestroyShaderModule,ds,"vkDestroyShaderModule",dev);
    BC_FN(PFN_vkCreateComputePipelines,cp,"vkCreateComputePipelines",dev);
    BC_FN(PFN_vkDestroyPipeline,dp,"vkDestroyPipeline",dev);
    if(!sm||!ds||!cp||!dp){pthread_mutex_unlock(&bc_mu);return VK_ERROR_FEATURE_NOT_PRESENT;}
    VkPhysicalDevice pd=VK_NULL_HANDLE;
    pthread_mutex_lock(&memory_lock);
    for(struct tracked_device *td=devices;td;td=td->next)if(td->device==dev){pd=td->physical;break;}
    pthread_mutex_unlock(&memory_lock);
    struct r68_decode_cache cache=r68_decode_cache_open(dev,pd);
    VkShaderModule module=VK_NULL_HANDLE;
    VkPipeline pipe=VK_NULL_HANDLE;
    VkShaderModuleCreateInfo mi={.sType=VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
        .codeSize=i==2?sizeof(panvk_bc_bc6_spv):sizeof(panvk_bc_bc7_spv),
        .pCode=i==2?panvk_bc_bc6_spv:panvk_bc_bc7_spv};
    VkResult r=sm(dev,&mi,NULL,&module);
    if(r==VK_SUCCESS){
        VkComputePipelineCreateInfo ci={.sType=VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO,
          .stage={.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,.stage=VK_SHADER_STAGE_COMPUTE_BIT,.module=module,.pName="main"},.layout=d->layout};
        r=cp(dev,cache.cache,1,&ci,NULL,&pipe);
        ds(dev,module,NULL);
        if(r==VK_SUCCESS)d->pipe[i]=pipe;
        else if(pipe)dp(dev,pipe,NULL);
    }
    r68_decode_cache_close(dev,&cache,r==VK_SUCCESS);
    pthread_mutex_unlock(&bc_mu);
    LOGI("R69 lazy BC%u pipeline result=%d",i==2?6u:7u,r);
    return r;
}
static bool bc_device_enabled(VkDevice dev){
    bool ok=false;
    pthread_mutex_lock(&memory_lock);
    for(struct tracked_device *d=devices;d;d=d->next)if(d->device==dev){ok=d->bc_enabled;break;}
    pthread_mutex_unlock(&memory_lock);return ok&&nx_compat_mode();
}
static bool bc_usage_ok(VkImageType type,VkImageTiling tiling,VkImageUsageFlags use,VkImageCreateFlags flags){
    return (type==VK_IMAGE_TYPE_2D||type==VK_IMAGE_TYPE_3D)&&tiling==VK_IMAGE_TILING_OPTIMAL&&
        !(use&~(VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT))&&
        !(flags&~(VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT|VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT|VK_IMAGE_CREATE_2D_ARRAY_COMPATIBLE_BIT|VK_IMAGE_CREATE_EXTENDED_USAGE_BIT));
}
static VKAPI_ATTR void VKAPI_CALL bc_format(VkPhysicalDevice pd,VkFormat f,VkFormatProperties *out){
    PFN_vkGetPhysicalDeviceFormatProperties fn=atomic_load(&bc_native_format);if(!fn)return;
    fn(pd,f,out);
    if(!nx_compat_mode()||!panvk_format_is_bc(f)||out->optimalTilingFeatures)return;
    VkFormatProperties p={0};fn(pd,mc7_bc_format(f),&p);
    VkFormatFeatureFlags need=VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT|VK_FORMAT_FEATURE_TRANSFER_DST_BIT;
    if((p.optimalTilingFeatures&need)==need)
      out->optimalTilingFeatures=p.optimalTilingFeatures&(need|VK_FORMAT_FEATURE_TRANSFER_SRC_BIT|VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT);
}
static VKAPI_ATTR VkResult VKAPI_CALL bc_image_format(VkPhysicalDevice pd,VkFormat f,VkImageType type,VkImageTiling tiling,VkImageUsageFlags use,VkImageCreateFlags flags,VkImageFormatProperties *out){
    PFN_vkGetPhysicalDeviceImageFormatProperties fn=atomic_load(&bc_native_image_format);if(!fn)return VK_ERROR_FORMAT_NOT_SUPPORTED;
    if(nx_compat_mode()&&panvk_format_is_bc(f)&&bc_usage_ok(type,tiling,use,flags)){
        VkResult r=fn(pd,mc7_bc_format(f),type,tiling,use,flags,out);
        if(r==VK_SUCCESS)out->sampleCounts&=VK_SAMPLE_COUNT_1_BIT;return r;
    }
    return fn(pd,f,type,tiling,use,flags,out);
}
static atomic_uint_fast64_t bc_caps_hits,bc_caps_misses,bc_inplace_regions,bc_inplace_bytes,r44_astc_uploads;
static atomic_uint_fast64_t r45_astc_per_mode[8],r47_copy_regions_saved;
static atomic_uint_fast64_t r86_copy_single,r86_copy_multi;
static _Thread_local struct {
    VkDevice dev;uint64_t epoch;struct bc_etc_caps caps;
} r69_caps_memo[8];
static inline bool r69_caps_match(const struct bc_etc_caps *e,VkPhysicalDevice pd,VkFormat fmt,const VkImageCreateInfo *ci){
    return e->valid&&e->pd==pd&&e->format==fmt&&e->type==ci->imageType&&
           e->tiling==ci->tiling&&e->usage==ci->usage&&e->flags==ci->flags;
}
static bool bc_etc_caps_query(struct bc_device *d,VkPhysicalDevice pd,VkFormat fmt,
                             const VkImageCreateInfo *ci,VkImageFormatProperties *out){
    unsigned slot=((unsigned)fmt^ci->usage^(ci->flags<<1)^((unsigned)ci->imageType<<2))&7u;
    uint64_t epoch=atomic_load_explicit(&r69_decoder_epoch,memory_order_acquire);
    if(r69_caps_memo[slot].dev==d->dev&&r69_caps_memo[slot].epoch==epoch&&
       r69_caps_match(&r69_caps_memo[slot].caps,pd,fmt,ci)){
        *out=r69_caps_memo[slot].caps.props;
        atomic_fetch_add_explicit(&bc_caps_hits,1,memory_order_relaxed);return true;
    }
    pthread_mutex_lock(&bc_mu);
    for(unsigned k=0;k<16;k++){
        const struct bc_etc_caps *e=&d->etc_caps[k];
        if(r69_caps_match(e,pd,fmt,ci)){
            *out=e->props;
            r69_caps_memo[slot].dev=d->dev;r69_caps_memo[slot].epoch=atomic_load_explicit(&r69_decoder_epoch,memory_order_relaxed);
            r69_caps_memo[slot].caps=*e;pthread_mutex_unlock(&bc_mu);
            atomic_fetch_add_explicit(&bc_caps_hits,1,memory_order_relaxed);return true;
        }
    }
    pthread_mutex_unlock(&bc_mu);
    atomic_fetch_add_explicit(&bc_caps_misses,1,memory_order_relaxed);
    PFN_vkGetPhysicalDeviceImageFormatProperties ip=atomic_load(&bc_native_image_format);
    if(!ip||ip(pd,fmt,ci->imageType,ci->tiling,ci->usage,ci->flags,out)!=VK_SUCCESS)return false;
    pthread_mutex_lock(&bc_mu);
    struct bc_etc_caps e={.pd=pd,.format=fmt,.type=ci->imageType,.tiling=ci->tiling,
        .usage=ci->usage,.flags=ci->flags,.props=*out,.valid=true};
    d->etc_caps[d->etc_caps_next++%16]=e;
    r69_caps_memo[slot].dev=d->dev;r69_caps_memo[slot].epoch=atomic_load_explicit(&r69_decoder_epoch,memory_order_relaxed);
    r69_caps_memo[slot].caps=e;
    pthread_mutex_unlock(&bc_mu);return true;
}
static VKAPI_ATTR VkResult VKAPI_CALL bc_create_image(VkDevice dev,const VkImageCreateInfo *ci,const VkAllocationCallbacks *a,VkImage *out){
    BC_FN(PFN_vkCreateImage,fn,"vkCreateImage",dev);if(!fn)return VK_ERROR_INITIALIZATION_FAILED;
    if(!nx_compat_mode()||!panvk_format_is_bc(ci->format))return fn(dev,ci,a,out);
    if(!bc_device_enabled(dev)||!bc_usage_ok(ci->imageType,ci->tiling,ci->usage,ci->flags)||ci->samples!=VK_SAMPLE_COUNT_1_BIT)return VK_ERROR_FORMAT_NOT_SUPPORTED;
    struct bc_device *decoder=bc_init(dev);
    if(!decoder)return VK_ERROR_FORMAT_NOT_SUPPORTED;
    VkResult rare=r69_require_rare_pipeline(decoder,panvk_bc_shader_index(ci->format));
    if(rare!=VK_SUCCESS)return rare;
    VkImageCreateInfo mod=*ci;mod.format=mc7_bc_format(ci->format);
    VkFormat etc=r32_etc_format(ci->format);
    VkPhysicalDevice pd=VK_NULL_HANDLE;
    unsigned xc=r42_etc_mode(ci->format);
    const char *extended=getenv("MC7_ETC_EXTENDED");
    /* R62 optimizes the actual runtime shader: require its per-mode GPU
     * probe even for BC1, not merely the separate reference probe.
     * Failed modes use the existing non-ETC decoder path. */
    if(!r42_runtime_mode(dev,ci->format)||(xc!=1&&extended&&!strcmp(extended,"0")))
        etc=VK_FORMAT_UNDEFINED;
    /* Limit the experimental path to large, single-layer, 2D compressed
     * sampled images. Transfer-source usage is allowed for the matched
     * host, but incompatible raw readback/copies are explicitly rejected. */
    const char *mode=getenv("MC7_ETC_BC1");
    bool allow_src=!mode||strcmp(mode,"1")!=0;
    if(!etc||!decoder||!decoder->pipe[4]||!r32_etc_device(dev,&pd)||
       ci->imageType!=VK_IMAGE_TYPE_2D||ci->arrayLayers!=1||ci->extent.depth!=1||
       ci->extent.width<256||ci->extent.height<256||
       !(ci->usage&VK_IMAGE_USAGE_SAMPLED_BIT)||!(ci->usage&VK_IMAGE_USAGE_TRANSFER_DST_BIT)||
       (!allow_src&&(ci->usage&VK_IMAGE_USAGE_TRANSFER_SRC_BIT))||
       (ci->flags&~VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT))etc=VK_FORMAT_UNDEFINED;
    if(etc&&ci->pNext){
        const VkBaseInStructure *p=ci->pNext;
        if(p->sType!=VK_STRUCTURE_TYPE_IMAGE_FORMAT_LIST_CREATE_INFO||p->pNext)etc=VK_FORMAT_UNDEFINED;
        else{
            const VkImageFormatListCreateInfo *list=(const VkImageFormatListCreateInfo *)p;
            if(list->viewFormatCount>32)etc=VK_FORMAT_UNDEFINED;
            for(uint32_t j=0;etc&&j<list->viewFormatCount;j++)
                if(!r32_etc_format(list->pViewFormats[j])||r42_etc_mode(list->pViewFormats[j])!=xc)etc=VK_FORMAT_UNDEFINED;
        }
    }
    /* PR112: prefer tested GPU BC1->ASTC only for the already eligible
     * images, with format-list compatibility and native caps checked below.
     * BC3/4/5 retain the R43 ETC2/EAC implementation. */
    if(etc&&r45_astc_prefer(ci->format)&&r45_astc_mode(dev,ci->format,false)&&
       decoder->pipe[r45_astc_pipe(ci->format)]&&r44_astc_format(ci->format)){
        bool compatible=true;
        if(ci->pNext){
            const VkImageFormatListCreateInfo *list=(const VkImageFormatListCreateInfo *)ci->pNext;
            for(uint32_t j=0;j<list->viewFormatCount;j++)if(!r44_astc_format(list->pViewFormats[j]))compatible=false;
        }
        VkImageFormatProperties ap={0};
        VkFormat af=r44_astc_format(ci->format);
        if(compatible&&bc_etc_caps_query(decoder,pd,af,ci,&ap)&&
           ap.maxExtent.width>=ci->extent.width&&ap.maxExtent.height>=ci->extent.height&&
           ap.maxMipLevels>=ci->mipLevels&&ap.maxArrayLayers>=ci->arrayLayers&&
           (ap.sampleCounts&VK_SAMPLE_COUNT_1_BIT))etc=af;
    }
    if(etc){
        VkImageFormatProperties props={0};
        if(!bc_etc_caps_query(decoder,pd,etc,ci,&props)||
           props.maxExtent.width<ci->extent.width||props.maxExtent.height<ci->extent.height||
           props.maxMipLevels<ci->mipLevels||props.maxArrayLayers<ci->arrayLayers||
           !(props.sampleCounts&VK_SAMPLE_COUNT_1_BIT))etc=VK_FORMAT_UNDEFINED;
    }
    if(etc)mod.format=etc;
    VkImageFormatListCreateInfo fl;VkFormat formats[32];
    if(ci->pNext){
        const VkBaseInStructure *p=ci->pNext;
        if(p->sType!=VK_STRUCTURE_TYPE_IMAGE_FORMAT_LIST_CREATE_INFO||p->pNext)return VK_ERROR_FORMAT_NOT_SUPPORTED;
        fl=*(const VkImageFormatListCreateInfo *)p;if(fl.viewFormatCount>32)return VK_ERROR_FORMAT_NOT_SUPPORTED;
        for(uint32_t i=0;i<fl.viewFormatCount;i++){
            formats[i]=r44_is_astc(etc)?r44_astc_format(fl.pViewFormats[i]):etc?r32_etc_format(fl.pViewFormats[i]):mc7_bc_format(fl.pViewFormats[i]);
            if(formats[i]==VK_FORMAT_UNDEFINED)return VK_ERROR_FORMAT_NOT_SUPPORTED;
        }fl.pViewFormats=formats;mod.pNext=&fl;
    }
    struct bc_image *i=calloc(1,sizeof(*i));if(!i)return VK_ERROR_OUT_OF_HOST_MEMORY;
    VkResult r=fn(dev,&mod,a,out);
    if(r&&r44_is_astc(etc)){
        /* Retry the previously validated ETC/EAC representation before
         * falling all the way back to expanded texels. */
        VkFormat ef=r32_etc_format(ci->format);VkImageFormatProperties ep={0};
        if(ef&&bc_etc_caps_query(decoder,pd,ef,ci,&ep)&&
           ep.maxExtent.width>=ci->extent.width&&ep.maxExtent.height>=ci->extent.height&&
           ep.maxMipLevels>=ci->mipLevels&&ep.maxArrayLayers>=ci->arrayLayers&&
           (ep.sampleCounts&VK_SAMPLE_COUNT_1_BIT)){
            etc=ef;mod.format=ef;
            if(ci->pNext)for(uint32_t j=0;j<fl.viewFormatCount;j++)
                formats[j]=r32_etc_format(((const VkImageFormatListCreateInfo *)ci->pNext)->pViewFormats[j]);
            r=fn(dev,&mod,a,out);
        }
    }
    if(r&&etc){
        LOGI("R62 compressed image allocation fallback fmt=%d result=%d",ci->format,r);
        etc=VK_FORMAT_UNDEFINED;mod.format=mc7_bc_format(ci->format);
        if(ci->pNext)for(uint32_t j=0;j<fl.viewFormatCount;j++)
            formats[j]=mc7_bc_format(((const VkImageFormatListCreateInfo *)ci->pNext)->pViewFormats[j]);
        r=fn(dev,&mod,a,out);
    }
    if(r){free(i);return r;}
    i->dev=dev;i->image=*out;i->format=ci->format;i->etc_format=etc;
    if(etc){
        uint64_t count=atomic_fetch_add(&r32_etc_images,1)+1;
        if(count<=16||count%256==0)LOGI("R42 ETC image=%llu fmt=%d native=%d %ux%u mips=%u caps_hits=%llu caps_misses=%llu",
          (unsigned long long)count,ci->format,etc,ci->extent.width,ci->extent.height,ci->mipLevels,
          (unsigned long long)atomic_load(&bc_caps_hits),(unsigned long long)atomic_load(&bc_caps_misses));
    }
    unsigned bucket=bc_image_bucket(*out);
    pthread_mutex_lock(&r47_image_mu);i->next=bc_images[bucket];bc_images[bucket]=i;mc7_image_memo_invalidate(r67_image_epochs,bucket);pthread_mutex_unlock(&r47_image_mu);
    return r;
}
static VKAPI_ATTR void VKAPI_CALL bc_destroy_image(VkDevice dev,VkImage img,const VkAllocationCallbacks *a){
    pthread_mutex_lock(&r47_image_mu);struct bc_image **p=&bc_images[bc_image_bucket(img)];
    while(*p&&((*p)->dev!=dev||(*p)->image!=img))p=&(*p)->next;
    if(*p){struct bc_image *i=*p;*p=i->next;free(i);mc7_image_memo_invalidate(r67_image_epochs,bc_image_bucket(img));}pthread_mutex_unlock(&r47_image_mu);
    BC_FN(PFN_vkDestroyImage,fn,"vkDestroyImage",dev);if(fn)fn(dev,img,a);
}
static VKAPI_ATTR VkResult VKAPI_CALL bc_create_view(VkDevice dev,const VkImageViewCreateInfo *ci,const VkAllocationCallbacks *a,VkImageView *out){
    BC_FN(PFN_vkCreateImageView,fn,"vkCreateImageView",dev);if(!fn)return VK_ERROR_INITIALIZATION_FAILED;
    VkFormat etc=VK_FORMAT_UNDEFINED;
    VkFormat base=bc_find_image_pair(ci->image,&etc);
    if(base==VK_FORMAT_UNDEFINED)return fn(dev,ci,a,out);
    if(etc&&r42_etc_mode(base)!=r42_etc_mode(ci->format))return VK_ERROR_FORMAT_NOT_SUPPORTED;
    VkImageViewCreateInfo mod=*ci;
    mod.format=r44_is_astc(etc)?r44_astc_format(ci->format):etc?r32_etc_format(ci->format):mc7_bc_format(ci->format);
    if(mod.format==VK_FORMAT_UNDEFINED)return VK_ERROR_FORMAT_NOT_SUPPORTED;
    if(r44_is_astc(etc)&&(base==VK_FORMAT_BC4_UNORM_BLOCK||base==VK_FORMAT_BC5_UNORM_BLOCK)){
        bool bc5=base==VK_FORMAT_BC5_UNORM_BLOCK;
        mod.components=(VkComponentMapping){
            r45_bc_component(ci->components.r,0,bc5),r45_bc_component(ci->components.g,1,bc5),
            r45_bc_component(ci->components.b,2,bc5),r45_bc_component(ci->components.a,3,bc5)};
    }
    /* UNORM8 only for known LDR blocks produced by our shader, never HDR
     * or arbitrary native ASTC images. Preserve caller extension chains. */
    VkImageViewASTCDecodeModeEXT mode={.sType=VK_STRUCTURE_TYPE_IMAGE_VIEW_ASTC_DECODE_MODE_EXT,.decodeMode=VK_FORMAT_R8G8B8A8_UNORM};
    if(mod.format==VK_FORMAT_ASTC_4x4_UNORM_BLOCK&&!mod.pNext&&r44_decode_mode(dev))mod.pNext=&mode;
    VkResult r=fn(dev,&mod,a,out);
    if(r&&mod.pNext==&mode){mod.pNext=ci->pNext;r=fn(dev,&mod,a,out);}
    return r;
}
static VKAPI_ATTR VkResult VKAPI_CALL bc_alloc_cmd(VkDevice dev,const VkCommandBufferAllocateInfo *ai,VkCommandBuffer *out){
    BC_FN(PFN_vkAllocateCommandBuffers,fn,"vkAllocateCommandBuffers",dev);
    BC_FN(PFN_vkFreeCommandBuffers,fr,"vkFreeCommandBuffers",dev);
    if(!fn||!fr)return VK_ERROR_INITIALIZATION_FAILED;
    struct bc_cmd *list=NULL;
    bool push_tracking=false;
    pthread_mutex_lock(&memory_lock);
    for(struct tracked_device *td=devices;td;td=td->next)if(td->device==dev){push_tracking=td->r58_push_enabled;break;}
    pthread_mutex_unlock(&memory_lock);
    PFN_vkCmdPushDescriptorSetKHR native_push=NULL;
    if(push_tracking){
        native_push=(PFN_vkCmdPushDescriptorSetKHR)r56_cached_proc(dev,"vkCmdPushDescriptorSetKHR");
        if(!native_push)native_push=(PFN_vkCmdPushDescriptorSetKHR)r56_cached_proc(dev,"vkCmdPushDescriptorSet");
        if(!native_push)return VK_ERROR_INITIALIZATION_FAILED;
    }
    PFN_vkBeginCommandBuffer begin=(PFN_vkBeginCommandBuffer)r56_cached_proc(dev,"vkBeginCommandBuffer");
    PFN_vkResetCommandBuffer reset=(PFN_vkResetCommandBuffer)r56_cached_proc(dev,"vkResetCommandBuffer");
    for(uint32_t i=0;i<ai->commandBufferCount;i++){
        struct bc_cmd *c=calloc(1,sizeof(*c));if(!c){while(list){c=list;list=c->next;free(c);}return VK_ERROR_OUT_OF_HOST_MEMORY;}
        c->dev=dev;c->pool=ai->commandPool;c->native_begin=begin;c->native_reset=reset;c->r58_push_tracking=push_tracking;c->r59_native_push=native_push;c->next=list;list=c;
        const char *host=getenv("DM_BUILD_COMMIT"),*opt=getenv("MC7_POOL_BIND_DEDUP");
        c->pool_dedup=ai->level==VK_COMMAND_BUFFER_LEVEL_PRIMARY&&host&&!strcmp(host,"21d8242068b9")&&opt&&!strcmp(opt,"1");
        if(c->pool_dedup)atomic_store_explicit(&r55_graphics_dedup,true,memory_order_relaxed);
        const char *keep=getenv("MC7_POOL_KEEP_PIPELINE");
        c->pool_keep_pipeline=c->pool_dedup&&(!keep||strcmp(keep,"0"));
    }
    VkResult r=fn(dev,ai,out);
    if(r){while(list){struct bc_cmd *c=list;list=c->next;free(c);}return r;}
    pthread_mutex_lock(&bc_mu);
    for(uint32_t i=0;i<ai->commandBufferCount;i++){struct bc_cmd *c=list;list=c->next;c->cb=out[i];unsigned k=bc_cmd_bucket(c->cb);c->next=bc_cmds[k];bc_cmds[k]=c;r56_cmd_occupied[k>>6]|=UINT64_C(1)<<(k&63u);}
    pthread_mutex_unlock(&bc_mu);return r;
}
static VKAPI_ATTR void VKAPI_CALL bc_free_cmd(VkDevice dev,VkCommandPool pool,uint32_t n,const VkCommandBuffer *cmds){
    BC_FN(PFN_vkFreeCommandBuffers,fn,"vkFreeCommandBuffers",dev);if(fn)fn(dev,pool,n,cmds);
    for(uint32_t i=0;i<n;i++){
        pthread_mutex_lock(&bc_mu);unsigned k=bc_cmd_bucket(cmds[i]);struct bc_cmd **p=&bc_cmds[k];while(*p&&(*p)->cb!=cmds[i])p=&(*p)->next;
        struct bc_cmd *c=*p;
        if(c){*p=c->next;if(!bc_cmds[k])r56_cmd_occupied[k>>6]&=~(UINT64_C(1)<<(k&63u));atomic_fetch_add_explicit(&r69_cmd_epoch[k],1,memory_order_release);}
        pthread_mutex_unlock(&bc_mu);
        if(c){bc_release_temps(c);bc_free_tracking(c);}
    }
}
static VKAPI_ATTR VkResult VKAPI_CALL bc_reset_pool(VkDevice dev,VkCommandPool pool,VkCommandPoolResetFlags flags){
    BC_FN(PFN_vkResetCommandPool,fn,"vkResetCommandPool",dev);if(!fn)return VK_ERROR_INITIALIZATION_FAILED;
    VkResult r=fn(dev,pool,flags);if(!r)bc_cleanup_cmds(dev,pool,false,false,!(flags&VK_COMMAND_POOL_RESET_RELEASE_RESOURCES_BIT));return r;
}
static VKAPI_ATTR void VKAPI_CALL bc_destroy_pool(VkDevice dev,VkCommandPool pool,const VkAllocationCallbacks *a){
    BC_FN(PFN_vkDestroyCommandPool,fn,"vkDestroyCommandPool",dev);if(fn)fn(dev,pool,a);bc_cleanup_cmds(dev,pool,false,true,false);
}
static VKAPI_ATTR VkResult VKAPI_CALL bc_begin(VkCommandBuffer cb,const VkCommandBufferBeginInfo *bi){
    struct bc_cmd *c=bc_find_cmd(cb);if(!c)return VK_ERROR_INITIALIZATION_FAILED;
    PFN_vkBeginCommandBuffer fn=c->native_begin;if(!fn)return VK_ERROR_INITIALIZATION_FAILED;
    VkResult r=fn(cb,bi);if(!r){bc_reset_temps(c,true);c->simultaneous=(bi->flags&VK_COMMAND_BUFFER_USAGE_SIMULTANEOUS_USE_BIT)!=0;}return r;
}
static VKAPI_ATTR VkResult VKAPI_CALL bc_reset(VkCommandBuffer cb,VkCommandBufferResetFlags flags){
    struct bc_cmd *c=bc_find_cmd(cb);if(!c)return VK_ERROR_INITIALIZATION_FAILED;
    PFN_vkResetCommandBuffer fn=c->native_reset;if(!fn)return VK_ERROR_INITIALIZATION_FAILED;
    VkResult r=fn(cb,flags);if(!r)bc_reset_temps(c,!(flags&VK_COMMAND_BUFFER_RESET_RELEASE_RESOURCES_BIT));return r;
}
static VKAPI_ATTR VkResult VKAPI_CALL bc_end(VkCommandBuffer cb){
    PFN_vkEndCommandBuffer fn=atomic_load(&bc_native_end);if(!fn)return VK_ERROR_INITIALIZATION_FAILED;
    struct bc_cmd *c=bc_find_cmd(cb);VkResult r=fn(cb);
    if(c&&c->pool_seen){
        uint64_t seen=atomic_fetch_add_explicit(&r48_pool_seen,c->pool_seen,memory_order_relaxed)+c->pool_seen;
        uint64_t skipped=atomic_fetch_add_explicit(&r48_pool_skipped,c->pool_skipped,memory_order_relaxed)+c->pool_skipped;
        uint64_t reports=atomic_fetch_add_explicit(&r48_pool_reports,1,memory_order_relaxed)+1;
        if(reports<=4||reports%128==0)LOGI("R62 graphics pool binds seen=%llu skipped=%llu",(unsigned long long)seen,(unsigned long long)skipped);
        c->pool_seen=c->pool_skipped=0;
    }
    return r?r:c?c->error:VK_SUCCESS;
}
static VKAPI_ATTR void VKAPI_CALL bc_bind(VkCommandBuffer cb,VkPipelineBindPoint point,VkPipeline p){
    PFN_vkCmdBindPipeline fn=atomic_load(&bc_native_bind);if(fn)fn(cb,point,p);
    if(point==VK_PIPELINE_BIND_POINT_COMPUTE){struct bc_cmd *c=bc_find_cmd(cb);if(c)c->compute=p;}
    else if(point==VK_PIPELINE_BIND_POINT_GRAPHICS&&atomic_load_explicit(&r55_graphics_dedup,memory_order_relaxed)){struct bc_cmd *c=bc_find_cmd(cb);if(c&&c->pool_dedup&&!c->pool_keep_pipeline)mc7_pool_bind_clear(&c->graphics_pool);}
}
static VKAPI_ATTR void VKAPI_CALL bc_push(VkCommandBuffer cb,VkPipelineLayout l,VkShaderStageFlags st,uint32_t off,uint32_t size,const void *data){
    PFN_vkCmdPushConstants fn=atomic_load(&bc_native_push);if(fn)fn(cb,l,st,off,size,data);
    if(!(st&VK_SHADER_STAGE_COMPUTE_BIT))return;
    struct bc_cmd *c=bc_find_cmd(cb);if(!c)return;
    if(size>256||!data){c->overflow=true;return;}
    /* Keep the native call. Only avoid redundant bookkeeping when the
     * last restore record is byte-identical; do not reorder overlaps. */
    if(c->np){
        struct bc_push *last=&c->pushes[c->np-1];
        if(last->layout==l&&last->stages==st&&last->off==off&&last->size==size&&
           !memcmp(last->data,data,size))return;
    }
    uint32_t i=0;while(i<c->np&&(c->pushes[i].layout!=l||c->pushes[i].stages!=st||c->pushes[i].off!=off||c->pushes[i].size!=size))i++;
    if(i==c->np&&!bc_grow_pushes(c)){c->overflow=true;return;}
    if(i<c->np){memmove(c->pushes+i,c->pushes+i+1,(c->np-i-1)*sizeof(c->pushes[0]));c->np--;}
    struct bc_push *p=&c->pushes[c->np++];p->layout=l;p->stages=st;p->off=off;p->size=size;memcpy(p->data,data,size);
}
/* Preserve compute descriptor binds, including dynamic offsets. */
static VKAPI_ATTR void VKAPI_CALL bc_sets(VkCommandBuffer cb,VkPipelineBindPoint point,VkPipelineLayout l,uint32_t first,uint32_t n,const VkDescriptorSet *sets,uint32_t ndyn,const uint32_t *offsets){
    PFN_vkCmdBindDescriptorSets fn=atomic_load(&bc_native_sets);
    if(point==VK_PIPELINE_BIND_POINT_GRAPHICS&&atomic_load_explicit(&r55_graphics_dedup,memory_order_relaxed)&&!atomic_load_explicit(&r48_other_descriptor_api,memory_order_relaxed)){
        struct bc_cmd *c=bc_find_cmd(cb);
        if(c&&c->pool_dedup){
            if(first==0||first==1)c->pool_seen++;
            if(mc7_pool_bind_repeat(&c->graphics_pool,l,first,n,sets,ndyn)){c->pool_skipped++;return;}
        }
    }
    if(fn)fn(cb,point,l,first,n,sets,ndyn,offsets);
    if(point!=VK_PIPELINE_BIND_POINT_COMPUTE)return;
    struct bc_cmd *c=bc_find_cmd(cb);if(!c||!n)return;
    if(c->r58_push_tracking){if(!r58_journal_bind(&c->r58_journal,l,first,n,sets,ndyn,offsets))c->overflow=true;return;}
    if(n>16||ndyn>64||!sets||(ndyn&&!offsets)){c->overflow=true;return;}
    if(c->ns){
        struct bc_set_bind *last=&c->sets[c->ns-1];
        if(last->layout==l&&last->first==first&&last->count==n&&last->ndyn==ndyn&&
           !memcmp(last->sets,sets,n*sizeof(*sets))&&(!ndyn||!memcmp(last->offsets,offsets,ndyn*sizeof(*offsets))))return;
    }
    uint32_t i=0;
    while(i<c->ns&&(c->sets[i].layout!=l||c->sets[i].first!=first||c->sets[i].count!=n))i++;
    if(i==c->ns&&!bc_grow_sets(c)){c->overflow=true;return;}
    if(i<c->ns){memmove(c->sets+i,c->sets+i+1,(c->ns-i-1)*sizeof(c->sets[0]));c->ns--;}
    struct bc_set_bind *b=&c->sets[c->ns++];b->layout=l;b->first=first;b->count=n;b->ndyn=ndyn;
    memcpy(b->sets,sets,n*sizeof(*sets));if(ndyn)memcpy(b->offsets,offsets,ndyn*sizeof(*offsets));
}
/* Graphics push calls never enter the compute history. Payloads for
 * compute are copied before the encoder's input storage can be recycled. */
static VKAPI_ATTR void VKAPI_CALL r58_push_desc(VkCommandBuffer cb,VkPipelineBindPoint bp,
    VkPipelineLayout l,uint32_t set,uint32_t n,const VkWriteDescriptorSet *w){
    struct bc_cmd *c=bc_find_cmd(cb);
    if(!c||!c->r58_push_tracking){
        PFN_vkCmdPushDescriptorSetKHR fn=atomic_load(&r58_native_push_desc);
        if(fn)fn(cb,bp,l,set,n,w);
        if(c&&bp==VK_PIPELINE_BIND_POINT_COMPUTE)c->overflow=true;
        return;
    }
    PFN_vkCmdPushDescriptorSetKHR fn=c->r59_native_push;
    if(!n)return;
    /* Pinned host: one descriptor per write and set 0. Keep the native
     * driver's advertised limit authoritative; never invent a resource.
     * No borrowed encoder pointers are passed to the vendor call. */
    VkWriteDescriptorSet clean[64];
    union r58_value values[64];
    uint32_t bad=0;
    if(!fn||!l||set!=0||n>64||!w||
        (bp!=VK_PIPELINE_BIND_POINT_GRAPHICS&&bp!=VK_PIPELINE_BIND_POINT_COMPUTE))goto reject;
    for(bad=0;bad<n;bad++)if(!r59_clean_write(&w[bad],&clean[bad],&values[bad]))goto reject;
    if(bp==VK_PIPELINE_BIND_POINT_COMPUTE){
        if(!r58_journal_push(&c->r58_journal,l,set,n,clean)){c->overflow=true;goto reject;}
        atomic_fetch_add_explicit(&r58_compute_pushes,1,memory_order_relaxed);
    }
    static atomic_uint_fast64_t calls;
    uint64_t k=atomic_fetch_add_explicit(&calls,1,memory_order_relaxed)+1;
    if(k<=8||!(k&65535u))
        LOGI("R62 native push call=%llu bind_point=%d count=%u first_binding=%u first_type=%d",
            (unsigned long long)k,bp,n,clean[0].dstBinding,clean[0].descriptorType);
    fn(cb,bp,l,set,n,clean);
    return;
reject:
    c->error=VK_ERROR_FEATURE_NOT_PRESENT;
    c->overflow=true;
    static atomic_uint rejected;
    if(atomic_fetch_add_explicit(&rejected,1,memory_order_relaxed)<16)
        LOGE("R62 unsupported push payload bp=%d set=%u count=%u index=%u; command buffer will fail",bp,set,n,bad);
}
static VKAPI_ATTR void VKAPI_CALL r58_push_template(VkCommandBuffer cb,VkDescriptorUpdateTemplate t,
    VkPipelineLayout l,uint32_t set,const void *data){
    PFN_vkCmdPushDescriptorSetWithTemplateKHR fn=atomic_load(&r58_native_push_template);
    if(fn)fn(cb,t,l,set,data);
    /* The pinned host does not use templates. Do not decode opaque data. */
    struct bc_cmd *c=bc_find_cmd(cb);if(c)c->overflow=true;
}
static VKAPI_ATTR void VKAPI_CALL r48_execute(VkCommandBuffer cb,uint32_t n,const VkCommandBuffer *commands){
    if(atomic_load_explicit(&r55_graphics_dedup,memory_order_relaxed)){struct bc_cmd *c=bc_find_cmd(cb);if(c)mc7_pool_bind_clear(&c->graphics_pool);}
    PFN_vkCmdExecuteCommands fn=atomic_load(&r48_native_execute);if(fn)fn(cb,n,commands);
    /* State of primary is undefined after executing secondary buffers. */
    struct bc_cmd *c=bc_find_cmd(cb);if(c&&c->r58_push_tracking){r58_journal_clear(&c->r58_journal);c->compute=VK_NULL_HANDLE;c->np=0;c->ns=0;c->overflow=false;}
}
static VkResult bc_temp_alloc(struct bc_cmd *c,struct bc_device *d,uint64_t size,struct bc_temp **out){
    /* Each scratch allocation is private to one recorded command buffer.
     * Sequential decodes can safely reuse it with a transfer/compute barrier.
     * Keep old allocations until reset because earlier commands reference them. */
    struct bc_temp *best=NULL;
    for(struct bc_temp *t=c->temps;t;t=t->next)
        if(t->capacity>=size&&(!best||t->capacity<best->capacity))best=t;
    if(best){*out=best;atomic_fetch_add(&bc_reuse,1);return VK_SUCCESS;}
    uint64_t capacity=4096;
    while(capacity<size&&capacity<BC_MAX_BYTES)capacity*=2;
    if(capacity<size)return VK_ERROR_OUT_OF_DEVICE_MEMORY;
    VkDevice dev=c->dev;
    BC_FN(PFN_vkCreateBuffer,cb,"vkCreateBuffer",dev);BC_FN(PFN_vkDestroyBuffer,db,"vkDestroyBuffer",dev);
    BC_FN(PFN_vkGetBufferMemoryRequirements,req,"vkGetBufferMemoryRequirements",dev);
    BC_FN(PFN_vkAllocateMemory,al,"vkAllocateMemory",dev);BC_FN(PFN_vkFreeMemory,fr,"vkFreeMemory",dev);
    BC_FN(PFN_vkBindBufferMemory,bind,"vkBindBufferMemory",dev);
    BC_FN(PFN_vkCreateDescriptorPool,dp,"vkCreateDescriptorPool",dev);
    BC_FN(PFN_vkDestroyDescriptorPool,dd,"vkDestroyDescriptorPool",dev);
    BC_FN(PFN_vkAllocateDescriptorSets,ds,"vkAllocateDescriptorSets",dev);
    BC_FN(PFN_vkUpdateDescriptorSets,up,"vkUpdateDescriptorSets",dev);
    if(!cb||!db||!req||!al||!fr||!bind||!dp||!dd||!ds||!up)return VK_ERROR_FEATURE_NOT_PRESENT;
    struct bc_temp *t=calloc(1,sizeof(*t));if(!t)return VK_ERROR_OUT_OF_HOST_MEMORY;
    VkBufferCreateInfo bi={.sType=VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,.size=capacity,.usage=VK_BUFFER_USAGE_TRANSFER_SRC_BIT|VK_BUFFER_USAGE_TRANSFER_DST_BIT|VK_BUFFER_USAGE_STORAGE_BUFFER_BIT};
    VkResult r=cb(dev,&bi,NULL,&t->buf);if(r)goto fail;
    VkMemoryRequirements mr;req(dev,t->buf,&mr);if(mr.size>BC_MAX_BYTES){r=VK_ERROR_OUT_OF_DEVICE_MEMORY;goto fail;}
    uint64_t old=atomic_fetch_add(&bc_bytes,mr.size);
    if(old+mr.size>BC_LIVE_BYTES){atomic_fetch_sub(&bc_bytes,mr.size);r=VK_ERROR_OUT_OF_DEVICE_MEMORY;goto fail;}
    t->bytes=mr.size;
    const VkPhysicalDeviceMemoryProperties *mp=&d->memory;
    uint32_t type=UINT32_MAX;
    /* Prefer a GPU-local type without CPU mapping flags if available.
     * Scratch is accessed only by transfer and compute commands. */
    for(uint32_t i=0;i<mp->memoryTypeCount;i++){
        VkMemoryPropertyFlags flags=mp->memoryTypes[i].propertyFlags;
        if(!(mr.memoryTypeBits&(1u<<i))||!(flags&VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)||
           (flags&(VK_MEMORY_PROPERTY_PROTECTED_BIT|VK_MEMORY_PROPERTY_LAZILY_ALLOCATED_BIT)))continue;
        if(type==UINT32_MAX)type=i;
        if(!(flags&VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT)){type=i;break;}
    }
    if(type==UINT32_MAX){r=VK_ERROR_FEATURE_NOT_PRESENT;goto fail;}
    VkMemoryAllocateInfo ai={.sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,.allocationSize=mr.size,.memoryTypeIndex=type};
    if((r=al(dev,&ai,NULL,&t->mem))||(r=bind(dev,t->buf,t->mem,0)))goto fail;
    VkDescriptorPoolSize ps={.type=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,.descriptorCount=1};
    VkDescriptorPoolCreateInfo pi={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,.maxSets=1,.poolSizeCount=1,.pPoolSizes=&ps};
    if((r=dp(dev,&pi,NULL,&t->descriptor_pool)))goto fail;
    VkDescriptorSetAllocateInfo si={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,.descriptorPool=t->descriptor_pool,.descriptorSetCount=1,.pSetLayouts=&d->set_layout};
    if((r=ds(dev,&si,&t->descriptor_set)))goto fail;
    VkDescriptorBufferInfo dbi={.buffer=t->buf,.range=capacity};
    VkWriteDescriptorSet wr={.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,.dstSet=t->descriptor_set,.dstBinding=0,.descriptorCount=1,.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,.pBufferInfo=&dbi};
    up(dev,1,&wr,0,NULL);
    t->capacity=capacity;
    t->next=c->temps;c->temps=t;*out=t;atomic_fetch_add(&bc_new,1);return VK_SUCCESS;
fail:
    if(t->descriptor_pool)dd(dev,t->descriptor_pool,NULL);
    if(t->buf)db(dev,t->buf,NULL);
    if(t->mem)fr(dev,t->mem,NULL);
    if(t->bytes)atomic_fetch_sub(&bc_bytes,t->bytes);
    free(t);return r;
}
static void bc_record_error(struct bc_cmd *c,VkResult r,VkFormat fmt){
    if(c)c->error=r;
    unsigned n=atomic_fetch_add(&bc_errors,1)+1;
    if(n<=16)LOGE("R42 BC upload rejected fmt=%d result=%d",fmt,r);
}
static void bc_copy_batch(VkCommandBuffer cb,VkBuffer src,VkImage img,VkImageLayout layout,uint32_t n,const VkBufferImageCopy *regions,VkFormat fmt,struct bc_cmd *c,bool etc,bool astc){
    PFN_vkCmdCopyBufferToImage fn=atomic_load(&bc_native_copy);if(!fn)return;
    if(!c||c->overflow||!n||n>256){bc_record_error(c,VK_ERROR_FEATURE_NOT_PRESENT,fmt);return;}
    struct bc_device *d=c->decoder;
    if(!d)c->decoder=d=bc_init(c->dev);
    if(!d){bc_record_error(c,VK_ERROR_FEATURE_NOT_PRESENT,fmt);return;}
    PFN_vkCmdCopyBuffer copy=d->copy;
    PFN_vkCmdPipelineBarrier bar=d->bar;
    PFN_vkCmdBindPipeline bind=d->bind;
    PFN_vkCmdPushConstants push=d->push;
    PFN_vkCmdDispatch dispatch=d->dispatch;
    PFN_vkCmdBindDescriptorSets sets=d->sets;
    PFN_vkCmdPushDescriptorSetKHR host_push=NULL;
    if(c->r58_push_tracking){
        host_push=c->r59_native_push;
        if(!host_push){bc_record_error(c,VK_ERROR_FEATURE_NOT_PRESENT,fmt);return;}
    }
    const uint32_t block=panvk_bc_block_size(fmt),texel=mc7_bc_texel(fmt);
    uint64_t total=0,inplace_regions=0,inplace_bytes=0;
    const bool can_inplace=etc&&(astc?r45_astc_mode(c->dev,fmt,true):r42_runtime_mode(c->dev,fmt));
    const uint32_t dst_block=astc?16:block;
    VkBufferCopy copies[256];VkBufferImageCopy decoded[256];struct panvk_bc_decode_push pc[256];
    uint32_t etcpc[256][14];
    for(uint32_t i=0;i<n;i++){
        const VkBufferImageCopy *r=&regions[i];
        uint64_t w=r->imageExtent.width,h=r->imageExtent.height,z=(uint64_t)r->imageExtent.depth*r->imageSubresource.layerCount;
        uint64_t row=((r->bufferRowLength?r->bufferRowLength:w)+3)/4*block;
        uint64_t slice=((r->bufferImageHeight?r->bufferImageHeight:h)+3)/4*row;
        if(!w||!h||!z||w>16384||h>16384||z>2048||row>UINT32_MAX||slice>UINT32_MAX||
           r->bufferOffset%4||r->imageSubresource.aspectMask!=VK_IMAGE_ASPECT_COLOR_BIT){bc_record_error(c,VK_ERROR_FORMAT_NOT_SUPPORTED,fmt);return;}
        uint64_t in=(z-1)*slice+((h-1)/4)*row+((w+3)/4)*block;
        uint64_t dst_row=etc?((w+3)/4)*dst_block:mc7_bc_row(w,texel);
        uint64_t rows=etc?(h+3)/4:h,out=dst_row*rows*z;
        /* Exact matching tight pitches only; never overwrite guest memory.
         * The shader reads and writes the same disjoint block in scratch. */
        bool inplace=can_inplace&&row==dst_row&&slice==dst_row*rows&&in==out;
        uint64_t need=inplace?in:in+out;
        if(in>BC_MAX_BYTES||out>BC_MAX_BYTES||total+need+128>BC_MAX_BYTES){bc_record_error(c,VK_ERROR_OUT_OF_DEVICE_MEMORY,fmt);return;}
        copies[i]=(VkBufferCopy){.srcOffset=r->bufferOffset,.dstOffset=total,.size=in};
        total=mc7_copy_scratch_end(total+in,etc&&!astc);
        decoded[i]=*r;decoded[i].bufferOffset=inplace?copies[i].dstOffset:total;decoded[i].bufferRowLength=etc?0:(uint32_t)(dst_row/texel);decoded[i].bufferImageHeight=0;
        if(inplace){inplace_regions++;inplace_bytes+=out;}
        else total=mc7_copy_scratch_end(total+out,etc&&!astc);
        pc[i]=(struct panvk_bc_decode_push){.src_row_B=(uint32_t)row,.src_slice_B=(uint32_t)slice,
           .dst_row_B=(uint32_t)dst_row,.dst_slice_B=(uint32_t)(dst_row*h),.width=(int32_t)w,.height=(int32_t)h,.depth=(int32_t)z,.format=fmt};
        if(etc){
            uint32_t p[14]={(uint32_t)copies[i].dstOffset,0,(uint32_t)decoded[i].bufferOffset,0,
                (uint32_t)row,(uint32_t)slice,(uint32_t)dst_row,(uint32_t)(dst_row*rows),
                0,0,(uint32_t)((w+3)/4),(uint32_t)rows,r42_etc_mode(fmt),0x30000u};
            memcpy(etcpc[i],p,sizeof(p));
        }
    }
    struct bc_temp *t=NULL;VkResult r=bc_temp_alloc(c,d,total,&t);
    if(r){bc_record_error(c,r,fmt);return;}
    /* Preserve producer stages, but restrict visibility to the actual input buffer. */
    VkBufferMemoryBarrier input={.sType=VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER,
        .srcAccessMask=VK_ACCESS_MEMORY_WRITE_BIT|VK_ACCESS_HOST_WRITE_BIT,
        .dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT,
        .srcQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED,.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED,
        .buffer=src,.offset=0,.size=VK_WHOLE_SIZE};
    /* Batch source availability and scratch reuse in one barrier below.
     * Preserve the global alias dependency for compressed input. */
    /* Previous copy-to-image reads the decoded region; previous compute
     * reads the compressed region and writes the decoded one. Complete all
     * those accesses before either region is overwritten in this upload.
     * The source buffer's own producer dependency above is unchanged. */
    VkBufferMemoryBarrier reuse={.sType=VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER,
        .srcAccessMask=VK_ACCESS_TRANSFER_READ_BIT|VK_ACCESS_TRANSFER_WRITE_BIT|VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT,
        .dstAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT|VK_ACCESS_SHADER_WRITE_BIT,
        .srcQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED,.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED,
        .buffer=t->buf,.offset=0,.size=VK_WHOLE_SIZE};
    VkMemoryBarrier mb={.sType=VK_STRUCTURE_TYPE_MEMORY_BARRIER,
        .srcAccessMask=VK_ACCESS_MEMORY_WRITE_BIT|VK_ACCESS_HOST_WRITE_BIT,.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT};
    VkBufferMemoryBarrier deps[2];uint32_t ndeps=0;
    if(!etc)deps[ndeps++]=input;
    if(t->used)deps[ndeps++]=reuse;
    VkPipelineStageFlags dst=VK_PIPELINE_STAGE_TRANSFER_BIT;
    if(t->used)dst|=VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
    bar(cb,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT|VK_PIPELINE_STAGE_HOST_BIT,dst,
        0,etc?1:0,etc?&mb:NULL,ndeps,ndeps?deps:NULL,0,NULL);
    t->used=true;
    /* Save per-region decoder offsets before compacting the copy list.
     * Merge only adjacent source AND scratch ranges, never across padding.
     * Keep each original dispatch and decoded image region unchanged. */
    if(!etc)for(uint32_t i=0;i<n;i++){
        pc[i].src[0]=(uint32_t)copies[i].dstOffset;pc[i].src[1]=1;
        pc[i].dst[0]=(uint32_t)decoded[i].bufferOffset;pc[i].dst[1]=1;
    }
    /* A single region cannot merge. For multiple regions retain the strict byte mapping. */
    uint32_t nc=n>1?mc7_coalesce_copies(copies,n):n;
    if(nc<n)atomic_fetch_add_explicit(&r47_copy_regions_saved,n-nc,memory_order_relaxed);
    atomic_fetch_add_explicit(n>1?&r86_copy_multi:&r86_copy_single,1,memory_order_relaxed);
    copy(cb,src,t->buf,nc,copies);
    reuse.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;reuse.dstAccessMask=VK_ACCESS_SHADER_READ_BIT|(inplace_regions?VK_ACCESS_SHADER_WRITE_BIT:0);
    reuse.size=total;
    bar(cb,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,0,0,NULL,1,&reuse,0,NULL);
    bind(cb,VK_PIPELINE_BIND_POINT_COMPUTE,d->pipe[astc?r45_astc_pipe(fmt):etc?4:panvk_bc_shader_index(fmt)]);
    sets(cb,VK_PIPELINE_BIND_POINT_COMPUTE,d->layout,0,1,&t->descriptor_set,0,NULL);
    uint64_t etc_blocks=0;
    for(uint32_t i=0;i<n;i++){
        if(etc){
            push(cb,d->layout,VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(etcpc[i]),etcpc[i]);
            dispatch(cb,(etcpc[i][10]+15)/16,(etcpc[i][11]+3)/4,(uint32_t)pc[i].depth);
            etc_blocks+=(uint64_t)etcpc[i][10]*etcpc[i][11]*(uint32_t)pc[i].depth;
            continue;
        }
        push(cb,d->layout,VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(pc[i]),&pc[i]);
        uint32_t x=(uint32_t)pc[i].width;
        if(texel<4){uint32_t k=4/texel;x=(x+k-1)/k;}
        dispatch(cb,(x+7)/8,((uint32_t)pc[i].height+7)/8,(uint32_t)pc[i].depth);
    }
    reuse.srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT;reuse.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
    bar(cb,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,NULL,1,&reuse,0,NULL);
    fn(cb,t->buf,img,layout,n,decoded);
    if(c->compute)bind(cb,VK_PIPELINE_BIND_POINT_COMPUTE,c->compute);
    if(c->r58_push_tracking){
        if(!r58_journal_replay(&c->r58_journal,cb,sets,host_push)){bc_record_error(c,VK_ERROR_FEATURE_NOT_PRESENT,fmt);return;}
        if(c->r58_journal.count){uint64_t k=atomic_fetch_add_explicit(&r58_compute_restores,1,memory_order_relaxed)+1;
            if(k<=4||k%256==0)LOGI("R62 compute descriptor restores=%llu pushes=%llu journal_ops=%u bytes=%zu",(unsigned long long)k,(unsigned long long)atomic_load(&r58_compute_pushes),c->r58_journal.count,c->r58_journal.bytes);}
    }else for(uint32_t i=0;i<c->ns;i++){struct bc_set_bind *p=&c->sets[i];sets(cb,VK_PIPELINE_BIND_POINT_COMPUTE,p->layout,p->first,p->count,p->sets,p->ndyn,p->offsets);}
    for(uint32_t i=0;i<c->np;i++){struct bc_push *p=&c->pushes[i];push(cb,p->layout,p->stages,p->off,p->size,p->data);}
    if(astc){
        uint64_t a=atomic_fetch_add(&r44_astc_uploads,1)+1;
        unsigned m=r42_etc_mode(fmt);
        uint64_t per=atomic_fetch_add(&r45_astc_per_mode[m],1)+1;
        if(per<=4||per%128==0)LOGI("R62 PR112 ASTC mode=%u uploads=%llu mode_uploads=%llu blocks_this_batch=%llu inplace_regions=%llu",m,(unsigned long long)a,(unsigned long long)per,(unsigned long long)etc_blocks,(unsigned long long)inplace_regions);
    }
    if(etc){
        atomic_fetch_add_explicit(&r32_etc_blocks,etc_blocks,memory_order_relaxed);
        atomic_fetch_add_explicit(&bc_inplace_regions,inplace_regions,memory_order_relaxed);
        atomic_fetch_add_explicit(&bc_inplace_bytes,inplace_bytes,memory_order_relaxed);
        uint64_t done=atomic_fetch_add(&r32_etc_uploads,1)+1;
        if(done<=8||done%128==0)LOGI("R42 ETC runtime uploads=%llu blocks=%llu images=%llu staging=%llu MiB rejected=%llu inplace_regions=%llu scratch_avoided_total_MiB=%llu",
            (unsigned long long)done,(unsigned long long)atomic_load(&r32_etc_blocks),
            (unsigned long long)atomic_load(&r32_etc_images),(unsigned long long)(atomic_load(&bc_bytes)>>20),
            (unsigned long long)atomic_load(&r32_etc_rejected),
            (unsigned long long)atomic_load(&bc_inplace_regions),(unsigned long long)(atomic_load(&bc_inplace_bytes)>>20));
        if(done%1024==0)LOGI("R62 scratch retained on completed resets=%llu",(unsigned long long)atomic_load_explicit(&r52_scratch_retained,memory_order_relaxed));
        if(done%1024==0)LOGI("R86 copy batches single=%llu multi=%llu merged=%llu",
            (unsigned long long)atomic_load_explicit(&r86_copy_single,memory_order_relaxed),
            (unsigned long long)atomic_load_explicit(&r86_copy_multi,memory_order_relaxed),
            (unsigned long long)atomic_load_explicit(&r47_copy_regions_saved,memory_order_relaxed));
        return;
    }
    uint64_t done=atomic_fetch_add(&bc_uploads,1)+1;
    if(done<=8||done%128==0)LOGI("R42 BC GPU decode recorded fmt=%d uploads=%llu staging=%llu MiB new=%llu reused=%llu errors=%u splits=%llu",fmt,(unsigned long long)done,(unsigned long long)(atomic_load(&bc_bytes)>>20),(unsigned long long)atomic_load(&bc_new),(unsigned long long)atomic_load(&bc_reuse),atomic_load(&bc_errors),(unsigned long long)atomic_load(&bc_split));
}
/* Keep small batches intact. Large regions are decomposed along the
 * original compressed block rows and array/depth slices. The source
 * pitch is unchanged; each emitted copy targets the corresponding
 * uncompressed image offset. Scratch space remains command-local. */
static VKAPI_ATTR void VKAPI_CALL bc_copy(VkCommandBuffer cb,VkBuffer src,VkImage img,VkImageLayout layout,uint32_t n,const VkBufferImageCopy *regions){
    VkFormat native_etc=VK_FORMAT_UNDEFINED;
    VkFormat fmt=bc_find_image_pair(img,&native_etc);
    if(!panvk_format_is_bc(fmt)){
        PFN_vkCmdCopyBufferToImage fn=atomic_load(&bc_native_copy);
        if(fn)fn(cb,src,img,layout,n,regions);
        return;
    }
    struct bc_cmd *c=bc_find_cmd(cb);
    if(!c||!regions||!n||n>256||c->overflow||c->simultaneous){bc_record_error(c,VK_ERROR_FEATURE_NOT_PRESENT,fmt);return;}
    if(c->error)return;
    bool etc=native_etc!=VK_FORMAT_UNDEFINED,astc=r44_is_astc(native_etc);
    uint32_t blk=panvk_bc_block_size(fmt),tex=mc7_bc_texel(fmt),dst_blk=astc?16:blk;
    uint64_t total=0,region_bytes[256];
    for(uint32_t i=0;i<n;i++){
        const VkBufferImageCopy *r=&regions[i];
        uint64_t w=r->imageExtent.width,h=r->imageExtent.height;
        uint64_t depth=r->imageExtent.depth,layers=r->imageSubresource.layerCount,z=depth*layers;
        uint64_t rp=r->bufferRowLength?r->bufferRowLength:w,ih=r->bufferImageHeight?r->bufferImageHeight:h;
        uint64_t row=(rp+3)/4*blk,slice=(ih+3)/4*row;
        if(!w||!h||!depth||!layers||w>16384||h>16384||z>2048||rp<w||ih<h||
           row>UINT32_MAX||slice>UINT32_MAX||r->bufferOffset%blk||
           (depth>1&&layers>1)||r->imageSubresource.aspectMask!=VK_IMAGE_ASPECT_COLOR_BIT||
           r->imageOffset.x<0||r->imageOffset.y<0||r->imageOffset.z<0||
           r->imageOffset.x%4||r->imageOffset.y%4||
           (uint64_t)r->imageOffset.y+h>INT32_MAX||(uint64_t)r->imageOffset.z+depth>INT32_MAX||
           (uint64_t)r->imageSubresource.baseArrayLayer+layers>UINT32_MAX){
            bc_record_error(c,VK_ERROR_FORMAT_NOT_SUPPORTED,fmt);return;
        }
        uint64_t input=(z-1)*slice+((h-1)/4)*row+((w+3)/4)*blk;
        if(r->bufferOffset>UINT64_MAX-input){bc_record_error(c,VK_ERROR_FORMAT_NOT_SUPPORTED,fmt);return;}
        uint64_t output=etc?((w+3)/4)*dst_blk*((h+3)/4)*z:mc7_bc_row(w,tex)*h*z;
        bool inplace=etc&&(astc?r45_astc_mode(c->dev,fmt,true):r42_runtime_mode(c->dev,fmt))&&
            row==((w+3)/4)*dst_blk&&slice==row*((h+3)/4)&&input==output;
        region_bytes[i]=mc7_copy_scratch_end(input,etc&&!astc)+(inplace?0:mc7_copy_scratch_end(output,etc&&!astc));
        total+=region_bytes[i];
    }
    if(total<=BC_MAX_BYTES-128){bc_copy_batch(cb,src,img,layout,n,regions,fmt,c,etc,astc);return;}
    atomic_fetch_add(&bc_split,1);
    for(uint32_t i=0;i<n;i++){
        if(region_bytes[i]<=BC_MAX_BYTES-128){
            uint64_t bytes=region_bytes[i];uint32_t j=i+1;
            while(j<n&&region_bytes[j]<=BC_MAX_BYTES-128-bytes){bytes+=region_bytes[j];j++;}
            bc_copy_batch(cb,src,img,layout,j-i,regions+i,fmt,c,etc,astc);
            if(c->error)return;
            i=j-1;continue;
        }
        const VkBufferImageCopy *r=&regions[i];
        uint64_t w=r->imageExtent.width,h=r->imageExtent.height;
        uint64_t rp=r->bufferRowLength?r->bufferRowLength:w,ih=r->bufferImageHeight?r->bufferImageHeight:h;
        uint64_t row=(rp+3)/4*blk,slice=(ih+3)/4*row;
        /* Match the actual in-place eligibility of each tight stripe.
         * BC3/5 ASTC and same-size ETC/EAC require only one region;
         * BC1/4 ASTC expansion still reserves separate source/destination. */
        uint64_t dst_row=etc?((w+3)/4)*dst_blk:4*mc7_bc_row(w,tex);
        bool stripe_inplace=etc&&row==dst_row&&blk==dst_blk&&
            (astc?r45_astc_mode(c->dev,fmt,true):r42_runtime_mode(c->dev,fmt));
        uint64_t stripe_blocks=(BC_MAX_BYTES-256)/(row+(stripe_inplace?0:dst_row));
        if(!stripe_blocks){bc_record_error(c,VK_ERROR_OUT_OF_DEVICE_MEMORY,fmt);return;}
        uint64_t stripe=4*stripe_blocks;
        for(uint32_t layer=0;layer<r->imageSubresource.layerCount;layer++){
            for(uint32_t z=0;z<r->imageExtent.depth;z++){
                for(uint64_t y=0;y<h;y+=stripe){
                    VkBufferImageCopy part=*r;
                    part.bufferOffset=r->bufferOffset+((uint64_t)layer*r->imageExtent.depth+z)*slice+(y/4)*row;
                    part.bufferRowLength=(uint32_t)rp;
                    part.bufferImageHeight=0;
                    part.imageSubresource.baseArrayLayer+=layer;
                    part.imageSubresource.layerCount=1;
                    part.imageOffset.y+=(int32_t)y;
                    part.imageOffset.z+=(int32_t)z;
                    part.imageExtent.height=(uint32_t)((h-y)<stripe?h-y:stripe);
                    part.imageExtent.depth=1;
                    bc_copy_batch(cb,src,img,layout,1,&part,fmt,c,etc,astc);
                    if(c->error)return;
                }
            }
        }
    }
}
#undef BC_FN
