/* SPDX-License-Identifier: GPL-3.0-or-later
 * Experimental NXNative-only BC sampled-image upload path.
 * Shader interface and shader binaries from Blobferry (pinned commit in CI),
 * derived from PanVK. No complete Vulkan textureCompressionBC feature claim.
 * Internal buffers live until the host resets/frees the command buffer.
 */
#include "bc/panvk_bc.h"
#include "bc/mc7_fc166_s3tc_spv.h"
#include "bc/mc7_etc_runtime_spv.h"
#include "bc/mc7_astc_spv.h"
#include "mc7_copy_coalesce.h"
#include "mc7_bc_batch.h"
#include "mc7_pool_bind.h"
#include "mc7_push_journal.h"
#include "mc7_cv12_copy.h"
#include "mc7_optional_live.h"
static bool r32_etc_device(VkDevice dev,VkPhysicalDevice *pd);
static VkFormat mc7_bc_format(VkFormat f){
    if(mc7_bc_rgba8_only(f))return mc7_bc_fallback_format(f);
    switch(f){
    case VK_FORMAT_BC4_UNORM_BLOCK:return VK_FORMAT_R8_UNORM;
    case VK_FORMAT_BC4_SNORM_BLOCK:return VK_FORMAT_R8_SNORM;
    case VK_FORMAT_BC5_UNORM_BLOCK:return VK_FORMAT_R8G8_UNORM;
    case VK_FORMAT_BC5_SNORM_BLOCK:return VK_FORMAT_R8G8_SNORM;
    default:return panvk_bc_decoded_format(f);
    }
}
static uint32_t mc7_bc_texel(VkFormat f){
    if(mc7_bc_rgba8_only(f))return 4;
    if(f==VK_FORMAT_BC4_UNORM_BLOCK||f==VK_FORMAT_BC4_SNORM_BLOCK)return 1;
    if(f==VK_FORMAT_BC5_UNORM_BLOCK||f==VK_FORMAT_BC5_SNORM_BLOCK)return 2;
    return panvk_bc_decoded_texel_size(f);
}
static uint64_t mc7_bc_row(uint64_t w,uint32_t tex){return (w*tex+3u)&~3ull;}
#define BC_MAX_BYTES (8ull*1024*1024)
#define BC_LIVE_BYTES (384ull*1024*1024)
struct bc_image {
    VkDevice dev;
    VkImage image;
    VkFormat format,etc_format,native_format,bc_twin;
    VkExtent3D extent;
    VkImageType type;
    uint32_t mip_levels,array_layers;
    VkImageUsageFlags usage;
    VkImageCreateFlags flags;
    struct bc_image *next;
};
struct bc_temp { VkBuffer buf; VkDeviceMemory mem; uint64_t bytes,capacity; bool used; VkDescriptorPool descriptor_pool; VkDescriptorSet descriptor_set; struct bc_temp *next; };
struct bc_push { VkPipelineLayout layout; VkShaderStageFlags stages; uint32_t off,size; unsigned char data[256]; };
struct bc_set_bind { VkPipelineLayout layout; uint32_t first,count,ndyn; VkDescriptorSet sets[16]; uint32_t offsets[64]; };
struct bc_device;
#include "mc7_csf_state.h"
#include "mc7_pool_reuse.h"
struct bc_cmd { bool p13_compute_elide,p13_compute_known; uint64_t p13_compute_seen,p13_compute_repeat,p13_compute_skipped; struct bc_device *decoder; VkDevice dev; VkCommandPool pool; VkCommandBuffer cb; VkPipeline compute;
    struct bc_push *pushes; struct bc_set_bind *sets; uint32_t np,ns,pcap,scap; bool overflow,simultaneous;
    VkResult error; struct bc_temp *temps; struct bc_cmd *next;
    bool r58_push_tracking; struct r58_journal r58_journal;
    PFN_vkCmdPushDescriptorSetKHR r59_native_push;
    struct mc7_pool_bind_state graphics_pool; bool pool_dedup,pool_keep_pipeline; uint64_t pool_seen,pool_skipped;
    PFN_vkBeginCommandBuffer native_begin; PFN_vkResetCommandBuffer native_reset;
    struct mc7_push_arena push_arena;
    struct fc159_record fc159;
    bool fc163_secondary;
    struct bc_cmd *reset_next;
    /* P40 feedback loop emulation (mc7_fbl_emu.h): the open dynamic or classic pass */
    bool fbl_in,fbl_classic,fbl_has_depth,fbl_has_stencil,fbl_drawn; uint32_t fbl_aspects; VkRenderingInfo fbl_ri;
    VkRenderingAttachmentInfo fbl_col[8],fbl_depth,fbl_stencil;
    VkRenderPass fbl_rp_load; VkFramebuffer fbl_fb; VkRect2D fbl_area; uint32_t fbl_nviews,fbl_ncol; VkImageView fbl_views[9]; };   /* P40 push emulation (mc7_push_emu.h) */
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
struct bc_device { struct bc_etc_caps etc_caps[16]; unsigned etc_caps_next; VkDevice dev; VkPhysicalDeviceMemoryProperties memory; VkPipelineLayout layout; VkDescriptorSetLayout set_layout; VkPipeline pipe[13]; PFN_vkCmdCopyBuffer copy; PFN_vkCmdPipelineBarrier bar; PFN_vkCmdBindPipeline bind; PFN_vkCmdPushConstants push; PFN_vkCmdDispatch dispatch; PFN_vkCmdBindDescriptorSets sets; bool ready; struct bc_device *next; };
static pthread_mutex_t bc_mu=PTHREAD_MUTEX_INITIALIZER;
/* Strict ASTC probe and production layout are identical (one SSBO,
 * 56-byte compute push range). Keep successful pipeline handles on
 * their original logical device, then transfer ownership to bc_init.
 * Protected by bc_mu; never reuse across devices. */
static VkDevice cv12_probe_pipeline_device;
static VkPipeline cv12_probe_pipelines[13];
static bool cv12_probe_active;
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
static atomic_uint_fast64_t p40_fc_etc_decoded_images,p40_fc_etc_decode_blits;
static _Atomic(PFN_vkGetPhysicalDeviceFormatProperties) bc_native_format;
static _Atomic(PFN_vkGetPhysicalDeviceImageFormatProperties) bc_native_image_format;
static _Atomic(PFN_vkGetPhysicalDeviceFormatProperties2) bc_native_format2;
static _Atomic(PFN_vkGetPhysicalDeviceImageFormatProperties2) bc_native_image_format2;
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
 * all TLS entries before any tracked command is freed. Never cache misses.
 * This removes the global mutex from repeated compute state recording. */
static atomic_uint_fast64_t r69_cmd_epoch[1024];
/* Keep up to 128 recent live command buffers in 64 two-way sets. Upload and
 * replay recording can alternate buffers on the same thread. The existing
 * deletion epoch and Vulkan external synchronization still govern lifetime. */
#include "mc7_cmd_memo.h"
static _Thread_local struct mc7_cmd_memo_set r56_cmd_cache[MC7_CMD_MEMO_SETS];
static _Thread_local uint64_t p14_cmd_hits,p14_cmd_misses;
static struct bc_cmd *bc_find_cmd(VkCommandBuffer cb){
    unsigned bucket=bc_cmd_bucket(cb);
    uint64_t epoch=atomic_load_explicit(&r69_cmd_epoch[bucket],memory_order_acquire);
    struct bc_cmd *c=mc7_cmd_memo_get(r56_cmd_cache,(uintptr_t)cb,epoch);
    if(c){++p14_cmd_hits;return c;}
    ++p14_cmd_misses;
    pthread_mutex_lock(&bc_mu);c=bc_cmds[bucket];
    while(c&&c->cb!=cb)c=c->next;
    mc7_cmd_memo_put(r56_cmd_cache,(uintptr_t)cb,
        atomic_load_explicit(&r69_cmd_epoch[bucket],memory_order_relaxed),c);
    pthread_mutex_unlock(&bc_mu);
    if(p14_cmd_misses==64||!(p14_cmd_misses&4095u))LOGI("P14 cmd memo TLS hits=%llu misses=%llu",
        (unsigned long long)p14_cmd_hits,(unsigned long long)p14_cmd_misses);
    return c;
}
static VkFormat bc_find_image_pair(VkImage img,VkFormat *etc){
    uint64_t key=(uint64_t)(uintptr_t)img;
    uint32_t fmt,ef;
    if(mc7_image_memo_get(r67_image_cache,r67_image_epochs,key,&fmt,&ef)){
        ++r67_img_hits;
    }else{
        ++r67_img_misses;
        pthread_mutex_lock(&r47_image_mu);struct bc_image *i=bc_images[bc_image_bucket(img)];
        while(i&&(i->image!=img||i->format==VK_FORMAT_UNDEFINED))i=i->next;
        fmt=i?i->format:VK_FORMAT_UNDEFINED;
        ef=i?i->etc_format:VK_FORMAT_UNDEFINED;
        mc7_image_memo_put(r67_image_cache,r67_image_epochs,key,fmt,ef);
        pthread_mutex_unlock(&r47_image_mu);
    }
    uint64_t total=r67_img_hits+r67_img_misses;
    if(total==256||!(total&32767u))LOGI("R114 image metadata TLS hits=%llu misses=%llu (per thread)",
        (unsigned long long)r67_img_hits,(unsigned long long)r67_img_misses);
    if(etc)*etc=(VkFormat)ef;
    return (VkFormat)fmt;
}
static VkFormat bc_find_image(VkImage img){return bc_find_image_pair(img,NULL);}
/* Same-size compressed alternatives, not an ASTC encoder. P63
 * (118.40.115): every BC format but BC6H (HDR) has its ETC2/EAC twin, BC7
 * (mode 8) included, so no BC texture is held as 4-byte RGBA8 texels when
 * its mode passed the GPU probe. Modes are the transcoder's XC_* values. */
static unsigned r42_etc_mode(VkFormat fmt){
    switch(fmt){
    case VK_FORMAT_BC1_RGB_UNORM_BLOCK:case VK_FORMAT_BC1_RGB_SRGB_BLOCK:return 0;
    case VK_FORMAT_BC1_RGBA_UNORM_BLOCK:case VK_FORMAT_BC1_RGBA_SRGB_BLOCK:return 1;
    case VK_FORMAT_BC2_UNORM_BLOCK:case VK_FORMAT_BC2_SRGB_BLOCK:return 2;
    case VK_FORMAT_BC3_UNORM_BLOCK:case VK_FORMAT_BC3_SRGB_BLOCK:return 3;
    case VK_FORMAT_BC4_UNORM_BLOCK:return 4;
    case VK_FORMAT_BC4_SNORM_BLOCK:return 5;
    case VK_FORMAT_BC5_UNORM_BLOCK:return 6;
    case VK_FORMAT_BC5_SNORM_BLOCK:return 7;
    case VK_FORMAT_BC7_UNORM_BLOCK:case VK_FORMAT_BC7_SRGB_BLOCK:return 8;
    default:return 32;
    }
}
static bool r42_runtime_mode(VkDevice dev,VkFormat fmt){
    if(mc7_bc_rgba8_only(fmt))return false;
    unsigned m=r42_etc_mode(fmt);
    return m<9&&atomic_load(&r35_etc_inplace_device)==dev&&
        (atomic_load(&r42_etc_runtime_modes)&(1u<<m));
}
static unsigned r45_astc_codec(VkFormat fmt){
    return fmt==VK_FORMAT_BC6H_UFLOAT_BLOCK?9u:r42_etc_mode(fmt);
}
static bool r44_is_astc(VkFormat fmt){
    return fmt==VK_FORMAT_ASTC_4x4_UNORM_BLOCK||fmt==VK_FORMAT_ASTC_4x4_SRGB_BLOCK||
        fmt==VK_FORMAT_ASTC_4x4_SFLOAT_BLOCK;
}
static VkFormat r44_astc_format(VkFormat fmt){
    switch(fmt){
    case VK_FORMAT_BC1_RGB_UNORM_BLOCK:return (MC7_CV11_QUALIFIED_MASK&1u)?VK_FORMAT_ASTC_4x4_UNORM_BLOCK:VK_FORMAT_UNDEFINED;
    case VK_FORMAT_BC1_RGB_SRGB_BLOCK:return (MC7_CV11_QUALIFIED_MASK&1u)?VK_FORMAT_ASTC_4x4_SRGB_BLOCK:VK_FORMAT_UNDEFINED;
    case VK_FORMAT_BC6H_UFLOAT_BLOCK:return MC7_CV12_HDR_QUALIFIED?VK_FORMAT_ASTC_4x4_SFLOAT_BLOCK:VK_FORMAT_UNDEFINED;
    /* 166: physical tests confirm BC7 ASTC conversion is exceptionally
     * expensive; use the accurate expanded decoder on all titles. */
    case VK_FORMAT_BC7_UNORM_BLOCK:case VK_FORMAT_BC7_SRGB_BLOCK:return VK_FORMAT_UNDEFINED;
    case VK_FORMAT_BC1_RGBA_UNORM_BLOCK:case VK_FORMAT_BC2_UNORM_BLOCK:case VK_FORMAT_BC3_UNORM_BLOCK:
    case VK_FORMAT_BC4_UNORM_BLOCK:case VK_FORMAT_BC5_UNORM_BLOCK:return VK_FORMAT_ASTC_4x4_UNORM_BLOCK;
    case VK_FORMAT_BC1_RGBA_SRGB_BLOCK:case VK_FORMAT_BC2_SRGB_BLOCK:case VK_FORMAT_BC3_SRGB_BLOCK:return VK_FORMAT_ASTC_4x4_SRGB_BLOCK;
    default:return VK_FORMAT_UNDEFINED;
    }
}
static unsigned r45_astc_pipe(VkFormat fmt){
    switch(r45_astc_codec(fmt)){case 1:return 5;case 3:return 6;case 4:return 7;case 6:return 8;case 2:return 9;case 0:return 10;case 8:return 11;case 9:return 12;default:return 0;}
}
static bool r45_astc_mode(VkDevice dev,VkFormat fmt,bool inplace){
    if(mc7_bc_rgba8_only(fmt)||(mc7_fc148_title()&&mc7_fc166_exact(fmt)))return false;
    unsigned m=r45_astc_codec(fmt);
    return m<10&&atomic_load(&r44_astc_device)==dev&&
      ((inplace?atomic_load(&r45_astc_inplace):atomic_load(&r45_astc_modes))&(1u<<m));
}
#include "mc7_cv8_astc_chain.h"
static bool cv7_astc_only(void){return nx_compat_mode()&&mc7_texture_policy(getenv("DM_BUILD_COMMIT"));}
/* Pick the representation once per image. Never reinterpret existing
 * images based on the result of another device's startup probe. */
static VkFormat mc7_bc_selected(VkFormat f,bool passed){
    return mc7_bc_route_profile(f,r44_astc_format(f),passed,false,mc7_fc148_title());
}
static unsigned r47_astc_mask(void){
    if(cv7_astc_only()){
        unsigned mask=0x5eu|MC7_CV11_QUALIFIED_MASK|(MC7_CV12_HDR_QUALIFIED?0x200u:0u);
        return mc7_fc148_title()?mc7_fc166_astc_mask(mask):mc7_bc_compressed_runtime_mask(mask);
    }
    const char *v=getenv("MC7_ASTC_MASK");
    /* R50: ETC2/EAC by default; all PR112 modes remain explicit opt-in. */
    return mc7_bc_compressed_runtime_mask((v?(unsigned)strtoul(v,NULL,0):0u)&0x5eu);
}
static bool r45_astc_prefer(VkFormat fmt){
    unsigned m=r45_astc_codec(fmt);
    return m<10&&(r47_astc_mask()&(1u<<m));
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
    case VK_FORMAT_BC1_RGB_UNORM_BLOCK:return VK_FORMAT_ETC2_R8G8B8_UNORM_BLOCK;
    case VK_FORMAT_BC1_RGB_SRGB_BLOCK:return VK_FORMAT_ETC2_R8G8B8_SRGB_BLOCK;
    case VK_FORMAT_BC1_RGBA_UNORM_BLOCK:return VK_FORMAT_ETC2_R8G8B8A1_UNORM_BLOCK;
    case VK_FORMAT_BC1_RGBA_SRGB_BLOCK:return VK_FORMAT_ETC2_R8G8B8A1_SRGB_BLOCK;
    case VK_FORMAT_BC2_UNORM_BLOCK:case VK_FORMAT_BC3_UNORM_BLOCK:return VK_FORMAT_ETC2_R8G8B8A8_UNORM_BLOCK;
    case VK_FORMAT_BC2_SRGB_BLOCK:case VK_FORMAT_BC3_SRGB_BLOCK:return VK_FORMAT_ETC2_R8G8B8A8_SRGB_BLOCK;
    case VK_FORMAT_BC4_UNORM_BLOCK:return VK_FORMAT_EAC_R11_UNORM_BLOCK;
    case VK_FORMAT_BC4_SNORM_BLOCK:return VK_FORMAT_EAC_R11_SNORM_BLOCK;
    case VK_FORMAT_BC5_UNORM_BLOCK:return VK_FORMAT_EAC_R11G11_UNORM_BLOCK;
    case VK_FORMAT_BC5_SNORM_BLOCK:return VK_FORMAT_EAC_R11G11_SNORM_BLOCK;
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
    /* P21: retain a larger upload scratch only when aggregate occupancy
     * is low; no increase to the 64 MiB retention cutoff or live cap.
     * Retention never occurs before successful native reset/begin. */
    uint64_t limit=live<(24ull<<20)?(4ull<<20):live<(32ull<<20)?(2ull<<20):(1ull<<20);
    unsigned pressure=atomic_load_explicit(&p26_scratch_pressure,memory_order_relaxed);
    pressure=mc7_fc157_scratch(pressure,atomic_load_explicit(&mc7_fc157_pressure,memory_order_relaxed));
    /* Keep small hot allocations at low headroom, avoiding a recreate
     * storm. Under critical pressure release only at safe reset points.
     * Do not touch active allocations or the hard allocation cap. */
    if(pressure&&limit>(512ull<<10))limit=512ull<<10;
    const uint64_t live_cap=pressure?(16ull<<20):(64ull<<20);
    if(retain && pressure<2u && live<live_cap){
        struct bc_temp **best=NULL;
        for(struct bc_temp **p=&c->temps;*p;p=&(*p)->next)
            if((*p)->capacity<=limit&&(!best||(*p)->capacity>(*best)->capacity))best=p;
        if(best){keep=*best;*best=keep->next;keep->next=NULL;
            atomic_fetch_add_explicit(&r52_scratch_retained,1,memory_order_relaxed);}
    }
    struct bc_temp *release=c->temps;c->temps=keep;
    if(keep)keep->used=false;
    r58_journal_clear(&c->r58_journal);
    c->compute=VK_NULL_HANDLE;c->np=0;c->ns=0;c->overflow=false;c->simultaneous=false;
    VkResult result=mc7_push_retire(&c->push_arena,c->dev,retain,pressure);
    if(c->error!=VK_ERROR_DEVICE_LOST)c->error=result;
    c->p13_compute_known=false;c->p13_compute_seen=c->p13_compute_repeat=c->p13_compute_skipped=0;
    mc7_pool_bind_clear(&c->graphics_pool);c->pool_seen=0;c->pool_skipped=0;
    fc163_legacy_reset(&c->fc159);
    c->fbl_in=c->fbl_classic=c->fbl_drawn=false;c->fbl_aspects=0;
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
    struct bc_cmd *reset=NULL;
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
            c->reset_next=reset;reset=c;
            p=&c->next;
        }
    }
    if(!bc_cmds[k])r56_cmd_occupied[word]&=~(UINT64_C(1)<<(k&63u));
    }
    }
    pthread_mutex_unlock(&bc_mu);
    /* The app externally synchronizes the reset pool and its command
     * buffers. Leave the registry links intact. Keep vendor reset, resource
     * destruction and journal cleanup outside the global tracking lock. */
    while(reset){
        struct bc_cmd *c=reset;reset=c->reset_next;c->reset_next=NULL;
        bc_reset_temps(c,retain);
    }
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
    VkPipeline unused[13]={0};
    if(cv12_probe_pipeline_device==dev){
        memcpy(unused,cv12_probe_pipelines,sizeof unused);
        memset(cv12_probe_pipelines,0,sizeof cv12_probe_pipelines);
        cv12_probe_pipeline_device=VK_NULL_HANDLE;
        cv12_probe_active=false;
    }
    pthread_mutex_unlock(&bc_mu);
    BC_FN(PFN_vkDestroyPipeline,unused_dp,"vkDestroyPipeline",dev);
    if(unused_dp)for(unsigned j=0;j<13;j++)if(unused[j])unused_dp(dev,unused[j],NULL);
    if(d){
        BC_FN(PFN_vkDestroyPipeline,dp,"vkDestroyPipeline",dev);
        BC_FN(PFN_vkDestroyPipelineLayout,dl,"vkDestroyPipelineLayout",dev);
        BC_FN(PFN_vkDestroyDescriptorSetLayout,ds,"vkDestroyDescriptorSetLayout",dev);
        for(unsigned j=0;j<13;j++)if(d->pipe[j]&&dp)dp(dev,d->pipe[j],NULL);
        if(d->layout&&dl)dl(dev,d->layout,NULL);
        if(d->set_layout&&ds)ds(dev,d->set_layout,NULL);
        free(d);
    }
}
static struct bc_device *bc_init(VkDevice dev){
    /* Do not cache a reduced pipeline set while the startup probe is
     * still pending. A failed ASTC probe must not disable signed/HDR
     * decoded compatibility pipelines. */
    const bool fc166=mc7_fc148_title();
    if(cv7_astc_only()&&!fc166&&atomic_load(&r44_astc_device)!=dev){
        bool pending=false;pthread_mutex_lock(&memory_lock);
        for(struct tracked_device *td=devices;td;td=td->next)
            if(td->device==dev){pending=td->probe_etc_pending;break;}
        pthread_mutex_unlock(&memory_lock);
        if(pending)return NULL;
    }
    uint64_t epoch=atomic_load_explicit(&r69_decoder_epoch,memory_order_acquire);
    if(r69_decoder_memo.d&&r69_decoder_memo.dev==dev&&r69_decoder_memo.epoch==epoch)return r69_decoder_memo.d;
    pthread_mutex_lock(&bc_mu);
    if(cv12_probe_active&&cv12_probe_pipeline_device==dev){pthread_mutex_unlock(&bc_mu);return NULL;}
    struct bc_device *d=bc_devices;while(d&&d->dev!=dev)d=d->next;
    if(d){if(d->ready){r69_decoder_memo.dev=dev;r69_decoder_memo.d=d;r69_decoder_memo.epoch=atomic_load_explicit(&r69_decoder_epoch,memory_order_relaxed);}pthread_mutex_unlock(&bc_mu);return d->ready?d:NULL;}
    d=calloc(1,sizeof(*d));if(!d){pthread_mutex_unlock(&bc_mu);return NULL;}
    d->dev=dev;d->next=bc_devices;bc_devices=d;
    /* Physical memory types are immutable for the lifetime of this device. */
    pthread_mutex_lock(&memory_lock);
    for(struct tracked_device *td=devices;td;td=td->next)
        if(td->device==dev){d->memory=td->memory;break;}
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
        {fc166?mc7_fc166_s3tc_spv:panvk_bc_s3tc_spv,
         fc166?sizeof(mc7_fc166_s3tc_spv):sizeof(panvk_bc_s3tc_spv)},{panvk_bc_rgtc_spv,sizeof(panvk_bc_rgtc_spv)},
        {panvk_bc_bc6_spv,sizeof(panvk_bc_bc6_spv)},{panvk_bc_bc7_spv,sizeof(panvk_bc_bc7_spv)},
        {mc7_etc_runtime_spv,sizeof(mc7_etc_runtime_spv)},{mc7_astc_spv,sizeof(mc7_astc_spv)},
        {mc7_astc3_spv,sizeof(mc7_astc3_spv)},{mc7_astc4_spv,sizeof(mc7_astc4_spv)},{mc7_astc6_spv,sizeof(mc7_astc6_spv)},{mc7_astc2_spv,sizeof(mc7_astc2_spv)},{mc7_astc0_spv,sizeof(mc7_astc0_spv)},{mc7_astc8_spv,sizeof(mc7_astc8_spv)},{mc7_astc9_spv,sizeof(mc7_astc9_spv)}};
    unsigned count=fc166?4:atomic_load(&r44_astc_device)==dev?13:r32_etc_device(dev,NULL)?5:4;
    const unsigned astc_modes[]={1,3,4,6,2,0,8,9};
    const bool adaptive=cv7_astc_only();
    /* Prepare ASTC first. Compile the extra lossless decoders only for
     * missing modes, including a failure to create a qualified pipeline. */
    for(unsigned step=0;step<count;step++){
        unsigned i=adaptive&&count==13?(step+5)%13:step;
        if(adaptive&&i==4)continue;
        if(adaptive&&i==0&&d->pipe[10]&&d->pipe[5]&&d->pipe[9]&&d->pipe[6])continue;
        /* BC7 always decoded; skip its costly ASTC pipeline. */
        if(i==11)continue;
        const bool optional=adaptive&&!fc166&&i==0;
        if(i>=5&&!(atomic_load(&r45_astc_modes)&r47_astc_mask()&(1u<<astc_modes[i-5])))continue;
        if(i>=5&&cv12_probe_pipeline_device==dev&&cv12_probe_pipelines[i]){
            d->pipe[i]=cv12_probe_pipelines[i];
            cv12_probe_pipelines[i]=VK_NULL_HANDLE;
            LOGI("CV2P12 reuse validated ASTC pipeline mode=%u (no recompilation)",astc_modes[i-5]);
            continue;
        }
        VkShaderModule m=VK_NULL_HANDLE;
        VkShaderModuleCreateInfo mi={.sType=VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,.codeSize=shaders[i].size,.pCode=shaders[i].code};
        if((r=sm(dev,&mi,NULL,&m))){
            if(optional&&r!=VK_ERROR_DEVICE_LOST&&r!=VK_ERROR_OUT_OF_DEVICE_MEMORY&&r!=VK_ERROR_OUT_OF_HOST_MEMORY){
                LOGI("MC7 155 optional decoder shader %u unavailable (%d)",i,r);
                r=VK_SUCCESS;continue;
            }
            if(i<4||r==VK_ERROR_DEVICE_LOST||r==VK_ERROR_OUT_OF_DEVICE_MEMORY||r==VK_ERROR_OUT_OF_HOST_MEMORY)goto done;
            LOGI("R62 compressed shader unavailable=%d",r);
            r=VK_SUCCESS;
            if(i>=5)continue;
            break;
        }
        VkComputePipelineCreateInfo ci={.sType=VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO,
          .stage={.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,.stage=VK_SHADER_STAGE_COMPUTE_BIT,.module=m,.pName="main"},.layout=d->layout};
        const uint32_t local[2]={16,4};
        VkSpecializationMapEntry maps[2]={{.constantID=0,.offset=0,.size=4},{.constantID=1,.offset=4,.size=4}};
        VkSpecializationInfo spec={.mapEntryCount=2,.pMapEntries=maps,.dataSize=sizeof(local),.pData=local};
        if(i==4)ci.stage.pSpecializationInfo=&spec;
        r=p76_compute_call(cp,dev,VK_NULL_HANDLE,1,&ci,NULL,&d->pipe[i]);ds(dev,m,NULL);
        if(r){
            if((i<4&&!optional)||r==VK_ERROR_DEVICE_LOST||r==VK_ERROR_OUT_OF_DEVICE_MEMORY||r==VK_ERROR_OUT_OF_HOST_MEMORY)goto done;
            if(d->pipe[i]){BC_FN(PFN_vkDestroyPipeline,dp,"vkDestroyPipeline",dev);if(dp)dp(dev,d->pipe[i],NULL);d->pipe[i]=VK_NULL_HANDLE;}
            LOGI("R62 compressed pipeline unavailable=%d",r);r=VK_SUCCESS;if(i>=5||optional)continue;break;}
        if(fc166&&i==0)LOGI("MC7 166 exact BC1-3 native decoder: GPU pixel validation on Mali-G720");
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
    pthread_mutex_unlock(&bc_mu);LOGI("R42 BC GPU decoder initialization=%d",r);return d->ready?d:NULL;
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
static VkFormat cv12_query_target(VkPhysicalDevice pd,VkFormat f);
static VKAPI_ATTR void VKAPI_CALL bc_format(VkPhysicalDevice pd,VkFormat f,VkFormatProperties *out){
    PFN_vkGetPhysicalDeviceFormatProperties fn=atomic_load(&bc_native_format);if(!fn)return;
    fn(pd,f,out);
    /* 118.40.50: the vendor driver lists no linear filtering for 16-bit
     * normalized formats (Hogwarts: "sampler ID ...: VkFormat 77 does not
     * support its filter; nearest sampling for this view"), which PanVK
     * filters; Valhall's texture unit filters them. MC7_R16_FILTER=0 off. */
    if(nx_compat_mode()&&(f==VK_FORMAT_R16_UNORM||f==VK_FORMAT_R16G16_UNORM||f==VK_FORMAT_R16G16B16A16_UNORM||
       f==VK_FORMAT_R16_SNORM||f==VK_FORMAT_R16G16_SNORM||f==VK_FORMAT_R16G16B16A16_SNORM)&&
       (out->optimalTilingFeatures&VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT)&&
       !(out->optimalTilingFeatures&VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT)){
        const char *e=getenv("MC7_R16_FILTER");
        if(!e||strcmp(e,"0")){
            out->optimalTilingFeatures|=VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
            static atomic_uint logged;
            if(atomic_fetch_add(&logged,1)<6)LOGI("P40 linear filtering reported for VkFormat %d (16-bit normalized; MC7_R16_FILTER=0 off)",(int)f);
        }
    }
    if(!nx_compat_mode()||!panvk_format_is_bc(f))return;
    const bool strict=cv7_astc_only()||mc7_bc_rgba8_only(f);
    if(!strict&&out->optimalTilingFeatures)return;
    if(strict)memset(out,0,sizeof(*out));
    VkFormat target=strict?cv12_query_target(pd,f):mc7_bc_format(f);
    if(!target)return;
    VkFormatProperties p={0};fn(pd,target,&p);
    VkFormatFeatureFlags need=VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT|VK_FORMAT_FEATURE_TRANSFER_DST_BIT;
    if((p.optimalTilingFeatures&need)==need)
      out->optimalTilingFeatures=p.optimalTilingFeatures&(need|VK_FORMAT_FEATURE_TRANSFER_SRC_BIT|VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT);
}
static VKAPI_ATTR VkResult VKAPI_CALL bc_image_format(VkPhysicalDevice pd,VkFormat f,VkImageType type,VkImageTiling tiling,VkImageUsageFlags use,VkImageCreateFlags flags,VkImageFormatProperties *out){
    PFN_vkGetPhysicalDeviceImageFormatProperties fn=atomic_load(&bc_native_image_format);if(!fn)return VK_ERROR_FORMAT_NOT_SUPPORTED;
    const bool bc=nx_compat_mode()&&panvk_format_is_bc(f);
    const bool strict=bc&&(cv7_astc_only()||mc7_bc_rgba8_only(f));
    const bool eligible=bc_usage_ok(type,tiling,use,flags);
    if(strict&&(!eligible||!(use&VK_IMAGE_USAGE_SAMPLED_BIT)||
       !(use&VK_IMAGE_USAGE_TRANSFER_DST_BIT)))return VK_ERROR_FORMAT_NOT_SUPPORTED;
    if(bc&&eligible){
        VkFormat target=strict?cv12_query_target(pd,f):mc7_bc_format(f);
        if(!target)return VK_ERROR_FORMAT_NOT_SUPPORTED;
        VkResult r=fn(pd,target,type,tiling,use,flags,out);
        if(r==VK_SUCCESS)out->sampleCounts&=VK_SAMPLE_COUNT_1_BIT;return r;
    }
    return fn(pd,f,type,tiling,use,flags,out);
}
/* Core 1.1/KHR queries must obey the same per-format policy as the
 * legacy queries. Do not return guest-native BC capabilities for a
 * format the bridge will reject at creation. */
static VkFormat cv12_query_target(VkPhysicalDevice pd,VkFormat f){
    /* Before device creation this is a capability query. After queue
     * acquisition only advertise a tested converter on the owning device.
     * If the probe is skipped or unavailable, query the decoded format. */
    VkDevice probed=atomic_load(&r44_astc_device),dev=VK_NULL_HANDLE;
    pthread_mutex_lock(&memory_lock);
    for(struct tracked_device *td=devices;td;td=td->next)if(td->physical==pd){
        dev=td->device;
        if(dev==probed)break;
    }
    pthread_mutex_unlock(&memory_lock);
    if(!dev)return mc7_bc_selected(f,true);
    VkFormat target=mc7_bc_selected(f,r45_astc_mode(dev,f,false));
    pthread_mutex_lock(&bc_mu);
    for(struct bc_device *d=bc_devices;d;d=d->next)if(d->dev==dev){
        /* Only qualified modes populate these slots. A later probe on
         * another device must not invalidate a ready device's pipeline. */
        unsigned k=r45_astc_pipe(f);
        target=d->ready?mc7_bc_selected(f,k&&d->pipe[k]):VK_FORMAT_UNDEFINED;
        if(target&&target==mc7_bc_fallback_format(f)&&!d->pipe[panvk_bc_shader_index(f)])
            target=VK_FORMAT_UNDEFINED;
        break;
    }
    pthread_mutex_unlock(&bc_mu);
    return target;
}
static VKAPI_ATTR void VKAPI_CALL cv12_format2(VkPhysicalDevice pd,VkFormat f,VkFormatProperties2 *out){
    PFN_vkGetPhysicalDeviceFormatProperties2 fn=atomic_load(&bc_native_format2);
    if(!fn||!out)return;
    if(!panvk_format_is_bc(f)||!(cv7_astc_only()||(nx_compat_mode()&&mc7_bc_rgba8_only(f)))){fn(pd,f,out);return;}
    VkFormat target=cv12_query_target(pd,f);
    fn(pd,target?target:f,out);
    const VkFormatFeatureFlags mask=VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT|
        VK_FORMAT_FEATURE_TRANSFER_DST_BIT|VK_FORMAT_FEATURE_TRANSFER_SRC_BIT|
        VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
    const VkFormatFeatureFlags need=VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT|VK_FORMAT_FEATURE_TRANSFER_DST_BIT;
    bool ok=target&&(out->formatProperties.optimalTilingFeatures&need)==need;
    out->formatProperties.linearTilingFeatures=0;
    out->formatProperties.bufferFeatures=0;
    out->formatProperties.optimalTilingFeatures=ok?out->formatProperties.optimalTilingFeatures&mask:0;
    for(VkBaseOutStructure *p=out->pNext;p;p=p->pNext){
        if(p->sType==VK_STRUCTURE_TYPE_FORMAT_PROPERTIES_3){
            VkFormatProperties3 *q=(VkFormatProperties3 *)p;
            q->linearTilingFeatures=0;q->bufferFeatures=0;
            q->optimalTilingFeatures=ok?q->optimalTilingFeatures&(VkFormatFeatureFlags2)mask:0;
        }
    }
}
static VKAPI_ATTR VkResult VKAPI_CALL cv12_image_format2(VkPhysicalDevice pd,
    const VkPhysicalDeviceImageFormatInfo2 *in,VkImageFormatProperties2 *out){
    PFN_vkGetPhysicalDeviceImageFormatProperties2 fn=atomic_load(&bc_native_image_format2);
    if(!fn||!in||!out)return VK_ERROR_FORMAT_NOT_SUPPORTED;
    if(!panvk_format_is_bc(in->format)||!(cv7_astc_only()||(nx_compat_mode()&&mc7_bc_rgba8_only(in->format))))return fn(pd,in,out);
    memset(&out->imageFormatProperties,0,sizeof(out->imageFormatProperties));
    VkFormat target=cv12_query_target(pd,in->format);
    if(!target||!bc_usage_ok(in->type,in->tiling,in->usage,in->flags)||
       !(in->usage&VK_IMAGE_USAGE_SAMPLED_BIT)||!(in->usage&VK_IMAGE_USAGE_TRANSFER_DST_BIT))
        return VK_ERROR_FORMAT_NOT_SUPPORTED;
    /* Only translate representation-independent view format lists.
     * External handles, video profiles, and other query chains are not
     * supported by this emulation path. */
    const VkBaseInStructure *p=in->pNext;
    if(p&&(p->sType!=VK_STRUCTURE_TYPE_IMAGE_FORMAT_LIST_CREATE_INFO||p->pNext))
        return VK_ERROR_FORMAT_NOT_SUPPORTED;
    struct cv8_astc_chain chain={0};
    const void *next=NULL;
    bool compat=target==mc7_bc_fallback_format(in->format);
    if(!cv8_astc_chain_map(in->pNext,in->format,
        compat?mc7_bc_fallback_format:r44_astc_format,
        compat?cv12_compat_mode:r45_astc_codec,&chain,&next))
        return VK_ERROR_FORMAT_NOT_SUPPORTED;
    VkPhysicalDeviceImageFormatInfo2 mapped=*in;
    mapped.format=target;mapped.pNext=next;
    VkResult r=fn(pd,&mapped,out);
    if(r==VK_SUCCESS)out->imageFormatProperties.sampleCounts&=VK_SAMPLE_COUNT_1_BIT;
    return r;
}
static atomic_uint_fast64_t bc_caps_hits,bc_caps_misses,bc_inplace_regions,bc_inplace_bytes,r44_astc_uploads;
static atomic_uint_fast64_t r45_astc_per_mode[10],r47_copy_regions_saved;
static atomic_uint_fast64_t p75_layer_merges,p75_decode_reuses;
/* P75 (layer merge and repeated-source decode reuse of the Builder's baa800a): OFF unless MC7_P75=1 from 118.40.134. In the FC 27 logs it did nothing
 * (merges=0, repeated decodes avoided=0) and its only test is of the join function, not of the converter that consumes the joined regions; Dragon Ball
 * Sparking! ZERO (texture arrays, virtual-texture pages) is where it could act, and its textures are reported broken. */
static bool p75_on(void){
    static atomic_int st=-1;
    int v=atomic_load_explicit(&st,memory_order_relaxed);
    if(v<0){const char *e=getenv("MC7_P75");v=e&&*e&&strcmp(e,"0");atomic_store_explicit(&st,v,memory_order_relaxed);
        LOGI("P75 upload layer merge / decode reuse: %s (MC7_P75=1 on)",v?"on":"off");}
    return v!=0;
}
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
/* Decode-blit capability bit of the UNORM ETC2 format a BC format is held
 * in (P63: BC1 RGB, BC2 and BC7 as well as FC 27's BC1 and BC3). */
static unsigned p40_fc_etc_blit_mode(VkFormat format){
    switch(r32_etc_format(format)){
    case VK_FORMAT_ETC2_R8G8B8_UNORM_BLOCK:return 1u<<0;
    case VK_FORMAT_ETC2_R8G8B8A1_UNORM_BLOCK:return 1u<<1;
    case VK_FORMAT_ETC2_R8G8B8A8_UNORM_BLOCK:return 1u<<3;
    default:return 0;
    }
}
static bool p40_fc_etc_copy_needs_decoded_image(const VkImageCreateInfo *ci,unsigned blit_modes){
    const uint32_t w=ci->extent.width,h=ci->extent.height,levels=ci->mipLevels;
    const bool can_blit=blit_modes&p40_fc_etc_blit_mode(ci->format);
    switch(ci->format){
    case VK_FORMAT_BC1_RGBA_UNORM_BLOCK:
    case VK_FORMAT_BC1_RGBA_SRGB_BLOCK:
        /* The traced copies are from a compressed layer into an RGBA8 array. */
        return !can_blit&&((w==512&&h==256&&levels==10)||
            (w==256&&h==256&&levels==9)||(w==1024&&h==1024&&levels==11));
    case VK_FORMAT_BC3_UNORM_BLOCK:
    case VK_FORMAT_BC3_SRGB_BLOCK:
        /* FC 27 also copies single-mip BC3 tiles into decoded atlases.
         * Decode the original block once, without ETC2 recompression and
         * a second decode blit on these tiles. */
        return (levels==3&&((w==1024&&h==1024)||(w==128&&h==128)||(w==256&&h==256)))||
            (levels==1&&w==256&&h==256);
    default:
        return false;
    }
}
/* P70 (118.40.123): the smallest BC texture held as ETC2/EAC (smaller
 * ones are held decoded: RGBA8, RG8 or R8). 256 since NC3-L1. Unreal's mip
 * streaming (Sparking! ZERO, Hogwarts Legacy) makes a texture again bigger
 * and copies the old one's mips into it: a decoded source into an ETC2
 * destination is a copy no format allows, so it was skipped (the 121 DB
 * session: 48 "R42 ETC incompatible copy image", 64x128 -> 256x512 and
 * 128x128 -> 512x512 from mip 2 down) and those mips stayed empty. For
 * those two titles a BC texture from 4x4 is held as ETC2/EAC, so the copy
 * is a block copy. MC7_ETC_SMALL=0 off (256), 1 every title. */
static atomic_uint p70_min_state;
static uint32_t p70_etc_min(void){
    unsigned m=atomic_load_explicit(&p70_min_state,memory_order_relaxed);
    if(m)return m;
    const char *e=getenv("MC7_ETC_SMALL");
    if(!e&&!getenv("DM_TEMP"))return 256;      /* the title is not known yet: asked again */
    const bool on=e?strcmp(e,"0")!=0:(p1_title("/010035F022078000")||p1_title("/0100F7E00C70E000"));
    m=on?4u:256u;
    unsigned u=0;
    if(atomic_compare_exchange_strong(&p70_min_state,&u,m)&&(on||e))
        LOGI("P70 small BC textures held as ETC2/EAC too (Unreal's mip streaming copies them into bigger ETC2 ones): from %ux%u (MC7_ETC_SMALL=0 off, 1 every title)",m,m);
    return atomic_load(&p70_min_state);
}
static void bc_register_image(struct bc_image *i,VkDevice dev,VkImage image,
    const VkImageCreateInfo *ci,VkFormat format,VkFormat etc,VkFormat native,VkFormat twin){
    unsigned bucket=bc_image_bucket(image);
    *i=(struct bc_image){.dev=dev,.image=image,.format=format,.etc_format=etc,.native_format=native,.bc_twin=twin,
        .extent=ci->extent,.type=ci->imageType,.mip_levels=ci->mipLevels,.array_layers=ci->arrayLayers,
        .usage=ci->usage,.flags=ci->flags};
    pthread_mutex_lock(&r47_image_mu);
    i->next=bc_images[bucket];bc_images[bucket]=i;
    if(format!=VK_FORMAT_UNDEFINED)mc7_image_memo_invalidate(r67_image_epochs,bucket);
    pthread_mutex_unlock(&r47_image_mu);
}
static VkImage mc7_flat3d[256];
static atomic_uint mc7_flat3d_live;
static bool mc7_is_flat3d(VkImage img){
    if(!img||!mc7_optional_any(&mc7_flat3d_live))return false;
    bool f=false;pthread_mutex_lock(&r47_image_mu);
    for(int k=0;k<256&&!f;k++)f=mc7_flat3d[k]==img;
    pthread_mutex_unlock(&r47_image_mu);return f;
}
/* 118.40.67: Hogwarts' light grid cells (64 px) go wrong exactly when the
 * fog scattering shaders write their 3D volumes (no writes: right; zero
 * writes: wrong). Test of writes landing past the image's memory: 3D storage
 * images report 4x their vendor size (below the host's 4 MiB dedicated
 * limit), so the host leaves room after each. Opt-in since 118.40.68
 * (MC7_3D_PAD=1): the blocks stayed. */
struct mc7_pad3d { VkImage img; uint32_t w,h,d,fmt,usage,flags,natural; };
static struct mc7_pad3d mc7_pad3d_tab[256];
static atomic_uint mc7_pad3d_live;
static int mc7_pad3d_on(void){
    static atomic_int on=-1;int v=atomic_load(&on);
    if(v>=0)return v;
    const char *e=getenv("MC7_3D_PAD");
    v=e&&strcmp(e,"0")!=0;   /* 118.40.68: opt-in; the padding did not remove the blocks */
    atomic_store(&on,v);
    LOGI("P41 3D storage images padded 4x in memory: %s (MC7_3D_PAD=0/1)",v?"on":"off");
    return v;
}
static void mc7_pad3d_note(VkImage img,const VkImageCreateInfo *ci){
    if(!ci||ci->imageType!=VK_IMAGE_TYPE_3D||!(ci->usage&VK_IMAGE_USAGE_STORAGE_BIT)||!mc7_pad3d_on())return;
    uint32_t bpp=ci->format==VK_FORMAT_R16G16B16A16_SFLOAT?8:ci->format==VK_FORMAT_R32G32B32A32_SFLOAT?16:4;
    pthread_mutex_lock(&r47_image_mu);
    for(int k=0;k<256;k++)if(!mc7_pad3d_tab[k].img){mc7_pad3d_tab[k]=(struct mc7_pad3d){img,ci->extent.width,ci->extent.height,ci->extent.depth,
        (uint32_t)ci->format,ci->usage,ci->flags,ci->extent.width*ci->extent.height*ci->extent.depth*bpp};mc7_optional_add(&mc7_pad3d_live);break;}
    pthread_mutex_unlock(&r47_image_mu);
}
static void mc7_pad3d_forget(VkImage img){
    if(!img||!mc7_optional_any(&mc7_pad3d_live))return;
    pthread_mutex_lock(&r47_image_mu);
    for(int k=0;k<256;k++)if(mc7_pad3d_tab[k].img==img){mc7_pad3d_tab[k].img=VK_NULL_HANDLE;mc7_optional_remove(&mc7_pad3d_live);}
    pthread_mutex_unlock(&r47_image_mu);
}
static void mc7_pad3d_req(VkImage img,VkMemoryRequirements *r){
    if(!r||!img||!mc7_optional_any(&mc7_pad3d_live))return;
    struct mc7_pad3d p={0};
    pthread_mutex_lock(&r47_image_mu);
    for(int k=0;k<256;k++)if(mc7_pad3d_tab[k].img==img){p=mc7_pad3d_tab[k];break;}
    pthread_mutex_unlock(&r47_image_mu);
    if(!p.img)return;
    VkDeviceSize v=r->size,n=v*4;
    if(n>=(4ull<<20))n=v*2<(4ull<<20)?(4ull<<20)-65536:v;
    if(n<v)n=v;
    r->size=n;
    static atomic_uint cnt;if(atomic_fetch_add(&cnt,1)<24)
        LOGI("P41 3D storage image %ux%ux%u VkFormat %u usage 0x%x flags 0x%x: vendor size %llu align %llu (texels x bpp %u), reported %llu",
            p.w,p.h,p.d,p.fmt,p.usage,p.flags,(unsigned long long)v,(unsigned long long)r->alignment,p.natural,(unsigned long long)n);
}
static VKAPI_ATTR void VKAPI_CALL mc7_img_req(VkDevice dev,VkImage img,VkMemoryRequirements *r){
    BC_FN(PFN_vkGetImageMemoryRequirements,fn,"vkGetImageMemoryRequirements",dev);if(!fn)return;
    fn(dev,img,r);mc7_pad3d_req(img,r);
}
static VKAPI_ATTR void VKAPI_CALL mc7_img_req2(VkDevice dev,const VkImageMemoryRequirementsInfo2 *i,VkMemoryRequirements2 *r){
    BC_FN(PFN_vkGetImageMemoryRequirements2,fn,"vkGetImageMemoryRequirements2",dev);
    if(!fn){BC_FN(PFN_vkGetImageMemoryRequirements2,k,"vkGetImageMemoryRequirements2KHR",dev);fn=k;}
    if(!fn)return;
    fn(dev,i,r);if(i&&r)mc7_pad3d_req(i->image,&r->memoryRequirements);
}
static void mc7_tw_created(VkDevice dev,const VkBufferViewCreateInfo *ci,VkBufferView view);
/* 118.40.68: diagnostic: texel buffer view formats and sizes (Hogwarts'
 * light grid: 30720 and 983040 bytes), the first 48 distinct pairs. */
static VKAPI_ATTR VkResult VKAPI_CALL mc7_bview_log(VkDevice dev,const VkBufferViewCreateInfo *ci,const VkAllocationCallbacks *a,VkBufferView *out){
    BC_FN(PFN_vkCreateBufferView,fn,"vkCreateBufferView",dev);if(!fn)return VK_ERROR_INITIALIZATION_FAILED;
    VkResult r=fn(dev,ci,a,out);
    if(r==VK_SUCCESS&&out)mc7_tw_created(dev,ci,*out);
    if(r==VK_SUCCESS){mc7_lg_view(ci);mc7_ld_view(ci);}
    if(ci&&nx_compat_mode()){
        /* 118.40.73: each format once (the first 48 (format, range) pairs
         * were all vertex data) */
        static int seen[64];static int ns;static pthread_mutex_t mu=PTHREAD_MUTEX_INITIALIZER;
        int fmt=(int)ci->format;uint64_t rg=ci->range;bool fresh=false;
        pthread_mutex_lock(&mu);
        if(ns<64){int i=0;while(i<ns&&seen[i]!=fmt)i++;
            if(i==ns){seen[ns++]=fmt;fresh=true;}}
        pthread_mutex_unlock(&mu);
        if(fresh)LOGI("P41 texel buffer view VkFormat %d range %llu offset %llu result %d",fmt,(unsigned long long)rg,(unsigned long long)ci->offset,r);
    }
    return r;
}
static VKAPI_ATTR VkResult VKAPI_CALL bc_create_image(VkDevice dev,const VkImageCreateInfo *ci,const VkAllocationCallbacks *a,VkImage *out){
    p22_thread_policy();
    BC_FN(PFN_vkCreateImage,fn,"vkCreateImage",dev);if(!fn)return VK_ERROR_INITIALIZATION_FAILED;
    if(!nx_compat_mode()||!panvk_format_is_bc(ci->format)){
        /* 118.40.64: MC7_3D_FLAT=1 makes 3D images without the 2D-array
         * compatible flag (Hogwarts' fog volumes are written and sampled
         * as 3D; a layout split between the two would draw blocks). */
        VkImageCreateInfo flat;
        if(nx_compat_mode()&&ci&&ci->imageType==VK_IMAGE_TYPE_3D&&(ci->flags&VK_IMAGE_CREATE_2D_ARRAY_COMPATIBLE_BIT)){
            static int on=-1;if(on<0){const char *e=getenv("MC7_3D_FLAT");on=e&&!strcmp(e,"1");}
            if(on){flat=*ci;flat.flags&=~(VkImageCreateFlags)VK_IMAGE_CREATE_2D_ARRAY_COMPATIBLE_BIT;ci=&flat;
                static atomic_uint nf;if(atomic_fetch_add(&nf,1)<8)LOGI("P41 3D image %ux%ux%u VkFormat %d made without the 2D-array flag (MC7_3D_FLAT=1)",
                    ci->extent.width,ci->extent.height,ci->extent.depth,(int)ci->format);}
        }
        VkResult r=fn(dev,ci,a,out);
        if(r==VK_SUCCESS&&nx_compat_mode()){mc7_pad3d_note(*out,ci);mc7_fs_note(dev,*out,ci);}
        if(r==VK_SUCCESS&&ci==&flat){pthread_mutex_lock(&r47_image_mu);
            for(int k=0;k<256;k++)if(!mc7_flat3d[k]){mc7_flat3d[k]=*out;mc7_optional_add(&mc7_flat3d_live);break;}
            pthread_mutex_unlock(&r47_image_mu);}
        /* 118.40.63: diagnostic: 3D images and 32-bit float images with
         * sampled use, with whether the vendor driver filters the format
         * linearly (Hogwarts' volumetric fog draws 64-pixel blocks). */
        if(r==VK_SUCCESS&&nx_compat_mode()&&ci&&(ci->usage&VK_IMAGE_USAGE_SAMPLED_BIT)&&
           (ci->imageType==VK_IMAGE_TYPE_3D||ci->format==VK_FORMAT_R32G32B32A32_SFLOAT||ci->format==VK_FORMAT_R32G32_SFLOAT||ci->format==VK_FORMAT_R32_SFLOAT)){
            static atomic_uint n3d;unsigned k=atomic_fetch_add(&n3d,1);
            if(k<40){VkPhysicalDevice pd=VK_NULL_HANDLE;VkFormatProperties fp={0};
                PFN_vkGetPhysicalDeviceFormatProperties q=atomic_load(&bc_native_format);
                (void)r32_etc_device(dev,&pd);if(q&&pd)q(pd,ci->format,&fp);
                LOGI("P41 image %s VkFormat %d %ux%ux%u levels %u layers %u usage 0x%x flags 0x%x: vendor linear filter %s, storage %s",
                    ci->imageType==VK_IMAGE_TYPE_3D?"3D":"2D",(int)ci->format,ci->extent.width,ci->extent.height,ci->extent.depth,ci->mipLevels,ci->arrayLayers,
                    ci->usage,ci->flags,pd?((fp.optimalTilingFeatures&VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT)?"yes":"NO"):"?",
                    pd?((fp.optimalTilingFeatures&VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT)?"yes":"no"):"?");}
        }
        /* Native images can also participate in mixed copies. Track these
         * for the FC trace only, without exposing them as emulated BC. */
        if(r==VK_SUCCESS&&(atomic_load_explicit(&p40_fc_etc_device,memory_order_relaxed)==dev||cv7_astc_only())){
            struct bc_image *i=malloc(sizeof(*i));
            if(i)bc_register_image(i,dev,*out,ci,VK_FORMAT_UNDEFINED,VK_FORMAT_UNDEFINED,ci->format,VK_FORMAT_UNDEFINED);
        }
        return r;
    }
    const bool strict=cv7_astc_only()||mc7_bc_rgba8_only(ci->format);
    if(!bc_device_enabled(dev)||!bc_usage_ok(ci->imageType,ci->tiling,ci->usage,ci->flags)||
       ci->samples!=VK_SAMPLE_COUNT_1_BIT)return VK_ERROR_FORMAT_NOT_SUPPORTED;
    if(strict&&(!(ci->usage&VK_IMAGE_USAGE_SAMPLED_BIT)||!(ci->usage&VK_IMAGE_USAGE_TRANSFER_DST_BIT)))
        return VK_ERROR_FORMAT_NOT_SUPPORTED;
    struct bc_device *decoder=bc_init(dev);
    if(!decoder)return VK_ERROR_FORMAT_NOT_SUPPORTED;
    unsigned pipe=r45_astc_pipe(ci->format);
    VkFormat target=strict?mc7_bc_selected(ci->format,pipe&&decoder->pipe[pipe]):VK_FORMAT_UNDEFINED;
    if(strict&&!target)return VK_ERROR_FORMAT_NOT_SUPPORTED;
    if(strict&&target==mc7_bc_fallback_format(ci->format)){
        VkFormat compat=target;
        if(!decoder->pipe[panvk_bc_shader_index(ci->format)])return VK_ERROR_FORMAT_NOT_SUPPORTED;
        VkPhysicalDevice pd=VK_NULL_HANDLE;(void)r32_etc_device(dev,&pd);
        VkImageFormatProperties ap={0};
        if(!pd||!bc_etc_caps_query(decoder,pd,compat,ci,&ap)||
           ap.maxExtent.width<ci->extent.width||ap.maxExtent.height<ci->extent.height||
           ap.maxExtent.depth<ci->extent.depth||ap.maxMipLevels<ci->mipLevels||
           ap.maxArrayLayers<ci->arrayLayers||!(ap.sampleCounts&VK_SAMPLE_COUNT_1_BIT))
            return VK_ERROR_FORMAT_NOT_SUPPORTED;
        struct cv8_astc_chain chain={0};const void *next=NULL;
        if(!cv8_astc_chain_map(ci->pNext,ci->format,mc7_bc_fallback_format,cv12_compat_mode,&chain,&next))
            return VK_ERROR_FORMAT_NOT_SUPPORTED;
        VkImageCreateInfo mod=*ci;mod.format=compat;mod.pNext=next;
        struct bc_image *i=calloc(1,sizeof(*i));if(!i)return VK_ERROR_OUT_OF_HOST_MEMORY;
        VkResult r=fn(dev,&mod,a,out);
        if(r){free(i);return r;}
        VkFormat twin=mc7_bc_twin_permission(ci->format,compat,ci->flags,&chain.list);
        bc_register_image(i,dev,*out,ci,ci->format,VK_FORMAT_UNDEFINED,compat,twin);
        static atomic_uint ncompat;unsigned k=atomic_fetch_add(&ncompat,1);
        if(k<16||!(k&255u))LOGI("MC7 155 decoded image guest=%d native=%d %ux%ux%u mips=%u layers=%u",
            ci->format,compat,ci->extent.width,ci->extent.height,ci->extent.depth,ci->mipLevels,ci->arrayLayers);
        return VK_SUCCESS;
    }
    VkImageCreateInfo mod=*ci;mod.format=mc7_bc_format(ci->format);
    VkFormat etc=VK_FORMAT_UNDEFINED;
    VkPhysicalDevice pd=VK_NULL_HANDLE;
    /* Strict ASTC creation below starts with etc=UNDEFINED and remaps
     * its own chain/caps. The previous legacy ETC/ASTC prepass was
     * discarded unconditionally, including its temporary caps result.
     * Do not execute that dead work during bulk texture creation. */
    if(!strict){
        etc=r32_etc_format(ci->format);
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
        const uint32_t etc_min=p70_etc_min();
        if(!etc||!decoder||!decoder->pipe[4]||!r32_etc_device(dev,&pd)||
           ci->imageType!=VK_IMAGE_TYPE_2D||ci->arrayLayers!=1||ci->extent.depth!=1||
           ci->extent.width<etc_min||ci->extent.height<etc_min||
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
    } /* legacy compressed path only */
    struct cv8_astc_chain astc_chain={0};
    const void *astc_next=NULL;
    if(strict){
        etc=VK_FORMAT_UNDEFINED;
        VkFormat af=r44_astc_format(ci->format);
        (void)r32_etc_device(dev,&pd); /* obtains physical device even with ETC disabled */
        bool compatible=af&&pd&&decoder->pipe[r45_astc_pipe(ci->format)]&&
            ((ci->imageType==VK_IMAGE_TYPE_2D&&ci->extent.depth==1)||
             (ci->imageType==VK_IMAGE_TYPE_3D&&ci->arrayLayers==1&&ci->extent.depth>0))&&
            (ci->usage&VK_IMAGE_USAGE_SAMPLED_BIT)&&(ci->usage&VK_IMAGE_USAGE_TRANSFER_DST_BIT);
        bool chain_ok=cv8_astc_chain_map(ci->pNext,ci->format,r44_astc_format,r45_astc_codec,&astc_chain,&astc_next);
        VkImageFormatProperties ap={0};
        bool caps_ok=compatible&&chain_ok&&bc_etc_caps_query(decoder,pd,af,ci,&ap);
        if(caps_ok&&
           ap.maxExtent.width>=ci->extent.width&&ap.maxExtent.height>=ci->extent.height&&
           ap.maxExtent.depth>=ci->extent.depth&&
           ap.maxMipLevels>=ci->mipLevels&&ap.maxArrayLayers>=ci->arrayLayers&&
           (ap.sampleCounts&VK_SAMPLE_COUNT_1_BIT)){
            etc=af;
            if(ci->imageType==VK_IMAGE_TYPE_3D){
                static atomic_uint volume;
                if(atomic_fetch_add(&volume,1)<8)LOGI("CV2P11 native sliced ASTC volume guest=%d target=%d %ux%ux%u",ci->format,af,ci->extent.width,ci->extent.height,ci->extent.depth);
            }
        }
        if(!etc){
            static atomic_uint denied;unsigned n=atomic_fetch_add(&denied,1);
            if(n<32){
                LOGI("CV2P11 ASTC rejected fmt=%d %ux%ux%u levels=%u layers=%u usage=0x%x flags=0x%x type=%d chain=%d caps=%d shape=%d limits=%ux%ux%u/%u/%u",ci->format,ci->extent.width,ci->extent.height,ci->extent.depth,ci->mipLevels,ci->arrayLayers,ci->usage,ci->flags,ci->imageType,chain_ok,caps_ok,compatible,ap.maxExtent.width,ap.maxExtent.height,ap.maxExtent.depth,ap.maxMipLevels,ap.maxArrayLayers);
                const VkBaseInStructure *p=ci->pNext;
                for(unsigned k=0;p&&k<4;k++,p=p->pNext){
                    LOGI("CV2P11 ASTC rejected chain sType=%d",p->sType);
                    if(p->sType==VK_STRUCTURE_TYPE_IMAGE_FORMAT_LIST_CREATE_INFO){
                        const VkImageFormatListCreateInfo *list=(const VkImageFormatListCreateInfo *)p;
                        for(uint32_t j=0;list->pViewFormats&&j<list->viewFormatCount&&j<32;j++)
                            LOGI("CV2P11 ASTC rejected view[%u]=%d",j,list->pViewFormats[j]);
                    }
                }
            }
            return VK_ERROR_FORMAT_NOT_SUPPORTED;
        }
    }
    const bool fc_copy_fallback=!strict&&etc&&atomic_load_explicit(&p40_fc_etc_device,memory_order_acquire)==dev&&
        p40_fc_etc_copy_needs_decoded_image(ci,atomic_load_explicit(&p40_fc_etc_blit_modes,memory_order_relaxed));
    if(fc_copy_fallback)etc=VK_FORMAT_UNDEFINED;
    if(etc)mod.format=etc;
    VkImageFormatListCreateInfo fl;VkFormat formats[32];
    if(strict)mod.pNext=astc_next;
    else if(ci->pNext){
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
    if(r&&!strict&&r44_is_astc(etc)){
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
    if(r&&!strict&&etc){
        LOGI("R62 compressed image allocation fallback fmt=%d result=%d",ci->format,r);
        etc=VK_FORMAT_UNDEFINED;mod.format=mc7_bc_format(ci->format);
        if(ci->pNext)for(uint32_t j=0;j<fl.viewFormatCount;j++)
            formats[j]=mc7_bc_format(((const VkImageFormatListCreateInfo *)ci->pNext)->pViewFormats[j]);
        r=fn(dev,&mod,a,out);
    }
    if(r){free(i);return r;}
    if(fc_copy_fallback){
        uint64_t n=atomic_fetch_add_explicit(&p40_fc_etc_decoded_images,1,memory_order_relaxed)+1;
        if(n<=16||n%256==0)LOGI("P40 FC ETC copy fallback images=%llu guest=%d native=%d %ux%u mips=%u layers=%u",
            (unsigned long long)n,ci->format,mod.format,ci->extent.width,ci->extent.height,ci->mipLevels,ci->arrayLayers);
    }
    if(etc){
        uint64_t count=atomic_fetch_add(&r32_etc_images,1)+1;
        if(count<=16||count%256==0)LOGI("R42 compressed image=%llu fmt=%d native=%d %ux%u mips=%u caps_hits=%llu caps_misses=%llu",
          (unsigned long long)count,ci->format,etc,ci->extent.width,ci->extent.height,ci->mipLevels,
          (unsigned long long)atomic_load(&bc_caps_hits),(unsigned long long)atomic_load(&bc_caps_misses));
    }
    bc_register_image(i,dev,*out,ci,ci->format,etc,mod.format,VK_FORMAT_UNDEFINED);
    return r;
}
static VKAPI_ATTR void VKAPI_CALL bc_destroy_image(VkDevice dev,VkImage img,const VkAllocationCallbacks *a){
    mc7_pad3d_forget(img);mc7_fs_forget(img);
    if(img&&mc7_optional_any(&mc7_flat3d_live)){pthread_mutex_lock(&r47_image_mu);for(int k=0;k<256;k++)if(mc7_flat3d[k]==img){mc7_flat3d[k]=VK_NULL_HANDLE;mc7_optional_remove(&mc7_flat3d_live);}pthread_mutex_unlock(&r47_image_mu);}
    pthread_mutex_lock(&r47_image_mu);struct bc_image **p=&bc_images[bc_image_bucket(img)];
    while(*p&&((*p)->dev!=dev||(*p)->image!=img))p=&(*p)->next;
    if(*p){struct bc_image *i=*p;*p=i->next;
        if(i->format!=VK_FORMAT_UNDEFINED)mc7_image_memo_invalidate(r67_image_epochs,bc_image_bucket(img));
        free(i);}
    pthread_mutex_unlock(&r47_image_mu);
    BC_FN(PFN_vkDestroyImage,fn,"vkDestroyImage",dev);if(fn)fn(dev,img,a);
}
static VKAPI_ATTR VkResult VKAPI_CALL bc_create_view(VkDevice dev,const VkImageViewCreateInfo *ci,const VkAllocationCallbacks *a,VkImageView *out){
    BC_FN(PFN_vkCreateImageView,fn,"vkCreateImageView",dev);if(!fn)return VK_ERROR_INITIALIZATION_FAILED;
    VkFormat etc=VK_FORMAT_UNDEFINED;
    /* MC7_3D_FLAT: a 2D / 2D-array view of a 3D image made without the
     * 2D-array flag is not valid: refused, the host reads it as unbound. */
    if(ci&&(ci->viewType==VK_IMAGE_VIEW_TYPE_2D||ci->viewType==VK_IMAGE_VIEW_TYPE_2D_ARRAY)&&mc7_is_flat3d(ci->image)){
        static atomic_uint nr;if(atomic_fetch_add(&nr,1)<8)LOGI("P41 2D view of a flat 3D image refused (MC7_3D_FLAT=1)");
        return VK_ERROR_FORMAT_NOT_SUPPORTED;}
    VkFormat base=bc_find_image_pair(ci->image,&etc);
    if(base==VK_FORMAT_UNDEFINED)return fn(dev,ci,a,out);
    if((cv7_astc_only()||mc7_bc_rgba8_only(base))&&mc7_bc_fallback_format(base)&&!etc&&ci->format!=base){
        /* The image list was already translated at creation. A second
         * view needs the matching translation, including on first use. */
        if(!mc7_bc_other_format(base)||ci->format!=mc7_bc_other_format(base))
            return VK_ERROR_FORMAT_NOT_SUPPORTED;
        VkFormat permission=VK_FORMAT_UNDEFINED;
        pthread_mutex_lock(&r47_image_mu);
        for(const struct bc_image *i=bc_images[bc_image_bucket(ci->image)];i;i=i->next)
            if(i->dev==dev&&i->image==ci->image&&i->format==base){
                permission=i->bc_twin;
                break;
            }
        pthread_mutex_unlock(&r47_image_mu);
        VkImageViewCreateInfo native;
        VkResult result=mc7_bc_twin_view(base,permission,ci,&native);
        if(result==VK_SUCCESS)result=fn(dev,&native,a,out);
        static atomic_uint seen;
        if(atomic_fetch_add_explicit(&seen,1,memory_order_relaxed)<8)
            LOGI("MC7 155 BC twin base=%d view=%d native=%d result=%d",base,ci->format,permission,result);
        return result;
    }
    if(etc&&(r44_is_astc(etc)?r45_astc_codec(base)!=r45_astc_codec(ci->format):
        r42_etc_mode(base)!=r42_etc_mode(ci->format)))return VK_ERROR_FORMAT_NOT_SUPPORTED;
    VkImageViewCreateInfo mod=*ci;
    mod.format=r44_is_astc(etc)?r44_astc_format(ci->format):etc?r32_etc_format(ci->format):mc7_bc_format(ci->format);
    if(mod.format==VK_FORMAT_UNDEFINED)return VK_ERROR_FORMAT_NOT_SUPPORTED;
    if(r44_is_astc(etc)&&(base==VK_FORMAT_BC4_UNORM_BLOCK||base==VK_FORMAT_BC5_UNORM_BLOCK)){
        bool bc5=base==VK_FORMAT_BC5_UNORM_BLOCK;
        mod.components=(VkComponentMapping){
            r45_bc_component(ci->components.r,0,bc5),r45_bc_component(ci->components.g,1,bc5),
            r45_bc_component(ci->components.b,2,bc5),r45_bc_component(ci->components.a,3,bc5)};
    }
    /* P93 (malisx2 0.7.2): default LDR UNORM ASTC decodes wide.
     * No implicit precision demotion of converted guest BC textures;
     * explicit application decode-mode pNext remains untouched. */
    VkImageViewASTCDecodeModeEXT mode={.sType=VK_STRUCTURE_TYPE_IMAGE_VIEW_ASTC_DECODE_MODE_EXT,.decodeMode=VK_FORMAT_R8G8B8A8_UNORM};
    const char *narrow=getenv("MC7_ASTC_NARROW");
    if(narrow&&!strcmp(narrow,"1")&&p93_astc_narrow(narrow,
        mod.format==VK_FORMAT_ASTC_4x4_UNORM_BLOCK&&r44_decode_mode(dev),
        mod.format==VK_FORMAT_ASTC_4x4_UNORM_BLOCK&&!mc7_db114_tex(),mod.pNext!=NULL))mod.pNext=&mode;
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
    const char *host=getenv("DM_BUILD_COMMIT"),*opt=getenv("MC7_POOL_BIND_DEDUP"),*keep=getenv("MC7_POOL_KEEP_PIPELINE");
    bool old_host=host&&!strcmp(host,"21d8242068b9");
    bool replay_host=p40_frame_host(host);
    /* Keep the replay memo opt-in. The FC and TOTK runs skipped no binds. */
    bool dedup=ai->level==VK_COMMAND_BUFFER_LEVEL_PRIMARY&&opt&&!strcmp(opt,"1")&&
        (old_host||(replay_host&&!push_tracking));
    bool keep_pipeline=dedup&&old_host&&(!keep||strcmp(keep,"0"));
    const char *csf=getenv("MC7_CSF_COMPUTE_ELIDE");
    bool compute_elide=ai->level==VK_COMMAND_BUFFER_LEVEL_PRIMARY&&!push_tracking&&p1_new_host(host)&&p1_title("/0100F2C0115B6000")&&(!csf||!strcmp(csf,"1"));
    for(uint32_t i=0;i<ai->commandBufferCount;i++){
        struct bc_cmd *c=calloc(1,sizeof(*c));if(!c){while(list){c=list;list=c->next;free(c);}return VK_ERROR_OUT_OF_HOST_MEMORY;}
        c->dev=dev;c->pool=ai->commandPool;c->fc163_secondary=ai->level==VK_COMMAND_BUFFER_LEVEL_SECONDARY;c->native_begin=begin;c->native_reset=reset;c->r58_push_tracking=push_tracking;c->r59_native_push=native_push;c->next=list;list=c;
        c->pool_dedup=dedup;c->pool_keep_pipeline=keep_pipeline;c->p13_compute_elide=compute_elide;
    }
    if(dedup&&ai->commandBufferCount)atomic_store_explicit(&r55_graphics_dedup,true,memory_order_relaxed);
    VkResult r=fn(dev,ai,out);
    if(r){while(list){struct bc_cmd *c=list;list=c->next;free(c);}return r;}
    pthread_mutex_lock(&bc_mu);
    for(uint32_t i=0;i<ai->commandBufferCount;i++){struct bc_cmd *c=list;list=c->next;c->cb=out[i];unsigned k=bc_cmd_bucket(c->cb);c->next=bc_cmds[k];bc_cmds[k]=c;r56_cmd_occupied[k>>6]|=UINT64_C(1)<<(k&63u);}
    pthread_mutex_unlock(&bc_mu);return r;
}
static VKAPI_ATTR void VKAPI_CALL bc_free_cmd(VkDevice dev,VkCommandPool pool,uint32_t n,const VkCommandBuffer *cmds){
    BC_FN(PFN_vkFreeCommandBuffers,fn,"vkFreeCommandBuffers",dev);if(fn)fn(dev,pool,n,cmds);
    /* Detach bounded batches under the registry lock. Free scratch and
     * tracking after unlocking; invalidate each removed handle as before. */
    for(uint32_t i=0;i<n;){
        struct bc_cmd *retired[32];unsigned count=0;
        uint32_t batch=n-i>32u?32u:n-i;
        pthread_mutex_lock(&bc_mu);
        for(uint32_t j=0;j<batch;j++){
            unsigned k=bc_cmd_bucket(cmds[i+j]);struct bc_cmd **p=&bc_cmds[k];
            while(*p&&(*p)->cb!=cmds[i+j])p=&(*p)->next;
            struct bc_cmd *c=*p;
            if(c){*p=c->next;if(!bc_cmds[k])r56_cmd_occupied[k>>6]&=~(UINT64_C(1)<<(k&63u));
                atomic_fetch_add_explicit(&r69_cmd_epoch[k],1,memory_order_release);retired[count++]=c;}
        }
        pthread_mutex_unlock(&bc_mu);
        for(unsigned j=0;j<count;j++){bc_release_temps(retired[j]);bc_free_tracking(retired[j]);}
        i+=batch;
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
    p22_thread_policy();
    struct bc_cmd *c=bc_find_cmd(cb);if(!c)return VK_ERROR_INITIALIZATION_FAILED;
    PFN_vkBeginCommandBuffer fn=c->native_begin;if(!fn)return VK_ERROR_INITIALIZATION_FAILED;
    VkResult r=fn(cb,bi);if(!r){bc_reset_temps(c,true);c->simultaneous=(bi->flags&VK_COMMAND_BUFFER_USAGE_SIMULTANEOUS_USE_BIT)!=0;mc7_tp_begin(c->dev,cb,bi);mc7_lg_tick(c->dev);mc7_d75_props(c->dev);mc7_fs_begin(c->dev,cb,bi);mc7_sd_init(c->dev);}return r;
}
static VKAPI_ATTR VkResult VKAPI_CALL bc_reset(VkCommandBuffer cb,VkCommandBufferResetFlags flags){
    struct bc_cmd *c=bc_find_cmd(cb);if(!c)return VK_ERROR_INITIALIZATION_FAILED;
    PFN_vkResetCommandBuffer fn=c->native_reset;if(!fn)return VK_ERROR_INITIALIZATION_FAILED;
    VkResult r=fn(cb,flags);if(!r)bc_reset_temps(c,!(flags&VK_COMMAND_BUFFER_RESET_RELEASE_RESOURCES_BIT));return r;
}
static VKAPI_ATTR VkResult VKAPI_CALL bc_end(VkCommandBuffer cb){
    PFN_vkEndCommandBuffer fn=atomic_load(&bc_native_end);if(!fn)return VK_ERROR_INITIALIZATION_FAILED;
    struct bc_cmd *c=bc_find_cmd(cb);uint64_t start=r101_now_us();VkResult r=fn(cb);
    uint64_t stop=r101_now_us();
    if(c&&c->pool_seen){
        uint64_t seen=atomic_fetch_add_explicit(&r48_pool_seen,c->pool_seen,memory_order_relaxed)+c->pool_seen;
        uint64_t skipped=atomic_fetch_add_explicit(&r48_pool_skipped,c->pool_skipped,memory_order_relaxed)+c->pool_skipped;
        uint64_t reports=atomic_fetch_add_explicit(&r48_pool_reports,1,memory_order_relaxed)+1;
        if(reports<=4||reports%128==0)LOGI("R62 graphics pool binds seen=%llu skipped=%llu",(unsigned long long)seen,(unsigned long long)skipped);
        c->pool_seen=c->pool_skipped=0;
    }
    if(c&&c->p13_compute_seen){
        static atomic_uint_fast64_t seen,repeat,skipped,reports;
        uint64_t ns=atomic_fetch_add_explicit(&seen,c->p13_compute_seen,memory_order_relaxed)+c->p13_compute_seen;
        uint64_t nr=atomic_fetch_add_explicit(&repeat,c->p13_compute_repeat,memory_order_relaxed)+c->p13_compute_repeat;
        uint64_t nk=atomic_fetch_add_explicit(&skipped,c->p13_compute_skipped,memory_order_relaxed)+c->p13_compute_skipped;
        uint64_t k=atomic_fetch_add_explicit(&reports,1,memory_order_relaxed)+1;
        if(k<=4||!(k&255u))LOGI("P13 CSF compute binds seen=%llu repeat=%llu skipped=%llu",
            (unsigned long long)ns,(unsigned long long)nr,(unsigned long long)nk);
        c->p13_compute_seen=c->p13_compute_repeat=c->p13_compute_skipped=0;
    }
    VkResult result=r?r:c?c->error:VK_SUCCESS;
    p23_cmd_sample(stop>=start?stop-start:0,result);
    return result;
}
static VKAPI_ATTR void VKAPI_CALL bc_bind(VkCommandBuffer cb,VkPipelineBindPoint point,VkPipeline p){
    p22_thread_policy();
    PFN_vkCmdBindPipeline fn=atomic_load(&bc_native_bind);
    if(point==VK_PIPELINE_BIND_POINT_COMPUTE){
        struct bc_cmd *c=bc_find_cmd(cb);
        if(c){
            bool repeat=mc7_csf_compute_repeat((uint64_t)(uintptr_t)c->compute,(uint64_t)(uintptr_t)p,
                c->p13_compute_known&&!c->overflow&&c->error==VK_SUCCESS,
                atomic_load_explicit(&r48_other_descriptor_api,memory_order_relaxed));
            c->p13_compute_seen++;if(repeat)c->p13_compute_repeat++;
            if(fn&&repeat&&c->p13_compute_elide){c->p13_compute_skipped++;return;}
            if(fn){fn(cb,point,p);c->compute=p;c->p13_compute_known=p!=VK_NULL_HANDLE;}
            else c->p13_compute_known=false;
            return;
        }
    }
    if(point==VK_PIPELINE_BIND_POINT_GRAPHICS&&mc7_dt_on()>0){   /* P42 (mc7_draw_time.h) */
        uint64_t t=mc7_dt_now();if(fn)fn(cb,point,p);mc7_dt_call(1,t);mc7_dt_flags|=MC7_DT_PIPE;
    }else if(fn)fn(cb,point,p);
    if(point==VK_PIPELINE_BIND_POINT_GRAPHICS&&atomic_load_explicit(&r55_graphics_dedup,memory_order_relaxed)){struct bc_cmd *c=bc_find_cmd(cb);if(c&&c->pool_dedup&&!c->pool_keep_pipeline)mc7_pool_bind_clear(&c->graphics_pool);}
}
static VKAPI_ATTR void VKAPI_CALL bc_push(VkCommandBuffer cb,VkPipelineLayout l,VkShaderStageFlags st,uint32_t off,uint32_t size,const void *data){
    PFN_vkCmdPushConstants fn=atomic_load(&bc_native_push);if(fn)fn(cb,l,st,off,size,data);
    mc7_dt_flags|=MC7_DT_PC;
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
    if(point==VK_PIPELINE_BIND_POINT_GRAPHICS&&mc7_dt_on()>0){   /* P42 (mc7_draw_time.h) */
        uint64_t t=mc7_dt_now();if(fn)fn(cb,point,l,first,n,sets,ndyn,offsets);mc7_dt_call(2,t);mc7_dt_flags|=MC7_DT_SETS;
    }else if(fn)fn(cb,point,l,first,n,sets,ndyn,offsets);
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
    PFN_vkCmdExecuteCommands fn=atomic_load(&r48_native_execute);if(fn)fn(cb,n,commands);
    /* Vulkan: after secondary execution primary state is undefined.
     * Invalidate both the conventional and push descriptor histories. */
    struct bc_cmd *c=bc_find_cmd(cb);
    if(c){mc7_pool_bind_clear(&c->graphics_pool);r58_journal_clear(&c->r58_journal);
        c->compute=VK_NULL_HANDLE;c->np=0;c->ns=0;c->overflow=false;c->p13_compute_known=false;
        if(atomic_load_explicit(&mc7_fc163_legacy_active,memory_order_acquire))fc163_legacy_reset(&c->fc159);}
}
static VkResult bc_temp_alloc(struct bc_cmd *c,struct bc_device *d,uint64_t size,struct bc_temp **out){
    /* Each scratch allocation is private to one recorded command buffer.
     * Sequential decodes can safely reuse it with a transfer/compute barrier.
     * Keep old allocations until reset because earlier commands reference them. */
    uint64_t capacity=4096;
    while(capacity<size&&capacity<BC_MAX_BYTES)capacity*=2;
    if(capacity<size)return VK_ERROR_OUT_OF_DEVICE_MEMORY;
    struct bc_temp *best=NULL;
    for(struct bc_temp *t=c->temps;t;t=t->next){
        if(t->capacity>=size&&(!best||t->capacity<best->capacity))best=t;
        /* Every allocation in this list uses the same power-of-two
         * sizing rule. The rounded minimum is already the best fit. */
        if(best&&best->capacity==capacity)break;
    }
    if(best){*out=best;atomic_fetch_add_explicit(&bc_reuse,1,memory_order_relaxed);return VK_SUCCESS;}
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
    /* Reserve atomically without transient over-cap counters, including
     * when multiple upload workers create scratch simultaneously. */
    uint64_t old=atomic_load_explicit(&bc_bytes,memory_order_relaxed);
    do {
        if(old>BC_LIVE_BYTES||mr.size>BC_LIVE_BYTES-old){r=VK_ERROR_OUT_OF_DEVICE_MEMORY;goto fail;}
    } while(!atomic_compare_exchange_weak_explicit(&bc_bytes,&old,old+mr.size,memory_order_relaxed,memory_order_relaxed));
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
    t->next=c->temps;c->temps=t;*out=t;atomic_fetch_add_explicit(&bc_new,1,memory_order_relaxed);return VK_SUCCESS;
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
/* P56: set by P42 (mc7_etc_copy_guard.h) around its own decodes: the
 * source buffer is P42's private stage, written only by its readback (a
 * transfer), so the source dependency needs no drain of all commands. */
static _Thread_local bool p56_own_src;
static void bc_copy_batch(VkCommandBuffer cb,VkBuffer src,VkImage img,VkImageLayout layout,uint32_t n,const VkBufferImageCopy *regions,VkFormat fmt,struct bc_cmd *c,bool etc,bool astc,bool can_inplace){
    PFN_vkCmdCopyBufferToImage fn=atomic_load(&bc_native_copy);if(!fn)return;
    if(!c||c->overflow||!n||n>256){bc_record_error(c,VK_ERROR_FEATURE_NOT_PRESENT,fmt);return;}
    struct bc_device *d=c->decoder;
    if(!d)c->decoder=d=bc_init(c->dev);
    if(!d){bc_record_error(c,VK_ERROR_FEATURE_NOT_PRESENT,fmt);return;}
    if(cv7_astc_only()||mc7_bc_rgba8_only(fmt)){
        bool ok=astc?(r45_astc_pipe(fmt)&&d->pipe[r45_astc_pipe(fmt)]):
            (!etc&&mc7_bc_fallback_format(fmt)&&d->pipe[panvk_bc_shader_index(fmt)]);
        if(!ok){bc_record_error(c,VK_ERROR_FORMAT_NOT_SUPPORTED,fmt);return;}
    }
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
    /* P75: the vendor decoder already has private scratch and a single
     * descriptor set. Reduce dispatches instead of caching guest data. */
    VkBufferImageCopy joined[256];
    uint32_t merged=0,reused=0;
    const bool batching=etc&&n>1&&p75_on();
    if(batching){
        uint32_t count=mc7_bc_batch_layers(joined,regions,n,block);
        merged=n-count;
        regions=joined;n=count;
    }
    bool repeat[256]={0};
    uint64_t total=0,inplace_regions=0,inplace_bytes=0;
    const uint32_t dst_block=astc?16:block;
    VkBufferCopy copies[256];VkBufferImageCopy decoded[256];struct panvk_bc_decode_push pc[256];
    uint32_t etcpc[256][14];
    struct cv12_pack_plan compact={0};
    uint64_t source_row=0,source_slice=0;
    for(uint32_t i=0;i<n;i++){
        const VkBufferImageCopy *r=&regions[i];
        uint64_t w=r->imageExtent.width,h=r->imageExtent.height,z=(uint64_t)r->imageExtent.depth*r->imageSubresource.layerCount;
        uint64_t row=0,slice=0;
        if(!w||!h||!z||w>16384||h>16384||z>2048||
           !cv12_upload_pitch((uint32_t)w,(uint32_t)h,r->bufferRowLength,r->bufferImageHeight,block,&row,&slice)||
           r->bufferOffset%4||r->imageSubresource.aspectMask!=VK_IMAGE_ASPECT_COLOR_BIT){bc_record_error(c,VK_ERROR_FORMAT_NOT_SUPPORTED,fmt);return;}
        uint64_t in=(z-1)*slice+((h-1)/4)*row+((w+3)/4)*block;
        if(etc&&n==1&&cv12_pack_upload((uint32_t)w,(uint32_t)h,z,block,row,slice,&compact)){
            source_row=row;source_slice=slice;
            row=compact.row;slice=compact.slice;in=compact.bytes;
        }
        /* Identical compressed source and geometry: both image writes
         * consume the same immutable decoded bytes in this batch. */
        if(batching&&i&&mc7_bc_same_source(&regions[i-1],r)){
            decoded[i]=*r;
            decoded[i].bufferOffset=decoded[i-1].bufferOffset;
            decoded[i].bufferRowLength=decoded[i-1].bufferRowLength;
            decoded[i].bufferImageHeight=decoded[i-1].bufferImageHeight;
            repeat[i]=true;reused++;
            continue;
        }
        uint64_t dst_row=etc?((w+3)/4)*dst_block:mc7_bc_row(w,texel);
        uint64_t rows=etc?(h+3)/4:h,out=dst_row*rows*z;
        /* Exact matching tight pitches only; never overwrite guest memory.
         * The shader reads and writes the same disjoint block in scratch. */
        bool inplace=can_inplace&&row==dst_row&&slice==dst_row*rows&&in==out;
        uint64_t need=inplace?in:in+out;
        if(in>BC_MAX_BYTES||out>BC_MAX_BYTES||total+need+128>BC_MAX_BYTES){bc_record_error(c,VK_ERROR_OUT_OF_DEVICE_MEMORY,fmt);return;}
        copies[i]=(VkBufferCopy){.srcOffset=r->bufferOffset,.dstOffset=total,.size=in};
        total=(total+in+63)&~63ull;
        decoded[i]=*r;decoded[i].bufferOffset=inplace?copies[i].dstOffset:total;decoded[i].bufferRowLength=etc?0:(uint32_t)(dst_row/texel);decoded[i].bufferImageHeight=0;
        if(inplace){inplace_regions++;inplace_bytes+=out;}
        else total=(total+out+63)&~63ull;
        pc[i]=(struct panvk_bc_decode_push){.src_row_B=(uint32_t)row,.src_slice_B=(uint32_t)slice,
           .dst_row_B=(uint32_t)dst_row,.dst_slice_B=(uint32_t)(dst_row*h),.width=(int32_t)w,.height=(int32_t)h,.depth=(int32_t)z,.format=fmt};
        if(etc){
            uint32_t p[14]={(uint32_t)copies[i].dstOffset,0,(uint32_t)decoded[i].bufferOffset,0,
                (uint32_t)row,(uint32_t)slice,(uint32_t)dst_row,(uint32_t)(dst_row*rows),
                0,0,(uint32_t)((w+3)/4),(uint32_t)rows,astc?r45_astc_codec(fmt):r42_etc_mode(fmt),0x30000u};
            memcpy(etcpc[i],p,sizeof(p));
        }
    }
    struct bc_temp *t=NULL;VkResult r=bc_temp_alloc(c,d,total,&t);
    if(r){bc_record_error(c,r,fmt);return;}
    /* Guest placed-memory buffers can alias another producer's buffer.
     * Scope source availability across those aliases, not just the handle
     * passed to this upload. Keep the scratch-reuse dependency separate. */
    /* Previous copy-to-image reads the decoded region; previous compute
     * reads the compressed region and writes the decoded one. Complete all
     * those accesses before either region is overwritten in this upload.
     * The source buffer's own producer dependency above is unchanged. */
    VkBufferMemoryBarrier reuse={.sType=VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER,
        .srcAccessMask=VK_ACCESS_TRANSFER_READ_BIT|VK_ACCESS_TRANSFER_WRITE_BIT|VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT,
        .dstAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT|VK_ACCESS_SHADER_WRITE_BIT,
        .srcQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED,.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED,
        .buffer=t->buf,.offset=0,.size=total};
    /* Only this upload's private scratch footprint is overwritten.
     * Retain every source alias and execution dependency. */
    VkMemoryBarrier mb={.sType=VK_STRUCTURE_TYPE_MEMORY_BARRIER,
        .srcAccessMask=VK_ACCESS_MEMORY_WRITE_BIT|VK_ACCESS_HOST_WRITE_BIT,.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT};
    VkPipelineStageFlags dst=VK_PIPELINE_STAGE_TRANSFER_BIT;
    if(t->used)dst|=VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
    VkPipelineStageFlags src_stage=VK_PIPELINE_STAGE_ALL_COMMANDS_BIT|VK_PIPELINE_STAGE_HOST_BIT;
    if(p56_own_src){
        /* P56: the stage's readback and this scratch's earlier copies and
         * decodes are the only producers; scope the barrier to them. */
        src_stage=VK_PIPELINE_STAGE_TRANSFER_BIT|(t->used?VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT:0);
        mb.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
    }
    bar(cb,src_stage,dst,0,1,&mb,t->used?1:0,t->used?&reuse:NULL,0,NULL);
    t->used=true;
    /* pc/decoded already hold offsets for compressed mode. Merge only
     * adjacent source AND scratch ranges, never copy across padding.
     * Expanded decoders still consume the original copies[] below. */
    uint32_t nc=n;
    if(compact.count){
        const VkBufferImageCopy *region=regions;
        for(uint32_t k=0;k<compact.count;k++){
            uint64_t z=k/compact.rows,y=k%compact.rows;
            copies[k]=(VkBufferCopy){
                .srcOffset=region->bufferOffset+z*source_slice+y*source_row,
                .dstOffset=(uint64_t)k*compact.row,.size=compact.row};
        }
        nc=compact.count;
    }
    if(etc){
        if(reused){
            nc=0;
            for(uint32_t i=0;i<n;i++)if(!repeat[i])copies[nc++]=copies[i];
        }
        nc=mc7_coalesce_copies(copies,nc);
    }
    if(nc<n)atomic_fetch_add_explicit(&r47_copy_regions_saved,n-nc,memory_order_relaxed);
    copy(cb,src,t->buf,nc,copies);
    reuse.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;reuse.dstAccessMask=VK_ACCESS_SHADER_READ_BIT|(inplace_regions?VK_ACCESS_SHADER_WRITE_BIT:0);
    reuse.size=total;
    bar(cb,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,0,0,NULL,1,&reuse,0,NULL);
    bind(cb,VK_PIPELINE_BIND_POINT_COMPUTE,d->pipe[astc?r45_astc_pipe(fmt):etc?4:panvk_bc_shader_index(fmt)]);
    sets(cb,VK_PIPELINE_BIND_POINT_COMPUTE,d->layout,0,1,&t->descriptor_set,0,NULL);
    uint64_t etc_blocks=0;
    for(uint32_t i=0;i<n;i++){
        if(etc){
            if(repeat[i])continue;
            push(cb,d->layout,VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(etcpc[i]),etcpc[i]);
            dispatch(cb,(etcpc[i][10]+15)/16,(etcpc[i][11]+3)/4,(uint32_t)pc[i].depth);
            etc_blocks+=(uint64_t)etcpc[i][10]*etcpc[i][11]*(uint32_t)pc[i].depth;
            continue;
        }
        pc[i].src[0]=(uint32_t)copies[i].dstOffset;pc[i].src[1]=1;
        pc[i].dst[0]=(uint32_t)decoded[i].bufferOffset;pc[i].dst[1]=1;
        push(cb,d->layout,VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(pc[i]),&pc[i]);
        uint32_t x=(uint32_t)pc[i].width;
        if(texel<4){uint32_t k=4/texel;x=(x+k-1)/k;}
        dispatch(cb,(x+7)/8,((uint32_t)pc[i].height+7)/8,(uint32_t)pc[i].depth);
    }
    reuse.srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT;reuse.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
    bar(cb,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,NULL,1,&reuse,0,NULL);
    fn(cb,t->buf,img,layout,n,decoded);
    c->p13_compute_known=false;
    if(c->compute)bind(cb,VK_PIPELINE_BIND_POINT_COMPUTE,c->compute);
    if(c->r58_push_tracking){
        if(!r58_journal_replay(&c->r58_journal,cb,sets,host_push)){bc_record_error(c,VK_ERROR_FEATURE_NOT_PRESENT,fmt);return;}
        if(c->r58_journal.count){uint64_t k=atomic_fetch_add_explicit(&r58_compute_restores,1,memory_order_relaxed)+1;
            if(k<=4||k%256==0)LOGI("R62 compute descriptor restores=%llu pushes=%llu journal_ops=%u bytes=%zu",(unsigned long long)k,(unsigned long long)atomic_load(&r58_compute_pushes),c->r58_journal.count,c->r58_journal.bytes);}
    }else for(uint32_t i=0;i<c->ns;i++){struct bc_set_bind *p=&c->sets[i];sets(cb,VK_PIPELINE_BIND_POINT_COMPUTE,p->layout,p->first,p->count,p->sets,p->ndyn,p->offsets);}
    for(uint32_t i=0;i<c->np;i++){struct bc_push *p=&c->pushes[i];push(cb,p->layout,p->stages,p->off,p->size,p->data);}
    c->p13_compute_known=c->compute!=VK_NULL_HANDLE&&!c->overflow&&c->error==VK_SUCCESS;
    if(astc){
        uint64_t a=atomic_fetch_add(&r44_astc_uploads,1)+1;
        unsigned m=r45_astc_codec(fmt);
        uint64_t per=atomic_fetch_add(&r45_astc_per_mode[m],1)+1;
        if(per<=4||per%128==0)LOGI("R62 PR112 ASTC mode=%u uploads=%llu mode_uploads=%llu blocks_this_batch=%llu inplace_regions=%llu",m,(unsigned long long)a,(unsigned long long)per,(unsigned long long)etc_blocks,(unsigned long long)inplace_regions);
    }
    if(etc){
        atomic_fetch_add_explicit(&r32_etc_blocks,etc_blocks,memory_order_relaxed);
        if(merged)atomic_fetch_add_explicit(&p75_layer_merges,merged,memory_order_relaxed);
        if(reused)atomic_fetch_add_explicit(&p75_decode_reuses,reused,memory_order_relaxed);
        atomic_fetch_add_explicit(&bc_inplace_regions,inplace_regions,memory_order_relaxed);
        atomic_fetch_add_explicit(&bc_inplace_bytes,inplace_bytes,memory_order_relaxed);
        uint64_t done=atomic_fetch_add_explicit(&r32_etc_uploads,1,memory_order_relaxed)+1;
        if(done<=8||done%1024==0)LOGI("R42 %s runtime uploads=%llu blocks=%llu images=%llu staging=%llu MiB rejected=%llu inplace_regions=%llu scratch_avoided_total_MiB=%llu",cv7_astc_only()?"ASTC-only":"compressed (ASTC/ETC)",
            (unsigned long long)done,(unsigned long long)atomic_load(&r32_etc_blocks),
            (unsigned long long)atomic_load(&r32_etc_images),(unsigned long long)(atomic_load(&bc_bytes)>>20),
            (unsigned long long)atomic_load(&r32_etc_rejected),
            (unsigned long long)atomic_load(&bc_inplace_regions),(unsigned long long)(atomic_load(&bc_inplace_bytes)>>20));
        if(done%1024==0)LOGI("R62 scratch retained on completed resets=%llu",(unsigned long long)atomic_load_explicit(&r52_scratch_retained,memory_order_relaxed));
        if(done<=8||done%1024==0)LOGI("P75 upload layer merges=%llu repeated source decodes avoided=%llu",
            (unsigned long long)atomic_load_explicit(&p75_layer_merges,memory_order_relaxed),
            (unsigned long long)atomic_load_explicit(&p75_decode_reuses,memory_order_relaxed));
        if(done%1024==0)LOGI("R62 merged upload copy regions cumulative=%llu",
            (unsigned long long)atomic_load_explicit(&r47_copy_regions_saved,memory_order_relaxed));
        return;
    }
    uint64_t done=atomic_fetch_add_explicit(&bc_uploads,1,memory_order_relaxed)+1;
    if(done<=8||done%1024==0)LOGI("R42 BC GPU decode recorded fmt=%d uploads=%llu staging=%llu MiB new=%llu reused=%llu errors=%u splits=%llu",fmt,(unsigned long long)done,(unsigned long long)(atomic_load(&bc_bytes)>>20),(unsigned long long)atomic_load(&bc_new),(unsigned long long)atomic_load(&bc_reuse),atomic_load(&bc_errors),(unsigned long long)atomic_load(&bc_split));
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
    /* Copy image metadata once for the whole batch; validate before any
     * scratch allocation or command recording, including later stripes. */
    if(cv7_astc_only()||mc7_bc_rgba8_only(fmt)){
        struct bc_image meta={0};
        pthread_mutex_lock(&r47_image_mu);
        const struct bc_image *i=bc_images[bc_image_bucket(img)];
        while(i&&(i->image!=img||i->dev!=c->dev))i=i->next;
        if(i)meta=*i;
        pthread_mutex_unlock(&r47_image_mu);
        if(!meta.image||!(meta.usage&VK_IMAGE_USAGE_TRANSFER_DST_BIT)){
            bc_record_error(c,VK_ERROR_FORMAT_NOT_SUPPORTED,fmt);return;
        }
        for(uint32_t j=0;j<n;j++)
            if(!cv12_upload_region(meta.extent,meta.mip_levels,meta.array_layers,meta.type,regions+j)){
                bc_record_error(c,VK_ERROR_FORMAT_NOT_SUPPORTED,fmt);return;
            }
    }
    uint32_t blk=panvk_bc_block_size(fmt),tex=mc7_bc_texel(fmt),dst_blk=astc?16:blk;
    /* Use one device capability decision throughout this copy. Keep the
     * byte/stride checks per region and per emitted stripe. */
    const bool can_inplace=etc&&(astc?r45_astc_mode(c->dev,fmt,true):r42_runtime_mode(c->dev,fmt));
    uint64_t total=0,region_bytes[256];
    for(uint32_t i=0;i<n;i++){
        const VkBufferImageCopy *r=&regions[i];
        uint64_t w=r->imageExtent.width,h=r->imageExtent.height;
        uint64_t depth=r->imageExtent.depth,layers=r->imageSubresource.layerCount,z=depth*layers;
        uint64_t row=0,slice=0;
        if(!w||!h||!depth||!layers||w>16384||h>16384||z>2048||
           !cv12_upload_pitch((uint32_t)w,(uint32_t)h,r->bufferRowLength,r->bufferImageHeight,blk,&row,&slice)||
           r->bufferOffset%blk||
           (depth>1&&layers>1)||r->imageSubresource.aspectMask!=VK_IMAGE_ASPECT_COLOR_BIT||
           r->imageOffset.x<0||r->imageOffset.y<0||r->imageOffset.z<0||
           r->imageOffset.x%4||r->imageOffset.y%4||
           (uint64_t)r->imageOffset.x+w>INT32_MAX||
           (uint64_t)r->imageOffset.y+h>INT32_MAX||(uint64_t)r->imageOffset.z+depth>INT32_MAX||
           (uint64_t)r->imageSubresource.baseArrayLayer+layers>UINT32_MAX){
            bc_record_error(c,VK_ERROR_FORMAT_NOT_SUPPORTED,fmt);return;
        }
        uint64_t input=(z-1)*slice+((h-1)/4)*row+((w+3)/4)*blk;
        if(r->bufferOffset>UINT64_MAX-input){bc_record_error(c,VK_ERROR_FORMAT_NOT_SUPPORTED,fmt);return;}
        struct cv12_pack_plan compact={0};
        if(etc&&n==1&&cv12_pack_upload((uint32_t)w,(uint32_t)h,z,blk,row,slice,&compact)){
            row=compact.row;slice=compact.slice;input=compact.bytes;
        }
        uint64_t output=etc?((w+3)/4)*dst_blk*((h+3)/4)*z:mc7_bc_row(w,tex)*h*z;
        bool inplace=can_inplace&&
            row==((w+3)/4)*dst_blk&&slice==row*((h+3)/4)&&input==output;
        region_bytes[i]=((input+63)&~63ull)+(inplace?0:((output+63)&~63ull));
        total+=region_bytes[i];
    }
    if(total<=BC_MAX_BYTES-128){bc_copy_batch(cb,src,img,layout,n,regions,fmt,c,etc,astc,can_inplace);return;}
    atomic_fetch_add(&bc_split,1);
    for(uint32_t i=0;i<n;i++){
        if(region_bytes[i]<=BC_MAX_BYTES-128){
            uint64_t bytes=region_bytes[i];uint32_t j=i+1;
            while(j<n&&region_bytes[j]<=BC_MAX_BYTES-128-bytes){bytes+=region_bytes[j];j++;}
            bc_copy_batch(cb,src,img,layout,j-i,regions+i,fmt,c,etc,astc,can_inplace);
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
        bool stripe_inplace=can_inplace&&row==dst_row&&blk==dst_blk;
        uint64_t stripe_blocks=mc7_bc_stripe_blocks(BC_MAX_BYTES,row,dst_row,stripe_inplace);
        if(!stripe_blocks){bc_record_error(c,VK_ERROR_OUT_OF_DEVICE_MEMORY,fmt);return;}
        uint64_t stripe=4*stripe_blocks;
        for(uint32_t layer=0;layer<r->imageSubresource.layerCount;layer++){
            for(uint32_t z=0;z<r->imageExtent.depth;z++){
                for(uint64_t y=0;y<h;y+=stripe){
                    VkBufferImageCopy part=*r;
                    part.bufferOffset=r->bufferOffset+((uint64_t)layer*r->imageExtent.depth+z)*slice+(y/4)*row;
                    part.bufferRowLength=r->bufferRowLength;
                    part.bufferImageHeight=0;
                    part.imageSubresource.baseArrayLayer+=layer;
                    part.imageSubresource.layerCount=1;
                    part.imageOffset.y+=(int32_t)y;
                    part.imageOffset.z+=(int32_t)z;
                    part.imageExtent.height=(uint32_t)((h-y)<stripe?h-y:stripe);
                    part.imageExtent.depth=1;
                    bc_copy_batch(cb,src,img,layout,1,&part,fmt,c,etc,astc,can_inplace);
                    if(c->error)return;
                }
            }
        }
    }
}
#undef BC_FN
