#define _GNU_SOURCE
/* SPDX-License-Identifier: GPL-3.0-or-later
 * Original bridge portions MIT; BC module and combined R53 GPL-3.0-or-later.
 * Experimental Android HAL forwarding bridge; no vendor binary included.
 */
#include <hardware/hwvulkan.h>
#include <android/log.h>
#include <dlfcn.h>
#include <errno.h>
#include <limits.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <sys/system_properties.h>
#include <stdio.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <sys/mman.h>
#include <unistd.h>
#include <android/hardware_buffer.h>
#include <cutils/native_handle.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <sys/utsname.h>
#include <linux/dma-heap.h>
#include <sys/stat.h>
#include <stdarg.h>
#include <time.h>
#include "mc7_map_reserve_cache.h"
#include "mc7_placed_map.h"

/* Best-effort public diagnostic log; respect Android scoped storage.
 * Never redirect the host's stdout/stderr or request storage privileges.
 * Keep logcat intact, and bound disk writes per process. */
static pthread_once_t log_once=PTHREAD_ONCE_INIT;
static pthread_mutex_t log_lock=PTHREAD_MUTEX_INITIALIZER;
static int log_fd=-1;
static size_t log_bytes;
static void open_public_log(void)
{
    const char *dir="/storage/emulated/0/Download/MC7-Logs";
    if(mkdir(dir,0755)&&errno!=EEXIST){
        __android_log_print(ANDROID_LOG_WARN,"MC7Vendor","Download log directory unavailable: errno=%d",errno);
        return;
    }
    int d=open(dir,O_RDONLY|O_DIRECTORY|O_CLOEXEC|O_NOFOLLOW);
    if(d<0){
        __android_log_print(ANDROID_LOG_WARN,"MC7Vendor","Download log directory open failed: errno=%d",errno);
        return;
    }
    time_t now=time(NULL);
    struct tm tm={0};
    localtime_r(&now,&tm);
    char date[32]={0},name[100]={0};
    strftime(date,sizeof(date),"%Y%m%d-%H%M%S",&tm);
    for(unsigned n=0;n<8;n++){
        snprintf(name,sizeof(name),"MC7-R89-64B-%s-%ld-%u.log",date,(long)getpid(),n);
        log_fd=openat(d,name,O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC|O_NOFOLLOW,0644);
        if(log_fd>=0||errno!=EEXIST)break;
    }
    int err=errno;
    close(d);
    if(log_fd<0)__android_log_print(ANDROID_LOG_WARN,"MC7Vendor","Download log unavailable: errno=%d; logcat retained",err);
    else __android_log_print(ANDROID_LOG_INFO,"MC7Vendor","Writing diagnostics to %s/%s",dir,name);
}
static void bridge_log(int priority,const char *fmt,...)
    __attribute__((format(printf,2,3)));
static void bridge_log(int priority,const char *fmt,...)
{
    int saved_errno=errno;
    va_list ap;
    va_start(ap,fmt);
    char msg[768];
    vsnprintf(msg,sizeof(msg),fmt,ap);
    va_end(ap);
    __android_log_print(priority,"MC7Vendor","%s",msg);
    pthread_once(&log_once,open_public_log);
    if(log_fd>=0){
        char line[1024];
        struct timespec ts={0};
        clock_gettime(CLOCK_REALTIME,&ts);
        int n=snprintf(line,sizeof(line),"%lld.%03ld %s %s\n",(long long)ts.tv_sec,ts.tv_nsec/1000000,
                       priority==ANDROID_LOG_ERROR?"E":"I",msg);
        size_t len=n>0?(size_t)n:0;
        if(len>=sizeof(line))len=sizeof(line)-1;
        pthread_mutex_lock(&log_lock);
        if(len&&log_bytes<1024*1024&&len<=1024*1024-log_bytes){
            ssize_t w=write(log_fd,line,len);
            if(w>0)log_bytes+=(size_t)w;
        }
        pthread_mutex_unlock(&log_lock);
    }
    errno=saved_errno;
}
#define LOGE(...) bridge_log(ANDROID_LOG_ERROR,__VA_ARGS__)
#define LOGI(...) bridge_log(ANDROID_LOG_INFO,__VA_ARGS__)
#define EXPORT __attribute__((visibility("default")))

extern EXPORT hwvulkan_module_t HAL_MODULE_INFO_SYM;
static pthread_once_t load_once = PTHREAD_ONCE_INIT;
static hwvulkan_module_t *vendor_module;
static void *vendor_handle; /* Pin the vendor library for process lifetime. */

static int try_vendor(const char *path)
{
    void *h = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    if (!h) {
        LOGE("Cannot load %s: %s", path, dlerror());
        return 0;
    }
    hwvulkan_module_t *m = (hwvulkan_module_t *)dlsym(h, HAL_MODULE_INFO_SYM_AS_STR);
    if (!m || m == &HAL_MODULE_INFO_SYM ||
        m->common.tag != HARDWARE_MODULE_TAG || !m->common.id ||
        strcmp(m->common.id, HWVULKAN_HARDWARE_MODULE_ID) ||
        !m->common.methods || !m->common.methods->open) {
        LOGE("Invalid or recursive vendor HAL: %s", path);
        dlclose(h);
        return 0;
    }
    vendor_handle = h;
    vendor_module = m;
    LOGI("Using installed vendor HAL %s (%s)", path,
         m->common.name ? m->common.name : "unknown");
    return 1;
}

static void load_vendor(void)
{
    /* Absolute vendor paths only: never open libvulkan.so, which might
     * select this very HAL through the application's custom loader. */
    if (try_vendor("/vendor/lib64/hw/vulkan.mali.so"))
        return;
    char prop[PROP_VALUE_MAX] = {0};
    if (__system_property_get("ro.hardware.vulkan", prop) > 0 &&
        strspn(prop, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") == strlen(prop)) {
        char path[256];
        int n = snprintf(path, sizeof(path), "/vendor/lib64/hw/vulkan.%s.so", prop);
        if (n > 0 && (size_t)n < sizeof(path) &&
            strcmp(path, "/vendor/lib64/hw/vulkan.mali.so") &&
            try_vendor(path))
            return;
    }
    LOGE("Vendor HAL unavailable in current linker namespace");
}

static _Atomic(PFN_vkCreateDevice) native_create_device;
static _Atomic(PFN_vkGetPhysicalDeviceFeatures2) native_features2;
static _Atomic(PFN_vkGetPhysicalDeviceMemoryProperties) native_memory_props;
/* R2: test Linux shared VMA duplication without moving the vendor's
 * own mapping. No extension advertised; NXNative's genuine probe decides.
 * Only full, host-visible coherent allocations are eligible. */
static _Atomic(PFN_vkGetInstanceProcAddr) native_gipa;
static _Atomic(PFN_vkGetDeviceProcAddr) native_gdpa;
static _Atomic(PFN_vkGetPhysicalDeviceProperties2) native_props2;
static _Atomic(PFN_vkEnumerateDeviceExtensionProperties) native_enum_ext;
static _Atomic(PFN_vkGetPhysicalDeviceExternalBufferProperties) native_extbuf;
static atomic_int placed_stage, placed_errno, ahb_stage, ahb_result;
static atomic_int dma_stage, dma_result, heap_stage, heap_result;
static atomic_int ahb_fds, ahb_format;
static atomic_uint heap_bits, heap_buffer_bits;
static atomic_int export_stage, export_result;
static atomic_uint export_count;
static atomic_int standalone_stage, standalone_result;
static atomic_uint standalone_caps;
static atomic_uint_fast64_t placed_success_count;
static atomic_uint_fast64_t validation_ns;
/* Linux procmap_query UAPI layout, independent of the NDK header version. */
struct mc7_vma_query {
    uint64_t size, query_flags, query_addr, vma_start, vma_end, vma_flags;
    uint64_t vma_page_size, vma_offset, inode;
    uint32_t dev_major, dev_minor, vma_name_size, build_id_size;
    uint64_t vma_name_addr, build_id_addr;
};
_Static_assert(sizeof(struct mc7_vma_query)==104,"procmap ABI");
static atomic_bool mc7_vma_unavailable;
static atomic_uint mc7_vma_reports;
static atomic_uint_fast64_t r88_maps_bytes,r88_maps_reads,r88_maps_scans;
static pthread_once_t r88_vma_context_once=PTHREAD_ONCE_INIT;
static void r88_vma_context(void){
    struct utsname u={0};
    char context[256]={0};
    int fd=open("/proc/self/attr/current",O_RDONLY|O_CLOEXEC);
    if(fd>=0){ssize_t n=read(fd,context,sizeof(context)-1);close(fd);if(n>0){context[n]='\0';char *nl=strchr(context,'\n');if(nl)*nl='\0';}}
    int r=uname(&u);
    LOGI("R88 VMA environment kernel=%s context=%s; ioctl permission is not changed by bridge",r?"unknown":u.release,context[0]?context:"unavailable");
}
static void mc7_vma_report(const char *stage,int err,uint64_t flags){
    pthread_once(&r88_vma_context_once,r88_vma_context);
    if(atomic_fetch_add(&mc7_vma_reports,1)<4)
        LOGI("R89-64B VMA query fallback stage=%s errno=%d flags=0x%llx",stage,err,(unsigned long long)flags);
}
static atomic_uint_fast64_t mc7_fast_hits,mc7_fast_fallbacks;
static atomic_uint_fast64_t mc7_target_reserve_hits,mc7_target_reserve_misses;
static atomic_uint_fast64_t mc7_target_reserve_installs,mc7_target_reserve_invalidations;
static bool mc7_fast_vma(uintptr_t src, uintptr_t dst, size_t len, bool fd_alias)
{
    if(atomic_load(&mc7_vma_unavailable))return false;
    int fd=open("/proc/self/maps",O_RDONLY|O_CLOEXEC);
    if(fd<0){int err=errno;mc7_vma_report("open",err,0);if(err==EACCES||err==EPERM)atomic_store(&mc7_vma_unavailable,true);return false;}
    bool ok=true;
    uintptr_t pos=dst;
    while(pos<dst+len){
        struct mc7_vma_query q={.size=sizeof(q),.query_addr=pos};
        if(ioctl(fd,_IOWR('f',17,struct mc7_vma_query),&q)){
            int err=errno;mc7_vma_report("target ioctl",err,0);
            if(err==ENOTTY||err==ENOSYS||err==EINVAL||err==EPERM||err==EACCES||err==EOPNOTSUPP)
                atomic_store(&mc7_vma_unavailable,true);
            ok=false;break;
        }
        if(q.vma_start>pos||q.vma_end<=pos||(q.vma_flags&4u)||
           (fd_alias?(q.vma_flags&8u):(q.vma_flags&3u))){mc7_vma_report("target permissions",0,q.vma_flags);ok=false;break;}
        pos=(uintptr_t)q.vma_end;
    }
    if(ok&&!fd_alias){
        struct mc7_vma_query q={.size=sizeof(q),.query_addr=src};
        int result=ioctl(fd,_IOWR('f',17,struct mc7_vma_query),&q);
        int err=result?errno:0;
        ok=!result&&q.vma_start<=src&&q.vma_end>=src+len&&(q.vma_flags&11u)==11u;
        if(!ok){mc7_vma_report("source",err,q.vma_flags);if(err==ENOTTY||err==ENOSYS||err==EPERM||err==EACCES||err==EOPNOTSUPP)atomic_store(&mc7_vma_unavailable,true);}
    }
    close(fd);
    return ok;
}

#include "mc7_maps_prefix.h"
/* Every invocation opens a fresh kernel view. No cached reservation proof. */
static bool r49_maps_validate(uintptr_t src,uintptr_t dst,size_t len,bool alias,
                              bool *source_ok,bool *target_ok){
    if(!len||src>UINTPTR_MAX-len||dst>UINTPTR_MAX-len)return false;
    int fd=open("/proc/self/maps",O_RDONLY|O_CLOEXEC);
    if(fd<0)return false;
    char chunk[32768],line[96];size_t used=0;
    uint64_t bytes=0,reads=0;
    struct mc7_maps_scan scan={.src=src,.src_end=src+len,.covered=dst,.dst_end=dst+len,
        .alias=alias,.source_ok=*source_ok,.target_ok=*target_ok};
    bool stop=false;
    for(;;){
        ssize_t got=read(fd,chunk,sizeof(chunk));
        if(got<0&&errno==EINTR)continue;
        if(got<=0)break;
        bytes+=(uint64_t)got;reads++;
        const char *p=chunk,*limit=chunk+got;
        while(p<limit){
            const char *nl=memchr(p,'\n',(size_t)(limit-p));
            size_t n=nl?(size_t)(nl-p):(size_t)(limit-p);
            if(nl&&!used)stop=mc7_maps_prefix(&scan,p,n);
            else{
                size_t take=n<sizeof(line)-used?n:sizeof(line)-used;
                memcpy(line+used,p,take);used+=take;
                if(!nl)break;
                stop=mc7_maps_prefix(&scan,line,used);
            }
            used=0;p=nl+1;
            if(stop)break;
        }
        if(stop)break;
    }
    close(fd);
    atomic_fetch_add_explicit(&r88_maps_bytes,bytes,memory_order_relaxed);
    atomic_fetch_add_explicit(&r88_maps_reads,reads,memory_order_relaxed);
    atomic_fetch_add_explicit(&r88_maps_scans,1,memory_order_relaxed);
    *source_ok=scan.source_ok;*target_ok=scan.target_ok&&!scan.failed;
    return *source_ok&&*target_ok;
}
static VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL bridge_gdpa(VkDevice dev, const char *name);
static pthread_mutex_t memory_lock = PTHREAD_MUTEX_INITIALIZER;
struct tracked_device {
    VkDevice device;
    VkPhysicalDeviceMemoryProperties memory;
    VkPhysicalDevice physical;
    bool ahb_enabled;
    bool dma_enabled;
    bool map2_enabled;
    bool placed_enabled;
    bool unmap_reserve_enabled;
    bool bc_enabled;
    bool etc_enabled;
    bool astc_enabled,astc_decode_mode;
    bool gpu_probe_allowed;
    uint32_t probe_family;
    uint64_t allocation_calls;
    unsigned r54_export_known,r54_export_ok;
    bool r58_push_enabled;
    struct tracked_device *next;
};
struct tracked_memory {
    VkDevice device;
    VkDeviceMemory memory;
    VkDeviceSize size;
    void *alias;
    size_t alias_size;
    int alias_fd; /* duplicate of validated AHB data fd; owned by bridge */
    struct mc7_map_reservation reserved_target;
    bool placed_enabled;
    bool unmap_reserve_enabled;
    bool ahb_export;
    struct tracked_memory *next;
};
static void bc_destroy_device(VkDevice dev);
static void r60_desc_cleanup(VkDevice dev,VkDescriptorPool pool,bool all);
static void mc7_performance_defaults(void);
static VkResult r82_storage_probe(VkDevice dev,VkPhysicalDevice pd,uint32_t family,const VkPhysicalDeviceMemoryProperties *mp);
static atomic_bool r82_storage_started,r82_storage_fatal;
static unsigned r47_astc_mask(void);

static bool mc7_native_has_map2(VkPhysicalDevice pd);
struct mc7_queue_perf_hint_features { VkStructureType sType; void *pNext; VkBool32 queuePerfHint; };
union mc7_feature_chain_node {
    VkPhysicalDeviceMaintenance5Features maintenance5;
    VkPhysicalDeviceVertexInputDynamicStateFeaturesEXT vertex_input_dynamic;
    VkPhysicalDeviceRobustness2FeaturesKHR robustness2;
    VkPhysicalDeviceIndexTypeUint8Features index_type_uint8;
    VkPhysicalDeviceVertexAttributeDivisorFeatures vertex_attribute_divisor;
    struct mc7_queue_perf_hint_features queue_perf_hint;
    VkPhysicalDeviceGraphicsPipelineLibraryFeaturesEXT graphics_pipeline_library;
    VkPhysicalDeviceMeshShaderFeaturesEXT mesh_shader;
    VkPhysicalDeviceFaultFeaturesEXT fault;
    VkPhysicalDeviceTransformFeedbackFeaturesEXT transform_feedback;
    VkPhysicalDeviceAttachmentFeedbackLoopLayoutFeaturesEXT feedback_loop_layout;
    VkPhysicalDeviceAttachmentFeedbackLoopDynamicStateFeaturesEXT feedback_loop_dynamic;
};
struct mc7_feature_chain_copy {
    union mc7_feature_chain_node nodes[16];
    VkBaseOutStructure *head;
    unsigned count;
    bool placed_found;
    VkPhysicalDeviceMapMemoryPlacedFeaturesEXT placed;
};
/* NXNative 0.1.9 appends the bridge-owned placed-map feature after its
 * optional device features. Copy every recognized tail node so the native
 * vkCreateDevice never receives an extension structure it does not own. */
static bool mc7_copy_feature_tail(const VkBaseInStructure *src,
                                  struct mc7_feature_chain_copy *dst)
{
    memset(dst,0,sizeof(*dst));
    VkBaseOutStructure *prev=NULL;
    while(src){
        if(src->sType==VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MAP_MEMORY_PLACED_FEATURES_EXT){
            if(dst->placed_found)return false;
            memcpy(&dst->placed,src,sizeof(dst->placed));
            dst->placed.pNext=NULL;
            dst->placed_found=true;
            src=(const VkBaseInStructure *)src->pNext;
            continue;
        }
        if(dst->count>=sizeof(dst->nodes)/sizeof(dst->nodes[0]))return false;
        union mc7_feature_chain_node *node=&dst->nodes[dst->count];
        size_t bytes=0;
        switch(src->sType){
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MAINTENANCE_5_FEATURES:
            bytes=sizeof(VkPhysicalDeviceMaintenance5Features);break;
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VERTEX_INPUT_DYNAMIC_STATE_FEATURES_EXT:
            bytes=sizeof(VkPhysicalDeviceVertexInputDynamicStateFeaturesEXT);break;
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ROBUSTNESS_2_FEATURES_KHR:
            bytes=sizeof(VkPhysicalDeviceRobustness2FeaturesKHR);break;
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_INDEX_TYPE_UINT8_FEATURES:
            bytes=sizeof(VkPhysicalDeviceIndexTypeUint8Features);break;
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VERTEX_ATTRIBUTE_DIVISOR_FEATURES:
            bytes=sizeof(VkPhysicalDeviceVertexAttributeDivisorFeatures);break;
        case (VkStructureType)1000302001:
            bytes=sizeof(struct mc7_queue_perf_hint_features);break;
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_GRAPHICS_PIPELINE_LIBRARY_FEATURES_EXT:
            bytes=sizeof(VkPhysicalDeviceGraphicsPipelineLibraryFeaturesEXT);break;
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MESH_SHADER_FEATURES_EXT:
            bytes=sizeof(VkPhysicalDeviceMeshShaderFeaturesEXT);break;
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FAULT_FEATURES_EXT:
            bytes=sizeof(VkPhysicalDeviceFaultFeaturesEXT);break;
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_TRANSFORM_FEEDBACK_FEATURES_EXT:
            bytes=sizeof(VkPhysicalDeviceTransformFeedbackFeaturesEXT);break;
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ATTACHMENT_FEEDBACK_LOOP_LAYOUT_FEATURES_EXT:
            bytes=sizeof(VkPhysicalDeviceAttachmentFeedbackLoopLayoutFeaturesEXT);break;
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ATTACHMENT_FEEDBACK_LOOP_DYNAMIC_STATE_FEATURES_EXT:
            bytes=sizeof(VkPhysicalDeviceAttachmentFeedbackLoopDynamicStateFeaturesEXT);break;
        default:
            return false;
        }
        if(bytes>sizeof(*node))return false;
        memcpy(node,src,bytes);
        VkBaseOutStructure *copy=(VkBaseOutStructure *)node;
        copy->pNext=NULL;
        if(prev)prev->pNext=copy;else dst->head=copy;
        prev=copy;
        dst->count++;
        src=(const VkBaseInStructure *)src->pNext;
    }
    return true;
}
static bool mc7_chain_has_sType(const VkBaseInStructure *src,VkStructureType sType)
{
    for(;src;src=(const VkBaseInStructure *)src->pNext)
        if(src->sType==sType)return true;
    return false;
}

static _Atomic(VkDevice) r32_etc_passed_device;
static _Atomic(VkDevice) r35_etc_inplace_device;
static atomic_uint r42_etc_runtime_modes;
static _Atomic(VkDevice) r44_astc_device;
static atomic_uint r45_astc_modes,r45_astc_inplace;
static void r31_probe_etc(VkDevice dev,VkPhysicalDevice pd,uint32_t family,const VkPhysicalDeviceMemoryProperties *mp);
static struct tracked_device *devices;
static struct tracked_memory *memories[4096];
static unsigned memory_bucket(VkDevice dev, VkDeviceMemory mem)
{
    uint64_t h=(uint64_t)(uintptr_t)mem ^ (uint64_t)(uintptr_t)dev;
    h ^= h >> 33; h *= UINT64_C(0xff51afd7ed558ccd); h ^= h >> 33;
    return (unsigned)(h & 4095u);
}

static PFN_vkVoidFunction vendor_device_proc(VkDevice device, const char *name)
{
    PFN_vkGetDeviceProcAddr fn = atomic_load(&native_gdpa);
    return fn ? fn(device, name) : NULL;
}
/* Cache only internal calls with static string literals. Device destruction
 * invalidates all thread-local entries before a handle can be reused.
 * Dynamic names from the application's GDPA always use the native resolver. */
static atomic_uint_fast64_t r56_proc_epoch=1;
static _Thread_local struct {
    VkDevice dev; const char *name; PFN_vkVoidFunction fn; uint64_t epoch;
} r56_proc_cache[256];
static inline PFN_vkVoidFunction r56_cached_proc(VkDevice dev,const char *literal){
    uintptr_t key=(uintptr_t)literal;
    unsigned slot=(unsigned)((key^(key>>6)^(key>>12))&255u);
    uint64_t epoch=atomic_load_explicit(&r56_proc_epoch,memory_order_acquire);
    if(r56_proc_cache[slot].epoch==epoch&&r56_proc_cache[slot].dev==dev&&
       r56_proc_cache[slot].name==literal&&r56_proc_cache[slot].fn)
        return r56_proc_cache[slot].fn;
    PFN_vkVoidFunction fn=vendor_device_proc(dev,literal);
    if(fn){
        r56_proc_cache[slot].dev=dev;r56_proc_cache[slot].name=literal;
        r56_proc_cache[slot].fn=fn;r56_proc_cache[slot].epoch=epoch;
    }
    return fn;
}
#include "mc7_gpu_probe.h"
static struct tracked_memory *lookup_memory(VkDevice dev, VkDeviceMemory mem)
{
    pthread_mutex_lock(&memory_lock);
    struct tracked_memory *m = memories[memory_bucket(dev,mem)];
    while (m && (m->device != dev || m->memory != mem)) m = m->next;
    pthread_mutex_unlock(&memory_lock);
    return m; /* Vulkan requires external synchronization for this memory. */
}
static VKAPI_ATTR VkResult VKAPI_CALL bridge_create_device(
    VkPhysicalDevice pd, const VkDeviceCreateInfo *info,
    const VkAllocationCallbacks *alloc, VkDevice *out)
{
    PFN_vkCreateDevice create=(PFN_vkCreateDevice)atomic_load(&native_create_device);
    PFN_vkGetPhysicalDeviceMemoryProperties props=atomic_load(&native_memory_props);
    if(!create||!info||!out)return VK_ERROR_INITIALIZATION_FAILED;
    if(nx_compat_mode()&&atomic_load(&r82_storage_fatal))return VK_ERROR_INITIALIZATION_FAILED;
    bool ahb=false,dma=false,fd=false,map2=false,push_desc=false,placed_ext=false;
    bool have_ahb=false,have_dma=false,have_fd=false,have_astc=false,astc_ext=false;
    for(uint32_t i=0;i<info->enabledExtensionCount;i++){
        const char *n=info->ppEnabledExtensionNames[i];
        if(!strcmp(n,VK_ANDROID_EXTERNAL_MEMORY_ANDROID_HARDWARE_BUFFER_EXTENSION_NAME))ahb=true;
        if(!strcmp(n,VK_EXT_EXTERNAL_MEMORY_DMA_BUF_EXTENSION_NAME))dma=true;
        if(!strcmp(n,VK_KHR_EXTERNAL_MEMORY_FD_EXTENSION_NAME))fd=true;
        if(!strcmp(n,VK_KHR_MAP_MEMORY_2_EXTENSION_NAME))map2=true;
        if(!strcmp(n,VK_KHR_PUSH_DESCRIPTOR_EXTENSION_NAME))push_desc=true;
        if(!strcmp(n,VK_EXT_ASTC_DECODE_MODE_EXTENSION_NAME))astc_ext=true;
        if(!strcmp(n,VK_EXT_MAP_MEMORY_PLACED_EXTENSION_NAME))placed_ext=true;
    }
    bool bridge_placed_ext=placed_ext&&nx_compat_mode();
    if(bridge_placed_ext&&(!map2||!mc7_native_has_map2(pd))){
        LOGE("R89-64B placed-map device request rejected: bridge dependency unavailable");
        return VK_ERROR_EXTENSION_NOT_PRESENT;
    }
    PFN_vkEnumerateDeviceExtensionProperties en=atomic_load(&native_enum_ext);
    uint32_t count=0;
    if(map2&&en&&en(pd,NULL,&count,NULL)==VK_SUCCESS&&count&&count<4096){
        VkExtensionProperties *ex=calloc(count,sizeof(*ex));
        if(ex&&en(pd,NULL,&count,ex)==VK_SUCCESS)
            for(uint32_t i=0;i<count;i++){
                if(!strcmp(ex[i].extensionName,VK_ANDROID_EXTERNAL_MEMORY_ANDROID_HARDWARE_BUFFER_EXTENSION_NAME))have_ahb=true;
                if(!strcmp(ex[i].extensionName,VK_EXT_EXTERNAL_MEMORY_DMA_BUF_EXTENSION_NAME))have_dma=true;
                if(!strcmp(ex[i].extensionName,VK_KHR_EXTERNAL_MEMORY_FD_EXTENSION_NAME))have_fd=true;
                if(!strcmp(ex[i].extensionName,VK_EXT_ASTC_DECODE_MODE_EXTENSION_NAME))have_astc=true;
            }
        free(ex);
    }
    VkDeviceCreateInfo ci=*info;
    const char **names=NULL;
    bool can_add=info->enabledExtensionCount<4096;
    bool add_ahb=can_add&&map2&&!ahb&&have_ahb;
    bool add_dma=can_add&&map2&&!dma&&have_dma&&(fd||have_fd);
    bool add_fd=add_dma&&!fd;
    const char *astc_switch=getenv("MC7_ASTC"),*decode_switch=getenv("MC7_ASTC_DECODE_MODE");
    const char *astc_host=getenv("DM_BUILD_COMMIT");
    bool astc_requested=nx_compat_mode()&&astc_host&&!strcmp(astc_host,"21d8242068b9")&&
        (!astc_switch||strcmp(astc_switch,"0"))&&r47_astc_mask()!=0;
    bool add_astc=can_add&&astc_requested&&have_astc&&!astc_ext&&
        (!decode_switch||strcmp(decode_switch,"0"));
    bool need_names=bridge_placed_ext||add_ahb||add_dma||add_astc;
    uint32_t base_ext_count=info->enabledExtensionCount;
    if(need_names){
        size_t cap=(size_t)info->enabledExtensionCount+4u;
        names=calloc(cap?cap:1u,sizeof(*names));
        if(!names&&bridge_placed_ext)return VK_ERROR_OUT_OF_HOST_MEMORY;
        if(names){
            ci.enabledExtensionCount=0;
            for(uint32_t i=0;i<info->enabledExtensionCount;i++){
                const char *n=info->ppEnabledExtensionNames[i];
                /* This extension is implemented by the bridge, not the
                 * installed vendor ICD. Never forward its name to the ICD. */
                if(bridge_placed_ext&&!strcmp(n,VK_EXT_MAP_MEMORY_PLACED_EXTENSION_NAME))continue;
                names[ci.enabledExtensionCount++]=n;
            }
            base_ext_count=ci.enabledExtensionCount;
            if(add_fd)names[ci.enabledExtensionCount++]=VK_KHR_EXTERNAL_MEMORY_FD_EXTENSION_NAME;
            if(add_dma)names[ci.enabledExtensionCount++]=VK_EXT_EXTERNAL_MEMORY_DMA_BUF_EXTENSION_NAME;
            if(add_ahb)names[ci.enabledExtensionCount++]=VK_ANDROID_EXTERNAL_MEMORY_ANDROID_HARDWARE_BUFFER_EXTENSION_NAME;
            if(add_astc)names[ci.enabledExtensionCount++]=VK_EXT_ASTC_DECODE_MODE_EXTENSION_NAME;
            ci.ppEnabledExtensionNames=names;
        }
    }
    const VkBaseInStructure *h=(const VkBaseInStructure *)ci.pNext;
    VkPhysicalDeviceFeatures2 c2={0},supported={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
    VkPhysicalDeviceVulkan11Features c11={0},original_c11={0};
    VkPhysicalDeviceVulkan12Features c12={0},original_c12={0};
    VkPhysicalDeviceVulkan13Features c13={0},original_c13={0},s13={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
    VkPhysicalDeviceFeatures2 original_c2={0};
    bool robust=false,feature_chain_cloned=false;
    bool placed_feature_requested=false,unmap_reserve_requested=false;
    struct mc7_feature_chain_copy feature_tail={0};
    struct mc7_probe_feature_chain probe_chain={0};
    const char *host_build=getenv("DM_BUILD_COMMIT"),*etc_mode=getenv("MC7_ETC_BC1");
    bool etc_requested=host_build&&!strcmp(host_build,"21d8242068b9")&&(!etc_mode||strcmp(etc_mode,"0"));
    PFN_vkGetPhysicalDeviceFeatures2 query=atomic_load(&native_features2);
    const void *original_chain=ci.pNext;
    bool base_chain=nx_compat_mode()&&h&&h->sType==VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2&&
        h->pNext&&h->pNext->sType==VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES&&
        h->pNext->pNext&&h->pNext->pNext->sType==VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES&&
        h->pNext->pNext->pNext&&h->pNext->pNext->pNext->sType==VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES;
    if(bridge_placed_ext&&mc7_chain_has_sType(h,VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MAP_MEMORY_PLACED_FEATURES_EXT)&&!base_chain){
        if(!mc7_copy_probe_features(h,&probe_chain)){
            free(names);
            LOGE("R89-64B placed-map feature chain shape or requested flags unsupported");
            return VK_ERROR_FEATURE_NOT_PRESENT;
        }
        placed_feature_requested=probe_chain.placed.memoryMapPlaced==VK_TRUE;
        unmap_reserve_requested=probe_chain.placed.memoryUnmapReserve==VK_TRUE;
        ci.pNext=&probe_chain.bda;
        feature_chain_cloned=true;
        LOGI("R89-64B readiness BDA chain preserved: bda=%d placed=%d reserve=%d",
             probe_chain.bda.bufferDeviceAddress,placed_feature_requested,unmap_reserve_requested);
    }
    if(base_chain){
        c2=*(const VkPhysicalDeviceFeatures2 *)h;
        c11=*(const VkPhysicalDeviceVulkan11Features *)h->pNext;
        c12=*(const VkPhysicalDeviceVulkan12Features *)h->pNext->pNext;
        c13=*(const VkPhysicalDeviceVulkan13Features *)h->pNext->pNext->pNext;
        original_c2=c2;original_c11=c11;original_c12=c12;original_c13=c13;
        if(bridge_placed_ext&&mc7_chain_has_sType((const VkBaseInStructure *)c13.pNext,
                VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MAP_MEMORY_PLACED_FEATURES_EXT)){
            if(!mc7_copy_feature_tail((const VkBaseInStructure *)c13.pNext,&feature_tail)){
                free(names);
                LOGE("R89-64B placed-map feature chain contains an unrecognized node");
                return VK_ERROR_FEATURE_NOT_PRESENT;
            }
            if(feature_tail.placed.memoryMapRangePlaced){
                free(names);
                LOGE("R89-64B range-placed maps were requested but are not implemented");
                return VK_ERROR_FEATURE_NOT_PRESENT;
            }
            placed_feature_requested=feature_tail.placed.memoryMapPlaced==VK_TRUE;
            unmap_reserve_requested=feature_tail.placed.memoryUnmapReserve==VK_TRUE;
            if(unmap_reserve_requested&&!placed_feature_requested){
                free(names);
                LOGE("R89-64B reserve-unmap requires the placed-map feature");
                return VK_ERROR_FEATURE_NOT_PRESENT;
            }
            c13.pNext=feature_tail.head;
            feature_chain_cloned=true;
        }
        if(placed_feature_requested&&!query){
            free(names);
            return VK_ERROR_FEATURE_NOT_PRESENT;
        }
        if(query){
            supported.pNext=&s13;
            query(pd,&supported);
            c2.features.robustBufferAccess|=supported.features.robustBufferAccess;
            if(etc_requested)c2.features.textureCompressionETC2|=supported.features.textureCompressionETC2;
            if(astc_requested)c2.features.textureCompressionASTC_LDR|=supported.features.textureCompressionASTC_LDR;
            c13.robustImageAccess|=s13.robustImageAccess;
            robust=true;
        }
        if(robust||feature_chain_cloned){
            c2.pNext=&c11;c11.pNext=&c12;c12.pNext=&c13;ci.pNext=&c2;
        }
    }
    if(bridge_placed_ext&&!placed_feature_requested&&
       mc7_chain_has_sType((const VkBaseInStructure *)ci.pNext,
           VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MAP_MEMORY_PLACED_FEATURES_EXT)){
        /* A feature structure with every bit disabled is still bridge-owned;
         * feature_chain_cloned must have removed it from the native chain. */
        if(!feature_chain_cloned){
            free(names);
            return VK_ERROR_FEATURE_NOT_PRESENT;
        }
    }
    if(placed_feature_requested&&!feature_chain_cloned){
        free(names);
        return VK_ERROR_FEATURE_NOT_PRESENT;
    }
    VkResult r=create(pd,&ci,alloc,out);
    if(robust&&r!=VK_SUCCESS){
        LOGE("R89-64B native robustness enable failed %d; retry without optional robustness bits",r);
        if(feature_chain_cloned){
            c2=original_c2;c11=original_c11;c12=original_c12;c13=original_c13;
            c13.pNext=feature_tail.head;
            c2.pNext=&c11;c11.pNext=&c12;c12.pNext=&c13;ci.pNext=&c2;
        }else{
            ci.pNext=original_chain;
        }
        robust=false;
        r=create(pd,&ci,alloc,out);
    }
    bool extras_added=names&&ci.enabledExtensionCount>base_ext_count;
    if(extras_added&&r!=VK_SUCCESS){
        LOGE("R89-64B optional external-memory/ASTC extensions rejected: %d; retry bridge-filtered original extensions",r);
        ci.enabledExtensionCount=base_ext_count;
        ci.ppEnabledExtensionNames=names;
        r=create(pd,&ci,alloc,out);
        add_ahb=add_dma=add_fd=add_astc=false;
    }
    if(r==VK_SUCCESS){
        if(add_ahb)ahb=true;
        if(add_dma)dma=true;
        if(add_fd)fd=true;
        if(add_astc)astc_ext=true;
    }
    free(names);
    LOGI("R89-64B CreateDevice intercepted: %d AHB=%d DMA=%d map2=%d placed=%d reserve=%d",
        r,ahb,dma&&fd,map2,placed_feature_requested,unmap_reserve_requested);
    if(r!=VK_SUCCESS)return r;
    struct tracked_device *d=props?calloc(1,sizeof(*d)):NULL;
    if(!d){
        if(placed_feature_requested){
            PFN_vkDestroyDevice destroy=(PFN_vkDestroyDevice)vendor_device_proc(*out,"vkDestroyDevice");
            if(destroy)destroy(*out,alloc);
            return props?VK_ERROR_OUT_OF_HOST_MEMORY:VK_ERROR_INITIALIZATION_FAILED;
        }
        return r;
    }
    d->device=*out;
    d->physical=pd;
    d->ahb_enabled=ahb;
    d->dma_enabled=dma&&fd;
    d->map2_enabled=map2;
    d->placed_enabled=bridge_placed_ext&&placed_feature_requested;
    d->unmap_reserve_enabled=d->placed_enabled&&unmap_reserve_requested;
    d->r58_push_enabled=push_desc;
    d->etc_enabled=robust&&etc_requested&&c2.features.textureCompressionETC2;
    d->astc_enabled=robust&&astc_requested&&c2.features.textureCompressionASTC_LDR;
    d->astc_decode_mode=d->astc_enabled&&astc_ext&&(!decode_switch||strcmp(decode_switch,"0"));
    LOGI("R89-64B PR112 ASTC LDR=%d decode_mode=%d",d->astc_enabled,d->astc_decode_mode);
    if(robust)LOGI("R89-64B ETC BC1 experiment enabled=%d (MC7_ETC_BC1=0 disables)",d->etc_enabled);
    d->gpu_probe_allowed=info->queueCreateInfoCount==1&&info->pQueueCreateInfos[0].queueCount==1&&info->pQueueCreateInfos[0].flags==0;
    if(d->gpu_probe_allowed)d->probe_family=info->pQueueCreateInfos[0].queueFamilyIndex;
    for(const VkBaseInStructure *p=(const VkBaseInStructure *)info->pNext;p;p=(const VkBaseInStructure *)p->pNext){
        if(p->sType==VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES)
            d->bc_enabled=((const VkPhysicalDeviceVulkan12Features *)p)->bufferDeviceAddress;
        if(p->sType==VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_BUFFER_DEVICE_ADDRESS_FEATURES)
            d->bc_enabled=((const VkPhysicalDeviceBufferDeviceAddressFeatures *)p)->bufferDeviceAddress;
    }
    props(pd,&d->memory);
    /* Only the temporary readiness BDA chain, never the gameplay device. */
    const char *storage_probe=getenv("MC7_STORAGE4_PROBE");
    if(nx_compat_mode()&&!base_chain&&feature_chain_cloned&&placed_feature_requested&&d->gpu_probe_allowed&&
       (!storage_probe||strcmp(storage_probe,"0"))&&!atomic_exchange(&r82_storage_started,true)){
        VkResult pr=r82_storage_probe(*out,pd,d->probe_family,&d->memory);
        if(pr==VK_TIMEOUT||pr==VK_ERROR_DEVICE_LOST){
            atomic_store(&r82_storage_fatal,true);
            if(pr==VK_ERROR_DEVICE_LOST){
                PFN_vkDestroyDevice destroy=(PFN_vkDestroyDevice)vendor_device_proc(*out,"vkDestroyDevice");
                if(destroy)destroy(*out,alloc);
            }
            free(d);*out=VK_NULL_HANDLE;
            LOGE("R89-64B storage4 aborted readiness; close the process and restore R79");
            return VK_ERROR_INITIALIZATION_FAILED;
        }
    }
    pthread_mutex_lock(&memory_lock);
    d->next=devices;
    devices=d;
    pthread_mutex_unlock(&memory_lock);
    if(nx_compat_mode()&&d->ahb_enabled&&d->bc_enabled&&d->gpu_probe_allowed)probe_ahb(*out);
    if(robust)mc7_performance_defaults();
    const char *build=getenv("DM_BUILD_COMMIT");
    const char *etc=getenv("MC7_ETC_PROBE");
    if(robust&&nx_compat_mode()&&d->gpu_probe_allowed&&build&&
       !strcmp(build,"21d8242068b9")&&(!etc||strcmp(etc,"0")))
        r31_probe_etc(*out,pd,d->probe_family,&d->memory);
    return r;
}
static VKAPI_ATTR void VKAPI_CALL bridge_destroy_device(
    VkDevice dev, const VkAllocationCallbacks *alloc)
{
    PFN_vkDestroyDevice destroy = (PFN_vkDestroyDevice)vendor_device_proc(dev, "vkDestroyDevice");
    if(atomic_load(&r32_etc_passed_device)==dev)atomic_store(&r32_etc_passed_device,VK_NULL_HANDLE);
    if(atomic_load(&r35_etc_inplace_device)==dev){atomic_store(&r35_etc_inplace_device,VK_NULL_HANDLE);atomic_store(&r42_etc_runtime_modes,0);}
    if(atomic_load(&r44_astc_device)==dev){atomic_store(&r44_astc_device,VK_NULL_HANDLE);atomic_store(&r45_astc_modes,0);atomic_store(&r45_astc_inplace,0);}
    r60_desc_cleanup(dev,VK_NULL_HANDLE,true);
    bc_destroy_device(dev);
    pthread_mutex_lock(&memory_lock);
    for(unsigned bucket=0;bucket<4096;bucket++){
    struct tracked_memory **m = &memories[bucket];
    while (*m) {
        if ((*m)->device != dev) { m = &(*m)->next; continue; }
        struct tracked_memory *old = *m;
        *m = old->next;
        if (old->alias) munmap(old->alias, old->alias_size);
        if (old->alias_fd >= 0) close(old->alias_fd);
        free(old);
    }
    }
    struct tracked_device **d = &devices;
    while (*d && (*d)->device != dev) d = &(*d)->next;
    if (*d) { struct tracked_device *old = *d; *d = old->next; free(old); }
    pthread_mutex_unlock(&memory_lock);
    atomic_fetch_add_explicit(&r56_proc_epoch,1,memory_order_release);
    if (destroy) destroy(dev, alloc);
}
/* Native BLOB import for NXNative host-coherent guest allocations. Keep the
 * original memory type, flags and size; never accept a metadata fd as data.
 * Android objects and function pointers are pinned for process lifetime. */
typedef void (*ahb_release_fn)(AHardwareBuffer *);
typedef void (*ahb_describe_fn)(const AHardwareBuffer *, AHardwareBuffer_Desc *);
typedef const native_handle_t *(*ahb_handle_fn)(const AHardwareBuffer *);
static pthread_once_t android_once=PTHREAD_ONCE_INIT;
static ahb_release_fn ahb_release;
static ahb_describe_fn ahb_describe;
static ahb_handle_fn ahb_handle;
static bool nx_process;
static bool nx_compat_mode(void);
static void init_android(void)
{
    void *a=dlopen("libandroid.so",RTLD_NOW|RTLD_LOCAL);
    void *w=dlopen("libnativewindow.so",RTLD_NOW|RTLD_LOCAL);
#define SYM(name) (a&&dlsym(a,name)?dlsym(a,name):w?dlsym(w,name):NULL)
    ahb_release=(ahb_release_fn)SYM("AHardwareBuffer_release");
    ahb_describe=(ahb_describe_fn)SYM("AHardwareBuffer_describe");
    ahb_handle=(ahb_handle_fn)SYM("AHardwareBuffer_getNativeHandle");
#undef SYM
    char name[256]={0};
    int fd=open("/proc/self/cmdline",O_RDONLY|O_CLOEXEC);
    if(fd>=0){ssize_t n=read(fd,name,sizeof(name)-1);close(fd);if(n>0)nx_process=strstr(name,"peanuts")||strstr(name,"nxnative");}
}
static bool nx_compat_mode(void)
{
    pthread_once(&android_once,init_android);
    return nx_process;
}
/* Only the inspected NXNative build uses this experimental path.
 * R60: explicit opt-in only after the two reproducible native crashes. */
static bool r58_push_requested(void){
    const char *build=getenv("DM_BUILD_COMMIT"),*opt=getenv("MC7_NATIVE_PUSH");
    return nx_compat_mode()&&build&&!strcmp(build,"21d8242068b9")&&opt&&!strcmp(opt,"1");
}
/* Read-only candidate inspection. Write only the actual Vulkan allocation
 * and restore its original words; do not write any unverified handle fd. */
static int verified_ahb_fd(AHardwareBuffer *ahb, void *native, size_t len)
{
    pthread_once(&android_once,init_android);
    if(!ahb_handle||!ahb_describe||!native||len<4096)return -1;
    AHardwareBuffer_Desc desc={0};
    ahb_describe(ahb,&desc);
    const native_handle_t *h=ahb_handle(ahb);
    atomic_store(&ahb_fds,h?h->numFds:-1);
    atomic_store(&ahb_format,(int)desc.format);
    if(!h||h->numFds<1||h->numFds>16||desc.format!=AHARDWAREBUFFER_FORMAT_BLOB||
       desc.height!=1||desc.layers!=1||desc.width<len)return -1;
    volatile uint32_t *orig=native;
    size_t last=len/4-1;
    uint32_t old0=orig[0],old1=orig[last];
    orig[0]=0x5eed1234u;orig[last]=0xc0ffee00u;
    atomic_thread_fence(memory_order_seq_cst);
    int found=-1;
    for(int i=0;i<h->numFds;i++){
        int fd=h->data[i];struct stat st={0};
        if(fd<0||fstat(fd,&st))continue;
        off_t size=lseek(fd,0,SEEK_END);
        if(size<0)size=st.st_size;
        if(size<(off_t)len)continue;
        void *p=mmap(NULL,len,PROT_READ,MAP_SHARED,fd,0);
        if(p==MAP_FAILED)continue;
        volatile const uint32_t *v=p;
        bool same=v[0]==0x5eed1234u&&v[last]==0xc0ffee00u;
        if(same){
            orig[0]=0x12345eedu;orig[last]=0x00ffc0eeu;
            atomic_thread_fence(memory_order_seq_cst);
            same=v[0]==0x12345eedu&&v[last]==0x00ffc0eeu;
            orig[0]=0x5eed1234u;orig[last]=0xc0ffee00u;
        }
        munmap(p,len);
        if(same){found=fcntl(fd,F_DUPFD_CLOEXEC,0);if(found>=0)break;}
    }
    orig[0]=old0;orig[last]=old1;
    atomic_thread_fence(memory_order_seq_cst);
    return found;
}
/* NXNative's segment allocator creates a guest buffer, gets requirements,
 * then allocates and binds it on the same thread. Only that exact usage
 * and sequence are eligible for the dedicated AHB export experiment. */
static _Thread_local struct {
    VkDevice dev;
    VkBuffer buffer;
    VkMemoryRequirements req;
    bool has_req;
} pending_guest;
static const VkBufferUsageFlags guest_usage =
    VK_BUFFER_USAGE_TRANSFER_SRC_BIT|VK_BUFFER_USAGE_TRANSFER_DST_BIT|
    VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT|VK_BUFFER_USAGE_STORAGE_BUFFER_BIT|
    VK_BUFFER_USAGE_INDEX_BUFFER_BIT|VK_BUFFER_USAGE_VERTEX_BUFFER_BIT|
    VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT|VK_BUFFER_USAGE_UNIFORM_TEXEL_BUFFER_BIT|
    VK_BUFFER_USAGE_STORAGE_TEXEL_BUFFER_BIT;
static VKAPI_ATTR VkResult VKAPI_CALL bridge_create_buffer(VkDevice dev,
    const VkBufferCreateInfo *info,const VkAllocationCallbacks *alloc,VkBuffer *out)
{
    PFN_vkCreateBuffer fn=(PFN_vkCreateBuffer)r56_cached_proc(dev,"vkCreateBuffer");
    if(!fn)return VK_ERROR_INITIALIZATION_FAILED;
    memset(&pending_guest,0,sizeof(pending_guest));
    /* Ordinary buffers cannot enter the placed-memory export path. Avoid
     * taking the tracking lock or querying Android for those allocations. */
    if(info->pNext||info->flags||info->sharingMode!=VK_SHARING_MODE_EXCLUSIVE||
       info->size<4096||info->size>UINT32_MAX||
       (info->usage!=guest_usage&&info->usage!=(guest_usage|VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT)))
        return fn(dev,info,alloc,out);
    if(!nx_compat_mode())return fn(dev,info,alloc,out);
    bool eligible=false;VkPhysicalDevice pd=VK_NULL_HANDLE;
    unsigned bit=(info->usage&VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT)?2u:1u;
    bool known=false,exportable=false;
    pthread_mutex_lock(&memory_lock);
    struct tracked_device *d=devices;
    while(d&&d->device!=dev)d=d->next;
    if(d){eligible=d->ahb_enabled&&d->map2_enabled;pd=d->physical;
        known=(d->r54_export_known&bit)!=0;exportable=(d->r54_export_ok&bit)!=0;}
    pthread_mutex_unlock(&memory_lock);
    if(!eligible||!ahb_handle||!ahb_release||!ahb_describe)return fn(dev,info,alloc,out);
    if(!known){
        PFN_vkGetPhysicalDeviceExternalBufferProperties ext=atomic_load(&native_extbuf);
        if(!ext)return fn(dev,info,alloc,out);
        VkPhysicalDeviceExternalBufferInfo ei={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_BUFFER_INFO,
            .usage=info->usage,.handleType=VK_EXTERNAL_MEMORY_HANDLE_TYPE_ANDROID_HARDWARE_BUFFER_BIT_ANDROID};
        VkExternalBufferProperties ep={.sType=VK_STRUCTURE_TYPE_EXTERNAL_BUFFER_PROPERTIES};
        ext(pd,&ei,&ep);
        exportable=(ep.externalMemoryProperties.externalMemoryFeatures&VK_EXTERNAL_MEMORY_FEATURE_EXPORTABLE_BIT)!=0;
        pthread_mutex_lock(&memory_lock);
        for(d=devices;d&&d->device!=dev;d=d->next){}
        if(d&&d->physical==pd){d->r54_export_known|=bit;if(exportable)d->r54_export_ok|=bit;}
        pthread_mutex_unlock(&memory_lock);
    }
    if(!exportable)return fn(dev,info,alloc,out);
    VkExternalMemoryBufferCreateInfo ex={.sType=VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_BUFFER_CREATE_INFO,
        .handleTypes=VK_EXTERNAL_MEMORY_HANDLE_TYPE_ANDROID_HARDWARE_BUFFER_BIT_ANDROID};
    VkBufferCreateInfo ci=*info;ci.pNext=&ex;
    atomic_store(&export_stage,1);
    VkResult r=fn(dev,&ci,alloc,out);
    atomic_store(&export_result,r);
    if(r==VK_SUCCESS){pending_guest.dev=dev;pending_guest.buffer=*out;atomic_store(&export_stage,2);}
    else r=fn(dev,info,alloc,out);
    return r;
}
static VKAPI_ATTR void VKAPI_CALL bridge_buffer_req(VkDevice dev,VkBuffer buffer,VkMemoryRequirements *out)
{
    PFN_vkGetBufferMemoryRequirements fn=(PFN_vkGetBufferMemoryRequirements)r56_cached_proc(dev,"vkGetBufferMemoryRequirements");
    if(!fn)return;
    fn(dev,buffer,out);
    if(pending_guest.dev==dev&&pending_guest.buffer==buffer){
        pending_guest.req=*out;pending_guest.has_req=true;
    }
}
static VKAPI_ATTR void VKAPI_CALL bridge_destroy_buffer(VkDevice dev,VkBuffer buffer,const VkAllocationCallbacks *alloc)
{
    if(pending_guest.dev==dev&&pending_guest.buffer==buffer)memset(&pending_guest,0,sizeof(pending_guest));
    PFN_vkDestroyBuffer fn=(PFN_vkDestroyBuffer)r56_cached_proc(dev,"vkDestroyBuffer");
    if(fn)fn(dev,buffer,alloc);
}
static VKAPI_ATTR VkResult VKAPI_CALL bridge_allocate(
    VkDevice dev, const VkMemoryAllocateInfo *info,
    const VkAllocationCallbacks *alloc, VkDeviceMemory *out)
{
    PFN_vkAllocateMemory fn = (PFN_vkAllocateMemory)r56_cached_proc(dev,"vkAllocateMemory");
    if (!fn) return VK_ERROR_INITIALIZATION_FAILED;
    const VkMemoryPropertyFlags required=VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT;
    bool track=false, ahb=false, first=false, placed_enabled=false, unmap_reserve_enabled=false;
    VkPhysicalDevice pd=VK_NULL_HANDLE;
    pthread_mutex_lock(&memory_lock);
    struct tracked_device *d=devices;
    while(d&&d->device!=dev)d=d->next;
    if(d){first=(d->allocation_calls++==0);pd=d->physical;placed_enabled=d->placed_enabled;unmap_reserve_enabled=d->unmap_reserve_enabled;}
    if(d&&info->memoryTypeIndex<d->memory.memoryTypeCount&&
       (d->memory.memoryTypes[info->memoryTypeIndex].propertyFlags&required)==required){
        track=true;ahb=d->ahb_enabled&&d->map2_enabled&&
            (d->memory.memoryTypes[info->memoryTypeIndex].propertyFlags&VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    }
    pthread_mutex_unlock(&memory_lock);
    struct tracked_memory *m=track?calloc(1,sizeof(*m)):NULL;
    if(track&&placed_enabled&&!m){memset(&pending_guest,0,sizeof(pending_guest));return VK_ERROR_OUT_OF_HOST_MEMORY;}
    int fd=-1;
    VkResult r=VK_SUCCESS;
    bool candidate=pending_guest.dev==dev&&pending_guest.buffer&&pending_guest.has_req&&
        pending_guest.req.size==info->allocationSize&&info->memoryTypeIndex<32&&
        (pending_guest.req.memoryTypeBits&(1u<<info->memoryTypeIndex));
    VkBuffer buffer=pending_guest.buffer;
    memset(&pending_guest,0,sizeof(pending_guest));
    const VkBaseInStructure *p=(const VkBaseInStructure *)info->pNext;
    bool flags_ok=!p||(p->sType==VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO&&!p->pNext&&
        ((const VkMemoryAllocateFlagsInfo *)p)->flags==VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT);
    bool exported=m&&ahb&&candidate&&flags_ok;
    if(exported){
        VkMemoryDedicatedAllocateInfo ded={.sType=VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO,.pNext=info->pNext,.buffer=buffer};
        VkExportMemoryAllocateInfo ex={.sType=VK_STRUCTURE_TYPE_EXPORT_MEMORY_ALLOCATE_INFO,.pNext=&ded,.handleTypes=VK_EXTERNAL_MEMORY_HANDLE_TYPE_ANDROID_HARDWARE_BUFFER_BIT_ANDROID};
        VkMemoryAllocateInfo ai=*info;ai.pNext=&ex;
        atomic_store(&export_stage,3);r=fn(dev,&ai,alloc,out);atomic_store(&export_result,r);
        if(r==VK_SUCCESS){atomic_store(&export_stage,4);atomic_fetch_add(&export_count,1);}
    }else {
        /* Whole-allocation maps are also valid before a resource is bound.
         * NXNative's runtime first allocation is unbound, unlike readiness.
         * Try a genuine non-dedicated BLOB export, never a dummy shadow map.
         * Limit the experiment to the first plain 64 KiB allocation. */
        pthread_once(&android_once,init_android);
        if(m&&ahb&&nx_process&&first&&!buffer&&!p&&info->allocationSize==65536&&ahb_handle&&ahb_release&&ahb_describe){
            PFN_vkGetPhysicalDeviceExternalBufferProperties ext=atomic_load(&native_extbuf);
            VkPhysicalDeviceExternalBufferInfo ei={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_BUFFER_INFO,.usage=guest_usage,.handleType=VK_EXTERNAL_MEMORY_HANDLE_TYPE_ANDROID_HARDWARE_BUFFER_BIT_ANDROID};
            VkExternalBufferProperties ep={.sType=VK_STRUCTURE_TYPE_EXTERNAL_BUFFER_PROPERTIES};
            if(ext)ext(pd,&ei,&ep);
            VkExternalMemoryFeatureFlags caps=ep.externalMemoryProperties.externalMemoryFeatures;
            atomic_store(&standalone_caps,caps);
            atomic_store(&standalone_stage,1);
            if((caps&VK_EXTERNAL_MEMORY_FEATURE_EXPORTABLE_BIT)&&!(caps&VK_EXTERNAL_MEMORY_FEATURE_DEDICATED_ONLY_BIT)){
                VkExportMemoryAllocateInfo ex={.sType=VK_STRUCTURE_TYPE_EXPORT_MEMORY_ALLOCATE_INFO,.handleTypes=VK_EXTERNAL_MEMORY_HANDLE_TYPE_ANDROID_HARDWARE_BUFFER_BIT_ANDROID};
                VkMemoryAllocateInfo ai=*info;ai.pNext=&ex;
                atomic_store(&standalone_stage,2);
                r=fn(dev,&ai,alloc,out);atomic_store(&standalone_result,r);
                if(r==VK_SUCCESS){exported=true;atomic_store(&standalone_stage,3);atomic_fetch_add(&export_count,1);}
            }
        }
        if(!exported)r=fn(dev,info,alloc,out);
    }
    if(r!=VK_SUCCESS){free(m);return r;}
    if(m){
        m->device=dev;m->memory=*out;m->size=info->allocationSize;m->alias_fd=fd;
        m->placed_enabled=placed_enabled;m->unmap_reserve_enabled=unmap_reserve_enabled;
        m->ahb_export=exported;
        pthread_mutex_lock(&memory_lock);
        unsigned bucket=memory_bucket(dev,*out);
        m->next=memories[bucket];memories[bucket]=m;
        pthread_mutex_unlock(&memory_lock);
    }
    return r;
}
static VKAPI_ATTR void VKAPI_CALL bridge_free(
    VkDevice dev, VkDeviceMemory mem, const VkAllocationCallbacks *alloc)
{
    PFN_vkFreeMemory fn = (PFN_vkFreeMemory)r56_cached_proc(dev,"vkFreeMemory");
    pthread_mutex_lock(&memory_lock);
    struct tracked_memory **p = &memories[memory_bucket(dev,mem)];
    while (*p && ((*p)->device != dev || (*p)->memory != mem)) p = &(*p)->next;
    struct tracked_memory *m = *p;
    if (m) *p = m->next;
    pthread_mutex_unlock(&memory_lock);
    if (m) {
        if (m->alias) munmap(m->alias, m->alias_size);
        if (m->alias_fd >= 0) close(m->alias_fd);
        free(m);
    }
    if (fn) fn(dev, mem, alloc);
}

/* Independent external-buffer probe. Do not change the application's
 * allocation or advertise placed maps until shared memory is verified. */
static void probe_ahb(VkDevice dev)
{
    int expected = 0;
    if (!atomic_compare_exchange_strong(&ahb_stage, &expected, 1)) return;
    pthread_mutex_lock(&memory_lock);
    struct tracked_device *d = devices;
    while (d && d->device != dev) d = d->next;
    bool enabled = d && d->ahb_enabled;
    bool gpu_test=d&&d->gpu_probe_allowed&&d->bc_enabled&&d->allocation_calls==0;
    uint32_t family=d?d->probe_family:0;
    VkPhysicalDevice pd = d ? d->physical : VK_NULL_HANDLE;
    VkPhysicalDeviceMemoryProperties mp = {0};
    if (d) mp = d->memory;
    pthread_mutex_unlock(&memory_lock);
    if (!enabled) { atomic_store(&ahb_stage, 2); return; }
    PFN_vkGetPhysicalDeviceExternalBufferProperties ext = atomic_load(&native_extbuf);
    PFN_vkCreateBuffer cb = (PFN_vkCreateBuffer)r56_cached_proc(dev,"vkCreateBuffer");
    PFN_vkDestroyBuffer db = (PFN_vkDestroyBuffer)r56_cached_proc(dev,"vkDestroyBuffer");
    PFN_vkGetBufferMemoryRequirements req = (PFN_vkGetBufferMemoryRequirements)r56_cached_proc(dev,"vkGetBufferMemoryRequirements");
    PFN_vkAllocateMemory al = (PFN_vkAllocateMemory)r56_cached_proc(dev,"vkAllocateMemory");
    PFN_vkFreeMemory fr = (PFN_vkFreeMemory)r56_cached_proc(dev,"vkFreeMemory");
    PFN_vkBindBufferMemory bind = (PFN_vkBindBufferMemory)vendor_device_proc(dev, "vkBindBufferMemory");
    PFN_vkMapMemory map = (PFN_vkMapMemory)r56_cached_proc(dev,"vkMapMemory");
    PFN_vkUnmapMemory unmap = (PFN_vkUnmapMemory)r56_cached_proc(dev,"vkUnmapMemory");
    PFN_vkGetMemoryAndroidHardwareBufferANDROID get = (PFN_vkGetMemoryAndroidHardwareBufferANDROID)r56_cached_proc(dev,"vkGetMemoryAndroidHardwareBufferANDROID");
    void *android = dlopen("libandroid.so", RTLD_NOW | RTLD_LOCAL);
    void *nativewindow = dlopen("libnativewindow.so", RTLD_NOW | RTLD_LOCAL);
    typedef const native_handle_t *(*get_handle_t)(const AHardwareBuffer *);
    typedef void (*release_t)(AHardwareBuffer *);
    get_handle_t handle = android ? (get_handle_t)dlsym(android, "AHardwareBuffer_getNativeHandle") : NULL;
    if (!handle && nativewindow) handle = (get_handle_t)dlsym(nativewindow, "AHardwareBuffer_getNativeHandle");
    release_t release = android ? (release_t)dlsym(android, "AHardwareBuffer_release") : NULL;
    if (!release && nativewindow) release = (release_t)dlsym(nativewindow, "AHardwareBuffer_release");
    if (!ext || !cb || !db || !req || !al || !fr || !bind || !map || !unmap || !get || !handle || !release) {
        atomic_store(&ahb_stage, 3); goto close_libs;
    }
    const VkBufferUsageFlags usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT |
        VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT |
        VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT |
        VK_BUFFER_USAGE_UNIFORM_TEXEL_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_TEXEL_BUFFER_BIT |
        VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
    const VkExternalMemoryHandleTypeFlagBits ht = VK_EXTERNAL_MEMORY_HANDLE_TYPE_ANDROID_HARDWARE_BUFFER_BIT_ANDROID;
    VkPhysicalDeviceExternalBufferInfo ei = { .sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_BUFFER_INFO, .usage=usage, .handleType=ht };
    VkExternalBufferProperties ep = { .sType=VK_STRUCTURE_TYPE_EXTERNAL_BUFFER_PROPERTIES };
    ext(pd, &ei, &ep);
    if (!(ep.externalMemoryProperties.externalMemoryFeatures & VK_EXTERNAL_MEMORY_FEATURE_EXPORTABLE_BIT)) {
        atomic_store(&ahb_stage, 4); goto close_libs;
    }
    VkBuffer buf = VK_NULL_HANDLE;
    VkDeviceMemory mem = VK_NULL_HANDLE;
    AHardwareBuffer *ahb = NULL;
    void *original = NULL, *alias = MAP_FAILED;
    VkResult r = VK_SUCCESS;
    VkMemoryRequirements mr = {0};
    VkExternalMemoryBufferCreateInfo eb = { .sType=VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_BUFFER_CREATE_INFO, .handleTypes=ht };
    VkBufferCreateInfo bi = { .sType=VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .pNext=&eb, .size=65536, .usage=usage, .sharingMode=VK_SHARING_MODE_EXCLUSIVE };
    atomic_store(&ahb_stage, 5);
    if ((r=cb(dev,&bi,NULL,&buf)) != VK_SUCCESS) goto done;
    req(dev,buf,&mr);
    uint32_t type=UINT32_MAX;
    const VkMemoryPropertyFlags need=VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    for (uint32_t i=0;i<mp.memoryTypeCount;i++)
        if ((mr.memoryTypeBits & (1u<<i)) && (mp.memoryTypes[i].propertyFlags & need)==need) {type=i;break;}
    atomic_store(&ahb_stage, 6);
    if (type==UINT32_MAX || mr.size<65536 || mr.size>16*1024*1024) goto done;
    VkMemoryAllocateFlagsInfo flags={.sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO,.flags=VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT};
    VkMemoryDedicatedAllocateInfo ded={.sType=VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO,.pNext=&flags,.buffer=buf};
    VkExportMemoryAllocateInfo ex={.sType=VK_STRUCTURE_TYPE_EXPORT_MEMORY_ALLOCATE_INFO,.pNext=&ded,.handleTypes=ht};
    VkMemoryAllocateInfo ai={.sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,.pNext=&ex,.allocationSize=mr.size,.memoryTypeIndex=type};
    atomic_store(&ahb_stage, 7);
    if ((r=al(dev,&ai,NULL,&mem))!=VK_SUCCESS) goto done;
    atomic_store(&ahb_stage, 8);
    if ((r=bind(dev,buf,mem,0))!=VK_SUCCESS) goto done;
    VkMemoryGetAndroidHardwareBufferInfoANDROID gi={.sType=VK_STRUCTURE_TYPE_MEMORY_GET_ANDROID_HARDWARE_BUFFER_INFO_ANDROID,.memory=mem};
    atomic_store(&ahb_stage, 9);
    if ((r=get(dev,&gi,&ahb))!=VK_SUCCESS || !ahb) goto done;
    atomic_store(&ahb_stage, 10);
    atomic_store(&ahb_stage,11);
    if ((r=map(dev,mem,0,VK_WHOLE_SIZE,0,&original))!=VK_SUCCESS || !original) goto done;
    atomic_store(&ahb_stage,12);
    int shared_fd=verified_ahb_fd(ahb,original,(size_t)mr.size);
    if(shared_fd<0){r=VK_ERROR_INVALID_EXTERNAL_HANDLE;goto done;}
    alias=mmap(NULL,(size_t)mr.size,PROT_READ|PROT_WRITE,MAP_SHARED,shared_fd,0);
    close(shared_fd);
    if (alias==MAP_FAILED) {r=VK_ERROR_MEMORY_MAP_FAILED;goto done;}
    volatile uint32_t *a=alias,*b=original;
    size_t last=(size_t)mr.size/4-1;
    b[0]=0x5eed1234;b[last]=0xc0ffee00;
    atomic_store(&ahb_stage, 13);
    if (a[0]!=0x5eed1234 || a[last]!=0xc0ffee00) goto done;
    a[0]=0xc0ffee00;a[last]=0x5eed1234;
    if (b[0]!=0xc0ffee00 || b[last]!=0x5eed1234) goto done;
    atomic_store(&ahb_stage, 14);
    if(gpu_test)gpu_alias_test(dev,family,buf,a,b,&mp);
done:
    atomic_store(&ahb_result,r);
    if (alias!=MAP_FAILED) munmap(alias,(size_t)mr.size);
    if (original) unmap(dev,mem);
    if (ahb) release(ahb);
    if (buf) db(dev,buf,NULL);
    if (mem) fr(dev,mem,NULL);
close_libs:
    if (nativewindow) dlclose(nativewindow);
    if (android) dlclose(android);
    LOGI("R89-64B AHB probe stage=%d result=%d",atomic_load(&ahb_stage),atomic_load(&ahb_result));
}

/* Independent DMA-BUF export and DMA-HEAP import probes, using real
 * Vulkan external buffers. No memory type substitution or extension spoofing.
 * Each path verifies both CPU mappings refer to the same allocation. */
static void probe_dma(VkDevice dev, bool import_heap)
{
    atomic_int *stage=import_heap?&heap_stage:&dma_stage;
    atomic_int *result=import_heap?&heap_result:&dma_result;
    int expected=0;
    if (!atomic_compare_exchange_strong(stage,&expected,1)) return;
    pthread_mutex_lock(&memory_lock);
    struct tracked_device *d=devices;
    while (d && d->device!=dev) d=d->next;
    bool enabled=d && d->dma_enabled;
    VkPhysicalDevice pd=d?d->physical:VK_NULL_HANDLE;
    VkPhysicalDeviceMemoryProperties mp={0};
    if(d) mp=d->memory;
    pthread_mutex_unlock(&memory_lock);
    if(!enabled){atomic_store(stage,2);return;}
    PFN_vkGetPhysicalDeviceExternalBufferProperties ext=atomic_load(&native_extbuf);
    PFN_vkCreateBuffer cb=(PFN_vkCreateBuffer)r56_cached_proc(dev,"vkCreateBuffer");
    PFN_vkDestroyBuffer db=(PFN_vkDestroyBuffer)r56_cached_proc(dev,"vkDestroyBuffer");
    PFN_vkGetBufferMemoryRequirements req=(PFN_vkGetBufferMemoryRequirements)r56_cached_proc(dev,"vkGetBufferMemoryRequirements");
    PFN_vkAllocateMemory al=(PFN_vkAllocateMemory)r56_cached_proc(dev,"vkAllocateMemory");
    PFN_vkFreeMemory fr=(PFN_vkFreeMemory)r56_cached_proc(dev,"vkFreeMemory");
    PFN_vkBindBufferMemory bind=(PFN_vkBindBufferMemory)vendor_device_proc(dev,"vkBindBufferMemory");
    PFN_vkMapMemory map=(PFN_vkMapMemory)r56_cached_proc(dev,"vkMapMemory");
    PFN_vkUnmapMemory unmap=(PFN_vkUnmapMemory)r56_cached_proc(dev,"vkUnmapMemory");
    PFN_vkGetMemoryFdKHR get=(PFN_vkGetMemoryFdKHR)vendor_device_proc(dev,"vkGetMemoryFdKHR");
    PFN_vkGetMemoryFdPropertiesKHR fdprops=(PFN_vkGetMemoryFdPropertiesKHR)vendor_device_proc(dev,"vkGetMemoryFdPropertiesKHR");
    if(!ext||!cb||!db||!req||!al||!fr||!bind||!map||!unmap||
       (import_heap?!fdprops:!get)){atomic_store(stage,3);return;}
    const VkBufferUsageFlags usage=VK_BUFFER_USAGE_TRANSFER_SRC_BIT|VK_BUFFER_USAGE_TRANSFER_DST_BIT|
       VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT|VK_BUFFER_USAGE_STORAGE_BUFFER_BIT|VK_BUFFER_USAGE_INDEX_BUFFER_BIT|
       VK_BUFFER_USAGE_VERTEX_BUFFER_BIT|VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT|
       VK_BUFFER_USAGE_UNIFORM_TEXEL_BUFFER_BIT|VK_BUFFER_USAGE_STORAGE_TEXEL_BUFFER_BIT|
       VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
    const VkExternalMemoryHandleTypeFlagBits ht=VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT;
    VkPhysicalDeviceExternalBufferInfo ei={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_BUFFER_INFO,.usage=usage,.handleType=ht};
    VkExternalBufferProperties ep={.sType=VK_STRUCTURE_TYPE_EXTERNAL_BUFFER_PROPERTIES};
    ext(pd,&ei,&ep);
    VkExternalMemoryFeatureFlags caps=ep.externalMemoryProperties.externalMemoryFeatures;
    if(!(caps&(import_heap?VK_EXTERNAL_MEMORY_FEATURE_IMPORTABLE_BIT:VK_EXTERNAL_MEMORY_FEATURE_EXPORTABLE_BIT))){
        atomic_store(stage,4);return;
    }
    VkBuffer buf=VK_NULL_HANDLE;
    VkDeviceMemory mem=VK_NULL_HANDLE;
    VkMemoryRequirements mr={0};
    int fd=-1, import_fd=-1;
    void *original=NULL,*alias=MAP_FAILED;
    VkResult r=VK_SUCCESS;
    VkExternalMemoryBufferCreateInfo eb={.sType=VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_BUFFER_CREATE_INFO,.handleTypes=ht};
    VkBufferCreateInfo bi={.sType=VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,.pNext=&eb,.size=65536,.usage=usage,.sharingMode=VK_SHARING_MODE_EXCLUSIVE};
    atomic_store(stage,5);
    if((r=cb(dev,&bi,NULL,&buf))!=VK_SUCCESS)goto done;
    req(dev,buf,&mr);
    if(mr.size<65536||mr.size>16*1024*1024){r=VK_ERROR_FEATURE_NOT_PRESENT;goto done;}
    uint32_t bits=mr.memoryTypeBits;
    if(import_heap){
        atomic_store(&heap_buffer_bits,bits);
        atomic_store(stage,6);
        const char *paths[]={"/dev/dma_heap/system","/dev/dma_heap/system-uncached"};
        for(size_t i=0;i<sizeof(paths)/sizeof(paths[0]);i++){
            int h=open(paths[i],O_RDONLY|O_CLOEXEC);
            if(h<0)continue;
            struct dma_heap_allocation_data ad={.len=mr.size,.fd_flags=O_RDWR|O_CLOEXEC};
            int e=ioctl(h,DMA_HEAP_IOCTL_ALLOC,&ad);
            close(h);
            if(!e){fd=(int)ad.fd;break;}
        }
        if(fd<0){r=VK_ERROR_INVALID_EXTERNAL_HANDLE;goto done;}
        atomic_store(stage,7);
        VkMemoryFdPropertiesKHR fp={.sType=VK_STRUCTURE_TYPE_MEMORY_FD_PROPERTIES_KHR};
        if((r=fdprops(dev,ht,fd,&fp))!=VK_SUCCESS)goto done;
        atomic_store(&heap_bits,fp.memoryTypeBits);
        bits&=fp.memoryTypeBits;
        import_fd=fcntl(fd,F_DUPFD_CLOEXEC,0);
        if(import_fd<0){r=VK_ERROR_INVALID_EXTERNAL_HANDLE;goto done;}
    }
    atomic_store(stage,8);
    uint32_t type=UINT32_MAX;
    const VkMemoryPropertyFlags need=VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    for(uint32_t i=0;i<mp.memoryTypeCount;i++)
        if((bits&(1u<<i))&&(mp.memoryTypes[i].propertyFlags&need)==need){type=i;break;}
    if(type==UINT32_MAX){r=VK_ERROR_FEATURE_NOT_PRESENT;goto done;}
    VkMemoryAllocateFlagsInfo flags={.sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO,.flags=VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT};
    VkMemoryDedicatedAllocateInfo ded={.sType=VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO,.pNext=&flags,.buffer=buf};
    const void *chain=(caps&VK_EXTERNAL_MEMORY_FEATURE_DEDICATED_ONLY_BIT)?(const void*)&ded:(const void*)&flags;
    VkExportMemoryAllocateInfo ex={.sType=VK_STRUCTURE_TYPE_EXPORT_MEMORY_ALLOCATE_INFO,.pNext=chain,.handleTypes=ht};
    VkImportMemoryFdInfoKHR im={.sType=VK_STRUCTURE_TYPE_IMPORT_MEMORY_FD_INFO_KHR,.pNext=chain,.handleType=ht,.fd=import_fd};
    VkMemoryAllocateInfo ai={.sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,.pNext=import_heap?(const void*)&im:(const void*)&ex,.allocationSize=mr.size,.memoryTypeIndex=type};
    atomic_store(stage,9);
    if((r=al(dev,&ai,NULL,&mem))!=VK_SUCCESS)goto done;
    if(import_heap)import_fd=-1; /* Vulkan consumes it on success. */
    atomic_store(stage,10);
    if((r=bind(dev,buf,mem,0))!=VK_SUCCESS)goto done;
    if(!import_heap){
        atomic_store(stage,11);
        VkMemoryGetFdInfoKHR gi={.sType=VK_STRUCTURE_TYPE_MEMORY_GET_FD_INFO_KHR,.memory=mem,.handleType=ht};
        if((r=get(dev,&gi,&fd))!=VK_SUCCESS)goto done;
    }
    atomic_store(stage,12);
    if(fd<0||lseek(fd,0,SEEK_END)<(off_t)mr.size){r=VK_ERROR_INVALID_EXTERNAL_HANDLE;goto done;}
    atomic_store(stage,13);
    if((r=map(dev,mem,0,VK_WHOLE_SIZE,0,&original))!=VK_SUCCESS||!original)goto done;
    atomic_store(stage,14);
    alias=mmap(NULL,(size_t)mr.size,PROT_READ|PROT_WRITE,MAP_SHARED,fd,0);
    if(alias==MAP_FAILED){r=VK_ERROR_MEMORY_MAP_FAILED;goto done;}
    volatile uint32_t *a=alias,*b=original;
    size_t last=(size_t)mr.size/4-1;
    atomic_store(stage,15);
    b[0]=0x5eed1234;b[last]=0xc0ffee00;
    if(a[0]!=0x5eed1234||a[last]!=0xc0ffee00){r=VK_ERROR_MEMORY_MAP_FAILED;goto done;}
    a[0]=0xc0ffee00;a[last]=0x5eed1234;
    if(b[0]!=0xc0ffee00||b[last]!=0x5eed1234){r=VK_ERROR_MEMORY_MAP_FAILED;goto done;}
    atomic_store(stage,16);
done:
    atomic_store(result,r);
    if(alias!=MAP_FAILED)munmap(alias,(size_t)mr.size);
    if(original)unmap(dev,mem);
    if(buf)db(dev,buf,NULL);
    if(mem)fr(dev,mem,NULL);
    if(import_fd>=0)close(import_fd);
    if(fd>=0)close(fd);
    LOGI("R89-64B %s stage=%d result=%d",import_heap?"DMA-HEAP":"DMA-BUF",atomic_load(stage),r);
}

static VKAPI_ATTR VkResult VKAPI_CALL bridge_map2(
    VkDevice dev, const VkMemoryMapInfoKHR *info, void **out)
{
    if (!nx_compat_mode() || !(info->flags & VK_MEMORY_MAP_PLACED_BIT_EXT)) {
        PFN_vkMapMemory2KHR normal = (PFN_vkMapMemory2KHR)r56_cached_proc(dev,"vkMapMemory2KHR");
        if (!normal) normal = (PFN_vkMapMemory2KHR)r56_cached_proc(dev,"vkMapMemory2");
        return normal ? normal(dev, info, out) : VK_ERROR_EXTENSION_NOT_PRESENT;
    }
    atomic_store(&placed_stage, 1);
    atomic_store(&placed_errno, 0);
    probe_dma(dev,false);
    probe_dma(dev,true);
    probe_ahb(dev);
    if (!out) return VK_ERROR_MEMORY_MAP_FAILED;
    *out = NULL;
    struct tracked_memory *m = lookup_memory(dev, info->memory);
    if (!m) LOGE("R89-64B placed MapMemory2: untracked allocation");
    if (!m || !m->placed_enabled) return VK_ERROR_FEATURE_NOT_PRESENT;
    atomic_store(&placed_stage, m ? 3 : 2);
    if (!m || m->alias || info->flags != VK_MEMORY_MAP_PLACED_BIT_EXT ||
        info->offset != 0 || (info->size != VK_WHOLE_SIZE && info->size != m->size) ||
        !m->size || m->size > SIZE_MAX) return VK_ERROR_MEMORY_MAP_FAILED;
    const VkBaseInStructure *next = (const VkBaseInStructure *)info->pNext;
    const VkMemoryMapPlacedInfoEXT *placed = NULL;
    for (; next; next = next->pNext)
        if (next->sType == VK_STRUCTURE_TYPE_MEMORY_MAP_PLACED_INFO_EXT)
            placed = (const VkMemoryMapPlacedInfoEXT *)next;
    atomic_store(&placed_stage, 4);
    long page = sysconf(_SC_PAGESIZE);
    if (!placed || !placed->pPlacedAddress || page <= 0 ||
        (uintptr_t)placed->pPlacedAddress % (size_t)page ||
        m->size % (size_t)page) return VK_ERROR_MEMORY_MAP_FAILED;
    PFN_vkMapMemory map = (PFN_vkMapMemory)r56_cached_proc(dev,"vkMapMemory");
    PFN_vkUnmapMemory unmap = (PFN_vkUnmapMemory)r56_cached_proc(dev,"vkUnmapMemory");
    if (!map || !unmap) return VK_ERROR_MEMORY_MAP_FAILED;
    void *native = NULL;
    atomic_store(&placed_stage, 5);
    VkResult r = map(dev, info->memory, 0, VK_WHOLE_SIZE, 0, &native);
    if (r != VK_SUCCESS) return r;
    size_t len = (size_t)m->size;
    if(m->ahb_export&&m->alias_fd<0&&native){
        PFN_vkGetMemoryAndroidHardwareBufferANDROID get=(PFN_vkGetMemoryAndroidHardwareBufferANDROID)r56_cached_proc(dev,"vkGetMemoryAndroidHardwareBufferANDROID");
        VkMemoryGetAndroidHardwareBufferInfoANDROID gi={.sType=VK_STRUCTURE_TYPE_MEMORY_GET_ANDROID_HARDWARE_BUFFER_INFO_ANDROID,.memory=info->memory};
        AHardwareBuffer *ahb=NULL;
        atomic_store(&export_stage,5);
        VkResult er=get?get(dev,&gi,&ahb):VK_ERROR_EXTENSION_NOT_PRESENT;
        atomic_store(&export_result,er);
        if(er==VK_SUCCESS&&ahb){
            atomic_store(&export_stage,6);
            m->alias_fd=verified_ahb_fd(ahb,native,len);
            ahb_release(ahb);
            if(m->alias_fd>=0){atomic_store(&export_stage,7);atomic_store(&export_result,0);}
            else atomic_store(&export_result,VK_ERROR_INVALID_EXTERNAL_HANDLE);
        }
        if(m->alias_fd<0){unmap(dev,info->memory);return VK_ERROR_MEMORY_MAP_FAILED;}
    }
    uintptr_t src = (uintptr_t)native, dst = (uintptr_t)placed->pPlacedAddress;
    atomic_store(&placed_stage, 6);
    if (!native || src % (size_t)page || src > UINTPTR_MAX - len ||
        dst > UINTPTR_MAX - len || (src < dst + len && dst < src + len)) {
        unmap(dev, info->memory);
        return VK_ERROR_MEMORY_MAP_FAILED;
    }
    /* An application can replace a reservation after unmap. Always obtain
     * fresh target VMA proof, and check the source unless using our AHB fd.
     * A matching cached address is telemetry only, not authorization. */
    struct timespec v0={0},v1={0};
    clock_gettime(CLOCK_MONOTONIC,&v0);
    bool same_reserved=mc7_map_reservation_matches(&m->reserved_target,dst,len);
    if(m->reserved_target.valid&&!same_reserved){
        mc7_map_reservation_clear(&m->reserved_target);
        atomic_fetch_add(&mc7_target_reserve_invalidations,1);
    }
    bool fast=mc7_fast_vma(src,dst,len,m->alias_fd>=0);
    if(fast)atomic_fetch_add(&mc7_fast_hits,1);else atomic_fetch_add(&mc7_fast_fallbacks,1);
    atomic_fetch_add(&mc7_target_reserve_misses,1);
    bool source_ok=fast||m->alias_fd>=0,target_ok=fast;
    if(!fast)
        r49_maps_validate(src,dst,len,m->alias_fd>=0,&source_ok,&target_ok);
    clock_gettime(CLOCK_MONOTONIC,&v1);
    uint64_t elapsed=(uint64_t)(v1.tv_sec-v0.tv_sec)*1000000000ull+
        (int64_t)v1.tv_nsec-(int64_t)v0.tv_nsec;
    atomic_fetch_add(&validation_ns,elapsed);
    atomic_store(&placed_stage,!source_ok?7:!target_ok?8:9);
    if(!source_ok||!target_ok){
        LOGE("R89-64B VMA validation failed: source=%d target=%d",source_ok,target_ok);
        unmap(dev,info->memory);
        return VK_ERROR_MEMORY_MAP_FAILED;
    }
    /* old_size=0 duplicates a shareable VMA; it must not move the source. */
    /* The reservation is consumed by this fixed alias attempt. If the
     * syscall fails, the next attempt must perform a fresh VMA validation. */
    if(m->reserved_target.valid)atomic_fetch_add(&mc7_target_reserve_invalidations,1);
    mc7_map_reservation_clear(&m->reserved_target);
    void *alias=m->alias_fd>=0?
        mmap(placed->pPlacedAddress,len,PROT_READ|PROT_WRITE,MAP_SHARED|MAP_FIXED,m->alias_fd,0):
        mremap(native,0,len,MREMAP_MAYMOVE|MREMAP_FIXED,placed->pPlacedAddress);
    if (alias == MAP_FAILED) {
        int err = errno;
        atomic_store(&placed_errno,err);
        unmap(dev, info->memory);
        LOGE("R89-64B placed alias rejected by kernel: errno=%d size=%zu", err, len);
        return VK_ERROR_MEMORY_MAP_FAILED;
    }
    if (alias != placed->pPlacedAddress) {
        munmap(alias, len);
        unmap(dev, info->memory);
        return VK_ERROR_MEMORY_MAP_FAILED;
    }
    atomic_store(&placed_stage, 10);
    m->alias = alias;
    m->alias_size = len;
    *out = alias;
    uint64_t count=atomic_fetch_add(&placed_success_count,1)+1;
    if(count<=4||count%128==0){
        LOGI("R89-64B placed maps=%llu validation cumulative=%llu ms; last size=%zu",
            (unsigned long long)count,(unsigned long long)(atomic_load(&validation_ns)/1000000),len);
        LOGI("R88 fresh VMA fallback scans=%llu reads=%llu bytes=%llu",
            (unsigned long long)atomic_load_explicit(&r88_maps_scans,memory_order_relaxed),
            (unsigned long long)atomic_load_explicit(&r88_maps_reads,memory_order_relaxed),
            (unsigned long long)atomic_load_explicit(&r88_maps_bytes,memory_order_relaxed));
        LOGI("R89-64B VMA fast hits=%llu fallback=%llu unsupported=%d target-reserve installs=%llu hits=%llu misses=%llu invalidations=%llu",
            (unsigned long long)atomic_load(&mc7_fast_hits),
            (unsigned long long)atomic_load(&mc7_fast_fallbacks),
            atomic_load(&mc7_vma_unavailable),
            (unsigned long long)atomic_load(&mc7_target_reserve_installs),
            (unsigned long long)atomic_load(&mc7_target_reserve_hits),
            (unsigned long long)atomic_load(&mc7_target_reserve_misses),
            (unsigned long long)atomic_load(&mc7_target_reserve_invalidations));
    }
    return VK_SUCCESS;
}
static VKAPI_ATTR VkResult VKAPI_CALL bridge_unmap2(
    VkDevice dev, const VkMemoryUnmapInfoKHR *info)
{
    if(!nx_compat_mode()){
        PFN_vkUnmapMemory2KHR native=(PFN_vkUnmapMemory2KHR)r56_cached_proc(dev,"vkUnmapMemory2KHR");
        if(!native)native=(PFN_vkUnmapMemory2KHR)r56_cached_proc(dev,"vkUnmapMemory2");
        return native?native(dev,info):VK_ERROR_EXTENSION_NOT_PRESENT;
    }
    struct tracked_memory *m = lookup_memory(dev, info->memory);
    if (m && m->alias) {
        if ((info->flags & VK_MEMORY_UNMAP_RESERVE_BIT_EXT) && !m->unmap_reserve_enabled)
            return VK_ERROR_FEATURE_NOT_PRESENT;
        if (info->flags & ~VK_MEMORY_UNMAP_RESERVE_BIT_EXT)
            return VK_ERROR_MEMORY_MAP_FAILED;
        PFN_vkUnmapMemory fn = (PFN_vkUnmapMemory)r56_cached_proc(dev,"vkUnmapMemory");
        if (!fn) return VK_ERROR_MEMORY_MAP_FAILED;
        struct timespec t0={0},t1={0},t2={0};
        clock_gettime(CLOCK_MONOTONIC,&t0);
        size_t released=m->alias_size;
        if (info->flags & VK_MEMORY_UNMAP_RESERVE_BIT_EXT) {
            void *reserved=mmap(m->alias, m->alias_size, PROT_NONE,
                     MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0);
            if(reserved==MAP_FAILED||reserved!=m->alias){
                if(reserved!=MAP_FAILED)munmap(reserved,m->alias_size);
                return VK_ERROR_MEMORY_MAP_FAILED;
            }
            mc7_map_reservation_set(&m->reserved_target,(uintptr_t)reserved,released);
            atomic_fetch_add(&mc7_target_reserve_installs,1);
        } else {
            if (munmap(m->alias, m->alias_size)) return VK_ERROR_MEMORY_MAP_FAILED;
            if(m->reserved_target.valid)atomic_fetch_add(&mc7_target_reserve_invalidations,1);
            mc7_map_reservation_clear(&m->reserved_target);
        }
        clock_gettime(CLOCK_MONOTONIC,&t1);
        m->alias = NULL; m->alias_size = 0;
        fn(dev, info->memory);
        clock_gettime(CLOCK_MONOTONIC,&t2);
        int64_t alias_us=(t1.tv_sec-t0.tv_sec)*1000000ll+(t1.tv_nsec-t0.tv_nsec)/1000;
        int64_t native_us=(t2.tv_sec-t1.tv_sec)*1000000ll+(t2.tv_nsec-t1.tv_nsec)/1000;
        static atomic_uint r56_slow_unmaps;
        if(alias_us+native_us>=5000&&atomic_fetch_add(&r56_slow_unmaps,1)<32)
            LOGI("R89-64B slow unmap size=%zu reserve=%d alias_us=%lld native_us=%lld",released,
                !!(info->flags&VK_MEMORY_UNMAP_RESERVE_BIT_EXT),(long long)alias_us,(long long)native_us);
        return VK_SUCCESS;
    }
    if (m && (info->flags & VK_MEMORY_UNMAP_RESERVE_BIT_EXT))
        return VK_ERROR_FEATURE_NOT_PRESENT;
    PFN_vkUnmapMemory2KHR fn = (PFN_vkUnmapMemory2KHR)r56_cached_proc(dev,"vkUnmapMemory2KHR");
    if (!fn) fn = (PFN_vkUnmapMemory2KHR)r56_cached_proc(dev,"vkUnmapMemory2");
    return fn ? fn(dev, info) : VK_ERROR_EXTENSION_NOT_PRESENT;
}
static VKAPI_ATTR void VKAPI_CALL bridge_unmap(VkDevice dev, VkDeviceMemory mem)
{
    struct tracked_memory *m = lookup_memory(dev, mem);
    if (m && m->alias) {
        VkMemoryUnmapInfoKHR info = { .sType = VK_STRUCTURE_TYPE_MEMORY_UNMAP_INFO_KHR, .memory = mem };
        (void)bridge_unmap2(dev, &info);
        return;
    }
    PFN_vkUnmapMemory fn = (PFN_vkUnmapMemory)r56_cached_proc(dev,"vkUnmapMemory");
    if (fn) fn(dev, mem);
}
static bool r32_etc_device(VkDevice dev,VkPhysicalDevice *pd){
    bool ok=false;pthread_mutex_lock(&memory_lock);
    for(struct tracked_device *d=devices;d;d=d->next)if(d->device==dev){
        ok=d->etc_enabled&&atomic_load(&r32_etc_passed_device)==dev;if(pd)*pd=d->physical;break;}
    pthread_mutex_unlock(&memory_lock);return ok;
}
#include "mc7_desc_batch.h"
#include "mc7_decode_cache.h"
#include "mc7_image_memo.h"
#include "mc7_bc_upload.h"
#include "mc7_etc_copy_guard.h"
#include "mc7_etc_probe.h"
#include "mc7_storage4_driver_probe.h"
#include "mc7_shader_cache.h"
static pthread_once_t r64_cache_once=PTHREAD_ONCE_INIT;
static int r64_shader_dir=-1;
static atomic_uint_fast64_t r64_cache_hits,r64_cache_writes,r64_cache_misses;
static pthread_once_t r78_mode_once=PTHREAD_ONCE_INIT;
static bool r78_strong_mode;
static void r78_init_mode(void){
    const char *s=getenv("MC7_SHADER_STRONG");
    r78_strong_mode=s&&!strcmp(s,"1");
}
static bool r78_shader_strong(void){
    pthread_once(&r78_mode_once,r78_init_mode);
    return r78_strong_mode;
}
static void r64_cache_init(void){
    const char *opt=getenv("MC7_SHADER_CACHE");
    if(!opt||strcmp(opt,"0"))r64_shader_dir=r64_open_cache(r78_shader_strong());
    LOGI("R89-64B persistent shader cache=%s generation=%s",r64_shader_dir>=0?"private":"unavailable/disabled",r78_shader_strong()?"r78":"r63");
}
extern int mc7_r63_optimize(const uint32_t *words,size_t n,uint32_t **out,size_t *out_n,int strong);
static bool r63_opt_enabled(void){
    const char *host=getenv("DM_BUILD_COMMIT"),*opt=getenv("MC7_SHADER_OPT");
    return nx_compat_mode()&&host&&!strcmp(host,"21d8242068b9")&&(!opt||strcmp(opt,"0"));
}
static atomic_uint_fast64_t r63_shader_attempts,r63_shader_used,r63_shader_fallback,r63_shader_saved;
static atomic_uint_fast64_t r89_shader_noopt_hits;
static VKAPI_ATTR VkResult VKAPI_CALL r63_create_shader(VkDevice dev,const VkShaderModuleCreateInfo *ci,
    const VkAllocationCallbacks *a,VkShaderModule *out){
    PFN_vkCreateShaderModule fn=(PFN_vkCreateShaderModule)r56_cached_proc(dev,"vkCreateShaderModule");
    if(!fn)return VK_ERROR_INITIALIZATION_FAILED;
    if(!r63_opt_enabled()||!ci||ci->pNext||ci->flags||a||ci->codeSize%4)return fn(dev,ci,a,out);
    uint32_t *words=NULL;size_t n=0;
    pthread_once(&r64_cache_once,r64_cache_init);
    size_t input_n=ci->codeSize/4;
    int opt=0;
    /* Only single-entry graphics candidates; no filesystem lookup for compute
     * and other stages. The optimizer repeats its own full eligibility checks. */
    bool candidate=false;
    if(ci->pCode&&input_n>=256&&input_n<=R64_CACHE_MAX_WORDS&&ci->pCode[0]==0x07230203u){
        for(size_t i=5;i<input_n;){
            unsigned wc=ci->pCode[i]>>16,op=ci->pCode[i]&65535u;
            if(!wc||wc>input_n-i)break;
            if(op==15&&wc>=4){candidate=ci->pCode[i+1]==0||ci->pCode[i+1]==4;break;}
            i+=wc;
        }
    }
    if(!candidate)return fn(dev,ci,a,out); /* Do not re-scan compute/non-graphics modules. */
    if(r89_noopt_get(ci->pCode,input_n,r78_shader_strong())){
        uint64_t hits=atomic_fetch_add_explicit(&r89_shader_noopt_hits,1,memory_order_relaxed)+1;
        if(hits<=4||!(hits&255u))LOGI("R89 exact no-opt shader cache hits=%llu",(unsigned long long)hits);
        return fn(dev,ci,a,out);
    }
    if(r64_shader_dir>=0&&r64_cache_get(r64_shader_dir,ci->pCode,input_n,&words,&n)){
        opt=1;
        atomic_fetch_add_explicit(&r64_cache_hits,1,memory_order_relaxed);
    }else{
        if(candidate)atomic_fetch_add_explicit(&r64_cache_misses,1,memory_order_relaxed);
        opt=mc7_r63_optimize(ci->pCode,input_n,&words,&n,r78_shader_strong());
        if(opt!=1&&r78_shader_strong())
            opt=mc7_r63_optimize(ci->pCode,input_n,&words,&n,0);
        if(opt==0&&!r78_shader_strong())r89_noopt_put(ci->pCode,input_n,false);
        if(opt==1&&r64_cache_put(r64_shader_dir,ci->pCode,input_n,words,n))
            atomic_fetch_add_explicit(&r64_cache_writes,1,memory_order_relaxed);
    }
    if(opt<0)atomic_fetch_add_explicit(&r63_shader_fallback,1,memory_order_relaxed);
    if(opt!=1)return fn(dev,ci,a,out);
    uint64_t k=atomic_fetch_add_explicit(&r63_shader_attempts,1,memory_order_relaxed)+1;
    VkShaderModuleCreateInfo tuned=*ci;tuned.pCode=words;tuned.codeSize=n*4;
    VkResult r=fn(dev,&tuned,a,out);free(words);
    if(r==VK_SUCCESS){
        atomic_fetch_add_explicit(&r63_shader_used,1,memory_order_relaxed);
        atomic_fetch_add_explicit(&r63_shader_saved,ci->codeSize-tuned.codeSize,memory_order_relaxed);
    }else{
        atomic_fetch_add_explicit(&r63_shader_fallback,1,memory_order_relaxed);
        r=fn(dev,ci,a,out);
    }
    if(k<=8||!(k&127u))LOGI("R89-64B graphics shader opt attempts=%llu accepted=%llu fallback=%llu bytes_removed=%llu last_bytes=%zu->%zu cache_hits=%llu cache_writes=%llu cache_misses=%llu",
        (unsigned long long)k,(unsigned long long)atomic_load(&r63_shader_used),
        (unsigned long long)atomic_load(&r63_shader_fallback),(unsigned long long)atomic_load(&r63_shader_saved),
        ci->codeSize,tuned.codeSize,(unsigned long long)atomic_load(&r64_cache_hits),
        (unsigned long long)atomic_load(&r64_cache_writes),(unsigned long long)atomic_load(&r64_cache_misses));
    return r;
}
static PFN_vkVoidFunction intercept_device(const char *name, PFN_vkVoidFunction real)
{
    if (!real) return NULL;
    if (!strcmp(name, "vkGetDeviceProcAddr")) return (PFN_vkVoidFunction)bridge_gdpa;
    if(nx_compat_mode()){
        if(!strcmp(name,"vkCmdPushDescriptorSetKHR")||!strcmp(name,"vkCmdPushDescriptorSet")){
            if(!r58_push_requested())return NULL;
            atomic_store(&r58_native_push_desc,(PFN_vkCmdPushDescriptorSetKHR)real);
            return (PFN_vkVoidFunction)r58_push_desc;
        }
        if(!strcmp(name,"vkCmdPushDescriptorSetWithTemplateKHR")||!strcmp(name,"vkCmdPushDescriptorSetWithTemplate")){
            if(!r58_push_requested())return NULL;
            atomic_store(&r58_native_push_template,(PFN_vkCmdPushDescriptorSetWithTemplateKHR)real);
            return (PFN_vkVoidFunction)r58_push_template;
        }
    }
    if(nx_compat_mode()){
#define BC_ROUTE(n,f) if(!strcmp(name,#n))return (PFN_vkVoidFunction)f
#define BC_RECORD(n,f,p) if(!strcmp(name,#n)){atomic_store(&p,(PFN_##n)real);return (PFN_vkVoidFunction)f;}
        BC_ROUTE(vkCreateShaderModule,r63_create_shader);
        BC_ROUTE(vkCreateDescriptorPool,r60_create_desc_pool);
        BC_ROUTE(vkAllocateDescriptorSets,r60_alloc_desc);
        BC_ROUTE(vkResetDescriptorPool,r60_reset_desc_pool);
        BC_ROUTE(vkDestroyDescriptorPool,r60_destroy_desc_pool);
        BC_ROUTE(vkDestroyDescriptorSetLayout,r60_destroy_desc_layout);
        BC_ROUTE(vkCreateImage,bc_create_image);
        BC_ROUTE(vkDestroyImage,bc_destroy_image);
        BC_ROUTE(vkCreateImageView,bc_create_view);
        BC_ROUTE(vkAllocateCommandBuffers,bc_alloc_cmd);
        BC_ROUTE(vkFreeCommandBuffers,bc_free_cmd);
        BC_ROUTE(vkBeginCommandBuffer,bc_begin);
        BC_ROUTE(vkResetCommandBuffer,bc_reset);
        BC_ROUTE(vkResetCommandPool,bc_reset_pool);
        BC_ROUTE(vkDestroyCommandPool,bc_destroy_pool);
        BC_RECORD(vkEndCommandBuffer,bc_end,bc_native_end)
        BC_RECORD(vkCmdBindPipeline,bc_bind,bc_native_bind)
        BC_RECORD(vkCmdBindDescriptorSets,bc_sets,bc_native_sets)
        BC_RECORD(vkCmdExecuteCommands,r48_execute,r48_native_execute)
        /* Alternative descriptor state APIs are not tracked. Disable the
         * experiment conservatively if any is actually exposed to the host. */
        /* Match full prefixes including extension aliases; generated
         * commands can also mutate graphics state without tracked binds. */
#define MC7_PREFIX(p) (!strncmp(name,p,sizeof(p)-1))
        if(MC7_PREFIX("vkCmdBindDescriptorSets2")||
           MC7_PREFIX("vkCmdBindDescriptorBuffers")||
           MC7_PREFIX("vkCmdSetDescriptorBufferOffsets")||
           MC7_PREFIX("vkCmdBindDescriptorBufferEmbeddedSamplers")||
           MC7_PREFIX("vkCmdPushDescriptorSet")||MC7_PREFIX("vkCmdBindShaders")||
           MC7_PREFIX("vkCmdExecuteGeneratedCommands"))
            atomic_store(&r48_other_descriptor_api,true);
#undef MC7_PREFIX
        BC_RECORD(vkCmdPushConstants,bc_push,bc_native_push)
        BC_RECORD(vkCmdCopyBufferToImage,bc_copy,bc_native_copy)
        BC_RECORD(vkCmdCopyImageToBuffer,r32_readback,r32_native_readback)
        BC_RECORD(vkCmdCopyImage,r32_copy_image,r32_native_copy_image)
        BC_RECORD(vkCmdBlitImage,r32_blit,r32_native_blit)
        BC_RECORD(vkCmdClearColorImage,r32_clear,r32_native_clear)
        if(!strcmp(name,"vkCmdCopyBufferToImage2")||!strcmp(name,"vkCmdCopyBufferToImage2KHR")){
            atomic_store(&r32_native_upload2,(PFN_vkCmdCopyBufferToImage2)real);return (PFN_vkVoidFunction)r32_upload2;}
        if(!strcmp(name,"vkCmdCopyImageToBuffer2")||!strcmp(name,"vkCmdCopyImageToBuffer2KHR")){
            atomic_store(&r32_native_readback2,(PFN_vkCmdCopyImageToBuffer2)real);return (PFN_vkVoidFunction)r32_readback2;}
        if(!strcmp(name,"vkCmdCopyImage2")||!strcmp(name,"vkCmdCopyImage2KHR")){
            atomic_store(&r32_native_copy_image2,(PFN_vkCmdCopyImage2)real);return (PFN_vkVoidFunction)r32_copy_image2;}
        if(!strcmp(name,"vkCmdBlitImage2")||!strcmp(name,"vkCmdBlitImage2KHR")){
            atomic_store(&r32_native_blit2,(PFN_vkCmdBlitImage2)real);return (PFN_vkVoidFunction)r32_blit2;}
#undef BC_RECORD
#undef BC_ROUTE
    }
    if (!strcmp(name, "vkCreateBuffer")) return (PFN_vkVoidFunction)bridge_create_buffer;
    if (!strcmp(name, "vkGetBufferMemoryRequirements")) return (PFN_vkVoidFunction)bridge_buffer_req;
    if (!strcmp(name, "vkDestroyBuffer")) return (PFN_vkVoidFunction)bridge_destroy_buffer;
    if (!strcmp(name, "vkAllocateMemory")) return (PFN_vkVoidFunction)bridge_allocate;
    if(nx_compat_mode()&&(!strcmp(name,"vkGetBufferDeviceAddress")||!strcmp(name,"vkGetBufferDeviceAddressKHR")))return (PFN_vkVoidFunction)bridge_bda;
    if (!strcmp(name, "vkFreeMemory")) return (PFN_vkVoidFunction)bridge_free;
    if (!strcmp(name, "vkDestroyDevice")) return (PFN_vkVoidFunction)bridge_destroy_device;
    if (!strcmp(name, "vkUnmapMemory")) return (PFN_vkVoidFunction)bridge_unmap;
    if (!strcmp(name, "vkMapMemory2KHR") || !strcmp(name, "vkMapMemory2"))
        return (PFN_vkVoidFunction)bridge_map2;
    if (!strcmp(name, "vkUnmapMemory2KHR") || !strcmp(name, "vkUnmapMemory2"))
        return (PFN_vkVoidFunction)bridge_unmap2;
    return real;
}
static VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL bridge_gdpa(VkDevice dev, const char *name)
{
    if (!name) return NULL;
    if (!strcmp(name, "vkGetDeviceProcAddr")) return (PFN_vkVoidFunction)bridge_gdpa;
    PFN_vkVoidFunction real = vendor_device_proc(dev, name);
    if (strstr(name, "MapMemory2") || strstr(name, "UnmapMemory2"))
        LOGI("R89-64B GDPA route %s native=%p", name, (void *)real);
    return intercept_device(name, real);
}
static bool mc7_native_has_map2(VkPhysicalDevice pd)
{
    PFN_vkEnumerateDeviceExtensionProperties en=atomic_load(&native_enum_ext);
    if(!en)return false;
    uint32_t n=0;
    VkResult r=en(pd,NULL,&n,NULL);
    if(r!=VK_SUCCESS||!n||n>4096)return false;
    VkExtensionProperties *p=calloc(n,sizeof(*p));
    if(!p)return false;
    r=en(pd,NULL,&n,p);
    bool found=false;
    if(r==VK_SUCCESS)for(uint32_t i=0;i<n;i++)
        if(!strcmp(p[i].extensionName,VK_KHR_MAP_MEMORY_2_EXTENSION_NAME)){found=true;break;}
    free(p);
    return found;
}
static VKAPI_ATTR void VKAPI_CALL bridge_features2(VkPhysicalDevice pd, VkPhysicalDeviceFeatures2 *out)
{
    PFN_vkGetPhysicalDeviceFeatures2 fn=atomic_load(&native_features2);
    if(!fn||!out)return;
    if(!nx_compat_mode()){fn(pd,out);return;}
    VkBaseOutStructure *chain=(VkBaseOutStructure *)out->pNext;
    struct mc7_pnext_detach det={0};
    bool has=mc7_pnext_detach_sType(&chain,
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MAP_MEMORY_PLACED_FEATURES_EXT,&det);
    out->pNext=(void *)chain;
    fn(pd,out);
    if(has){
        VkPhysicalDeviceMapMemoryPlacedFeaturesEXT *placed=
            (VkPhysicalDeviceMapMemoryPlacedFeaturesEXT *)det.node;
        bool support=nx_compat_mode()&&mc7_native_has_map2(pd);
        mc7_placed_features_set(placed,support,support);
        mc7_pnext_restore(&det);
        out->pNext=(void *)chain;
    }
}
static VKAPI_ATTR void VKAPI_CALL bridge_props2(VkPhysicalDevice pd, VkPhysicalDeviceProperties2 *out)
{
    PFN_vkGetPhysicalDeviceProperties2 fn = atomic_load(&native_props2);
    if (!fn) return;
    if(!nx_compat_mode()){fn(pd,out);return;}
    VkBaseOutStructure *chain=(VkBaseOutStructure *)out->pNext;
    struct mc7_pnext_detach det={0};
    bool has_placed=mc7_pnext_detach_sType(&chain,
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MAP_MEMORY_PLACED_PROPERTIES_EXT,&det);
    out->pNext=(void *)chain;
    fn(pd, out);
    if(has_placed){
        VkPhysicalDeviceMapMemoryPlacedPropertiesEXT *placed=
            (VkPhysicalDeviceMapMemoryPlacedPropertiesEXT *)det.node;
        bool support=nx_compat_mode()&&mc7_native_has_map2(pd);
        placed->minPlacedMemoryMapAlignment=support?
            mc7_placed_min_alignment(sysconf(_SC_PAGESIZE)):0;
        mc7_pnext_restore(&det);
        out->pNext=(void *)chain;
    }
    LOGI("R89-64B diagnostic P%d/E%d X%d/R%d/N%u S%d/R%d/C%x A%d",atomic_load(&placed_stage),atomic_load(&placed_errno),atomic_load(&export_stage),atomic_load(&export_result),atomic_load(&export_count),atomic_load(&standalone_stage),atomic_load(&standalone_result),atomic_load(&standalone_caps),atomic_load(&ahb_stage));
    for (VkBaseOutStructure *p = (VkBaseOutStructure *)out->pNext; p; p = p->pNext) {
        if (p->sType == VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES) {
            VkPhysicalDeviceDriverProperties *d = (VkPhysicalDeviceDriverProperties *)p;
            char suffix[160];
            snprintf(suffix,sizeof(suffix)," [MC7 R89-64B P%d/E%d X%d/R%d/N%u S%d/R%d/C%x A%d]",atomic_load(&placed_stage),atomic_load(&placed_errno),atomic_load(&export_stage),atomic_load(&export_result),atomic_load(&export_count),atomic_load(&standalone_stage),atomic_load(&standalone_result),atomic_load(&standalone_caps),atomic_load(&ahb_stage));
            size_t n = strnlen(d->driverInfo, sizeof(d->driverInfo));
            if (n + strlen(suffix) + 1 <= sizeof(d->driverInfo))
                memcpy(d->driverInfo + n, suffix, strlen(suffix) + 1);
        } else if (p->sType == VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_PROPERTIES) {
            VkPhysicalDeviceVulkan12Properties *d = (VkPhysicalDeviceVulkan12Properties *)p;
            char suffix[160];
            snprintf(suffix,sizeof(suffix)," [MC7 R89-64B P%d/E%d X%d/R%d/N%u S%d/R%d/C%x A%d]",atomic_load(&placed_stage),atomic_load(&placed_errno),atomic_load(&export_stage),atomic_load(&export_result),atomic_load(&export_count),atomic_load(&standalone_stage),atomic_load(&standalone_result),atomic_load(&standalone_caps),atomic_load(&ahb_stage));
            size_t n = strnlen(d->driverInfo, sizeof(d->driverInfo));
            if (n + strlen(suffix) + 1 <= sizeof(d->driverInfo))
                memcpy(d->driverInfo + n, suffix, strlen(suffix) + 1);
        }
    }
}
/* NXNative supports conventional descriptor sets. Hide the native push
 * extension only from that host, rather than dropping individual commands.
 * Preserve enumeration count/VK_INCOMPLETE semantics and layer queries. */
static VKAPI_ATTR VkResult VKAPI_CALL bridge_enum_ext(VkPhysicalDevice pd,
    const char *layer,uint32_t *count,VkExtensionProperties *out)
{
    PFN_vkEnumerateDeviceExtensionProperties fn=atomic_load(&native_enum_ext);
    if(!fn)return VK_ERROR_INITIALIZATION_FAILED;
    if(layer||!count||!nx_compat_mode())return fn(pd,layer,count,out);
    uint32_t n=0;
    VkResult r=fn(pd,NULL,&n,NULL);
    if(r!=VK_SUCCESS)return r;
    if(n>4096)return VK_ERROR_OUT_OF_HOST_MEMORY;
    VkExtensionProperties *props=calloc(n?n:1,sizeof(*props));
    if(!props)return VK_ERROR_OUT_OF_HOST_MEMORY;
    if(n){
        r=fn(pd,NULL,&n,props);
        if(r!=VK_SUCCESS){free(props);return r;}
    }
    uint32_t total=0,capacity=out?*count:0;
    bool native_map2=false,native_placed=false;
    bool native_push=false,allow_push=r58_push_requested();
    for(uint32_t i=0;i<n;i++){
        if(!strcmp(props[i].extensionName,VK_KHR_MAP_MEMORY_2_EXTENSION_NAME))native_map2=true;
        if(!strcmp(props[i].extensionName,VK_EXT_MAP_MEMORY_PLACED_EXTENSION_NAME))native_placed=true;
        if(!strcmp(props[i].extensionName,VK_KHR_PUSH_DESCRIPTOR_EXTENSION_NAME)){
            native_push=true;if(!allow_push)continue;
        }
        if(out&&total<capacity)out[total]=props[i];
        total++;
    }
    bool expose_placed=native_map2&&!native_placed;
    if(expose_placed){
        VkExtensionProperties placed={0};
        snprintf(placed.extensionName,sizeof(placed.extensionName),"%s",
                 VK_EXT_MAP_MEMORY_PLACED_EXTENSION_NAME);
        placed.specVersion=VK_EXT_MAP_MEMORY_PLACED_SPEC_VERSION;
        if(out&&total<capacity)out[total]=placed;
        total++;
    }
    static atomic_uint r58_push_reports;
    if(atomic_fetch_add(&r58_push_reports,1)<4)
        LOGI("R89-64B native push descriptor extension=%d exposed=%d (experimental); placed maps=%d",
             native_push,native_push&&allow_push,expose_placed);
    free(props);
    *count=out&&capacity<total?capacity:total;
    return out&&capacity<total?VK_INCOMPLETE:VK_SUCCESS;
}
static VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL bridge_gipa(VkInstance inst, const char *name)
{
    PFN_vkGetInstanceProcAddr gipa = atomic_load(&native_gipa);
    if (!gipa || !name) return NULL;
    PFN_vkVoidFunction real = gipa(inst, name);
    if (inst) {
        PFN_vkGetDeviceProcAddr gdpa = (PFN_vkGetDeviceProcAddr)gipa(inst, "vkGetDeviceProcAddr");
        if (gdpa) atomic_store(&native_gdpa, gdpa);
    }
    if (!real) return NULL;
    if (!strcmp(name, "vkGetInstanceProcAddr")) return (PFN_vkVoidFunction)bridge_gipa;
    if (!strcmp(name, "vkGetDeviceProcAddr")) return (PFN_vkVoidFunction)bridge_gdpa;
    if(!strcmp(name,"vkGetPhysicalDeviceFormatProperties")){
        atomic_store(&bc_native_format,(PFN_vkGetPhysicalDeviceFormatProperties)real);
        return (PFN_vkVoidFunction)bc_format;
    }
    if(!strcmp(name,"vkGetPhysicalDeviceImageFormatProperties")){
        atomic_store(&bc_native_image_format,(PFN_vkGetPhysicalDeviceImageFormatProperties)real);
        return (PFN_vkVoidFunction)bc_image_format;
    }
    if (!strcmp(name,"vkEnumerateDeviceExtensionProperties")) {
        atomic_store(&native_enum_ext,(PFN_vkEnumerateDeviceExtensionProperties)real);
        return (PFN_vkVoidFunction)bridge_enum_ext;
    }
    if (!strcmp(name, "vkGetPhysicalDeviceProperties2") || !strcmp(name, "vkGetPhysicalDeviceProperties2KHR")) {
        atomic_store(&native_props2, (PFN_vkGetPhysicalDeviceProperties2)real);
        atomic_store(&native_enum_ext,(PFN_vkEnumerateDeviceExtensionProperties)gipa(inst,"vkEnumerateDeviceExtensionProperties"));
        return (PFN_vkVoidFunction)bridge_props2;
    }
    if (!strcmp(name, "vkGetPhysicalDeviceFeatures2") || !strcmp(name, "vkGetPhysicalDeviceFeatures2KHR")) {
        atomic_store(&native_features2,(PFN_vkGetPhysicalDeviceFeatures2)real);
        atomic_store(&native_enum_ext,(PFN_vkEnumerateDeviceExtensionProperties)gipa(inst,"vkEnumerateDeviceExtensionProperties"));
        return (PFN_vkVoidFunction)bridge_features2;
    }
    if (!strcmp(name, "vkCreateDevice")) {
        atomic_store(&native_create_device, (PFN_vkCreateDevice)real);
        PFN_vkGetPhysicalDeviceFeatures2 f2=(PFN_vkGetPhysicalDeviceFeatures2)gipa(inst,"vkGetPhysicalDeviceFeatures2");
        if(!f2)f2=(PFN_vkGetPhysicalDeviceFeatures2)gipa(inst,"vkGetPhysicalDeviceFeatures2KHR");
        atomic_store(&native_features2,f2);
        atomic_store(&r31_queue_props,(PFN_vkGetPhysicalDeviceQueueFamilyProperties)gipa(inst,"vkGetPhysicalDeviceQueueFamilyProperties"));
        PFN_vkGetPhysicalDeviceMemoryProperties props =
            (PFN_vkGetPhysicalDeviceMemoryProperties)gipa(inst, "vkGetPhysicalDeviceMemoryProperties");
        if (props) atomic_store(&native_memory_props, props);
        atomic_store(&native_enum_ext,(PFN_vkEnumerateDeviceExtensionProperties)gipa(inst,"vkEnumerateDeviceExtensionProperties"));
        atomic_store(&native_extbuf,(PFN_vkGetPhysicalDeviceExternalBufferProperties)gipa(inst,"vkGetPhysicalDeviceExternalBufferProperties"));
        return (PFN_vkVoidFunction)bridge_create_device;
    }
    return intercept_device(name, real);
}

struct bridge_device {
    hwvulkan_device_t hal;
    struct hw_device_t *vendor;
};

static int bridge_close(struct hw_device_t *dev)
{
    struct bridge_device *b = (struct bridge_device *)dev;
    int ret = b->vendor->close ? b->vendor->close(b->vendor) : 0;
    free(b);
    return ret;
}

/* R53 conservative profile for NXNative 0.1.9 on Mali-G720 MC7.
 * Preserve native render targets after R41 crashed during render-scale transitions.
 * Explicit user settings remain authoritative. Apply before the first host device. */
/* R87: NXNative's async miss path deliberately skips draws/dispatches.
 * Apply before host PSO initialization, and reapply at device setup if needed.
 * Explicit bridge opt-out restores the user's host async policy. */
static void mc7_complete_graphics(void){
    if(!nx_compat_mode())return;
    const char *build=getenv("DM_BUILD_COMMIT"),*allow=getenv("MC7_ALLOW_MISSING_GRAPHICS");
    if(!build||strcmp(build,"21d8242068b9"))return;
    /* Reduce mprotect VMA fragmentation earlier; preserve explicit overrides. */
    if(!getenv("DM_DIRTY_BLOCK_AT"))setenv("DM_DIRTY_BLOCK_AT","4096",0);
    if(!getenv("DM_DIRTY_BLOCK_KB"))setenv("DM_DIRTY_BLOCK_KB","64",0);
    LOGI("R88 VMA pressure profile dirty_block_at=%s dirty_block_kb=%s",
        getenv("DM_DIRTY_BLOCK_AT")?getenv("DM_DIRTY_BLOCK_AT"):"host",
        getenv("DM_DIRTY_BLOCK_KB")?getenv("DM_DIRTY_BLOCK_KB"):"host");
    if(allow&&!strcmp(allow,"1"))return;
    int graphics=setenv("DM_VK_PSO_ASYNC","0",1);
    int compute=setenv("DM_VK_CS_ASYNC","0",1);
    int retype=setenv("DM_VK_CS_ASYNC_RETYPE","0",1);
    LOGI("R89-64B complete graphics policy graphics=%s compute=%s retype=%s",
        graphics?"failed":"sync",compute?"failed":"sync",retype?"failed":"sync");
}
static pthread_mutex_t perf_mu=PTHREAD_MUTEX_INITIALIZER;
static bool perf_applied;
static void mc7_performance_defaults(void)
{
    if(!nx_compat_mode())return;
    pthread_mutex_lock(&perf_mu);
    mc7_complete_graphics();
    if(perf_applied)goto done;
    const char *build=getenv("DM_BUILD_COMMIT");
    if(build&&*build&&strcmp(build,"21d8242068b9")){
        LOGI("R89-64B defaults skipped: host commit differs");
        goto done;
    }
    const char *temp=getenv("DM_TEMP");
    if(!temp||temp[0]!='/'){
        LOGI("R89-64B defaults deferred: DM_TEMP not available in native environment");
        goto done;
    }
    char dir[800];
    int nd=snprintf(dir,sizeof(dir),"%s",temp);
    if(nd<=0||(size_t)nd>=sizeof(dir))goto done;
    /* Preserve explicit overrides. The host checks the Vulkan cache header
     * against the actual native device UUID and validates the shader stamp. */
    if(!getenv("DM_VK_PCACHE")&&!getenv("DM_VK_PREWARM_FILE")){
        char chosen[1024]={0},keys[1024],cache[1024],stamp[1100];
        time_t newest=0;
        const unsigned candidates[]={64,63,62,61,60,59,58,57,56,55,54,53,52,51,50,49,48,47,46,45,44,43,42,41,40,39,38,37,36,35,34,33,32,31,30,29,28,27,26,25,24,23,22,21,20,19,18,17,16,15};
        for(unsigned i=0;i<sizeof(candidates)/sizeof(candidates[0]);i++){
            int n=snprintf(cache,sizeof(cache),"%s/vk_pipelines-MC7_Mali_Vendor_HAL_Bridge_R%u-fp0.bin",dir,candidates[i]);
            if(n<=0||(size_t)n>=sizeof(cache))continue;
            snprintf(stamp,sizeof(stamp),"%s.lib",cache);
            struct stat st={0},sl={0};
            if(!lstat(cache,&st)&&S_ISREG(st.st_mode)&&st.st_size>32&&st.st_size<=64ll*1024*1024&&
               !lstat(stamp,&sl)&&S_ISREG(sl.st_mode)&&sl.st_size>0&&sl.st_size<=64ll*1024*1024&&
               (!chosen[0]||st.st_mtime>newest)){
                newest=st.st_mtime;snprintf(chosen,sizeof(chosen),"%s",cache);
            }
        }
        if(r63_opt_enabled())snprintf(chosen,sizeof(chosen),"%s/vk_pipelines-MC7-%s-graphics-opt.bin",dir,r78_shader_strong()?"r78":"r63");
        else if(!chosen[0])snprintf(chosen,sizeof(chosen),"%s/vk_pipelines-MC7-native-r15-fp0.bin",dir);
        int k=snprintf(keys,sizeof(keys),"%s/vk_pipelines.keys",dir);
        if(k>0&&(size_t)k<sizeof(keys)&&!setenv("DM_VK_PREWARM_FILE",keys,0)){
            if(setenv("DM_VK_PCACHE",chosen,0))unsetenv("DM_VK_PREWARM_FILE");
            else LOGI("R89-64B native cache selected: %s",chosen);
        }
    }
    /* R27 candidate: encoder batching, not the lower upload limits.
     * Retain host/user overrides and limit to the inspected host revision. */
    if(build&&strcmp(build,"21d8242068b9")==0){
        /* Restore R65 upload throughput; R79's tighter cap did not
         * prevent the measured map-entry fence stalls. */
        if(!getenv("DM_VK_UPLOAD_BATCH_MB"))setenv("DM_VK_UPLOAD_BATCH_MB","24",0);
        if(!getenv("DM_VK_UPLOAD_INFLIGHT_MB"))setenv("DM_VK_UPLOAD_INFLIGHT_MB","128",0);
        /* R84: 8 KiB producer batches, 16 KiB acknowledgement, 25 us spin.
         * Test earlier publication without per-call wakes; no ordering changes. */
        if(!getenv("DM_VK_ENC_BATCH"))setenv("DM_VK_ENC_BATCH","8192",0);
        if(!getenv("DM_VK_ENC_TAIL"))setenv("DM_VK_ENC_TAIL","16384",0);
        if(!getenv("DM_VK_ENC_SPIN"))setenv("DM_VK_ENC_SPIN","25",0);
        /* R53 map-entry uploads took up to 299 ms with two helpers.
         * Restore three helpers, only split larger jobs to amortize wakes. */
        if(!getenv("DM_VK_UPLOAD_MT"))setenv("DM_VK_UPLOAD_MT","3",0);
        if(!getenv("DM_VK_UPLOAD_MT_MIN"))setenv("DM_VK_UPLOAD_MT_MIN","524288",0);
        if(!getenv("DM_VK_PSO_SLOTS"))setenv("DM_VK_PSO_SLOTS","1",0);
        /* R58 crashed during encoder record 50 (push descriptors).
         * Diagnostic isolation: no concurrent encoder, no instanced runs.
         * Preserve deliberate user overrides; these are host switches. */
        if(!r58_push_requested()){
            if(!getenv("DM_VK_ENC"))setenv("DM_VK_ENC","1",0);
            if(!getenv("DM_VK_INSTANCE"))setenv("DM_VK_INSTANCE","0",0);
        }else{
            if(!getenv("DM_VK_ENC"))setenv("DM_VK_ENC","0",0);
            if(!getenv("DM_VK_INSTANCE"))setenv("DM_VK_INSTANCE","0",0);
            if(!getenv("DM_VK_PUSH_DELTA"))setenv("DM_VK_PUSH_DELTA","0",0);
        }
        LOGI("R89-64B native push requested=%d encoder=%s instanced draws=%s delta=%s",r58_push_requested(),
            getenv("DM_VK_ENC")?getenv("DM_VK_ENC"):"host",getenv("DM_VK_INSTANCE")?getenv("DM_VK_INSTANCE"):"host",
            getenv("DM_VK_PUSH_DELTA")?getenv("DM_VK_PUSH_DELTA"):"host");
        LOGI("R89-64B conventional descriptor batch=%d (adaptive 4/8 fresh sets, max 7 reserved per pool)",r60_desc_enabled());
        LOGI("R89-64B NX upload helper minimum=%s bytes",getenv("DM_VK_UPLOAD_MT_MIN")?getenv("DM_VK_UPLOAD_MT_MIN"):"host");
        LOGI("R89-64B NX upload helpers=%s PSO slots=%s",getenv("DM_VK_UPLOAD_MT")?getenv("DM_VK_UPLOAD_MT"):"host",getenv("DM_VK_PSO_SLOTS")?getenv("DM_VK_PSO_SLOTS"):"host");
        LOGI("R89-64B NX upload batch=%s MiB in-flight=%s MiB",
             getenv("DM_VK_UPLOAD_BATCH_MB"),getenv("DM_VK_UPLOAD_INFLIGHT_MB"));
        LOGI("R89-64B NX encoder batch=%s tail=%s spin=%s",
             getenv("DM_VK_ENC_BATCH"),getenv("DM_VK_ENC_TAIL"),getenv("DM_VK_ENC_SPIN"));
    }
    /* R87: moderate prewarm expansion for complete graphics; keep one worker,
     * avoid ungated background compiles, and preserve the disk cache. */
    if(!getenv("DM_VK_PREWARM_MAX"))setenv("DM_VK_PREWARM_MAX",
        build&&!strcmp(build,"21d8242068b9")?"768":"768",0);
    if(!getenv("DM_VK_PREWARM"))setenv("DM_VK_PREWARM","1",0);
    if(build&&!strcmp(build,"21d8242068b9")){
        if(!getenv("DM_VK_PREWARM_OVERLAP"))setenv("DM_VK_PREWARM_OVERLAP","0",0);
        if(!getenv("DM_VK_PSO_PREFETCH"))setenv("DM_VK_PSO_PREFETCH","1",0);
        if(!getenv("DM_VK_PREWARM_HEAVY_MS"))setenv("DM_VK_PREWARM_HEAVY_MS","750",0);
    }
    /* R38 could not use instanced runs: the inspected host requires push
     * descriptors, which this bridge deliberately leaves disabled.
     * R89-64B restores the host's 150-draw boundary threshold after R79's
     * 96-draw experiment. Never split an open pass on the tile-based Mali. */
    if(build&&!strcmp(build,"21d8242068b9")){
        if(!getenv("DM_VK_CHUNK"))setenv("DM_VK_CHUNK","150",0);
        if(!getenv("DM_VK_CHUNK_PASS"))setenv("DM_VK_CHUNK_PASS","0",0);
        /* Mali keeps dynamic depth/stencil state across passes; opt out of the
         * host Qualcomm resend workaround. Explicit 1 restores the host path. */
        if(!getenv("DM_VK_DS_PASS"))setenv("DM_VK_DS_PASS","0",0);
        LOGI("R89-64B NX depth/stencil resend at each pass=%s (Mali experiment)",getenv("DM_VK_DS_PASS"));
        LOGI("R89-64B NX chunk=%s chunk-pass=%s (150-draw pass-boundary threshold; in-pass splits disabled)",
             getenv("DM_VK_CHUNK"),getenv("DM_VK_CHUNK_PASS"));
    }
    /* R53 removes the forced classic-pass experiment after the R41 crash.
     * Preserve an explicit user setting; otherwise let NXNative use its default. */
    if(build&&!strcmp(build,"21d8242068b9"))
        LOGI("R89-64B NX classic render passes=%s (host default unless explicitly configured)",
             getenv("DM_VK_CLASSIC_RP")?getenv("DM_VK_CLASSIC_RP"):"host default");
    /* Capture memory-pressure data to explain the repeated image-cache pruning. */
    if(build&&!strcmp(build,"21d8242068b9")){
        if(!getenv("DM_VK_IMG_DIAG"))setenv("DM_VK_IMG_DIAG","10",0);
        /* R87: bounded eviction slices; keep the host memory-pressure machinery.
         * A larger budget than R79 trades some work for faster reclamation. */
        if(!getenv("DM_VK_PRUNE_MS"))setenv("DM_VK_PRUNE_MS","8",0);
        /* Suppress expensive diagnostic grouping, not map counting or
         * compaction. Preserve all actual memory-map headroom checks. */
        if(!getenv("DM_VK_MAPS_HIST"))setenv("DM_VK_MAPS_HIST","0",0);
        LOGI("R89-64B frame pacing profile prune=%s ms maps-hist=%s (map count/compaction unchanged)",
             getenv("DM_VK_PRUNE_MS")?getenv("DM_VK_PRUNE_MS"):"host",getenv("DM_VK_MAPS_HIST"));
        /* R79 measured 43.7 ms in the unclassified draw/replay bucket because
         * draw timing was off. Sample one in 128 draws to expose host phases
         * at low overhead. GPU timestamp profiling stays off. */
        const char *profile=getenv("MC7_R62_PROFILE");
        bool profile_on=profile&&!strcmp(profile,"1");
        if(!getenv("DM_VK_PACE_PROF"))setenv("DM_VK_PACE_PROF",profile_on?"64":"256",0);
        if(profile_on&&!getenv("DM_VK_GPUPROF"))setenv("DM_VK_GPUPROF","600",0);
        LOGI("R89-64B graphics SPIR-V optimizer=%d strong=%d (bounded vertex/fragment, no fast math)",r63_opt_enabled(),r78_shader_strong());
        LOGI("R89-64B profiling pace_sample=%s gpu_every=%s (1/256 draw sample by default; GPU timestamps off)",
            getenv("DM_VK_PACE_PROF"),getenv("DM_VK_GPUPROF")?getenv("DM_VK_GPUPROF"):"off");
        /* Coalesce normal full-cache saves; host still saves on suspend/end
         * and retains its slow-pipeline emergency-save policy. */
        if(!getenv("DM_VK_PCACHE_SAVE_S"))setenv("DM_VK_PCACHE_SAVE_S","60",0);
        LOGI("R89-64B NX pipeline cache normal save interval=%s seconds",getenv("DM_VK_PCACHE_SAVE_S")?getenv("DM_VK_PCACHE_SAVE_S"):"host");
        /* R85 skipped zero of 6.35M binds: remove the ineffective hot-path lookup. */
        if(!getenv("MC7_POOL_BIND_DEDUP"))setenv("MC7_POOL_BIND_DEDUP","0",0);
        if(!getenv("MC7_POOL_KEEP_PIPELINE"))setenv("MC7_POOL_KEEP_PIPELINE","0",0);
        LOGI("R89-64B graphics descriptor memo across pipeline binds=%s",getenv("MC7_POOL_KEEP_PIPELINE")?getenv("MC7_POOL_KEEP_PIPELINE"):"1 (only when dedup enabled)");
        LOGI("R89-64B graphics pool bind dedup=%s (exact host, identical layouts only)",
             getenv("MC7_POOL_BIND_DEDUP")?getenv("MC7_POOL_BIND_DEDUP"):"0");
        LOGI("R89-64B NX pace draw profiling sample=%s ASTC requested mask=%s",
             getenv("DM_VK_PACE_PROF")?getenv("DM_VK_PACE_PROF"):"host",
             getenv("MC7_ASTC_MASK")?getenv("MC7_ASTC_MASK"):"0x0");
    }
    /* Native render target size by default. Explicit host overrides remain
     * authoritative; no forced scaling or classic render passes. */
    LOGI("R89-64B NX render target scale=%s (no automatic downscale)",
         getenv("DM_RES_SCALE")?getenv("DM_RES_SCALE"):"host/off");
    LOGI("R89-64B NXNative defaults: prewarm=%s/%s image-diag=%s scale=%s commit=%s",
        getenv("DM_VK_PREWARM_MAX")?getenv("DM_VK_PREWARM_MAX"):"host",
        getenv("DM_VK_PREWARM")?getenv("DM_VK_PREWARM"):"host",
        getenv("DM_VK_IMG_DIAG")?getenv("DM_VK_IMG_DIAG"):"host",
        getenv("DM_RES_SCALE")?getenv("DM_RES_SCALE"):"host/off",
        build&&*build?"matched":"not exported");
    perf_applied=true;
done:
    pthread_mutex_unlock(&perf_mu);
}
static int bridge_open(const struct hw_module_t *mod, const char *id,
                       struct hw_device_t **out)
{
    if (!out)
        return -EINVAL;
    *out = NULL;
    if (mod != &HAL_MODULE_INFO_SYM.common || !id ||
        strcmp(id, HWVULKAN_DEVICE_0))
        return -EINVAL;
    pthread_once(&load_once, load_vendor);
    if (!vendor_module)
        return -ENODEV;
    struct hw_device_t *raw = NULL;
    int ret = vendor_module->common.methods->open(&vendor_module->common, id, &raw);
    if (ret || !raw)
        return ret ? ret : -ENODEV;
    hwvulkan_device_t *v = (hwvulkan_device_t *)raw;
    if (raw->tag != HARDWARE_DEVICE_TAG ||
        raw->version != HWVULKAN_DEVICE_API_VERSION_0_1 ||
        !v->EnumerateInstanceExtensionProperties || !v->CreateInstance ||
        !v->GetInstanceProcAddr) {
        if (raw->close) raw->close(raw);
        return -ENODEV;
    }
    struct bridge_device *b = calloc(1, sizeof(*b));
    if (!b) {
        if (raw->close) raw->close(raw);
        return -ENOMEM;
    }
    /* Preserve native Vulkan dispatchable handles and every feature/extension
     * exactly as the installed ARM driver exposes them. */
    b->hal = *v;
    atomic_store(&native_gipa, v->GetInstanceProcAddr);
    b->hal.GetInstanceProcAddr = bridge_gipa;
    b->hal.common.module = (struct hw_module_t *)mod;
    b->hal.common.close = bridge_close;
    b->vendor = raw;
    *out = &b->hal.common;
    mc7_complete_graphics();
    LOGI("Vendor HAL R89-64B (R65 base) forwarding enabled; NXNative conventional descriptor fallback=%d",nx_compat_mode());
    return 0;
}

static hw_module_methods_t methods = { .open = bridge_open };
EXPORT hwvulkan_module_t HAL_MODULE_INFO_SYM = {
    .common = {
        .tag = HARDWARE_MODULE_TAG,
        .module_api_version = HWVULKAN_MODULE_API_VERSION_0_1,
        .hal_api_version = HARDWARE_HAL_API_VERSION,
        .id = HWVULKAN_HARDWARE_MODULE_ID,
        .name = "MC7 Vendor HAL Bridge R65",
        .author = "MC7 experimental port",
        .methods = &methods,
    },
};
