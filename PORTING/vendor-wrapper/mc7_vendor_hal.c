#define _GNU_SOURCE
/* SPDX-License-Identifier: GPL-3.0-or-later
 * Original bridge portions MIT; BC module and combined R53 GPL-3.0-or-later.
 * Experimental Android HAL forwarding bridge; no vendor binary included.
 */
#include <hardware/hwvulkan.h>
#include <android/api-level.h>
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
#include <linux/dma-heap.h>
#include <sys/stat.h>
#include <sys/resource.h>
#include <sched.h>
#include <stdarg.h>
#include <time.h>
#if defined(__BIONIC__)
#include <malloc.h>
#endif

/* Best-effort public diagnostic log; respect Android scoped storage.
 * Never redirect the host's stdout/stderr or request storage privileges.
 * Keep logcat intact, and bound disk writes per process. */
static pthread_mutex_t log_lock=PTHREAD_MUTEX_INITIALIZER;
static int log_fd=-1;
static size_t log_bytes;
static unsigned log_attempts;
static time_t log_retry_at;
/* Read the process name, never include a path or shell metacharacters. */
static void mc7_log_app(char *app,size_t cap)
{
    int fd=open("/proc/self/cmdline",O_RDONLY|O_CLOEXEC);
    ssize_t n=fd>=0?read(fd,app,cap-1):-1;
    if(fd>=0)close(fd);
    if(n<=0){snprintf(app,cap,"unknown");return;}
    app[n]='\0';
    for(size_t i=0;app[i];i++){
        unsigned char ch=(unsigned char)app[i];
        if(!((ch>='a'&&ch<='z')||(ch>='A'&&ch<='Z')||
             (ch>='0'&&ch<='9')||ch=='.'||ch=='-'||ch=='_'))app[i]='_';
    }
    if(!app[0])snprintf(app,cap,"unknown");
}
static int mc7_open_log_at(const char *dir,const char *app,const char *date)
{
    int d=open(dir,O_RDONLY|O_DIRECTORY|O_CLOEXEC|O_NOFOLLOW);
    if(d<0)return -1;
    char name[256];
    int fd=-1;
    for(unsigned n=0;n<8;n++){
        snprintf(name,sizeof(name),"mc7_display_%s_%s_P40_%ld_%u.txt",app,date,(long)getpid(),n);
        fd=openat(d,name,O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC|O_NOFOLLOW,0644);
        if(fd>=0||errno!=EEXIST)break;
    }
    int err=errno;
    close(d);
    if(fd>=0)__android_log_print(ANDROID_LOG_INFO,"MC7Vendor","Writing diagnostics to %s/%s",dir,name);
    errno=err;
    return fd;
}
/* Called with log_lock held. Retry if early loading precedes available
 * storage; do not request privileges or change Android storage policy. */
static void open_public_log(void)
{
    time_t now=time(NULL);
    if(log_fd>=0||log_attempts>=4||(log_attempts&&now<log_retry_at))return;
    log_attempts++;
    log_retry_at=now+5;
    char app[128]={0},date[32]={0};
    struct tm tm={0};
    mc7_log_app(app,sizeof(app));
    localtime_r(&now,&tm);
    strftime(date,sizeof(date),"%Y%m%d-%H%M%S",&tm);
    const char *public_dir="/storage/emulated/0/Download";
    const char *legacy="/storage/emulated/0/Download/MC7-Logs";
    log_fd=mc7_open_log_at(public_dir,app,date);
    if(log_fd<0){
        if(!mkdir(legacy,0755)||errno==EEXIST)log_fd=mc7_open_log_at(legacy,app,date);
    }
    if(log_fd<0){
        const char *temp=getenv("DM_TEMP");
        if(temp&&temp[0]=='/'&&strlen(temp)<1024)log_fd=mc7_open_log_at(temp,app,date);
    }
    if(log_fd<0){
        __android_log_print(ANDROID_LOG_WARN,"MC7Vendor","File log unavailable: errno=%d attempt=%u; logcat retained",errno,log_attempts);
        return;
    }
    char header[512];
    int n=snprintf(header,sizeof(header),"MC7 Vendor HAL R118 P40 HyperOS 4 118.40.250-HZ120-ID9 | native ID9 bridge\napp=%s time=%s pid=%ld\n",app,date,(long)getpid());
    if(n>0&&(size_t)n<sizeof(header)){
        ssize_t wr=write(log_fd,header,(size_t)n);
        if(wr>0)log_bytes+=(size_t)wr;
    }
}
static void bridge_log(int priority,const char *fmt,...)
    __attribute__((format(printf,2,3)));
static void bridge_log(int priority,const char *fmt,...)
{
    int saved_errno=errno;
    va_list ap;
    va_start(ap,fmt);
    char msg[1100];   /* 768 until 193: the lines of P57 and P113 were cut */
    vsnprintf(msg,sizeof(msg),fmt,ap);
    va_end(ap);
    __android_log_print(priority,"MC7Vendor","%s",msg);
    pthread_mutex_lock(&log_lock);
    if(log_fd<0)open_public_log();
    if(log_fd>=0){
        char line[1024];
        struct timespec ts={0};
        clock_gettime(CLOCK_REALTIME,&ts);
        int n=snprintf(line,sizeof(line),"%lld.%03ld %s %s\n",(long long)ts.tv_sec,ts.tv_nsec/1000000,
                       priority==ANDROID_LOG_ERROR?"E":"I",msg);
        size_t len=n>0?(size_t)n:0;
        if(len>=sizeof(line))len=sizeof(line)-1;
        if(len&&log_bytes<8u*1024u*1024u&&len<=8u*1024u*1024u-log_bytes){
            ssize_t w=write(log_fd,line,len);
            if(w>0)log_bytes+=(size_t)w;
        }
    }
    pthread_mutex_unlock(&log_lock);
    errno=saved_errno;
}
#define LOGE(...) bridge_log(ANDROID_LOG_ERROR,__VA_ARGS__)
#define LOGI(...) bridge_log(ANDROID_LOG_INFO,__VA_ARGS__)
#include "mc7_host_pool.h"
#include "mc7_p108_host_scan.h"
#include "mc7_p118_host_paths.h"
#include "mc7_env_log.h"
static uint64_t r101_now_us(void)
{
    struct timespec t={0};
    if(clock_gettime(CLOCK_MONOTONIC,&t))return 0;
    return (uint64_t)t.tv_sec*1000000u+(uint64_t)t.tv_nsec/1000u;
}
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
    /* P26: read-only inspection of configuration keys confirmed in the
     * extracted r49p1 libarm_mali_config_sysprops.so. The integer class
     * values are not documented byte budgets; do not write any property. */
    static const char *const keys[]={
        "vendor.mali.cctx_memory_class_gfx_descriptor_pool",
        "vendor.mali.cctx_memory_class_gfx_command_allocator",
        "vendor.mali.cctx_memory_class_gfx_command_allocator_host",
        "vendor.mali.cctx_memory_class_vk_bound_image",
        "vendor.mali.cctx_memory_class_vk_bound_buffer",
        "vendor.mali.cctx_memory_class_cmem_hoard",
        "vendor.mali.hal_serialize_run_commands"
    };
    for(unsigned i=0;i<sizeof(keys)/sizeof(keys[0]);i++){
        char value[PROP_VALUE_MAX]={0};
        int n=__system_property_get(keys[i],value);
        LOGI("P26 native config %s=%s (read only; unset/denied indistinguishable)",keys[i],n>0?value:"NA");
    }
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
static _Atomic(PFN_vkGetPhysicalDeviceProperties) p35_native_props;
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
/* P17: process page size is invariant; avoid querying libc per placement. */
static pthread_once_t p17_page_once=PTHREAD_ONCE_INIT;
static long p17_page_size;
static void p17_read_page_size(void){p17_page_size=sysconf(_SC_PAGESIZE);}
static pthread_once_t p17_adpf_once=PTHREAD_ONCE_INIT;
static void p17_adpf_audit(void){
    void *h=dlopen("libandroid.so",RTLD_NOW|RTLD_LOCAL);
    if(!h){LOGI("P17 ADPF API unavailable");return;}
    typedef void *(*get_manager_fn)(void);
    get_manager_fn get=(get_manager_fn)dlsym(h,"APerformanceHint_getManager");
    LOGI("P17 ADPF capability manager=%d setThreads=%d graphicsConfig=%d workDuration=%d (host owns session; no duplicate)",
         get&&get()!=NULL,
         dlsym(h,"APerformanceHint_setThreads")!=NULL,
         dlsym(h,"ASessionCreationConfig_setGraphicsPipeline")!=NULL&&dlsym(h,"APerformanceHint_createSessionUsingConfig")!=NULL,
         dlsym(h,"APerformanceHint_reportActualWorkDuration2")!=NULL);
    dlclose(h);
}
static atomic_bool mc7_vma_unavailable;
static atomic_uint mc7_vma_reports;
static void mc7_vma_report(const char *stage,int err,uint64_t flags){
    if(atomic_fetch_add(&mc7_vma_reports,1)<4)
        LOGI("R118 VMA query fallback stage=%s errno=%d flags=0x%llx",stage,err,(unsigned long long)flags);
}
static atomic_uint_fast64_t mc7_fast_hits,mc7_fast_fallbacks;
/* P42 (118.40.79): the host file-backs its shader-code pools by default on
 * a phone under 9 GiB of RAM (DM_MEM_FILEBACK_KINDS unset means "shader"),
 * so a pool it places can sit on a shared, non-executable piece of its
 * unlinked file. 118.40.78 accepted those only with the texture kind named:
 * Dragon Ball Sparking! ZERO's 203 shader-pool placements failed ("VMA
 * validation failed: source=1 target=0", host "placed map -5 ... the GPU
 * does not see it"). VK_EXT_map_memory_placed replaces what is there; the
 * host punches the piece out of its file afterwards. Off only with
 * DM_MEM_FILEBACK=0 (no file pieces then). */
static bool mc7_fb_shared_target(void){
    static atomic_int v=-1;int c=atomic_load_explicit(&v,memory_order_relaxed);
    if(c>=0)return c;
    const char *fb=getenv("DM_MEM_FILEBACK");
    c=!(fb&&*fb&&atoi(fb)<=0);
    atomic_store(&v,c);
    LOGI("P42 placed maps over the host's file-backed pool pieces (shared, not executable): %s (DM_MEM_FILEBACK=0 turns them off)",c?"accepted":"refused");
    return c;
}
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
        bool piece=(q.vma_flags&8u)&&mc7_fb_shared_target();
        if(q.vma_start>pos||q.vma_end<=pos||(q.vma_flags&4u)||
           (!piece&&(fd_alias?(q.vma_flags&8u):(q.vma_flags&3u)))){mc7_vma_report("target permissions",0,q.vma_flags);ok=false;break;}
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
static atomic_uint_fast64_t p14_vma_scans,p14_vma_read_bytes,p14_vma_read_calls;
/* P18: bounded advisory registry of reservations created by this bridge.
 * External code can alter VMAs outside Vulkan. These entries are hints
 * for profiling only, never authorization to overwrite a mapping. */
#define P18_RESERVATION_SLOTS 256u
static pthread_mutex_t p18_reservation_mu=PTHREAD_MUTEX_INITIALIZER;
static struct { uintptr_t addr; size_t len; } p18_reservation[P18_RESERVATION_SLOTS];
static atomic_uint_fast64_t p18_owned_candidates;
static atomic_bool p21_reservation_seen;
static void p18_note_reservation(uintptr_t addr,size_t len){
    if(!len||addr>UINTPTR_MAX-len)return;
    unsigned slot=(unsigned)(((addr>>12)^(addr>>24))&(P18_RESERVATION_SLOTS-1));
    pthread_mutex_lock(&p18_reservation_mu);
    p18_reservation[slot].addr=addr;p18_reservation[slot].len=len;
    atomic_store_explicit(&p21_reservation_seen,true,memory_order_release);
    pthread_mutex_unlock(&p18_reservation_mu);
}
static void p18_consume_reservation(uintptr_t addr,size_t len){
    /* The P18/P19 tests found zero candidates. Avoid locking and walking
     * a never-populated diagnostic table. Kernel validation is unchanged. */
    if(!atomic_load_explicit(&p21_reservation_seen,memory_order_acquire))return;
    if(!len||addr>UINTPTR_MAX-len)return;
    bool exact=false;
    pthread_mutex_lock(&p18_reservation_mu);
    bool remaining=false;
    for(unsigned i=0;i<P18_RESERVATION_SLOTS;i++){
        uintptr_t base=p18_reservation[i].addr;
        size_t size=p18_reservation[i].len;
        if(size&&base<addr+len&&addr<base+size){
            if(base==addr&&size==len)exact=true;
            p18_reservation[i].len=0;
        }else if(size)remaining=true;
    }
    atomic_store_explicit(&p21_reservation_seen,remaining,memory_order_release);
    pthread_mutex_unlock(&p18_reservation_mu);
    if(exact)atomic_fetch_add_explicit(&p18_owned_candidates,1,memory_order_relaxed);
}
static bool r49_maps_validate(uintptr_t src,uintptr_t dst,size_t len,bool alias,
                              bool *source_ok,bool *target_ok){
    if(!len||src>UINTPTR_MAX-len||dst>UINTPTR_MAX-len)return false;
    int fd=open("/proc/self/maps",O_RDONLY|O_CLOEXEC);
    if(fd<0)return false;
    /* P3's larger window did not improve measured validation latency.
     * Restore P2's bounded stack path, retaining fail-closed validation. */
    /* P18: 4 KiB kernel seq_file reads are unavoidable on this kernel.
     * Keep the small stack buffer and bounded prefix parser; never reuse
     * a prior snapshot as proof of an externally owned reservation. */
    char chunk[4096],line[96];size_t used=0;
    bool read_failed=false;
    uint64_t bytes=0,calls=0;
    /* P40: with the host's file-backed pools, a placement target can be a
     * shared, non-executable piece of the pool's file (118.40.25 TOTK log:
     * "VMA validation failed: source=1 target=0", then a 252 MiB pool the
     * GPU did not see). P42: shader-code pools too, the host's default
     * (mc7_fb_shared_target). */
    bool shared_target=mc7_fb_shared_target();
    struct mc7_maps_scan scan={.src=src,.src_end=src+len,.covered=dst,.dst_end=dst+len,
        .alias=alias,.source_ok=*source_ok,.target_ok=*target_ok,.shared_target=shared_target};
    bool stop=false;
    for(;;){
        ssize_t got=read(fd,chunk,sizeof(chunk));
        if(got<0&&errno==EINTR)continue;
        if(got<0){read_failed=true;break;}
        if(!got)break;
        bytes+=(uint64_t)got;calls++;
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
    uint64_t scans=atomic_fetch_add_explicit(&p14_vma_scans,1,memory_order_relaxed)+1;
    uint64_t total_bytes=atomic_fetch_add_explicit(&p14_vma_read_bytes,bytes,memory_order_relaxed)+bytes;
    uint64_t total_calls=atomic_fetch_add_explicit(&p14_vma_read_calls,calls,memory_order_relaxed)+calls;
    if(scans==1||!(scans&127u))LOGI("P18 VMA scan cost scans=%llu read_bytes=%llu read_calls=%llu (fresh kernel view)",
        (unsigned long long)scans,(unsigned long long)total_bytes,(unsigned long long)total_calls);
    *source_ok=scan.source_ok&&!read_failed;
    *target_ok=scan.target_ok&&!scan.failed&&!read_failed;
    return *source_ok&&*target_ok;
}
static VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL bridge_gdpa(VkDevice dev, const char *name);
static pthread_mutex_t memory_lock = PTHREAD_MUTEX_INITIALIZER;
#include "mc7_heap_budget.h"
static unsigned r105_available_mib(void);
static double r106_psi_avg10(const char *path,const char *kind);
struct p76_cache;
struct tracked_device {
    struct p76_cache *p76;
    VkDevice device;
    VkPhysicalDeviceMemoryProperties memory;
    VkPhysicalDevice physical;
    bool ahb_enabled;
    bool dma_enabled;
    bool map2_enabled;
    bool bc_enabled;
    bool etc_enabled;
    bool astc_enabled,astc_decode_mode,astc_hdr_enabled;
    uint32_t probe_family;
    bool probe_etc_pending;
    bool probe_fc_blit;
    bool probe_p63_blit,probe_forced;
    VkQueue probe_queue;
    pthread_t probe_queue_thread;
    uint64_t allocation_calls;
    unsigned r54_export_known,r54_export_ok;
    bool r58_push_enabled;
    bool heap_telemetry;
    bool pipeline_feedback;
    uint64_t heap_used[VK_MAX_MEMORY_HEAPS],heap_samples,heap_untracked;
    struct tracked_device *next;
};
struct tracked_memory {
    VkDevice device;
    VkDeviceMemory memory;
    VkDeviceSize size;
    void *alias;
    size_t alias_size;
    int alias_fd; /* duplicate of validated AHB data fd; owned by bridge */
    bool ahb_export;
    bool placed_eligible,heap_accounted;
    uint32_t heap_index;
    struct tracked_memory *next;
};
static void bc_destroy_device(VkDevice dev);
static void p84_forget_device(VkDevice dev);
/* P71 (118.40.123): the device whose BC/ETC decoder is being made in the background */
static _Atomic(VkDevice) p71_bg_dev;
static void r60_desc_cleanup(VkDevice dev,VkDescriptorPool pool,bool all);
static void mc7_performance_defaults(void);
static void p39_fc_defaults_fallback(void);
/* P39: read-only inventory of Vulkan 1.4 promoted extensions on the
 * actual vendor physical device. A listed extension is NOT a core 1.4
 * feature or proof of conformance. No feature-chain mutation. */
static void p39_native_audit(VkPhysicalDevice pd,
    PFN_vkGetPhysicalDeviceProperties prop,
    PFN_vkEnumerateDeviceExtensionProperties en){
    static atomic_uint reports;
    if(!prop||!en||atomic_fetch_add_explicit(&reports,1,memory_order_relaxed)>=2)return;
    VkPhysicalDeviceProperties p={0};prop(pd,&p);
    LOGI("P39 native API=%u.%u.%u headers_patch=%u gpu=%.255s; no core promotion",
        VK_VERSION_MAJOR(p.apiVersion),VK_VERSION_MINOR(p.apiVersion),
        VK_VERSION_PATCH(p.apiVersion),VK_HEADER_VERSION,p.deviceName);
    uint32_t n=0;
    if(en(pd,NULL,&n,NULL)!=VK_SUCCESS||!n||n>4096)return;
    VkExtensionProperties *ex=calloc(n,sizeof(*ex));
    if(!ex)return;
    if(en(pd,NULL,&n,ex)==VK_SUCCESS){
        const char *const names[]={
            "VK_KHR_maintenance5","VK_KHR_maintenance6",
            "VK_KHR_map_memory2","VK_KHR_dynamic_rendering_local_read",
            "VK_KHR_shader_float_controls2","VK_KHR_shader_subgroup_rotate",
            "VK_KHR_shader_expect_assume","VK_KHR_push_descriptor",
            "VK_KHR_pipeline_binary","VK_KHR_line_rasterization",
            "VK_KHR_index_type_uint8","VK_KHR_vertex_attribute_divisor",
            "VK_KHR_load_store_op_none","VK_EXT_host_image_copy",
            "VK_EXT_pipeline_robustness","VK_EXT_pipeline_protected_access",
            "VK_KHR_global_priority"
        };
        for(size_t j=0;j<sizeof(names)/sizeof(names[0]);j++){
            bool present=false;
            for(uint32_t i=0;i<n;i++)if(!strcmp(names[j],ex[i].extensionName)){present=true;break;}
            LOGI("P39 native extension %s listed=%d (feature enablement not implied)",names[j],present);
        }
    }
    free(ex);
}

static unsigned r47_astc_mask(void);
#include "mc7_p99_scene_size.h"
#include "mc7_p1_host.h"
#include "mc7_peanut_gpt.h"
#include "mc7_dual_spv.h"
#include "mc7_p33_budget.h"
#include "mc7_p38_budget.h"
static atomic_bool p38_fc_pressure;
static atomic_bool p40_fc_replay_affinity;
static _Atomic(VkDevice) r32_etc_passed_device;
static _Atomic(VkDevice) p40_fc_etc_device;
static atomic_uint p40_fc_etc_blit_modes;
/* P63: the decode blits (ETC image into a decoded copy of the same BC
 * texture) for the other P63 titles, without FC 27's traced shape rules. */
static _Atomic(VkDevice) p63_blit_device;
static _Atomic(VkDevice) r35_etc_inplace_device;
static atomic_uint r42_etc_runtime_modes;
static _Atomic(VkDevice) r44_astc_device;
/* The texture probe owns the global mode masks for one live device.
 * Release ownership on destruction so a recreated device is probed too. */
static _Atomic(VkDevice) r31_probe_owner;
static atomic_uint r45_astc_modes,r45_astc_inplace;
static void r31_probe_etc(VkDevice dev,VkPhysicalDevice pd,VkQueue queue,uint32_t family,const VkPhysicalDeviceMemoryProperties *mp);
static unsigned p40_fc_etc_blit_caps(VkDevice dev,VkPhysicalDevice pd,uint32_t family);
static struct tracked_device *devices;
static struct tracked_memory *memories[4096];
static unsigned memory_bucket(VkDevice dev, VkDeviceMemory mem)
{
    uint64_t h=(uint64_t)(uintptr_t)mem ^ (uint64_t)(uintptr_t)dev;
    h ^= h >> 33; h *= UINT64_C(0xff51afd7ed558ccd); h ^= h >> 33;
    return (unsigned)(h & 4095u);
}

#include "mc7_p150_shadow_size.h"
static PFN_vkVoidFunction vendor_device_proc(VkDevice device, const char *name)
{
    PFN_vkGetDeviceProcAddr fn = atomic_load(&native_gdpa);
    return fn ? p150_route(name, fn(device, name), p1_title("/0100C49025D3E000")) : NULL;   /* P150 (118.40.234): below everything, the driver's own calls too */
}
/* Cache only internal calls with static string literals. Device destruction
 * invalidates all thread-local entries before a handle can be reused.
 * Dynamic names from the application's GDPA always use the native resolver. */
static atomic_uint_fast64_t r56_proc_epoch=1;
struct p16_proc_entry {
    VkDevice dev; const char *name; PFN_vkVoidFunction fn; uint64_t epoch;
};
static _Thread_local struct {
    struct p16_proc_entry way[2];
    unsigned next;
} r56_proc_cache[64];
static inline PFN_vkVoidFunction r56_cached_proc(VkDevice dev,const char *literal){
    uintptr_t key=(uintptr_t)literal;
    unsigned slot=(unsigned)((key^(key>>6)^(key>>12))&63u);
    uint64_t epoch=atomic_load_explicit(&r56_proc_epoch,memory_order_acquire);
    unsigned victim=r56_proc_cache[slot].next;
    for(unsigned i=0;i<2;i++){
        struct p16_proc_entry *e=&r56_proc_cache[slot].way[i];
        if(e->epoch==epoch&&e->dev==dev&&e->name==literal&&e->fn){
            r56_proc_cache[slot].next=i^1u;
            return e->fn;
        }
        if(e->epoch!=epoch||!e->fn)victim=i;
    }
    PFN_vkVoidFunction fn=vendor_device_proc(dev,literal);
    if(fn){
        r56_proc_cache[slot].way[victim]=(struct p16_proc_entry){dev,literal,fn,epoch};
        r56_proc_cache[slot].next=victim^1u;
    }
    return fn;
}
#include "mc7_p93_malisx2.h"
#include "mc7_p76_pipeline_cache.h"
/* Only known NXNative application directories, private owner-checked.
 * Never use arbitrary game paths or storage permissions. */
static int p76_open_dir(void){
    static const char *const pkgs[]={"dev.nxnative.android.peanuts","dev.peanuts.app","dev.asterwake.android","dev.nxnative.peanutmali.mc7","dev.nxnative.peanutmali.gpt"};
    uid_t uid=getuid();char path[192];
    for(unsigned i=0;i<sizeof pkgs/sizeof pkgs[0];i++){
        snprintf(path,sizeof path,"/data/user/%u/%s/cache",(unsigned)(uid/100000u),pkgs[i]);
        int parent=open(path,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
        if(parent<0)continue;
        struct stat st;
        if(fstat(parent,&st)||st.st_uid!=uid){close(parent);continue;}
        char sub[64];(void)p93_cache_dirname(getenv("DM_TEMP"),sub);
        if(mkdirat(parent,sub,0700)&&errno!=EEXIST){close(parent);continue;}
        int dir=openat(parent,sub,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
        close(parent);
        if(dir<0)continue;
        if(fstat(dir,&st)||st.st_uid!=uid||(st.st_mode&077)){close(dir);continue;}
        return dir;
    }
    return -1;
}
static void p83_pressure_observe(unsigned available);
static bool p76_memory_ok(void){
    unsigned available=r105_available_mib();p83_pressure_observe(available);
    return available>=768;
}
static void p76_start_device(struct tracked_device *d){
    const char *temp=getenv("DM_TEMP"),*build=getenv("DM_BUILD_COMMIT");
    PFN_vkGetPhysicalDeviceProperties props=atomic_load(&p35_native_props);
    if(!temp||temp[0]!='/'||!build||!*build||!props)return;
    VkPhysicalDeviceProperties real={0};props(d->physical,&real);
    if(real.vendorID!=0x13b5u||!strstr(real.deviceName,"G720"))return;
    if(!p76_memory_ok()){LOGI("P76 pipeline cache skipped under memory pressure");return;}
    int dir=p76_open_dir();
    if(dir<0){LOGI("P76 private pipeline cache unavailable (original calls preserved)");return;}
    d->p76=p76_new(dir,d->device,&real,
        (PFN_vkCreatePipelineCache)r56_cached_proc(d->device,"vkCreatePipelineCache"),
        (PFN_vkGetPipelineCacheData)r56_cached_proc(d->device,"vkGetPipelineCacheData"),
        (PFN_vkDestroyPipelineCache)r56_cached_proc(d->device,"vkDestroyPipelineCache"),p76_memory_ok);
    LOGI("P93 private Vulkan cache per-title %s loaded=%zu background=%d",
        d->p76?"ready":"unavailable",d->p76?d->p76->loaded:0,d->p76&&d->p76->started);
}
static struct p76_cache *p76_find(VkDevice dev){
    struct p76_cache *p=NULL;
    pthread_mutex_lock(&memory_lock);
    for(struct tracked_device *d=devices;d;d=d->next)if(d->device==dev){p=d->p76;break;}
    pthread_mutex_unlock(&memory_lock);
    return p; /* Vulkan externally synchronizes destruction of the device. */
}
static void p76_stop_device(VkDevice dev){
    struct p76_cache *p=p76_find(dev);
    if(!p)return;
    LOGI("P76 private cache pipelines=%llu contention fallback=%llu compile calls over 16.67ms=%llu",
        (unsigned long long)atomic_load(&p->built),(unsigned long long)atomic_load(&p->contention),
        (unsigned long long)atomic_load(&p->slow_calls));
    pthread_mutex_lock(&memory_lock);
    for(struct tracked_device *d=devices;d;d=d->next)if(d->device==dev){d->p76=NULL;break;}
    pthread_mutex_unlock(&memory_lock);
    p76_delete(p);
}
static void p76_log_compile(struct p76_cache *p,uint64_t start,uint32_t n,VkResult r,const char *kind){
    if(!p||!start)return;
    uint64_t end=r101_now_us();if(end<start||end-start<16667)return;
    uint64_t slow=atomic_fetch_add_explicit(&p->slow_calls,1,memory_order_relaxed)+1;
    if(slow<=8||!(slow&255u))LOGI("P76 %s pipeline cache path: %.2f ms n=%u result=%d slow_calls=%llu",
        kind,(double)(end-start)/1000.0,n,r,(unsigned long long)slow);
}
static VkResult p76_compute_call(PFN_vkCreateComputePipelines f,VkDevice dev,VkPipelineCache cache,
    uint32_t n,const VkComputePipelineCreateInfo *info,const VkAllocationCallbacks *a,VkPipeline *out){
    if(!f)return VK_ERROR_INITIALIZATION_FAILED;
    if(cache||!n||!info)return f(dev,cache,n,info,a,out);
    struct p76_cache *p=p76_find(dev);
    for(uint32_t i=0;p&&i<n;i++)if(!p76_cacheable(info[i].flags,info[i].pNext))p=NULL;
    VkPipelineCache selected=p76_acquire(p,cache);
    uint64_t start=selected?r101_now_us():0;
    VkResult r=f(dev,selected,n,info,a,out);
    p76_release(p,selected,cache,r,n);
    p76_log_compile(p,start,n,r,"compute");return r;
}
static VKAPI_ATTR VkResult VKAPI_CALL p76_graphics(VkDevice dev,VkPipelineCache cache,
    uint32_t n,const VkGraphicsPipelineCreateInfo *info,const VkAllocationCallbacks *a,VkPipeline *out){
    struct p76_cache *p=p76_find(dev);
    PFN_vkCreateGraphicsPipelines f=p?atomic_load(&p->graphics):NULL;
    if(!f)f=(PFN_vkCreateGraphicsPipelines)r56_cached_proc(dev,"vkCreateGraphicsPipelines");
    if(!f)return VK_ERROR_INITIALIZATION_FAILED;
    if(cache||!n||!info)return f(dev,cache,n,info,a,out);
    for(uint32_t i=0;p&&i<n;i++)if(!p76_cacheable(info[i].flags,info[i].pNext))p=NULL;
    VkPipelineCache selected=p76_acquire(p,cache);
    uint64_t start=selected?r101_now_us():0;
    VkResult r=f(dev,selected,n,info,a,out);
    p76_release(p,selected,cache,r,n);
    p76_log_compile(p,start,n,r,"graphics");return r;
}
static VKAPI_ATTR VkResult VKAPI_CALL p76_compute(VkDevice dev,VkPipelineCache cache,
    uint32_t n,const VkComputePipelineCreateInfo *info,const VkAllocationCallbacks *a,VkPipeline *out){
    struct p76_cache *p=p76_find(dev);
    PFN_vkCreateComputePipelines f=p?atomic_load(&p->compute):NULL;
    if(!f)f=(PFN_vkCreateComputePipelines)r56_cached_proc(dev,"vkCreateComputePipelines");
    return p76_compute_call(f,dev,cache,n,info,a,out);
}
static PFN_vkVoidFunction p76_route(VkDevice dev,const char *name,PFN_vkVoidFunction next){
    if(!next||!name)return next;
    bool graphics=!strcmp(name,"vkCreateGraphicsPipelines");
    if(!graphics&&strcmp(name,"vkCreateComputePipelines"))return next;
    struct p76_cache *p=p76_find(dev);
    if(!p)return next;
    if(graphics){atomic_store(&p->graphics,(PFN_vkCreateGraphicsPipelines)next);return (PFN_vkVoidFunction)p76_graphics;}
    atomic_store(&p->compute,(PFN_vkCreateComputePipelines)next);return (PFN_vkVoidFunction)p76_compute;
}
#include "mc7_p77_barriers.h"
static _Atomic(PFN_vkCmdPipelineBarrier) p77_bar;
static _Atomic(PFN_vkCmdPipelineBarrier2) p77_bar2,p77_bar2khr;
static atomic_uint_fast64_t p77_saved;
static VKAPI_ATTR void VKAPI_CALL p77_barrier(VkCommandBuffer cb,VkPipelineStageFlags src,VkPipelineStageFlags dst,
    VkDependencyFlags flags,uint32_t n,const VkMemoryBarrier *mem,uint32_t nb,const VkBufferMemoryBarrier *buf,
    uint32_t ni,const VkImageMemoryBarrier *img){
    PFN_vkCmdPipelineBarrier f=atomic_load(&p77_bar);
    VkMemoryBarrier out[P77_MAX];uint32_t k=p77_legacy(mem,n,out);
    if(k<n){atomic_fetch_add_explicit(&p77_saved,n-k,memory_order_relaxed);mem=out;}
    if(f)f(cb,src,dst,flags,k,mem,nb,buf,ni,img);
}
static void p77_barrier2_impl(PFN_vkCmdPipelineBarrier2 f,VkCommandBuffer cb,const VkDependencyInfo *info){
    if(!f)return;
    if(!info||info->pNext||info->sType!=VK_STRUCTURE_TYPE_DEPENDENCY_INFO){f(cb,info);return;}
    VkMemoryBarrier2 out[P77_MAX];uint32_t k=p77_sync2(info->pMemoryBarriers,info->memoryBarrierCount,out);
    if(k==info->memoryBarrierCount){f(cb,info);return;}
    VkDependencyInfo copy=*info;copy.memoryBarrierCount=k;copy.pMemoryBarriers=out;
    atomic_fetch_add_explicit(&p77_saved,info->memoryBarrierCount-k,memory_order_relaxed);f(cb,&copy);
}
static VKAPI_ATTR void VKAPI_CALL p77_barrier2(VkCommandBuffer cb,const VkDependencyInfo *info){
    p77_barrier2_impl(atomic_load(&p77_bar2),cb,info);
}
static VKAPI_ATTR void VKAPI_CALL p77_barrier2_khr(VkCommandBuffer cb,const VkDependencyInfo *info){
    p77_barrier2_impl(atomic_load(&p77_bar2khr),cb,info);
}
static PFN_vkVoidFunction p77_route(VkDevice dev,const char *name,PFN_vkVoidFunction next){
    if(!name||!next)return next;
    bool legacy=!strcmp(name,"vkCmdPipelineBarrier"),core=!strcmp(name,"vkCmdPipelineBarrier2");
    if(!legacy&&!core&&strcmp(name,"vkCmdPipelineBarrier2KHR"))return next;
    if(!p76_find(dev))return next;
    /* Never replace an existing dispatch target with a different one:
     * command buffers routed for the first device keep their original ABI. */
    if(legacy){
        PFN_vkCmdPipelineBarrier f=NULL,target=(PFN_vkCmdPipelineBarrier)next;
        if(atomic_compare_exchange_strong(&p77_bar,&f,target)||f==target)return (PFN_vkVoidFunction)p77_barrier;
    }else{
        _Atomic(PFN_vkCmdPipelineBarrier2) *slot=core?&p77_bar2:&p77_bar2khr;
        PFN_vkCmdPipelineBarrier2 f=NULL,target=(PFN_vkCmdPipelineBarrier2)next;
        if(atomic_compare_exchange_strong(slot,&f,target)||f==target)
            return core?(PFN_vkVoidFunction)p77_barrier2:(PFN_vkVoidFunction)p77_barrier2_khr;
    }
    return next;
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
#include "mc7_p126_free_constants.h"
static bool nx_compat_mode(void);
static atomic_bool p140_records;   /* the device was made with scalarBlockLayout by us (P140) */
/* P5: report native extension availability and actual enablement separately.
 * Never add a name to the advertised extension list. Only query once per
 * successful reviewed-host device; an unavailable inventory is not support. */
static void p5_ext_audit(VkPhysicalDevice pd,const VkDeviceCreateInfo *ci){
    static const char *const targets[]={
        "VK_KHR_push_descriptor","VK_EXT_graphics_pipeline_library",
        "VK_EXT_descriptor_buffer","VK_EXT_memory_budget",
        "VK_EXT_map_memory_placed","VK_EXT_vertex_input_dynamic_state",
        "VK_EXT_image_compression_control","VK_EXT_pipeline_creation_cache_control",
        "VK_EXT_robustness2","VK_KHR_robustness2","VK_EXT_extended_dynamic_state3",
        "VK_EXT_pipeline_creation_feedback","VK_KHR_maintenance6",
        "VK_KHR_load_store_op_none","VK_EXT_subpass_merge_feedback",
        /* Native interop and rendering features relevant to ANGLE/Dawn.
         * Inventory only: do not advertise unsupported extensions. */
        "VK_ANDROID_external_memory_android_hardware_buffer",
        "VK_KHR_external_memory_fd","VK_KHR_external_semaphore_fd",
        "VK_KHR_sampler_ycbcr_conversion","VK_KHR_timeline_semaphore",
        "VK_KHR_synchronization2","VK_KHR_dynamic_rendering",
        "VK_EXT_swapchain_maintenance1","VK_EXT_host_image_copy"
    };
    PFN_vkEnumerateDeviceExtensionProperties en=atomic_load(&native_enum_ext);
    uint32_t n=0;
    if(!en||en(pd,NULL,&n,NULL)!=VK_SUCCESS||!n||n>4096)return;
    VkExtensionProperties *list=calloc(n,sizeof(*list));if(!list)return;
    if(en(pd,NULL,&n,list)!=VK_SUCCESS){free(list);return;}
    for(size_t i=0;i<sizeof(targets)/sizeof(targets[0]);i++){
        bool available=false,enabled=false;
        for(uint32_t j=0;j<n;j++)if(!strcmp(list[j].extensionName,targets[i])){available=true;break;}
        for(uint32_t j=0;j<ci->enabledExtensionCount;j++)if(!strcmp(ci->ppEnabledExtensionNames[j],targets[i])){enabled=true;break;}
        LOGI("P5 extension %s native=%d enabled=%d",targets[i],available,enabled);
    }
    /* Query feature bits, not just names. Only attach structures for
     * extensions enumerated by the physical device. Never synthesize bits. */
    bool gpl=false,db=false,rb=false;
    for(uint32_t j=0;j<n;j++){
        const char *e=list[j].extensionName;
        if(!strcmp(e,"VK_EXT_graphics_pipeline_library"))gpl=true;
        if(!strcmp(e,"VK_EXT_descriptor_buffer"))db=true;
        if(!strcmp(e,"VK_EXT_robustness2")||!strcmp(e,"VK_KHR_robustness2"))rb=true;
    }
    PFN_vkGetPhysicalDeviceFeatures2 q=atomic_load(&native_features2);
    if(q){
        VkPhysicalDeviceFeatures2 features={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
        VkPhysicalDeviceGraphicsPipelineLibraryFeaturesEXT g={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_GRAPHICS_PIPELINE_LIBRARY_FEATURES_EXT};
        VkPhysicalDeviceDescriptorBufferFeaturesEXT b={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DESCRIPTOR_BUFFER_FEATURES_EXT};
        VkPhysicalDeviceRobustness2FeaturesEXT r={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ROBUSTNESS_2_FEATURES_EXT};
        if(gpl){g.pNext=features.pNext;features.pNext=&g;}
        if(db){b.pNext=features.pNext;features.pNext=&b;}
        if(rb){r.pNext=features.pNext;features.pNext=&r;}
        q(pd,&features);
        LOGI("P7 native feature audit GPL=%u descriptorBuffer=%u robustBuffer2=%u robustImage2=%u nullDescriptor=%u",
            g.graphicsPipelineLibrary,b.descriptorBuffer,r.robustBufferAccess2,r.robustImageAccess2,r.nullDescriptor);
    }
    free(list);
}
#include "mc7_native_extensions.h"
/* P40 Hogwarts: the vendor driver reports vertexPipelineStoresAndAtomics
 * false, so the host's texture-pool read feedback skips vertex stages and a
 * texture only a vertex shader reads through the pool is never made (8
 * "[RED] texture pool reads ... vertexPipelineStoresAndAtomics" modules in
 * every 118.40.2x Hogwarts log; PanVK, which reports it, drew the scene's
 * lighting right on this phone). Those stores only OR bits into the read
 * bitmap, which a repeated vertex invocation cannot change. Report the
 * feature to the host for Hogwarts and strip it from the vendor device.
 * MC7_VTX_STORES=0 turns it off. */
static _Atomic(PFN_vkGetPhysicalDeviceFeatures2) p40_native_feat2;
static atomic_bool p40_vtx_real_known,p40_vtx_real;
static bool p40_vtx_spoof(void){
    const char *o=getenv("MC7_VTX_STORES");
    if(o&&!strcmp(o,"0"))return false;
    return nx_compat_mode()&&p40_hogwarts_host(getenv("DM_BUILD_COMMIT"));
}
/* P40: push descriptors emulated by the bridge (mc7_push_emu.h) for the
 * titles whose logs show copies left unmirrored for want of them: Hogwarts
 * and FC 27 on host 663e598b3c93. MC7_PUSH_EMU=0 turns it off; the native
 * push experiment (MC7_NATIVE_PUSH=1) takes precedence. */
/* P40: feedback loop emulation (mc7_fbl_emu.h), Hogwarts only.
 * MC7_FBL_EMU=0 turns it off. */
#include "mc7_nan_guard.h"
/* P40: fragment-output NaN guard (mc7_nan_guard.h) for Hogwarts: the
 * 118.40.35 scan found fragment 56aa7ed34e604447 writing NaN on this
 * compiler. MC7_NAN_GUARD=0 turns it off. */
static bool p40_nan_guard_on(void){
    /* 118.40.36 left the shadows as they were at 33-40 fps: opt-in now.
     * 118.40.121: on by default for FC 27 on the 0.1.11 family (0.1.11,
     * 2.0). Its field light still flickered a little with P40's bit tests
     * and P66: those keep the NaN rules, they do not stop a NaN made on this
     * GPU from reaching the light and exposure targets (MaliPeanutGPT's scan:
     * fragment b8e5d704c13cb6e0 wrote its 256x1 target all NaN in bursts).
     * A NaN component written by a fragment shader becomes 0; the test runs
     * under P66's SignedZeroInfNanPreserve, so it is not folded away.
     * Decided once the title is known; MC7_NAN_GUARD=0 off, 1 also Hogwarts. */
    static atomic_int st=-1;
    int s=atomic_load(&st);
    if(s>=0)return s;
    if(!nx_compat_mode())return false;
    const char *o=getenv("MC7_NAN_GUARD");
    if(!getenv("DM_TEMP"))return false;   /* the title is not known yet */
    const char *host=getenv("DM_BUILD_COMMIT");
    const bool fc=p1_title("/0100C49025D3E000")&&p1_is_0111(host);
    const int v=o?strcmp(o,"0")!=0&&(fc||p40_hogwarts_host(host)):fc;
    int u=-1;
    if(atomic_compare_exchange_strong(&st,&u,v)&&(fc||o))
        LOGI("P40 NaN guard on fragment outputs (a NaN component written becomes 0): %s (%s; MC7_NAN_GUARD=0/1)",
             v?"on":"off",o?"MC7_NAN_GUARD":"FC 27 float profile");
    return atomic_load(&st);
}
#include "mc7_nan_hold.h"
/* P68 (118.40.122): NaN hold for pipelines whose colour targets are 32-bit
 * floats (mc7_nan_hold.h): FC 27's light came out brighter near the goal
 * with the guard's NaN-to-0 in its 256x1 float targets. Their fragment
 * module is made again for that pipeline from the module as the game made
 * it (kept by P41's registry), with DenormPreserve and P66 as every module,
 * and a NaN written ends the invocation: the texel keeps its last value.
 * Wherever the guard is on (FC 27 on the 0.1.11 family); MC7_NAN_HOLD=0 off,
 * 1 also without the guard. */
static bool p68_hold_on(void){
    static atomic_int st=-1;
    int v=atomic_load(&st);
    if(v>=0)return v;
    if(!getenv("DM_TEMP"))return false;   /* the title is not known yet */
    const char *e=getenv("MC7_NAN_HOLD");
    v=e?strcmp(e,"0")!=0:p40_nan_guard_on();
    int u=-1;
    if(atomic_compare_exchange_strong(&st,&u,v)&&(v||e))
        LOGI("P68 NaN hold on 32-bit float colour targets (a NaN written keeps the texel's last value): %s (MC7_NAN_HOLD=0/1)",v?"on":"off");
    return atomic_load(&st);
}
#include "mc7_shader_io.h"
#include "mc7_w15.h"
#include "mc7_cv5.h"
#include "mc7_w16.h"
#include "mc7_w17.h"
#include "mc7_w18.h"
#include "mc7_cv2_light.h"
#include "mc7_draw_diag.h"
#include "mc7_narrow_rt.h"
#include "mc7_p119_shade.h"
#include "mc7_p156_eye.h"
#include "mc7_p159_steady.h"
#include "mc7_p160_room.h"
#include "mc7_denorm.h"
#include "mc7_defer_destroy.h"
#include "mc7_tbuf_refresh.h"
#include "mc7_tbuf_mirror.h"
#include "mc7_nan_bits.h"
#include "mc7_nan_keep.h"
#include "mc7_fc169_half.h"
#include "mc7_fc172_half.h"
#include "mc7_tbuf_bits.h"
#include "mc7_tbuf_atom.h"
#include "mc7_draw_time.h"
#include "mc7_uw.h"
#include "mc7_fc_camera_scan.h"
#include "mc7_p200_fps_patch.h"
/* 118.40.118: P42's match gate also opens while P47 refreshes the crowd's rows
 * (the pack Peanuts Native 2.0 made has another crowd shader hash). */
static unsigned long long p65_crowd_refreshes(void){
    return atomic_load_explicit(&mc7_tm_st_replays,memory_order_relaxed);
}
__attribute__((constructor)) static void p65_uw_crowd_signal(void){ mc7_uw_crowd_count=p65_crowd_refreshes; }
#include "mc7_fc_bg_fill.h"
/* P192 (245): FC 27 renders 16:9 (no 20:9 camera, no ultrawide layers, no aspect plan, no stretch):
 * must also detect FC 27 at bridge_open() readiness before DM_TEMP is set (via build/profile hint)
 * so P67 does not patch main to 20:9. MC7_FC_20_9=1 restores the old 20:9 path. */
static bool p192_env_has_fc(const char *name){
    const char *v=getenv(name),*q=v?strstr(v,"/0100C49025D3E000"):NULL;
    return q&&(q[17]=='\0'||q[17]=='/');
}
static bool p192_is_fc27(void){
    if(p1_title("/0100C49025D3E000")||p192_env_has_fc("DM_SAVE")||p192_env_has_fc("DM_AOC_DIR")||
       mc7_fc27_build()||mc7_fc_camera_selected())return true;
    const char *b=mc7_fcs_build_hint();
    return b&&(!strncasecmp(b,MC7_FC_BUILD_655360,32)||!strncasecmp(b,MC7_FC_CAMERA_BUILD,32));
}
static void p192_fc_16_9(void){
    if(!p192_is_fc27())return;
    const char *k=getenv("MC7_FC_20_9");
    if(k&&!strcmp(k,"1"))return;
    setenv("MC7_FC_NATIVE_CAMERA","0",1);
    setenv("MC7_UW","0",1);
    setenv("MC7_UW_UI","0",1);
    setenv("MC7_AUTO_20_9","0",1);
    setenv("DM_VK_STRETCH","0",1);
    setenv("DM_VK_PICTURE_ASPECT","16:9",1);
    unsetenv("DM_ASPECT_PLAN");
    unsetenv("MC7_FC_CAMERA_ROWS");
    static atomic_int logged;
    if(!atomic_exchange(&logged,1))
        LOGI("P192 FC 27 16:9 forced: 20:9 camera/plan/stretch off (MC7_FC_20_9=1 restores)");
}
static void p40_fbl_features(VkPhysicalDeviceFeatures2 *f);
static bool p40_fbl_name(const char *e);
/* P80 (118.40.134, rewritten in 118.40.139): FC 27's lighting set. Three sets, one per piece of evidence:
 *   0  the Builder's baa800a (118.40.133): no feedback-loop emulation, no P66 on the 0.2.2.x host, P68 kinds without the multi-channel Inf hold. Crowd and scene
 *      colours right at 1080p (no complaint on the crowd in the 118.40.133 test); at 720p handheld the picture was "muito embranquecido".
 *   1  the handheld default of 118.40.139: baa800a's plus the Inf hold on multi-channel 32-bit float targets (mc7_nr_expand 2). The 118.40.134-136 builds put back
 *      the whole 118.40.130 set (feedback-loop emulation of classic passes with every attachment stored, P66 in every shader, B10G11R11 twins) and with it the
 *      complaints the Builder had removed those pieces for: crowd "demorando / bugada / não corrigida" and the lighting of scenes and animations. No FC log of
 *      those builds ever had a pass reopened for a draw sampling its own attachment, and the 256x1 exposure pipelines are the same 63-65 with twins in both sets:
 *      what differs for the lighting is the Inf hold of multi-channel 32-bit float targets, so that stays.
 *   2  the full 118.40.130 set (MC7_LIGHT_SET=130): feedback-loop emulation, P66 in every shader, B10G11R11 twins.
 * P94 (148): on the exact Native 0.2.2.1 FC docked path, add only the
 * Inf hold for a single multi-channel FP32 attachment. The latest user
 * reports wrong lighting at 1080p; do not change mixed MRTs, shadows,
 * the crowd mirror, render dimensions or the full 130 profile.
 * 173: docked takes set 1, the one under which the handheld white-out went
 * away; MC7_LIGHT_SET=3 brings the 148-172 docked set back.
 * Original explicit MC7_LIGHT_SET choices remain authoritative. */
#include "mc7_p94_malisx2.h"
static atomic_int p80_state=-1;
static pthread_mutex_t p80_mu=PTHREAD_MUTEX_INITIALIZER;
static int p80_mode(void){
    int v=atomic_load_explicit(&p80_state,memory_order_acquire);
    if(v>=0)return v;
    if(!nx_compat_mode()||!getenv("DM_TEMP"))return 0;
    /* Publish the attachment classification before announcing readiness;
     * concurrent render-pass and pipeline creation must not disagree. */
    pthread_mutex_lock(&p80_mu);
    v=atomic_load_explicit(&p80_state,memory_order_relaxed);
    if(v<0){
        const char *e=getenv("MC7_LIGHT_SET"),*om=getenv("DM_OPMODE");
        const bool fc=p1_title("/0100C49025D3E000");
        v=p94_light_mode(fc,p1_host_0221(getenv("DM_BUILD_COMMIT")),om,e);
        atomic_store_explicit(&mc7_nr_expand,p94_target_mode(v),memory_order_release);
        atomic_store_explicit(&p80_state,v,memory_order_release);
        if(fc)LOGI("P94 FC lighting set %d: %s (DM_OPMODE=%s, override=%s)",
            v,v==3?"148-172 docked: single FP32 target Inf hold":
            v==2?"full 130 opt-in":v==1?"hybrid (Inf hold on every multi-channel FP32 target)":"baa800a original",
            om?om:"unset",e?e:"default");
    }
    pthread_mutex_unlock(&p80_mu);
    return v;
}
/* Mode 3 deliberately leaves previous twin-selection logic unchanged. */
static bool p80_light_a(void){int v=p80_mode();return v==1||v==2;}
static bool p80_full(void){return p80_mode()==2;}
static bool p40_fbl_emu(void){
    /* 118.40.74: on by default for Hogwarts and FC 27 (MC7_FBL_EMU=0 turns it
     * off). PanVK's FC 27 log shows fragment dc446d7f52c14ea6 sampling its own
     * 1024x1024 colour attachment in 30->60 fps replay/cutscene passes while
     * the vendor Mali driver lacks the feedback-loop extensions; splitting
     * both dynamic and classic (DM_VK_CLASSIC_RP=1) passes flushes the tile
     * buffer before self-sampling draws. 118.40.134: FC 27 only with the P80 handheld set. */
    const char *o=getenv("MC7_FBL_EMU");
    if(o&&!strcmp(o,"0"))return false;
    const char *b=getenv("DM_BUILD_COMMIT");
    /* 118.40.139: FC 27 only with MC7_FBL_EMU=1 or the full 130 set (MC7_LIGHT_SET=130): in the 118.40.134-136 tests it never reopened a pass, stored every attachment of
     * every classic single-subpass pass, and came with the crowd and scene-lighting complaints the Builder's baa800a had removed it for */
    bool on=nx_compat_mode()&&(p40_hogwarts_host(b)||(p40_fc_etc_host(b)&&(p80_full()||(o&&!strcmp(o,"1")))));
    static atomic_bool said;
    if(on&&!atomic_exchange(&said,true))LOGI("P41 feedback loop emulation: on (Hogwarts; FC 27 with MC7_FBL_EMU=1 or MC7_LIGHT_SET=130; MC7_FBL_EMU=0 off); every attachment stored (MC7_FBL_STORE=0 keeps the host's), pass reopened before each self-sampling draw");
    return on;
}
static bool p40_push_emu(void){
    const char *o=getenv("MC7_PUSH_EMU");
    if(o&&!strcmp(o,"0"))return false;
    const char *b=getenv("DM_BUILD_COMMIT"),*np=getenv("MC7_NATIVE_PUSH");
    if(np&&!strcmp(np,"1"))return false;
    return nx_compat_mode()&&(p40_hogwarts_host(b)||p40_fc_etc_host(b));
}
static VKAPI_ATTR void VKAPI_CALL p40_features2(VkPhysicalDevice pd,VkPhysicalDeviceFeatures2 *f){
    PFN_vkGetPhysicalDeviceFeatures2 q=atomic_load(&p40_native_feat2);
    if(!q)return;
    q(pd,f);
    if(!f)return;
    if(!atomic_load(&p40_vtx_real_known)){
        atomic_store(&p40_vtx_real,f->features.vertexPipelineStoresAndAtomics!=VK_FALSE);
        atomic_store(&p40_vtx_real_known,true);
    }
    if(p40_fbl_emu())p40_fbl_features(f);
    mc7_fc_vin_features(f);   /* P42 (118.40.78): FC 27 without dynamic vertex input */
    if(!f->features.vertexPipelineStoresAndAtomics&&p40_vtx_spoof()){
        f->features.vertexPipelineStoresAndAtomics=VK_TRUE;
        static atomic_uint reported;
        if(atomic_fetch_add(&reported,1)<2)LOGI("P40 Hogwarts vertexPipelineStoresAndAtomics reported to the host (vendor=0; MC7_VTX_STORES=0 disables)");
    }
}

static void p106_features(const VkDeviceCreateInfo *ci);   /* what P106 may keep, below */
#include "mc7_tex_probe_guard.h"
static _Atomic(PFN_vkGetPhysicalDeviceQueueFamilyProperties) r31_queue_props;   /* mc7_etc_probe.h */
static VKAPI_ATTR VkResult VKAPI_CALL bridge_create_device(
    VkPhysicalDevice pd, const VkDeviceCreateInfo *info,
    const VkAllocationCallbacks *alloc, VkDevice *out)
{
    PFN_vkCreateDevice create = (PFN_vkCreateDevice)atomic_load(&native_create_device);
    PFN_vkGetPhysicalDeviceMemoryProperties props = atomic_load(&native_memory_props);
    if (!create) return VK_ERROR_INITIALIZATION_FAILED;
    /* Only NX needs the memory/export compatibility bridge. Other apps
     * must see the unmodified vendor device and feature chain. */
    if(!nx_compat_mode())return create(pd,info,alloc,out);
    p106_features(info);
    /* P40: the emulated feedback-loop extensions stay off the vendor device. */
    VkDeviceCreateInfo fbl_info;const char *fbl_names[256];
    if(p40_fbl_emu()&&info->enabledExtensionCount<=256){
        uint32_t m=0;
        for(uint32_t i=0;i<info->enabledExtensionCount;i++)
            if(!p40_fbl_name(info->ppEnabledExtensionNames[i]))fbl_names[m++]=info->ppEnabledExtensionNames[i];
        if(m!=info->enabledExtensionCount){
            fbl_info=*info;fbl_info.enabledExtensionCount=m;fbl_info.ppEnabledExtensionNames=fbl_names;info=&fbl_info;
            LOGI("P40 feedback loop emulation on: extensions reported to the host, kept from the vendor device (MC7_FBL_EMU=0 disables)");
        }
    }
    /* P40: never hand the vendor driver the reported-only feature. */
    VkDeviceCreateInfo vtx_info;VkPhysicalDeviceFeatures2 vtx_f2;VkPhysicalDeviceFeatures vtx_f1;
    if(p40_vtx_spoof()&&atomic_load(&p40_vtx_real_known)&&!atomic_load(&p40_vtx_real)){
        const VkBaseInStructure *head=(const VkBaseInStructure *)info->pNext;
        bool strip=false;
        vtx_info=*info;
        if(head&&head->sType==VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2&&
           ((const VkPhysicalDeviceFeatures2 *)head)->features.vertexPipelineStoresAndAtomics){
            vtx_f2=*(const VkPhysicalDeviceFeatures2 *)head;
            vtx_f2.features.vertexPipelineStoresAndAtomics=VK_FALSE;
            vtx_info.pNext=&vtx_f2;strip=true;
        }
        if(info->pEnabledFeatures&&info->pEnabledFeatures->vertexPipelineStoresAndAtomics){
            vtx_f1=*info->pEnabledFeatures;
            vtx_f1.vertexPipelineStoresAndAtomics=VK_FALSE;
            vtx_info.pEnabledFeatures=&vtx_f1;strip=true;
        }
        if(strip){info=&vtx_info;LOGI("P40 Hogwarts vertexPipelineStoresAndAtomics kept from the vendor device");}
    }
    bool ahb=false, dma=false, fd=false, map2=false, push_desc=false,feedback=false;
    bool have_ahb=false, have_dma=false, have_fd=false, have_astc=false, astc_ext=false, have_rule=false;
    for (uint32_t i=0;i<info->enabledExtensionCount;i++) {
        const char *n=info->ppEnabledExtensionNames[i];
        if (!strcmp(n,VK_ANDROID_EXTERNAL_MEMORY_ANDROID_HARDWARE_BUFFER_EXTENSION_NAME)) ahb=true;
        if (!strcmp(n,VK_EXT_EXTERNAL_MEMORY_DMA_BUF_EXTENSION_NAME)) dma=true;
        if (!strcmp(n,VK_KHR_EXTERNAL_MEMORY_FD_EXTENSION_NAME)) fd=true;
        if (!strcmp(n,VK_KHR_MAP_MEMORY_2_EXTENSION_NAME)) map2=true;
        if (!strcmp(n,VK_KHR_PUSH_DESCRIPTOR_EXTENSION_NAME)) push_desc=true;
        if (!strcmp(n,VK_EXT_PIPELINE_CREATION_FEEDBACK_EXTENSION_NAME)) feedback=true;
        if (!strcmp(n,VK_EXT_ASTC_DECODE_MODE_EXTENSION_NAME)) astc_ext=true;
    }
    bool fc_title=p1_title("/0100C49025D3E000");
    PFN_vkEnumerateDeviceExtensionProperties en=atomic_load(&native_enum_ext);
    const char *p8_opt=getenv("MC7_NATIVE_EXTENSIONS");
    bool p8=p1_reviewed_host(getenv("DM_BUILD_COMMIT"))&&(!p8_opt||strcmp(p8_opt,"0"));
    bool p8_available[P8_EXT_COUNT]={0};
    uint32_t count=0;
    /* malisx2 exposes ASTC decode mode independently of memory import.
     * Query the installed vendor's capability even without MapMemory2. */
    const bool astc_inventory=nx_compat_mode()&&mc7_cv2_texture_profile(getenv("DM_BUILD_COMMIT"))&&!astc_ext;
    if ((map2||p8||astc_inventory) && en && en(pd,NULL,&count,NULL)==VK_SUCCESS && count && count<4096) {
        VkExtensionProperties *ex=calloc(count,sizeof(*ex));
        if (ex && en(pd,NULL,&count,ex)==VK_SUCCESS)
            for (uint32_t i=0;i<count;i++) {
                if (!strcmp(ex[i].extensionName,VK_ANDROID_EXTERNAL_MEMORY_ANDROID_HARDWARE_BUFFER_EXTENSION_NAME)) have_ahb=true;
                if (!strcmp(ex[i].extensionName,VK_EXT_EXTERNAL_MEMORY_DMA_BUF_EXTENSION_NAME)) have_dma=true;
                if (!strcmp(ex[i].extensionName,VK_KHR_EXTERNAL_MEMORY_FD_EXTENSION_NAME)) have_fd=true;
                if (!strcmp(ex[i].extensionName,VK_EXT_ASTC_DECODE_MODE_EXTENSION_NAME)) have_astc=true;
                if (!strcmp(ex[i].extensionName,P126_EXT)) have_rule=true;
                if(p8)for(size_t j=0;j<P8_EXT_COUNT;j++)
                    if(!strcmp(ex[i].extensionName,p8_extensions[j]))p8_available[j]=true;
            }
        free(ex);
    }
    VkDeviceCreateInfo ci=*info;
    const char **names=NULL;
    bool add_ahb=map2 && !ahb && have_ahb;
    bool add_dma=map2 && !dma && have_dma && (fd || have_fd);
    bool add_fd=add_dma && !fd;
    const char *astc_switch=getenv("MC7_ASTC"),*decode_switch=getenv("MC7_ASTC_DECODE_MODE");
    const char *astc_host=getenv("DM_BUILD_COMMIT");
    const bool cv7_astc_only=nx_compat_mode()&&mc7_cv2_texture_profile(astc_host);
    bool astc_requested=!mc7_db114_tex()&&(cv7_astc_only||(nx_compat_mode()&&astc_host&&!strcmp(astc_host,"21d8242068b9")&&(!astc_switch||strcmp(astc_switch,"0"))&&r47_astc_mask()!=0));
    bool add_astc=astc_requested&&have_astc&&!astc_ext&&(!decode_switch||strcmp(decode_switch,"0"));
    /* 240: leave Sparking! ZERO's fragment UBO behaviour at the device default.
     * A pre-existing FC override must not opt another title out of bounds checks. */
    const bool arena_title=mc7_db114();
    const bool free_title=fc_title&&!arena_title;
    bool rule=!p8_has_ext(info,P126_EXT)&&p126_ask(pd,free_title,have_rule,atomic_load(&native_features2),getenv("MC7_FC_UB_FREE")),ruled=false;   /* P126 */
    VkPhysicalDevicePipelineRobustnessFeaturesEXT rule_f={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PIPELINE_ROBUSTNESS_FEATURES_EXT,.pipelineRobustness=VK_TRUE};
    if ((add_ahb||add_dma||add_astc||p8||rule) && info->enabledExtensionCount<4096) {
        names=calloc(info->enabledExtensionCount+5+P8_EXT_COUNT,sizeof(*names));
        if (names) {
            for (uint32_t i=0;i<info->enabledExtensionCount;i++) names[i]=info->ppEnabledExtensionNames[i];
            if (add_fd) names[ci.enabledExtensionCount++]=VK_KHR_EXTERNAL_MEMORY_FD_EXTENSION_NAME;
            if (add_dma) names[ci.enabledExtensionCount++]=VK_EXT_EXTERNAL_MEMORY_DMA_BUF_EXTENSION_NAME;
            if (add_ahb) names[ci.enabledExtensionCount++]=VK_ANDROID_EXTERNAL_MEMORY_ANDROID_HARDWARE_BUFFER_EXTENSION_NAME;
            if (add_astc) names[ci.enabledExtensionCount++]=VK_EXT_ASTC_DECODE_MODE_EXTENSION_NAME;
            if (rule) names[ci.enabledExtensionCount++]=P126_EXT;
            ci.ppEnabledExtensionNames=names;
            if(p8)p8_add_exts(&ci,names,p8_available);
        }
    }
    /* NXNative explicitly disables these core robustness features. Clone
     * its known feature-chain prefix and enable only native supported bits.
     * Do not mutate the caller's const data or modify unrelated extensions. */
    const VkBaseInStructure *h=(const VkBaseInStructure *)ci.pNext;
    VkPhysicalDeviceFeatures2 c2={0},supported={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
    VkPhysicalDeviceVulkan11Features c11={0};
    VkPhysicalDeviceVulkan12Features c12={0};
    VkPhysicalDeviceVulkan13Features c13={0},s13={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
    VkPhysicalDeviceVulkan11Features s11={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES};
    VkPhysicalDeviceVulkan12Features s12={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
    VkPhysicalDeviceImageCompressionControlFeaturesEXT ic={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_IMAGE_COMPRESSION_CONTROL_FEATURES_EXT};
    VkPhysicalDeviceSubpassMergeFeedbackFeaturesEXT sm={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBPASS_MERGE_FEEDBACK_FEATURES_EXT};
    VkPhysicalDeviceMaintenance6FeaturesKHR m6={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MAINTENANCE_6_FEATURES_KHR};
    VkPhysicalDeviceExtendedDynamicState3FeaturesEXT ds3={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTENDED_DYNAMIC_STATE_3_FEATURES_EXT};
    VkPhysicalDeviceExtendedDynamicState3FeaturesEXT ds3_enable={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTENDED_DYNAMIC_STATE_3_FEATURES_EXT};
    bool robust=false;
    if(nx_compat_mode()){
        if(mc7_cv6_performance(getenv("DM_BUILD_COMMIT")))
            LOGI("CV2P11 host policy giveback=%s texture_memo=%s vin=%s stamp=%s upload_helpers=%s; native resolution and fences retained",
                 getenv("DM_VK_GIVEBACK_ASYNC")?getenv("DM_VK_GIVEBACK_ASYNC"):"host",
                 getenv("DM_VK_TEX_MEMO"),getenv("DM_VK_VIN_SKIP"),getenv("DM_VK_DRV_STAMP"),getenv("DM_VK_UPLOAD_MT"));
        if(mc7_w5_witcher_defaults(getenv("DM_BUILD_COMMIT")))
            LOGI("CV2P11 Witcher native camera or 4.04b projected 20:9, other builds Fit, no Stretch; native atomics, stock dead-image sweep=%s, ADPF span=%s",getenv("DM_VK_IMG_DEAD"),getenv("DM_VK_ADPF_SPAN")?getenv("DM_VK_ADPF_SPAN"):"host");
        if(mc7_w6_witcher(getenv("DM_BUILD_COMMIT")))
            LOGI("W16 Witcher: NaN keep=%s bit tests=%s ADPF floor=%s (native resolution, thermal protection retained)",getenv("MC7_NAN_KEEP")?getenv("MC7_NAN_KEEP"):"host",getenv("MC7_NAN_BITS")?getenv("MC7_NAN_BITS"):"host",getenv("DM_VK_GPU_FLOOR")?getenv("DM_VK_GPU_FLOOR"):"host");
        if(mc7_alt021_start(getenv("DM_BUILD_COMMIT"),r105_available_mib()))
            LOGI("MC7 b5: preserved b2 performance profile and compatible cache=%s compile_slots=%s; preserve async, textures, resolution, thermal and fences",
                getenv("DM_VK_PCACHE")?getenv("DM_VK_PCACHE"):"host",
                getenv("DM_VK_PSO_SLOTS")?getenv("DM_VK_PSO_SLOTS"):"host");
        p192_fc_16_9();
        (void)mc7_display_prepare();
    }
    const char *host_build=getenv("DM_BUILD_COMMIT"),*etc_mode=getenv("MC7_ETC_BC1");
    /* Keep the older FC host's default after R107 mixed-copy rejections.
     * The 0.1.11 FC trial still requires the native feature and GPU probes. */
    bool fc_etc=p40_fc_etc_host(host_build);
    bool etc_host=!mc7_db114()&&(fc_etc||(host_build&&!strcmp(host_build,"21d8242068b9"))||
        (p1_new_host(host_build)&&p1_title("/0100F2C0115B6000"))||p63_etc_title_host(host_build));
    bool etc_requested=!cv7_astc_only&&etc_host&&(etc_mode?strcmp(etc_mode,"0")!=0:fc_etc||!fc_title);
    if(fc_title&&!fc_etc&&!etc_mode)LOGI("R118 FC mixed-copy guard: ETC experiment off, normal BC decoder retained");
    PFN_vkGetPhysicalDeviceFeatures2 query=atomic_load(&native_features2);
    const void *original_chain=ci.pNext;
    if(nx_compat_mode()&&query&&h&&h->sType==VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2&&
       h->pNext&&h->pNext->sType==VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES&&
       h->pNext->pNext&&h->pNext->pNext->sType==VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES&&
       h->pNext->pNext->pNext&&h->pNext->pNext->pNext->sType==VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES){
        c2=*(const VkPhysicalDeviceFeatures2 *)h;
        c11=*(const VkPhysicalDeviceVulkan11Features *)h->pNext;
        c12=*(const VkPhysicalDeviceVulkan12Features *)h->pNext->pNext;
        c13=*(const VkPhysicalDeviceVulkan13Features *)h->pNext->pNext->pNext;
        supported.pNext=&s11;s11.pNext=&s12;s12.pNext=&s13;
        if(p8&&p8_has_ext(&ci,"VK_EXT_image_compression_control")){ic.pNext=s13.pNext;s13.pNext=&ic;}
        if(p8&&p8_has_ext(&ci,"VK_EXT_subpass_merge_feedback")){sm.pNext=s13.pNext;s13.pNext=&sm;}
        if(p8&&p8_has_ext(&ci,"VK_KHR_maintenance6")){m6.pNext=s13.pNext;s13.pNext=&m6;}
        if(p8&&p8_has_ext(&ci,"VK_EXT_extended_dynamic_state3")){ds3.pNext=s13.pNext;s13.pNext=&ds3;}
        query(pd,&supported);
        if(fc_title)c12.scalarBlockLayout|=s12.scalarBlockLayout;
        if(p8){
            /* Native feature enablement does not change the host's choice
             * of rendering or semaphore APIs; no new rendering commands. */
            c11.samplerYcbcrConversion|=s11.samplerYcbcrConversion;
            c12.timelineSemaphore|=s12.timelineSemaphore;
            c13.pipelineCreationCacheControl|=s13.pipelineCreationCacheControl;
            c13.synchronization2|=s13.synchronization2;
            c13.dynamicRendering|=s13.dynamicRendering;
            /* Retain the complete original tail, never duplicate sTypes. */
            if(ic.imageCompressionControl&&!p8_has_feature(original_chain,ic.sType)){ic.pNext=c13.pNext;c13.pNext=&ic;}
            if(sm.subpassMergeFeedback&&!p8_has_feature(original_chain,sm.sType)){sm.pNext=c13.pNext;c13.pNext=&sm;}
            if(m6.maintenance6&&!p8_has_feature(original_chain,m6.sType)){m6.pNext=c13.pNext;c13.pNext=&m6;}
            /* Select independent, native-supported blend state bits only.
             * Other optional state bits can depend on additional extensions
             * or core features; leave the host's own feature chain intact. */
            if(!p8_has_feature(original_chain,ds3.sType)){
                ds3_enable.extendedDynamicState3ColorBlendEnable=ds3.extendedDynamicState3ColorBlendEnable;
                ds3_enable.extendedDynamicState3ColorBlendEquation=ds3.extendedDynamicState3ColorBlendEquation;
                ds3_enable.extendedDynamicState3ColorWriteMask=ds3.extendedDynamicState3ColorWriteMask;
                if(ds3_enable.extendedDynamicState3ColorBlendEnable||
                   ds3_enable.extendedDynamicState3ColorBlendEquation||
                   ds3_enable.extendedDynamicState3ColorWriteMask){
                    ds3_enable.pNext=c13.pNext;c13.pNext=&ds3_enable;
                }
            }
        }
        /* Core robustness and descriptor update-after-bind are not always
         * simultaneously supported. Preserve caller requests, but never
         * force core robustness into an unsupported feature combination. */
        bool uab=c12.descriptorBindingUniformBufferUpdateAfterBind||
            c12.descriptorBindingStorageBufferUpdateAfterBind||
            c12.descriptorBindingUniformTexelBufferUpdateAfterBind||
            c12.descriptorBindingStorageTexelBufferUpdateAfterBind;
        bool allow_robust=!uab;
        if(uab){
            PFN_vkGetPhysicalDeviceProperties2 qp=atomic_load(&native_props2);
            if(qp){
                VkPhysicalDeviceVulkan12Properties p12={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_PROPERTIES};
                VkPhysicalDeviceProperties2 pp={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2,.pNext=&p12};
                qp(pd,&pp);
                allow_robust=p12.robustBufferAccessUpdateAfterBind;
            }
        }
        /* P40 Hogwarts/FC 27: the host turns core robustness off (Metal/macOS
         * zero-fills OOB buffer reads natively, whereas Mali CSF faults with
         * GROUP_ERROR_FATAL 0x250002c2 and deforms the crowd when buffer=0).
         * Keep image robustness host-driven (0) and re-enable buffer=1 for FC
         * (MC7_ROBUST_BUF=0 disables). */
        const char *rob_opt=getenv("MC7_ROBUST");
        bool host_robust=(p40_hogwarts_host(host_build)||fc_title)&&!(rob_opt&&!strcmp(rob_opt,"1"));
        if(host_robust)LOGI("P40 %s core robustness as the host asks: buffer=%u image=%u (MC7_ROBUST=1 forces it)",
            fc_title?"FC 27":"Hogwarts",c2.features.robustBufferAccess,c13.robustImageAccess);
        const char *rob_buf=getenv("MC7_ROBUST_BUF");
        const bool fc_buf_robust=fc_title&&!(rob_buf&&!strcmp(rob_buf,"0"));
        if(allow_robust&&(!host_robust||fc_buf_robust||arena_title))c2.features.robustBufferAccess |= supported.features.robustBufferAccess;
        if(etc_requested)c2.features.textureCompressionETC2 |= supported.features.textureCompressionETC2;
        if(astc_requested)c2.features.textureCompressionASTC_LDR |= supported.features.textureCompressionASTC_LDR;
        /* Core 1.3 HDR feature is enabled only on the reviewed chain and
         * only after independent unsigned HDR quality approval. */
        if(cv7_astc_only&&(r47_astc_mask()&0x200u))
            c13.textureCompressionASTC_HDR|=s13.textureCompressionASTC_HDR;
        if(!host_robust)c13.robustImageAccess |= s13.robustImageAccess;
        if(rule&&names&&(fc_buf_robust||!fc_title)&&c2.features.robustBufferAccess){rule_f.pNext=c13.pNext;c13.pNext=&rule_f;ruled=true;}
        c2.pNext=&c11;c11.pNext=&c12;c12.pNext=&c13;ci.pNext=&c2;
        robust=true;
    }
    const VkDeviceCreateInfo *accepted=&ci;
    VkResult r=create(pd,&ci,alloc,out);
    if(ruled&&(r==VK_ERROR_FEATURE_NOT_PRESENT||r==VK_ERROR_EXTENSION_NOT_PRESENT)){   /* P126 alone given up first */
        LOGE("P126 the device was refused with it (%d): without",r);
        c13.pNext=rule_f.pNext;ruled=false;
        for(uint32_t i=0;i<ci.enabledExtensionCount;i++)if(!strcmp(names[i],P126_EXT)){names[i]=names[--ci.enabledExtensionCount];break;}
        r=create(pd,&ci,alloc,out);
    }
    /* Retry only unsupported optional feature/extension changes; never
     * disguise device loss, OOM, or unrelated native creation failures.
     * Track the feature chain and extensions actually accepted by the HAL. */
    if(robust&&(r==VK_ERROR_FEATURE_NOT_PRESENT||r==VK_ERROR_EXTENSION_NOT_PRESENT)){
        LOGE("R118 native robustness enable failed %d; retry original feature chain",r);
        ci.pNext=original_chain;robust=false;r=create(pd,&ci,alloc,out);
    }
    if(names&&(r==VK_ERROR_FEATURE_NOT_PRESENT||r==VK_ERROR_EXTENSION_NOT_PRESENT)){
        LOGE("R118 external-memory extension enable failed: %d; retry original create info",r);
        robust=false;
        accepted=info;
        r=create(pd,info,alloc,out);
    }else if(names&&r==VK_SUCCESS){
        ahb |= add_ahb;
        dma |= add_dma;
        fd |= add_fd;
        astc_ext |= add_astc;
    }
    if(fc_title&&r==VK_SUCCESS)atomic_store(&p140_records,robust&&accepted==&ci&&ci.pNext==&c2&&c12.scalarBlockLayout);   /* P140 reads records of any size */
    if((free_title||arena_title)&&r==VK_SUCCESS){
        const bool enabled=robust&&accepted==&ci&&ci.pNext==&c2;
        p126_result(free_title&&ruled&&enabled);
        if(arena_title)LOGI("P179 DB fragment UBO override=0, buffer robustness requested by bridge=%u",
                            (unsigned)(enabled&&c2.features.robustBufferAccess));
    }
    LOGI("R118 robustness chain=%d buffer=%d image=%d",robust&&r==VK_SUCCESS,
        robust&&r==VK_SUCCESS?c2.features.robustBufferAccess:0,
        robust&&r==VK_SUCCESS?c13.robustImageAccess:0);
    if(r==VK_SUCCESS&&p1_reviewed_host(host_build)){
        /* A failed augmented creation followed by success with the original
         * chain must not report the optional additions as enabled. */
        p5_ext_audit(pd,accepted);
        feedback=p8_has_ext(accepted,VK_EXT_PIPELINE_CREATION_FEEDBACK_EXTENSION_NAME);
        LOGI("P8 native extension enablement added=%u feature_chain=%d",accepted->enabledExtensionCount-info->enabledExtensionCount,robust);
        if(robust&&p8)LOGI("P8 core enabled ycbcr=%u timeline=%u cache_control=%u sync2=%u dynamic_rendering=%u",
            c11.samplerYcbcrConversion,c12.timelineSemaphore,c13.pipelineCreationCacheControl,c13.synchronization2,c13.dynamicRendering);
    }
    free(names);
    LOGI("R118 CreateDevice intercepted: %d AHB=%d DMA=%d",r,ahb,dma&&fd);
    /* The reviewed Hogwarts shader pools need bounds that can be validated
     * as placed memory. Anonymous backing avoids the rejected file VMAs. */
    if(r==VK_SUCCESS&&p40_hogwarts_host(host_build)){
        setenv("DM_MEM_FILEBACK","0",0);
        const char *fileback=getenv("DM_MEM_FILEBACK");
        LOGI("P40 Hogwarts shader pool fileback=%s",fileback?fileback:"host");
        /* 118.40.23: the earlier P40 diagnostics are no longer forced.
         * DM_VK_TABLE_POOL=0 cut Unreal's ShadowMapAOR (640 entries),
         * ReflectionTextureAOR (512) and LightProbesTextureAOR (784) to the
         * translator's 32-element arrays with the index clamped, so any
         * shadow map, reflection capture or probe past entry 31 read
         * another one (host docs/reference/shaders.md, "A table of handles
         * longer than the translator's 32-element array"); the host's pool
         * rewrite is its fix and also its cheaper path. DM_VK_GPUPROF timed
         * one frame in 600 without the encoder, and DM_VK_BIND_LOG only
         * logged. Explicit user settings are still honoured by the host. */
        LOGI("P40 Hogwarts host defaults: table_pool=%s gpuprof=%s (no forced diagnostics)",
            getenv("DM_VK_TABLE_POOL")?getenv("DM_VK_TABLE_POOL"):"host",
            getenv("DM_VK_GPUPROF")?getenv("DM_VK_GPUPROF"):"off");
        /* 118.40.20-23 compiled missing pipelines on the frame path. The
         * 118.40.23 log put 1087 ms of long frames in pipeline creation and
         * the asynchronous path had skipped only 65 draws with a warm cache,
         * so the launcher's background compiles are back.
         * MC7_HOGWARTS_SYNC=1 compiles on the frame path again. This lives
         * here because Hogwarts leaves mc7_performance_defaults through the
         * compatibility fallback. */
        const char *hsync=getenv("MC7_HOGWARTS_SYNC");
        if(hsync&&!strcmp(hsync,"1"))setenv("DM_VK_PSO_ASYNC","0",1);
        /* Loading: four prewarm compiles at once waited 27.6 s for memory
         * in the 118.40.19 log while the first scene streamed in. Two
         * threads, and only above 2.5 GiB available, as TOTK and FC. */
        setenv("DM_VK_PREWARM","2",0);
        setenv("DM_VK_PREWARM_MEM_MB","2560",0);
        LOGI("P40 Hogwarts pipelines async=%s prewarm=%s mem_mb=%s (MC7_HOGWARTS_SYNC=1 compiles on the frame path)",
            getenv("DM_VK_PSO_ASYNC")?getenv("DM_VK_PSO_ASYNC"):"host",
            getenv("DM_VK_PREWARM"),getenv("DM_VK_PREWARM_MEM_MB"));
        /* 118.40.21-22 forced DM_VK_OCCLUSION=0: the 118.40.22 logs show it
         * active and the shadows unchanged, so the GPU's occlusion counts
         * (and the culling they buy) are back. MC7_HOGWARTS_OCCLUSION=0
         * still answers every query visible. */
        const char *hocc=getenv("MC7_HOGWARTS_OCCLUSION");
        if(hocc&&!strcmp(hocc,"0"))setenv("DM_VK_OCCLUSION","0",1);
        LOGI("P40 Hogwarts occlusion=%s (host counts unless MC7_HOGWARTS_OCCLUSION=0)",
            getenv("DM_VK_OCCLUSION")?getenv("DM_VK_OCCLUSION"):"host");
        /* 118.40.35 diagnostic: the host's NaN / infinite texel scan after
         * every pass (needs push descriptors: emulated), from frame 900 so
         * the title and menus do not use the 200 lines. Finds the pass and
         * shaders whose output turns the lighting black on this compiler.
         * MC7_NANSCAN=0 turns it off; it costs frame time. */
        const char *ns=getenv("MC7_NANSCAN");
        if(ns&&!strcmp(ns,"1")){
            setenv("DM_VK_NANSCAN","1",0);
            setenv("DM_VK_NANSCAN_FROM","900",0);
            setenv("DM_VK_NANSCAN_LINES","300",0);
        }
        LOGI("P40 Hogwarts NaN scan=%s from=%s (MC7_NANSCAN=1 enables)",
            getenv("DM_VK_NANSCAN")?getenv("DM_VK_NANSCAN"):"off",getenv("DM_VK_NANSCAN_FROM")?getenv("DM_VK_NANSCAN_FROM"):"-");
    }
    /* P40 (118.40.52): no mid-pass submission splits on this tiler. The host
     * ends an open pass every 150 draws to start the GPU early (DM_VK_CHUNK_PASS,
     * tuned on Adreno); on Mali each split stores and reloads every attachment
     * of the pass. MaliPeanutGPT keeps them off on Mali (DM_VK_MALI_ARCH_OPT).
     * Pass-boundary parts (DM_VK_CHUNK) stay. MC7_PASS_SPLIT=1 keeps the host's. */
    if(r==VK_SUCCESS&&nx_compat_mode()){
        const char *ps=getenv("MC7_PASS_SPLIT");
        if(!ps||strcmp(ps,"1"))setenv("DM_VK_CHUNK_PASS","0",0);
        LOGI("P40 mid-pass splits: DM_VK_CHUNK_PASS=%s (MC7_PASS_SPLIT=1 keeps the host's 150)",
            getenv("DM_VK_CHUNK_PASS")?getenv("DM_VK_CHUNK_PASS"):"host default");
    }
    /* P40 push emulation: the host's helper passes (texture mirroring among
     * them) push; draw and compute layouts keep allocated sets. */
    if(r==VK_SUCCESS&&p40_push_emu()){
        setenv("DM_VK_PUSH_DESC","0",0);
        LOGI("P40 push emulation on: helper passes push through the bridge, draw sets as before (push_desc=%s; MC7_PUSH_EMU=0 disables)",
            getenv("DM_VK_PUSH_DESC"));
    }
    /* P40 RAM saver for TOTK and FC on the 7 GiB device: the 118.40.23 logs
     * had MemAvailable at 394-570 MiB, 1600 textures evicted and made again,
     * and 160k-250k major page faults inside the long frames of every title.
     * The host's own "RAM saver" (launcher Game settings) file-backs big
     * texture pools as well as shader pools, so the kernel drops their clean
     * pages instead of compressing them into zram. Set here, before
     * mc7_performance_defaults, whose FILEBACK=0 rule yields to an explicit
     * DM_MEM_FILEBACK_KINDS. MC7_RAM_SAVER=0 turns it off. */
    if(r==VK_SUCCESS&&(p40_totk_upload_host(host_build)||p40_fc_etc_host(host_build))){
        const char *saver=getenv("MC7_RAM_SAVER");
        const bool fc_022=p40_fc_etc_host(host_build)&&p1_host_022(host_build);
        const unsigned total_ram=fc_022?mc7_total_ram_mib():0,avail_ram=fc_022?r105_available_mib():0;
        const bool want_fileback=fc_022
            ?((saver&&!strcmp(saver,"1"))||(!(saver&&!strcmp(saver,"0"))&&((total_ram>0&&total_ram<=9216u)||(avail_ram>0&&avail_ram<2560u))))
            :(!saver||strcmp(saver,"0"));
        if(want_fileback){
            /* 118.40.52: FC 27 file-backs shader code only. Its 1.8d.f570
             * match had texture prepare at 4-10 ms of a 12-38 ms recording,
             * up to 12,100 major faults in a frame, with texture pools
             * paged back from flash. TOTK keeps both kinds. */
            setenv("DM_MEM_FILEBACK_KINDS",p40_fc_etc_host(host_build)?"shader":"shader,texture",0);
            setenv("DM_MEM_FILEBACK","1",0);
        }
        LOGI("P40 RAM saver fileback=%s kinds=%s (MC7_RAM_SAVER=0 disables)",
            getenv("DM_MEM_FILEBACK")?getenv("DM_MEM_FILEBACK"):"host",
            getenv("DM_MEM_FILEBACK_KINDS")?getenv("DM_MEM_FILEBACK_KINDS"):"host");
    }
    /* P40 FC 27: on pre-0.2.2 hosts texture ID 2883 (NVN 0x2c, 256x256,
     * 9 levels, made as VkFormat 95 R16G16B16A16_UINT) lacked SFLOAT in its
     * format list, so DM_VK_UBWC=0 forced MUTABLE_FORMAT on every colour
     * image. P182 (241): on 0.2.2+, DM_VK_UBWC=1 keeps Mali AFBC on all
     * 1080p render targets while host DM_VK_VIEW_RELIST=1 learns and remakes
     * only the cross-class texture. MC7_FC_MUTABLE=1 forces legacy mutable. */
    if(r==VK_SUCCESS&&p40_fc_etc_host(host_build)){
        const char *mut=getenv("MC7_FC_MUTABLE");
        if(p1_host_022(host_build)){
            if(mut&&!strcmp(mut,"1"))setenv("DM_VK_UBWC","0",0);
            LOGI("P182 FC framebuffer compression (AFBC): %s (host view relist active; MC7_FC_MUTABLE=1 forces mutable)",
                getenv("DM_VK_UBWC")?getenv("DM_VK_UBWC"):"on");
        }else{
            if(!mut||strcmp(mut,"0"))setenv("DM_VK_UBWC","0",0);
            LOGI("P40 FC mutable colour images ubwc=%s (MC7_FC_MUTABLE=0 keeps format lists)",
                getenv("DM_VK_UBWC")?getenv("DM_VK_UBWC"):"host");
        }
    }
    if (r != VK_SUCCESS || !props) return r;
    struct tracked_device *d = calloc(1, sizeof(*d));
    if (!d) return r;
    d->device = *out;
    d->physical = pd;
    d->ahb_enabled = ahb;
    d->dma_enabled = dma && fd;
    d->map2_enabled = map2;
    d->r58_push_enabled=push_desc&&!p40_push_emu();   /* P40: emulated pushes are binds */
    d->pipeline_feedback=feedback;
    d->etc_enabled=robust&&etc_requested&&c2.features.textureCompressionETC2;
    d->astc_enabled=robust&&astc_requested&&c2.features.textureCompressionASTC_LDR;
    d->astc_hdr_enabled=d->astc_enabled&&robust&&c13.textureCompressionASTC_HDR;
    d->astc_decode_mode=d->astc_enabled&&astc_ext&&(!decode_switch||strcmp(decode_switch,"0"));
    LOGI("R118 PR118 ASTC LDR=%d decode_mode=%d",d->astc_enabled,d->astc_decode_mode);
    /* CV2P11: inventory the real HDR capability, not just LDR or the
     * decode-mode extension. Never advertise or enable a synthetic feature. */
    PFN_vkGetPhysicalDeviceProperties hdr_prop=atomic_load(&p35_native_props);
    if(query&&hdr_prop){
        VkPhysicalDeviceProperties hp={0};hdr_prop(pd,&hp);
        if(hp.apiVersion>=VK_API_VERSION_1_3){
            VkPhysicalDeviceTextureCompressionASTCHDRFeatures hdr={
                .sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_TEXTURE_COMPRESSION_ASTC_HDR_FEATURES};
            VkPhysicalDeviceFeatures2 hf={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2,.pNext=&hdr};
            query(pd,&hf);
            LOGI("CV2P12 native ASTC HDR feature=%u enabled=%u unsigned_candidate=%u",hdr.textureCompressionASTC_HDR,d->astc_hdr_enabled,(r47_astc_mask()>>9)&1u);
        }
    }
    if(robust)LOGI("R118 ETC BC1 experiment enabled=%d (MC7_ETC_BC1=0 disables)",d->etc_enabled);
    bool single_queue=info->queueCreateInfoCount==1&&info->pQueueCreateInfos[0].queueCount==1&&info->pQueueCreateInfos[0].flags==0;
    if(single_queue)d->probe_family=info->pQueueCreateInfos[0].queueFamilyIndex;
    /* P63 (118.40.115): the GPU texture self-test also runs on Android 17
     * for the P63 titles (until 114 only with MC7_ETC_PROBE=1 there, so no
     * BC texture ever became ETC2/EAC on SDK 37: FC 27 held 1.2-1.3 GB of
     * RGBA8-decoded textures). It uses only native entry points and its own
     * command buffer on the host's queue, before the host submits anything.
     * A marker in the app cache covers a crash inside it: the next run keeps
     * the BC decoder (MC7_ETC_PROBE=1 runs it anyway, 0 never). */
    const char *etc=getenv("MC7_ETC_PROBE");
    int sdk=android_get_device_api_level();
    bool p63_title=p63_etc_title_host(host_build);
    d->probe_etc_pending=robust&&single_queue&&
        (cv7_astc_only?d->astc_enabled:(etc_host&&
        (etc?strcmp(etc,"0")!=0:((d->etc_enabled||d->astc_enabled)&&(sdk<37||p63_title)))));
    if(cv7_astc_only)LOGI("CV2P12 ASTC LDR policy: feature=%d probe_pending=%d; signed/HDR native-format compatibility fallback, no ETC",d->astc_enabled,d->probe_etc_pending);
    if(cv7_astc_only)LOGI("CV2P11 ASTC candidate quality mask=0x%x (BC1 RGB bit 0, BC7 bit 8); hardware probe also required",r47_astc_mask()&0x101u);
    d->probe_forced=etc&&!strcmp(etc,"1");
    d->probe_fc_blit=fc_etc&&d->etc_enabled;
    d->probe_p63_blit=!fc_etc&&p63_title&&d->etc_enabled;
    for(const VkBaseInStructure *p=(const VkBaseInStructure *)info->pNext;p;p=p->pNext){
        if(p->sType==VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES)
            d->bc_enabled=((const VkPhysicalDeviceVulkan12Features *)p)->bufferDeviceAddress;
        if(p->sType==VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_BUFFER_DEVICE_ADDRESS_FEATURES)
            d->bc_enabled=((const VkPhysicalDeviceBufferDeviceAddressFeatures *)p)->bufferDeviceAddress;
    }
    props(pd, &d->memory);
    const char *heap_opt=getenv("MC7_HEAP_TELEMETRY");
    d->heap_telemetry=p1_reviewed_host(host_build)&&(!heap_opt||strcmp(heap_opt,"0"));
    if(nx_compat_mode())p76_start_device(d);
    pthread_mutex_lock(&memory_lock);
    d->next = devices;
    devices = d;
    pthread_mutex_unlock(&memory_lock);
    /* Launcher readiness may open the HAL before the real host environment
     * exists. Recheck on the actual robust logical-device creation. */
    if(robust)mc7_performance_defaults();
    else p39_fc_defaults_fallback();
    p39_native_audit(pd,atomic_load(&p35_native_props),atomic_load(&native_enum_ext));
    LOGI("P40 startup: SDK=%d device created, texture probe pending=%d",sdk,d->probe_etc_pending);
    return r;
}
static void pending_end(VkDevice dev);
static void p178_stop(VkDevice dev);
static VKAPI_ATTR void VKAPI_CALL bridge_destroy_device(
    VkDevice dev, const VkAllocationCallbacks *alloc)
{
    PFN_vkDestroyDevice destroy = (PFN_vkDestroyDevice)vendor_device_proc(dev, "vkDestroyDevice");
    for(int k=0;k<5000&&atomic_load(&p71_bg_dev)==dev;k++)usleep(1000);   /* P71: its background decoder made first */
    VkDevice fc_etc_dev=dev;
    atomic_compare_exchange_strong(&p40_fc_etc_device,&fc_etc_dev,VK_NULL_HANDLE);
    VkDevice p63_dev=dev;
    atomic_compare_exchange_strong(&p63_blit_device,&p63_dev,VK_NULL_HANDLE);
    if(atomic_load(&r32_etc_passed_device)==dev)atomic_store(&r32_etc_passed_device,VK_NULL_HANDLE);
    if(atomic_load(&r35_etc_inplace_device)==dev){atomic_store(&r35_etc_inplace_device,VK_NULL_HANDLE);atomic_store(&r42_etc_runtime_modes,0);}
    if(atomic_load(&r44_astc_device)==dev){atomic_store(&r44_astc_device,VK_NULL_HANDLE);atomic_store(&r45_astc_modes,0);atomic_store(&r45_astc_inplace,0);}
    r60_desc_cleanup(dev,VK_NULL_HANDLE,true);
    p84_forget_device(dev);
    bc_destroy_device(dev);
    p76_stop_device(dev);
    pending_end(dev);   /* P176: what was made ahead */
    p178_stop(dev);
    LOGI("P77 duplicate global barriers removed=%llu",(unsigned long long)atomic_load(&p77_saved));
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
    VkDevice probe_owner=dev;
    atomic_compare_exchange_strong(&r31_probe_owner,&probe_owner,VK_NULL_HANDLE);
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
static bool nx_process,p30_mali_process,p30_mc7_process,core2_candidate;
static bool nx_compat_mode(void);
static void p30_mali_defaults(void);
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
    if(fd>=0){ssize_t n=read(fd,name,sizeof(name)-1);close(fd);if(n<=0)name[0]=0;}
    p30_mc7_process=p30_mc7_package(name);
    p30_mali_process=p30_mali_package(name)&&!p30_mc7_process;
    /* The loader may open the custom HAL during the separate readiness
     * process. Recognize both the exact package and its private driver path.
     * Do not select a graphics revision profile or advertise any extension. */
    const char *drv=getenv("DM_VK_DRIVER");
    const bool aw_path=drv&&(!strncmp(drv,"/data/user/0/dev.asterwake.android/",sizeof("/data/user/0/dev.asterwake.android/")-1)||
                            !strncmp(drv,"/data/data/dev.asterwake.android/",sizeof("/data/data/dev.asterwake.android/")-1));
    const bool aw=p30_process_matches(name,"dev.asterwake.android")||aw_path;
    core2_candidate=mc7_core2_candidate(name);
    nx_process=(strstr(name,"peanuts")||strstr(name,"nxnative")||aw)&&!p30_mali_process&&!core2_candidate;
    p1_mc7_host=p30_mc7_process;p1_fork_host=p30_mali_process||aw;
    LOGI("CV2P11 dispatch process=%s Asterwake=%d path=%d legacy_nx=%d proposed_shell=%d",name,aw,aw_path,nx_process,core2_candidate);
}
static bool nx_compat_mode(void)
{
    pthread_once(&android_once,init_android);
    return nx_process;
}
/* Only the inspected NXNative build uses this experimental path.
 * R60: explicit opt-in only after the two reproducible native crashes.
 * P40: the FC 27 default of 118.40.22 crashed in the vendor driver at the
 * first native push and was withdrawn in 118.40.23. */
static bool r58_push_requested(void){
    const char *build=getenv("DM_BUILD_COMMIT"),*opt=getenv("MC7_NATIVE_PUSH");
    return nx_compat_mode()&&p40_push_requested(build,opt);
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
    VkDeviceMemory memory;   /* P176: made ahead with this buffer, not yet asked for */
    uint32_t type;
    bool address;
    VkDeviceSize size;
    VkBufferUsageFlags usage;
} pending_guest;
#include "mc7_p176_pool_stock.h"
static void pending_clear(void)
{
    if(pending_guest.memory){
        PFN_vkFreeMemory fr=(PFN_vkFreeMemory)r56_cached_proc(pending_guest.dev,"vkFreeMemory");
        if(fr)fr(pending_guest.dev,pending_guest.memory,NULL);
    }
    memset(&pending_guest,0,sizeof(pending_guest));
}
static void pending_end(VkDevice dev)
{
    if(pending_guest.dev==dev)pending_clear();
    p176_end(dev);
}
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
    pending_clear();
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
    if(!alloc&&p176_take(dev,info->size,info->usage,out,&pending_guest.memory,&pending_guest.type,&pending_guest.address)){
        pending_guest.dev=dev;pending_guest.buffer=*out;pending_guest.size=info->size;pending_guest.usage=info->usage;
        atomic_store(&export_stage,2);return VK_SUCCESS;
    }
    VkExternalMemoryBufferCreateInfo ex={.sType=VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_BUFFER_CREATE_INFO,
        .handleTypes=VK_EXTERNAL_MEMORY_HANDLE_TYPE_ANDROID_HARDWARE_BUFFER_BIT_ANDROID};
    VkBufferCreateInfo ci=*info;ci.pNext=&ex;
    atomic_store(&export_stage,1);
    VkResult r=fn(dev,&ci,alloc,out);
    atomic_store(&export_result,r);
    if(r==VK_SUCCESS){pending_guest.dev=dev;pending_guest.buffer=*out;pending_guest.size=info->size;pending_guest.usage=info->usage;atomic_store(&export_stage,2);}
    else if(r==VK_ERROR_INVALID_EXTERNAL_HANDLE||r==VK_ERROR_FORMAT_NOT_SUPPORTED||r==VK_ERROR_FEATURE_NOT_PRESENT||r==VK_ERROR_EXTENSION_NOT_PRESENT)
        r=fn(dev,info,alloc,out);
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
    if(pending_guest.dev==dev&&pending_guest.buffer==buffer)pending_clear();
    PFN_vkDestroyBuffer fn=(PFN_vkDestroyBuffer)r56_cached_proc(dev,"vkDestroyBuffer");
    if(fn)fn(dev,buffer,alloc);
}
/* P40 (118.40.52): new memory reads as zero, as fresh kernel pages do.
 * Hogwarts' 640x360 RGBA16F history target (serial 31073 in the NaN scan)
 * was 100 % NaN right after a load and recovered over hundreds of frames:
 * it starts from whatever the vendor driver's recycled pool memory held,
 * where PanVK's allocations come zeroed from the kernel. Host-visible
 * allocations are cleared through a map; the others are counted.
 * Hogwarts by default; MC7_ZERO_MEM=0 off, 1 every title. */
static void p40_zero_new_memory(VkDevice dev,const VkMemoryAllocateInfo *info,VkDeviceMemory mem){
    static atomic_int on=-1;
    int o=atomic_load(&on);
    if(o<0){
        if(!nx_compat_mode())return;
        const char *e=getenv("MC7_ZERO_MEM");
        if(!e&&!getenv("DM_TEMP"))return;
        o=e?strcmp(e,"0")!=0:0;   /* 118.40.52: opt-in, it did not change the shadows */
        atomic_store(&on,o);
        LOGI("P40 zeroed allocations: %s (MC7_ZERO_MEM=0/1)",o?"on":"off");
    }
    if(!o||!info||!mem)return;
    for(const VkBaseInStructure *q=(const VkBaseInStructure *)info->pNext;q;q=q->pNext)
        if(q->sType==VK_STRUCTURE_TYPE_IMPORT_ANDROID_HARDWARE_BUFFER_INFO_ANDROID||
           q->sType==VK_STRUCTURE_TYPE_IMPORT_MEMORY_FD_INFO_KHR||
           q->sType==VK_STRUCTURE_TYPE_IMPORT_MEMORY_HOST_POINTER_INFO_EXT)return;   /* imported: not ours to clear */
    VkMemoryPropertyFlags fl=0;
    pthread_mutex_lock(&memory_lock);
    struct tracked_device *d=devices;
    while(d&&d->device!=dev)d=d->next;
    if(d&&info->memoryTypeIndex<d->memory.memoryTypeCount)fl=d->memory.memoryTypes[info->memoryTypeIndex].propertyFlags;
    pthread_mutex_unlock(&memory_lock);
    static atomic_uint_fast64_t zeroed_bytes,zeroed_n,skipped_n;
    if(!(fl&VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT)){
        uint64_t k=atomic_fetch_add(&skipped_n,1)+1;
        if(k<=4||!(k&1023u))LOGI("P40 zeroed allocations: %llu device-only allocations left as they are (type %u flags 0x%x)",
            (unsigned long long)k,info->memoryTypeIndex,fl);
        return;
    }
    PFN_vkMapMemory map=(PFN_vkMapMemory)r56_cached_proc(dev,"vkMapMemory");
    PFN_vkUnmapMemory unmap=(PFN_vkUnmapMemory)r56_cached_proc(dev,"vkUnmapMemory");
    PFN_vkFlushMappedMemoryRanges flush=(PFN_vkFlushMappedMemoryRanges)r56_cached_proc(dev,"vkFlushMappedMemoryRanges");
    void *ptr=NULL;
    if(!map||!unmap||map(dev,mem,0,VK_WHOLE_SIZE,0,&ptr)!=VK_SUCCESS||!ptr)return;
    memset(ptr,0,(size_t)info->allocationSize);
    if(!(fl&VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)&&flush){
        VkMappedMemoryRange rg={.sType=VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE,.memory=mem,.offset=0,.size=VK_WHOLE_SIZE};
        flush(dev,1,&rg);
    }
    unmap(dev,mem);
    uint64_t n=atomic_fetch_add(&zeroed_n,1)+1,b=atomic_fetch_add(&zeroed_bytes,info->allocationSize)+info->allocationSize;
    if(n<=2||!(n&255u))LOGI("P40 zeroed allocations: %llu (%llu MiB)",(unsigned long long)n,(unsigned long long)(b>>20));
}
/* P176: the pair bridge_create_buffer, bridge_buffer_req and bridge_allocate would make for the host */
static void p176_drop(VkDevice dev,VkBuffer b,VkDeviceMemory mem)
{
    PFN_vkDestroyBuffer db=(PFN_vkDestroyBuffer)r56_cached_proc(dev,"vkDestroyBuffer");
    PFN_vkFreeMemory fr=(PFN_vkFreeMemory)r56_cached_proc(dev,"vkFreeMemory");
    if(b&&db)db(dev,b,NULL);
    if(mem&&fr)fr(dev,mem,NULL);
}
static bool p176_make(VkDevice dev,const struct p176_kind *k,VkBuffer *b,VkDeviceMemory *mem)
{
    PFN_vkCreateBuffer cb=(PFN_vkCreateBuffer)r56_cached_proc(dev,"vkCreateBuffer");
    PFN_vkGetBufferMemoryRequirements rq=(PFN_vkGetBufferMemoryRequirements)r56_cached_proc(dev,"vkGetBufferMemoryRequirements");
    PFN_vkAllocateMemory al=(PFN_vkAllocateMemory)r56_cached_proc(dev,"vkAllocateMemory");
    if(!cb||!rq||!al)return false;
    *b=VK_NULL_HANDLE;*mem=VK_NULL_HANDLE;
    VkExternalMemoryBufferCreateInfo xb={.sType=VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_BUFFER_CREATE_INFO,.handleTypes=VK_EXTERNAL_MEMORY_HANDLE_TYPE_ANDROID_HARDWARE_BUFFER_BIT_ANDROID};
    VkBufferCreateInfo ci={.sType=VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,.pNext=&xb,.size=k->size,.usage=k->usage,.sharingMode=VK_SHARING_MODE_EXCLUSIVE};
    if(cb(dev,&ci,NULL,b)!=VK_SUCCESS)return false;
    VkMemoryRequirements mr={0};rq(dev,*b,&mr);
    VkMemoryAllocateFlagsInfo af={.sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO,.flags=VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT};
    VkMemoryDedicatedAllocateInfo ded={.sType=VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO,.pNext=k->address?&af:NULL,.buffer=*b};
    VkExportMemoryAllocateInfo ex={.sType=VK_STRUCTURE_TYPE_EXPORT_MEMORY_ALLOCATE_INFO,.pNext=&ded,.handleTypes=VK_EXTERNAL_MEMORY_HANDLE_TYPE_ANDROID_HARDWARE_BUFFER_BIT_ANDROID};
    VkMemoryAllocateInfo ai={.sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,.pNext=&ex,.allocationSize=mr.size,.memoryTypeIndex=k->type};
    if(mr.size==k->bytes&&k->type<32&&(mr.memoryTypeBits&(1u<<k->type))&&al(dev,&ai,NULL,mem)==VK_SUCCESS)return true;
    p176_drop(dev,*b,VK_NULL_HANDLE);*b=VK_NULL_HANDLE;*mem=VK_NULL_HANDLE;
    return false;
}
static const struct p176_calls p176_native={p176_make,p176_drop,r105_available_mib};
static VKAPI_ATTR VkResult VKAPI_CALL bridge_allocate(
    VkDevice dev, const VkMemoryAllocateInfo *info,
    const VkAllocationCallbacks *alloc, VkDeviceMemory *out)
{
    PFN_vkAllocateMemory fn = (PFN_vkAllocateMemory)r56_cached_proc(dev,"vkAllocateMemory");
    if (!fn) return VK_ERROR_INITIALIZATION_FAILED;
    const VkMemoryPropertyFlags required=VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    bool track=false, ahb=false, first=false,account=false;
    uint32_t heap_index=UINT32_MAX;
    VkPhysicalDevice pd=VK_NULL_HANDLE;
    pthread_mutex_lock(&memory_lock);
    struct tracked_device *d=devices;
    while(d&&d->device!=dev)d=d->next;
    if(d){first=(d->allocation_calls++==0);pd=d->physical;}
    if(d&&info->memoryTypeIndex<d->memory.memoryTypeCount){
        const VkMemoryType *mt=&d->memory.memoryTypes[info->memoryTypeIndex];
        track=(mt->propertyFlags&required)==required;
        ahb=track&&d->ahb_enabled&&d->map2_enabled;
        heap_index=mt->heapIndex;
        account=d->heap_telemetry&&heap_index<d->memory.memoryHeapCount&&heap_index<VK_MAX_MEMORY_HEAPS;
    }
    pthread_mutex_unlock(&memory_lock);
    struct tracked_memory *m=(track||account)?calloc(1,sizeof(*m)):NULL;
    int fd=-1;
    VkResult r=VK_SUCCESS;
    bool candidate=pending_guest.dev==dev&&pending_guest.buffer&&pending_guest.has_req&&
        pending_guest.req.size==info->allocationSize&&info->memoryTypeIndex<32&&
        (pending_guest.req.memoryTypeBits&(1u<<info->memoryTypeIndex));
    VkBuffer buffer=pending_guest.buffer;
    const VkBaseInStructure *p=(const VkBaseInStructure *)info->pNext;
    bool flags_ok=!p||(p->sType==VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO&&!p->pNext&&
        ((const VkMemoryAllocateFlagsInfo *)p)->flags==VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT);
    bool exported=m&&ahb&&candidate&&flags_ok;
    /* P176: the memory was made with the buffer, by the same call with the same numbers */
    const VkDeviceSize guest_size=pending_guest.size;const VkBufferUsageFlags guest_use=pending_guest.usage;
    const bool ready=exported&&!alloc&&pending_guest.memory&&pending_guest.type==info->memoryTypeIndex&&pending_guest.address==(p!=NULL);
    if(ready){*out=pending_guest.memory;pending_guest.memory=VK_NULL_HANDLE;}
    pending_clear();
    if(ready){atomic_store(&export_stage,4);atomic_store(&export_result,0);atomic_fetch_add(&export_count,1);
        p176_asked(dev,&p176_native,guest_size,info->allocationSize,guest_use,info->memoryTypeIndex,p!=NULL,true);
    }else if(exported){
        VkMemoryDedicatedAllocateInfo ded={.sType=VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO,.pNext=info->pNext,.buffer=buffer};
        VkExportMemoryAllocateInfo ex={.sType=VK_STRUCTURE_TYPE_EXPORT_MEMORY_ALLOCATE_INFO,.pNext=&ded,.handleTypes=VK_EXTERNAL_MEMORY_HANDLE_TYPE_ANDROID_HARDWARE_BUFFER_BIT_ANDROID};
        VkMemoryAllocateInfo ai=*info;ai.pNext=&ex;
        atomic_store(&export_stage,3);r=fn(dev,&ai,alloc,out);atomic_store(&export_result,r);
        if(r==VK_SUCCESS){atomic_store(&export_stage,4);atomic_fetch_add(&export_count,1);if(!alloc)p176_asked(dev,&p176_native,guest_size,info->allocationSize,guest_use,info->memoryTypeIndex,p!=NULL,false);}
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
        /* Fall back only for optional export incompatibility. Do not
         * retry an allocation that already reported OOM or device loss. */
        if(!exported&&(r==VK_SUCCESS||r==VK_ERROR_INVALID_EXTERNAL_HANDLE||
            r==VK_ERROR_FEATURE_NOT_PRESENT||r==VK_ERROR_EXTENSION_NOT_PRESENT||
            r==VK_ERROR_FORMAT_NOT_SUPPORTED))
            r=fn(dev,info,alloc,out);
    }
    if(r!=VK_SUCCESS){free(m);return r;}
    p40_zero_new_memory(dev,info,*out);
    if(m||account){
        uint64_t used[VK_MAX_MEMORY_HEAPS]={0},sizes[VK_MAX_MEMORY_HEAPS]={0};
        uint64_t missed=0;uint32_t heaps=0,shared=0;bool report=false;
        if(m){
            m->device=dev;m->memory=*out;m->size=info->allocationSize;m->alias_fd=fd;
            m->ahb_export=exported;m->placed_eligible=track;m->heap_index=heap_index;
        }
        pthread_mutex_lock(&memory_lock);
        if(account){
            struct tracked_device *owner=devices;
            while(owner&&owner->device!=dev)owner=owner->next;
            if(owner){
                if(m&&mc7_heap_add(&owner->heap_used[heap_index],info->allocationSize))m->heap_accounted=true;
                else owner->heap_untracked++;
                uint64_t sample=++owner->heap_samples;
                report=sample<=2||!(sample&1023u);
                if(report){
                    heaps=owner->memory.memoryHeapCount;
                    if(heaps>VK_MAX_MEMORY_HEAPS)heaps=VK_MAX_MEMORY_HEAPS;
                    for(uint32_t h=0;h<heaps;h++){
                        used[h]=owner->heap_used[h];sizes[h]=owner->memory.memoryHeaps[h].size;
                    }
                    for(uint32_t i=0;i<owner->memory.memoryTypeCount;i++){
                        const VkMemoryType *t=&owner->memory.memoryTypes[i];
                        if((t->propertyFlags&VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT)&&t->heapIndex<heaps)
                            shared|=1u<<t->heapIndex;
                    }
                    missed=owner->heap_untracked;
                }
            }
        }
        if(m){
            unsigned bucket=memory_bucket(dev,*out);
            m->next=memories[bucket];memories[bucket]=m;
        }
        pthread_mutex_unlock(&memory_lock);
        /* No procfs read or log under the registry lock. Never report this
         * lower-bound explicit allocation counter as the native heapUsage. */
        if(report){
            uint64_t available=(uint64_t)r105_available_mib()*MC7_MIB;
            for(uint32_t h=0;h<heaps;h++){
                bool estimate=shared==(1u<<h)&&available!=0;
                uint64_t budget=estimate?mc7_shared_heap_budget(sizes[h],used[h],available,640u*MC7_MIB):0;
                LOGI("P6 heap=%u explicit_live_mib=%llu estimated_budget_mib=%llu estimate_valid=%d available_mib=%llu missed=%llu",
                    h,(unsigned long long)(used[h]/MC7_MIB),(unsigned long long)(budget/MC7_MIB),
                    estimate,(unsigned long long)(available/MC7_MIB),(unsigned long long)missed);
            }
        }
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
    if (m){
        *p=m->next;
        if(m->heap_accounted){
            struct tracked_device *owner=devices;
            while(owner&&owner->device!=dev)owner=owner->next;
            if(owner&&!mc7_heap_remove(&owner->heap_used[m->heap_index],m->size))owner->heap_untracked++;
        }
    }
    pthread_mutex_unlock(&memory_lock);
    if (m) {
        if (m->alias) munmap(m->alias, m->alias_size);
        if (m->alias_fd >= 0) close(m->alias_fd);
        free(m);
    }
    uint64_t free_start=r101_now_us();
    if (fn) fn(dev, mem, alloc);
    uint64_t free_end=r101_now_us();
    static atomic_uint slow_frees;
    if(free_start&&free_end>=free_start&&free_end-free_start>=5000u&&
        atomic_fetch_add_explicit(&slow_frees,1,memory_order_relaxed)<64u)
        LOGI("R118 native memory free slow_us=%llu tid=%ld",
            (unsigned long long)(free_end-free_start),(long)gettid());
}

/* Independent external-buffer probe. Do not change the application's
 * allocation or advertise placed maps until shared memory is verified. */
static void probe_ahb(VkDevice dev)
{
    const char *opt=getenv("MC7_AHB_PROBE");
    if(android_get_device_api_level()>=37&&(!opt||strcmp(opt,"1")))return;
    int expected = 0;
    if (!atomic_compare_exchange_strong(&ahb_stage, &expected, 1)) return;
    pthread_mutex_lock(&memory_lock);
    struct tracked_device *d = devices;
    while (d && d->device != dev) d = d->next;
    bool enabled = d && d->ahb_enabled;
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
    LOGI("R118 AHB probe stage=%d result=%d",atomic_load(&ahb_stage),atomic_load(&ahb_result));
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
    LOGI("R118 %s stage=%d result=%d",import_heap?"DMA-HEAP":"DMA-BUF",atomic_load(stage),r);
}

static VKAPI_ATTR VkResult VKAPI_CALL bridge_map2(
    VkDevice dev, const VkMemoryMapInfoKHR *info, void **out)
{
    if (!(info->flags & VK_MEMORY_MAP_PLACED_BIT_EXT)) {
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
    if (!m) LOGE("R118 placed MapMemory2: untracked allocation");
    atomic_store(&placed_stage, m ? 3 : 2);
    if (!m || !m->placed_eligible || m->alias || info->flags != VK_MEMORY_MAP_PLACED_BIT_EXT ||
        info->offset != 0 || (info->size != VK_WHOLE_SIZE && info->size != m->size) ||
        !m->size || m->size > SIZE_MAX) return VK_ERROR_MEMORY_MAP_FAILED;
    const VkBaseInStructure *next = (const VkBaseInStructure *)info->pNext;
    const VkMemoryMapPlacedInfoEXT *placed = NULL;
    for (; next; next = next->pNext)
        if (next->sType == VK_STRUCTURE_TYPE_MEMORY_MAP_PLACED_INFO_EXT)
            placed = (const VkMemoryMapPlacedInfoEXT *)next;
    atomic_store(&placed_stage, 4);
    pthread_once(&p17_page_once,p17_read_page_size);
    long page=p17_page_size;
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
    /* A validated AHB fd does not need a second source-VMA search.
     * /proc/self/maps is ordered by address. Stop immediately when the
     * requested range is fully covered, rather than scanning the thousands
     * of unrelated mappings above it. Preserve the original target policy. */
    struct timespec v0={0},v1={0};
    clock_gettime(CLOCK_MONOTONIC,&v0);
    p18_consume_reservation(dst,len);
    bool fast=mc7_fast_vma(src,dst,len,m->alias_fd>=0);
    if(fast)atomic_fetch_add_explicit(&mc7_fast_hits,1,memory_order_relaxed);
    else atomic_fetch_add_explicit(&mc7_fast_fallbacks,1,memory_order_relaxed);
    bool source_ok=fast||m->alias_fd>=0,target_ok=fast;
    static atomic_uint_fast64_t p3_text_ok,p3_text_fail;
    /* P177 (118.40.235): the text of /proc/self/maps read before each map, 0.65 ms of the drawing thread each time. In no log so far did it refuse one, and the bytes come
     * from a descriptor that was itself compared with the driver's map. After 64 in a row that were right, one in 32 is read; one refusal, and all are again. */
    static atomic_uint p177_right;
    if(!fast&&m->alias_fd>=0){
        const unsigned k=atomic_fetch_add_explicit(&p177_right,1,memory_order_relaxed);
        if(k>=64&&(k&31u))fast=source_ok=target_ok=true;
        if(k==64)LOGI("P177 placed maps: 64 checked and right, from here one in 32");
    }
    if(!fast){
        bool valid=r49_maps_validate(src,dst,len,m->alias_fd>=0,&source_ok,&target_ok);
        if(valid)atomic_fetch_add_explicit(&p3_text_ok,1,memory_order_relaxed);
        else {
            atomic_fetch_add_explicit(&p3_text_fail,1,memory_order_relaxed);
            atomic_store_explicit(&p177_right,0,memory_order_relaxed);
            target_ok=false;
        }
    }
    clock_gettime(CLOCK_MONOTONIC,&v1);
    uint64_t elapsed=(uint64_t)(v1.tv_sec-v0.tv_sec)*1000000000ull+
        (int64_t)v1.tv_nsec-(int64_t)v0.tv_nsec;
    atomic_fetch_add(&validation_ns,elapsed);
    atomic_store(&placed_stage,!source_ok?7:!target_ok?8:9);
    if(!source_ok||!target_ok){
        LOGE("R118 VMA validation failed: source=%d target=%d",source_ok,target_ok);
        unmap(dev,info->memory);
        return VK_ERROR_MEMORY_MAP_FAILED;
    }
    /* old_size=0 duplicates a shareable VMA; it must not move the source. */
    void *alias=m->alias_fd>=0?
        mmap(placed->pPlacedAddress,len,PROT_READ|PROT_WRITE,MAP_SHARED|MAP_FIXED,m->alias_fd,0):
        mremap(native,0,len,MREMAP_MAYMOVE|MREMAP_FIXED,placed->pPlacedAddress);
    if (alias == MAP_FAILED) {
        int err = errno;
        atomic_store(&placed_errno,err);
        unmap(dev, info->memory);
        LOGE("R118 placed alias rejected by kernel: errno=%d size=%zu", err, len);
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
    mc7_hr_add(alias, len);   /* P118 */
    *out = alias;
    uint64_t count=atomic_fetch_add(&placed_success_count,1)+1;
    if(count<=4||count%128==0){
        LOGI("R118 placed maps=%llu validation cumulative=%llu ms; last size=%zu",
            (unsigned long long)count,(unsigned long long)(atomic_load(&validation_ns)/1000000),len);
        LOGI("P18 VMA own-reservation candidates=%llu (advisory; fresh validation retained)",(unsigned long long)atomic_load_explicit(&p18_owned_candidates,memory_order_relaxed));
        LOGI("R118 VMA fast hits=%llu fallback=%llu unsupported=%d",(unsigned long long)atomic_load(&mc7_fast_hits),(unsigned long long)atomic_load(&mc7_fast_fallbacks),atomic_load(&mc7_vma_unavailable));
        LOGI("P3 VMA text verified=%llu rejected=%llu; average validation_us=%llu",
            (unsigned long long)atomic_load_explicit(&p3_text_ok,memory_order_relaxed),
            (unsigned long long)atomic_load_explicit(&p3_text_fail,memory_order_relaxed),
            (unsigned long long)(atomic_load(&validation_ns)/count/1000u));
    }
    return VK_SUCCESS;
}
static VKAPI_ATTR VkResult VKAPI_CALL bridge_unmap2(
    VkDevice dev, const VkMemoryUnmapInfoKHR *info)
{
    struct tracked_memory *m = lookup_memory(dev, info->memory);
    if (m && m->alias) {
        if (info->flags & ~VK_MEMORY_UNMAP_RESERVE_BIT_EXT)
            return VK_ERROR_MEMORY_MAP_FAILED;
        PFN_vkUnmapMemory fn = (PFN_vkUnmapMemory)r56_cached_proc(dev,"vkUnmapMemory");
        if (!fn) return VK_ERROR_MEMORY_MAP_FAILED;
        struct timespec t0={0},t1={0},t2={0};
        clock_gettime(CLOCK_MONOTONIC,&t0);
        size_t released=m->alias_size;
        const bool keep_room = (info->flags & VK_MEMORY_UNMAP_RESERVE_BIT_EXT) != 0 || (nx_compat_mode() && p160_on());   /* P160 */
        const int helper = p160_on() ? p160_thread() : 0;
        if (helper) LOGI("P160 memory the game gives back: its address stays reserved, the host need not wait for the GPU (DM_VK_DEFER_FREE=%s); the thread that copies it %s", getenv("DM_VK_DEFER_FREE") ? getenv("DM_VK_DEFER_FREE") : "unset", helper > 0 ? "has the priority of those that wait" : "keeps its priority");
        mc7_hr_close_begin();   /* P118: not under a direct copy of it */
        const bool closed = p160_close(m->alias, m->alias_size, keep_room);
        mc7_hr_close_end(m->alias, m->alias_size, true);
        if (!closed) return VK_ERROR_MEMORY_MAP_FAILED;
        if (keep_room) p18_note_reservation((uintptr_t)m->alias,m->alias_size);
        clock_gettime(CLOCK_MONOTONIC,&t1);
        m->alias = NULL; m->alias_size = 0;
        fn(dev, info->memory);
        clock_gettime(CLOCK_MONOTONIC,&t2);
        int64_t alias_us=(t1.tv_sec-t0.tv_sec)*1000000ll+(t1.tv_nsec-t0.tv_nsec)/1000;
        int64_t native_us=(t2.tv_sec-t1.tv_sec)*1000000ll+(t2.tv_nsec-t1.tv_nsec)/1000;
        static atomic_uint r56_slow_unmaps;
        if(alias_us+native_us>=5000&&atomic_fetch_add(&r56_slow_unmaps,1)<32)
            LOGI("R118 slow unmap size=%zu reserve=%d alias_us=%lld native_us=%lld",released,
                !!(info->flags&VK_MEMORY_UNMAP_RESERVE_BIT_EXT),(long long)alias_us,(long long)native_us);
        return VK_SUCCESS;
    }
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
#include "mc7_p114_free_cores.h"
#include "mc7_p199_adpf_boost.h"
/* P24: narrow the encoder's own mask to at least two sufficiently fast
 * non-peak CPUs. The reviewed FC profile also favors high-capacity CPUs
 * on replay. Explicit host affinity settings take precedence. */
static atomic_bool p22_thread_audit,p22_thread_affinity,p113_wide;
static _Thread_local char p24_record_name[16];
static unsigned p22_cpu_capacity(unsigned cpu){
    char path[128],buf[32];
    snprintf(path,sizeof(path),"/sys/devices/system/cpu/cpu%u/cpu_capacity",cpu);
    int fd=open(path,O_RDONLY|O_CLOEXEC);
    if(fd<0)return 0;
    ssize_t n=read(fd,buf,sizeof(buf)-1);close(fd);
    if(n<=0)return 0;
    buf[n]=0;char *end=NULL;unsigned long v=strtoul(buf,&end,10);
    return end!=buf&&v>0&&v<=1000000ul?(unsigned)v:0;
}
static void p22_thread_policy(void){
    static _Thread_local bool checked;
    if(checked||!atomic_load_explicit(&p22_thread_audit,memory_order_acquire))return;
    checked=true;
    char name[16]={0};
    if(pthread_getname_np(pthread_self(),name,sizeof(name)))return;
    bool replay=!strcmp(name,"vk-replay"),encoder=!strcmp(name,"vk-enc");
    if(!replay&&!encoder)return;
    memcpy(p24_record_name,name,sizeof(p24_record_name));
    cpu_set_t allowed,preferred;
    CPU_ZERO(&allowed);CPU_ZERO(&preferred);
    int saved=errno;
    if(sched_getaffinity(0,sizeof(allowed),&allowed)){LOGI("P22 thread=%s affinity unavailable errno=%d",name,errno);errno=saved;return;}
    unsigned before=0,after=0,sys_cpus=0,max=0,min=UINT_MAX;
    unsigned caps[CPU_SETSIZE]={0};
    bool complete=true;
    for(unsigned i=0;i<CPU_SETSIZE;i++){
        bool in_allowed=CPU_ISSET(i,&allowed)!=0;
        if(in_allowed)before++;
        if(i<16u||in_allowed){
            caps[i]=p22_cpu_capacity(i);
            if(caps[i]){
                sys_cpus++;
                if(caps[i]>max)max=caps[i];
                if(caps[i]<min)min=caps[i];
            }else if(in_allowed){
                complete=false;
            }
        }
    }
    int rc=0,err=0;bool applied=false;
    const char *host_all=getenv("DM_VK_AFF_ALL"),*host_replay=getenv("DM_VK_AFF_REPLAY");
    bool host_aff=(host_all&&strcmp(host_all,"0"))||(host_replay&&strcmp(host_replay,"0"));
    const bool fc_split=atomic_load_explicit(&p40_fc_replay_affinity,memory_order_relaxed);
    bool replay_tune=replay&&!host_all&&!host_replay&&fc_split;
    const bool wide=atomic_load_explicit(&p113_wide,memory_order_relaxed)&&!host_all&&!host_replay;
    if((encoder||replay)&&wide&&!host_aff&&atomic_load_explicit(&p22_thread_affinity,memory_order_relaxed)&&complete){
        after=p113_pick(caps,CPU_SETSIZE,&preferred);   /* P113: every fast core for both */
        if(after&&!CPU_EQUAL(&preferred,&allowed)){
            rc=sched_setaffinity(0,sizeof(preferred),&preferred);err=rc?errno:0;
            applied=rc==0;
        }
        if(after){   /* P165: the second of them may get the other cores too while these are full */
            const char *ec=getenv("MC7_ENC_CORES");
            if(!ec||strcmp(ec,"0"))atomic_store(encoder?&p165_enc:&p165_rec,(int)gettid());
            const char *rc_=getenv("MC7_REPLAY_CORES");   /* P172 */
            if(replay&&(!rc_||strcmp(rc_,"0")))atomic_store(&p172_rec,(int)gettid());
        }
    }else if((encoder||replay_tune)&&!host_aff&&atomic_load_explicit(&p22_thread_affinity,memory_order_relaxed)&&complete&&sys_cpus>=4u&&max>min){
        unsigned threshold=max*80u/100u,non_max=0;
        int top_non_max=-1;
        for(unsigned i=0;i<CPU_SETSIZE;i++)
            if(caps[i]>=threshold&&caps[i]<max){non_max++;top_non_max=(int)i;}
        for(unsigned i=0;i<CPU_SETSIZE;i++){
            if(caps[i]<threshold)continue;
            if(replay_tune){
                if(caps[i]==max||(non_max>=3u&&(int)i==top_non_max)){CPU_SET(i,&preferred);after++;}
            }else if(caps[i]<max&&!(fc_split&&non_max>=3u&&(int)i==top_non_max)){
                CPU_SET(i,&preferred);after++;
            }
        }
        if(after>=(replay_tune?1u:2u)&&!CPU_EQUAL(&preferred,&allowed)){
            rc=sched_setaffinity(0,sizeof(preferred),&preferred);err=rc?errno:0;
            applied=rc==0;
        }
    }
    LOGI("P24 scheduler role=%s host_override=%d replay_mask_preserved=%d",name,host_aff,replay&&!applied);
    cpu_set_t effective;CPU_ZERO(&effective);
    unsigned effective_count=0;unsigned long long mask=0;
    if(!sched_getaffinity(0,sizeof(effective),&effective))for(unsigned i=0;i<CPU_SETSIZE;i++)if(CPU_ISSET(i,&effective)){effective_count++;if(i<64)mask|=1ull<<i;}
    LOGI("P23 thread=%s effective_cpus=%u mask_low64=%llx cpu_now=%d capacity_min=%u max=%u",name,effective_count,mask,sched_getcpu(),min,max);
    errno=0;int nice=getpriority(PRIO_PROCESS,0),nice_err=errno;
    LOGI("P24 thread=%s nice=%d nice_errno=%d allowed_cpus=%u preferred_cpus=%u capacity_known=%d affinity_applied=%d errno=%d",
         name,nice,nice_err,before,after,complete,applied,err);
    errno=saved;
}
/* P26: consume the existing five-second memory sample, no procfs I/O
 * or locks in the scratch reset path. 0=normal/unknown, 1=low, 2=critical.
 * Hysteresis prevents oscillating retention on successive summaries. */
static atomic_uint p26_scratch_pressure;
static void p26_sample_pressure(unsigned available){
    if(!available)return;
    unsigned old=atomic_load_explicit(&p26_scratch_pressure,memory_order_relaxed);
    unsigned next=atomic_load_explicit(&p38_fc_pressure,memory_order_relaxed)?
        mc7_p38_pressure(available,old):
        available<384u?2u:available<768u?(old==2u&&available<512u?2u:1u):available>=1024u?0u:old==2u?1u:old;
    if(next!=old){
        atomic_store_explicit(&p26_scratch_pressure,next,memory_order_relaxed);
        LOGI("P26 scratch pressure=%u previous=%u available_mib=%u; completed resets only",next,old,available);
    }
#if defined(__BIONIC__) && defined(M_PURGE)
    if(next>=1u){
        static atomic_uint_fast64_t last_purge_s;
        struct timespec ts={0};
        if(!clock_gettime(CLOCK_MONOTONIC,&ts)&&ts.tv_sec>0){
            uint64_t now_s=(uint64_t)ts.tv_sec,prev_s=atomic_load_explicit(&last_purge_s,memory_order_relaxed);
            if((next>old||now_s>=prev_s+30u)&&
               atomic_compare_exchange_strong_explicit(&last_purge_s,&prev_s,now_s,memory_order_relaxed,memory_order_relaxed)){
                (void)mallopt(M_PURGE,0);
            }
        }
    }
#endif
}
static void p23_cmd_sample(void);
#include "mc7_texel_probe.h"
#include "mc7_lgrid_dump.h"
#include "mc7_diag75.h"
#include "mc7_serial.h"
#include "mc7_bc_upload.h"
#include "mc7_tbuf_twin.h"
#include "mc7_bindless_fill.h"
#include "mc7_push_emu.h"
#include "mc7_bindless_guard.h"
#include "mc7_menu_fill.h"
static VKAPI_ATTR VkResult VKAPI_CALL p40_alloc_desc(VkDevice dev,const VkDescriptorSetAllocateInfo *ai,VkDescriptorSet *out){
    VkResult r=r60_alloc_desc(dev,ai,out);
    uintptr_t bl=atomic_load(&p40_bl_layout);
    if(r==VK_SUCCESS&&bl&&ai&&out&&ai->pSetLayouts)
        for(uint32_t i=0;i<ai->descriptorSetCount;i++)
            if((uintptr_t)ai->pSetLayouts[i]==bl)p40_bl_fill(dev,out[i]);
    return r;
}
#include "mc7_fbl_emu.h"
static atomic_uint_fast64_t p23_last_summary,p23_wait_count,p23_wait_us,p23_wait_errors;
static atomic_uint_fast64_t p40_timeline_calls,p40_timeline_us,p40_timeline_replay_us;
/* Every 5 s, at a command buffer's end: the memory that is left, for the upload scratch and Bionic's free pages (P26); every 30 s a line. */
static void p23_cmd_sample(void){
    if(!atomic_load_explicit(&p22_thread_audit,memory_order_relaxed))return;
    const uint64_t now=r101_now_us();
    uint64_t last=atomic_load_explicit(&p23_last_summary,memory_order_relaxed);
    if(!now||now<last||now-last<5000000u||
       !atomic_compare_exchange_strong_explicit(&p23_last_summary,&last,now,memory_order_relaxed,memory_order_relaxed))return;
    const unsigned available=r105_available_mib();
    p26_sample_pressure(available);
    static atomic_uint n;
    if(atomic_fetch_add_explicit(&n,1,memory_order_relaxed)%6u)return;
    struct rusage ru={0};(void)getrusage(RUSAGE_SELF,&ru);
    LOGI("P23 memory available_mib=%u major_faults=%ld maxrss_kib=%ld; texture uploads converted=%llu, scratch_mib=%llu, errors=%u",available,ru.ru_majflt,ru.ru_maxrss,
        (unsigned long long)(atomic_load_explicit(&bc_uploads,memory_order_relaxed)+atomic_load_explicit(&r32_etc_uploads,memory_order_relaxed)),
        (unsigned long long)(atomic_load_explicit(&bc_bytes,memory_order_relaxed)>>20),atomic_load_explicit(&bc_errors,memory_order_relaxed));
}
static VKAPI_ATTR VkResult VKAPI_CALL p23_wait_fences(VkDevice dev,uint32_t n,const VkFence *fences,VkBool32 all,uint64_t timeout){
    PFN_vkWaitForFences fn=(PFN_vkWaitForFences)r56_cached_proc(dev,"vkWaitForFences");
    if(!fn)return VK_ERROR_INITIALIZATION_FAILED;
    uint64_t start=r101_now_us();
    VkResult r=fn(dev,n,fences,all,timeout);
    uint64_t stop=r101_now_us(),elapsed=stop>=start?stop-start:0;
    atomic_fetch_add_explicit(&p23_wait_count,1,memory_order_relaxed);
    atomic_fetch_add_explicit(&p23_wait_us,elapsed,memory_order_relaxed);
    if(r<0)atomic_fetch_add_explicit(&p23_wait_errors,1,memory_order_relaxed);
    static atomic_uint slow;
    if(r<0||(elapsed>=100000u&&!(atomic_fetch_add_explicit(&slow,1,memory_order_relaxed)&31u)))
        LOGI("P23 fence wait wall_us=%llu count=%u result=%d",(unsigned long long)elapsed,n,r);
    return r;
}
/* NXNative uses the core command for both upload and render timelines.
 * Time only blocking calls and keep the native result and timeout intact. */
static VKAPI_ATTR VkResult VKAPI_CALL p40_wait_semaphores(VkDevice dev,const VkSemaphoreWaitInfo *info,uint64_t timeout){
    PFN_vkWaitSemaphores fn=(PFN_vkWaitSemaphores)r56_cached_proc(dev,"vkWaitSemaphores");
    if(!fn)return VK_ERROR_INITIALIZATION_FAILED;
    if(!timeout)return fn(dev,info,timeout);
    uint64_t start=r101_now_us();
    VkResult r=fn(dev,info,timeout);
    uint64_t stop=r101_now_us(),elapsed=start&&stop>=start?stop-start:0;
    atomic_fetch_add_explicit(&p40_timeline_calls,1,memory_order_relaxed);
    atomic_fetch_add_explicit(&p40_timeline_us,elapsed,memory_order_relaxed);
    if(!strcmp(p24_record_name,"vk-replay"))
        atomic_fetch_add_explicit(&p40_timeline_replay_us,elapsed,memory_order_relaxed);
    static atomic_uint slow;
    if(r<0||(elapsed>=100000u&&!(atomic_fetch_add_explicit(&slow,1,memory_order_relaxed)&31u))){
        char role[16]="unknown";
        pthread_getname_np(pthread_self(),role,sizeof(role));
        LOGI("P40 TIMELINE slow thread=%s wall_us=%llu result=%d",role,(unsigned long long)elapsed,r);
    }
    return r;
}
#include "mc7_etc_copy_guard.h"
#include "mc7_p111_overlap.h"
#include "mc7_p131_gather.h"
#include "mc7_p132_aniso.h"
#include "mc7_p138_coords.h"
#include "mc7_p148_shadow_edge.h"
#include "mc7_p175_shadow_dark.h"
#include "mc7_p154_geometry.h"
#include "mc7_p155_one_if.h"
#include "mc7_p163_lean.h"
#include "mc7_p168_pixel_rows.h"
#include "mc7_p170_dof.h"
#include "mc7_p110_upload_group.h"
#include "mc7_p125_shadow_bias.h"
#include "mc7_etc_probe.h"
#include "mc7_tex_probe_guard.h"
#include "mc7_loop_guard.h"
#include "mc7_shader_cache.h"
/* P83: memory advice applies only to our private RAM cache. The host's
 * texture eviction and FC's 114/B5 lifetime/cap do not change. The P76
 * background worker also samples this, even between shader creations. */
static pthread_mutex_t p83_pressure_mu=PTHREAD_MUTEX_INITIALIZER;
static unsigned p83_level;
static uint64_t p85_prev_us;
static long p85_prev_faults;
static atomic_uint_fast64_t p83_last_poll;
static void p83_pressure_observe(unsigned available){
    if(!available)return;
    pthread_mutex_lock(&p83_pressure_mu);
    const uint64_t now=r101_now_us();
    if(p85_prev_us&&now>=p85_prev_us&&now-p85_prev_us<2000000u){pthread_mutex_unlock(&p83_pressure_mu);return;}
    double psi=r106_psi_avg10("/proc/pressure/memory","some"),fault_rate=-1.0;
    struct rusage ru;
    if(getrusage(RUSAGE_SELF,&ru)==0){
        if(p85_prev_us&&now>p85_prev_us&&ru.ru_majflt>=p85_prev_faults)
            fault_rate=(double)(ru.ru_majflt-p85_prev_faults)*1000000.0/(double)(now-p85_prev_us);
        p85_prev_faults=ru.ru_majflt;
    }
    p85_prev_us=now;
    const unsigned next=p85_pressure_level(available,p83_level,psi,fault_rate);
    if((mc7_db114()||p1_title("/0100C49025D3E000"))&&nx_compat_mode())
        mc7_hp_pressure(next);
    if(next!=p83_level){
        unsigned removed=p83_trim_ram(next);p83_level=next;
        LOGI("P83/P85 shader RAM cache pressure=%u available=%u MiB psi=%.2f major_faults/s=%.1f evicted=%u (live images unchanged)",next,available,psi,fault_rate,removed);
    }
    pthread_mutex_unlock(&p83_pressure_mu);
}
static void p83_pressure_poll(void){
    uint64_t now=r101_now_us();uint_fast64_t prev=atomic_load_explicit(&p83_last_poll,memory_order_relaxed);
    if(!now||now<prev||(prev&&now-prev<2000000u))return;
    if(atomic_compare_exchange_strong_explicit(&p83_last_poll,&prev,now,memory_order_relaxed,memory_order_relaxed))
        p83_pressure_observe(r105_available_mib());
}

/* The loader can still be attaching dispatch state while this callback
 * runs. Remember the queue for the reviewed host's initialization timeline,
 * which it creates after its vkGetDeviceQueue call has returned. */
static VKAPI_ATTR void VKAPI_CALL p40_get_device_queue(VkDevice dev,
    uint32_t family,uint32_t index,VkQueue *queue)
{
    PFN_vkGetDeviceQueue get=(PFN_vkGetDeviceQueue)r56_cached_proc(dev,"vkGetDeviceQueue");
    if(!get){*queue=VK_NULL_HANDLE;return;}
    get(dev,family,index,queue);
    if(index||!*queue)return;

    pthread_mutex_lock(&memory_lock);
    struct tracked_device *d=devices;
    while(d&&d->device!=dev)d=d->next;
    if(d&&d->probe_etc_pending&&family==d->probe_family){
        d->probe_queue=*queue;
        d->probe_queue_thread=pthread_self();
    }
    pthread_mutex_unlock(&memory_lock);
}

/* P71 (118.40.123): the BC/ETC decoder's compute pipelines (5 to 9, made
 * without a cache) were made by the first compressed texture: Sparking!
 * ZERO's first BC3 vkCreateImage took 1129.9 ms in the 121 session (its
 * startup frame of 1.3 s). Once the texture probe has chosen the decoders,
 * they are made on a thread of their own; the first texture finds them
 * ready, or waits only for the rest. MC7_BC_EARLY=0 off. */
static void *p71_bg_main(void *arg){
    VkDevice dev=(VkDevice)arg;
    struct timespec a,b;clock_gettime(CLOCK_MONOTONIC,&a);
    const struct bc_device *d=bc_device_enabled(dev)?bc_init(dev):NULL;
    clock_gettime(CLOCK_MONOTONIC,&b);
    LOGI("P71 BC/ETC decoder made ahead of the first compressed texture: %s in %.1f ms (MC7_BC_EARLY=0 off)",
         d?"ready":"not made",(double)(b.tv_sec-a.tv_sec)*1e3+(double)(b.tv_nsec-a.tv_nsec)/1e6);
    atomic_store(&p71_bg_dev,VK_NULL_HANDLE);
    return NULL;
}
/* P178: the game's images made ahead, from the moment its device is ready for them (or, should that moment not be seen, from its first image on) */
static _Atomic(VkDevice) p178_begun;
static void p178_stop(VkDevice dev){VkDevice d=dev;atomic_compare_exchange_strong(&p178_begun,&d,VK_NULL_HANDLE);p178_end(dev);}
static void p178_start(VkDevice dev){
    if(!nx_compat_mode()||atomic_load_explicit(&p178_begun,memory_order_relaxed)==dev)return;
    const char *temp=getenv("DM_TEMP");if(!temp||temp[0]!='/')return;
    atomic_store(&p178_begun,dev);
    const struct p178_calls c={(PFN_vkCreateImage)r56_cached_proc(dev,"vkCreateImage"),(PFN_vkDestroyImage)r56_cached_proc(dev,"vkDestroyImage"),r105_available_mib};
    p178_begin(dev,&c,p76_open_dir());
}
static void p71_bc_early(VkDevice dev){
    const char *e=getenv("MC7_BC_EARLY");
    if((e&&!strcmp(e,"0"))||!bc_device_enabled(dev))return;
    VkDevice none=VK_NULL_HANDLE;
    if(!atomic_compare_exchange_strong(&p71_bg_dev,&none,dev))return;
    pthread_attr_t at;pthread_t t;
    if(pthread_attr_init(&at)){atomic_store(&p71_bg_dev,VK_NULL_HANDLE);return;}
    pthread_attr_setdetachstate(&at,PTHREAD_CREATE_DETACHED);
    if(pthread_create(&t,&at,p71_bg_main,dev))atomic_store(&p71_bg_dev,VK_NULL_HANDLE);
    pthread_attr_destroy(&at);
}
static VKAPI_ATTR VkResult VKAPI_CALL p40_create_semaphore(VkDevice dev,
    const VkSemaphoreCreateInfo *info,const VkAllocationCallbacks *alloc,VkSemaphore *out)
{
    PFN_vkCreateSemaphore create=(PFN_vkCreateSemaphore)r56_cached_proc(dev,"vkCreateSemaphore");
    if(!create)return VK_ERROR_INITIALIZATION_FAILED;
    VkResult result=create(dev,info,alloc,out);
    if(result!=VK_SUCCESS)return result;
    const VkBaseInStructure *next=info->pNext;
    if(!next||next->sType!=VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO||
       ((const VkSemaphoreTypeCreateInfo *)next)->semaphoreType!=VK_SEMAPHORE_TYPE_TIMELINE)return result;

    VkQueue queue=VK_NULL_HANDLE;
    VkPhysicalDevice pd=VK_NULL_HANDLE;
    VkPhysicalDeviceMemoryProperties memory;
    uint32_t family=0;
    bool fc_blit=false,p63_blit=false,forced=false;
    pthread_mutex_lock(&memory_lock);
    struct tracked_device *d=devices;
    while(d&&d->device!=dev)d=d->next;
    if(d&&d->probe_etc_pending&&d->probe_queue&&pthread_equal(d->probe_queue_thread,pthread_self())){
        d->probe_etc_pending=false;
        queue=d->probe_queue;
        pd=d->physical;
        memory=d->memory;
        family=d->probe_family;
        fc_blit=d->probe_fc_blit;
        p63_blit=d->probe_p63_blit;
        forced=d->probe_forced;
    }
    pthread_mutex_unlock(&memory_lock);
    if(!queue){p178_start(dev);return result;}

    int mark_dir=p63_app_cache_dir();
    if(!p63_probe_begin_at(mark_dir,forced)){
        LOGI("P63 texture probe skipped: an earlier run stopped inside it, BC decoder kept (MC7_ETC_PROBE=1 retries)");
        close(mark_dir);
        p178_start(dev);
        return result;
    }
    LOGI("P40 startup: running texture probe after host queue acquisition (crash marker %s)",mark_dir>=0?"on":"unavailable");
    r31_probe_etc(dev,pd,queue,family,&memory);
    p63_probe_end_at(mark_dir);
    if(mark_dir>=0)close(mark_dir);
    if((fc_blit||p63_blit)&&atomic_load(&r32_etc_passed_device)==dev){
        unsigned modes=p40_fc_etc_blit_caps(dev,pd,family);
        atomic_store_explicit(&p40_fc_etc_blit_modes,modes,memory_order_relaxed);
        atomic_store(fc_blit?&p40_fc_etc_device:&p63_blit_device,dev);
        LOGI("P%d ETC decode blit RGB8=%d BC1=%d RGBA8=%d",fc_blit?40:63,!!(modes&(1u<<0)),!!(modes&(1u<<1)),!!(modes&(1u<<3)));
    }
    LOGI("P63 texture probe done: ETC2/EAC %s, runtime modes 0x%x",
        atomic_load(&r32_etc_passed_device)==dev?"on":"off",atomic_load(&r42_etc_runtime_modes));
    p71_bc_early(dev);
    p178_start(dev);
    return result;
}

static pthread_once_t r64_cache_once=PTHREAD_ONCE_INIT;
static int r64_shader_dir=-1;
static bool r64_deep;
static bool p3_shader_deep_requested(void){
    const char *v=getenv("MC7_SHADER_DEEP");
    /* P8 cold deep-cache run regressed. Default to the proven normal
     * shader namespace; deep stays an explicit, separately cached test. */
    return v&&!strcmp(v,"1");
}
static atomic_uint_fast64_t r64_cache_hits,r64_cache_writes,r64_cache_misses;
static void r64_cache_init(void){
    const char *opt=getenv("MC7_SHADER_CACHE");
    r64_deep=p3_shader_deep_requested();
    if(!opt||strcmp(opt,"0"))r64_shader_dir=r64_deep?r64_open_cache_mode(true):r64_open_cache();
    LOGI("P3 shader deep mode=%d",r64_deep);
    const char *index_opt=getenv("MC7_MESA_CACHE_INDEX");
    bool indexed=(!index_opt||strcmp(index_opt,"0"))&&p12_index_init(r64_shader_dir);
    LOGI("P12 Mesa-style persistent cache slot index=%d",indexed);
    LOGI("R118 persistent shader cache=%s",r64_shader_dir>=0?"private":"unavailable/disabled");
}
extern int mc7_r63_optimize(const uint32_t *words,size_t n,uint32_t **out,size_t *out_n,int deep);
static bool r63_opt_enabled(void){
    const char *host=getenv("DM_BUILD_COMMIT"),*opt=getenv("MC7_SHADER_OPT");
    /* Exact Witcher 0.2.1 has a sustained GPU bottleneck. Enable the
     * existing conservative validated graphics-only optimizer, not deep
     * mode, fast math, precision changes or shader skipping. */
    return nx_compat_mode()&&!mc7_db114()&&(p1_reviewed_host(host)||(p1_host_022(host)&&!p1_title("/0100C49025D3E000"))||(p1_host_portable(host)&&mc7_w5_witcher(host)))&&(!opt||strcmp(opt,"0"));
}
static atomic_uint_fast64_t r63_shader_attempts,r63_shader_used,r63_shader_fallback,r63_shader_saved;
static VKAPI_ATTR VkResult VKAPI_CALL r63_create_shader_inner(VkDevice dev,const VkShaderModuleCreateInfo *ci,
    const VkAllocationCallbacks *a,VkShaderModule *out);
/* P64 (118.40.115): every shader loop bounded (mc7_loop_guard.h), as
 * TOTKDroid does on Mali: a loop that never ends holds the GPU until the
 * kernel driver ends the job (Sparking! ZERO's 4 s stops). Passes per loop
 * entry before the loop is left; 0 off. MC7_LOOP_GUARD=0 off, 1 on with the
 * default cap (every title), N cap N (at least 1024). Default 100000
 * (TOTKDroid's) for the P63 titles on 0.1.11. Decided once the title is
 * known. */
extern int mc7_spv_validate(const uint32_t *words,size_t n,char *msg,size_t msg_size);
#include "mc7_p84_alpha_vk.h"
static atomic_uint p64_cap_state=UINT_MAX;
static unsigned p64_loop_cap(void){
    unsigned c=atomic_load(&p64_cap_state);
    if(c!=UINT_MAX)return c;
    const char *e=getenv("MC7_LOOP_GUARD");
    if(!nx_compat_mode()||(!e&&!getenv("DM_TEMP")))return 0;
    if(e){
        char *end=NULL;unsigned long v=strtoul(e,&end,10);
        if(!end||end==e||*end)v=0;
        c=v==0?0:v==1?100000u:v<1024?1024u:v>0x7fffffffu?0x7fffffffu:(unsigned)v;
    }else c=p64_guard_title_host(getenv("DM_BUILD_COMMIT"))?100000u:0;
    atomic_store(&p64_cap_state,c);
    LOGI("P64 shader loop guard: %s, %u passes per loop entry (MC7_LOOP_GUARD=0 off, 1 on, N cap)",c?"on":"off",c);
    return c;
}
static atomic_uint p64_mods,p64_loops,p64_guarded,p64_left,p64_refused;
/* malloc'd guarded copy of a module, or NULL (no loop to guard, or the
 * result not valid SPIR-V: the module stays as it was) */
static uint32_t *p64_guard_module(const uint32_t *w,size_t nw,unsigned cap,uint64_t h,size_t *out_n){
    struct mc7_lg_stats st;
    uint32_t *g=mc7_lg_apply(w,nw,cap,out_n,&st);
    if(!st.loops){free(g);return NULL;}
    unsigned loops=atomic_fetch_add(&p64_loops,st.loops)+st.loops;
    unsigned left=atomic_fetch_add(&p64_left,st.skipped)+st.skipped;
    if(!g)return NULL;
    char msg[192];
    if(mc7_spv_validate(g,*out_n,msg,sizeof msg)!=1){
        unsigned k=atomic_fetch_add(&p64_refused,1)+1;
        if(k<=8||!(k&63u))LOGI("P64 loop guard: module %016llx left as it was (%u refused): %s",(unsigned long long)h,k,msg);
        free(g);*out_n=0;return NULL;
    }
    unsigned k=atomic_fetch_add(&p64_mods,1)+1;
    unsigned gd=atomic_fetch_add(&p64_guarded,st.guarded)+st.guarded;
    if(k<=8||!(k&63u))
        LOGI("P64 loop guard: %u modules, %u of %u loops bounded, %u left (last %016llx: %u back edge, %u header, %u break, %u unroll)",
             k,gd,loops,left,(unsigned long long)h,st.by_back_edge,st.by_header,st.by_break,st.unroll);
    return g;
}
/* P66 (118.40.120): NaN, infinities and signed zeros kept in every shader
 * (mc7_nan_keep.h). FC 27 by default on the 0.1.11 family (0.1.11, 2.0),
 * when the device keeps them for 32-bit floats; MC7_NAN_KEEP=0 off, 1 on
 * for every title. Decided once the title is known. */
static atomic_int p66_state=-1;
static atomic_uint p66_mods,p66_modes,p66_minmax,p66_relaxed_mods,p66_relaxed,p66_f16,p66_refused;
static bool cv5_float_profile(void){
    const char *host=getenv("DM_BUILD_COMMIT");
    /* 114 is the device-tested reference: no default DB NaN rewrite. */
    return p1_title("/0100C49025D3E000")&&p1_is_0111(host);
}
static int p66_on(VkDevice dev){
    int s=atomic_load(&p66_state);
    if(s>=0)return s;
    if(!nx_compat_mode())return 0;
    const char *e=getenv("MC7_NAN_KEEP");
    if(!e&&!getenv("DM_TEMP"))return 0;
    /* 118.40.134: on the 0.2.2.x host with the P80 handheld set; 118.40.137: and for Sparking! ZERO; 118.40.139: FC 27 on the 0.2.2.x host only with the full 130 set
     * (MC7_LIGHT_SET=130) or MC7_NAN_KEEP=1: with it in every shader the Builder's scene colours were wrong at 1080p and the crowd and scenes of the 134-136 tests again */
    const bool want=e?strcmp(e,"0")!=0:(cv5_float_profile()&&(!p1_host_022(getenv("DM_BUILD_COMMIT"))||p80_full()));
    int keeps=-1;
    if(want){
        VkPhysicalDevice pd=VK_NULL_HANDLE;(void)r32_etc_device(dev,&pd);
        PFN_vkGetPhysicalDeviceProperties2 fn=atomic_load(&native_props2);
        if(!pd||!fn)return 0;                 /* asked again at the next module */
        VkPhysicalDeviceVulkan12Properties v12={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_PROPERTIES};
        VkPhysicalDeviceProperties2 p2={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2,.pNext=&v12};
        fn(pd,&p2);
        keeps=v12.shaderSignedZeroInfNanPreserveFloat32?1:0;
    }
    int v=want&&keeps==1,expect=-1;
    if(!atomic_compare_exchange_strong(&p66_state,&expect,v))return atomic_load(&p66_state);
    LOGI("P66 NaN, infinity and signed zero kept in every shader (SignedZeroInfNanPreserve 32, min / max / clamp NaN-exact): %s (%s; device %s; MC7_NAN_KEEP=0/1)",
         v?"on":"off",e?"MC7_NAN_KEEP":want?"float profile (FC 27, Sparking! ZERO)":"default off for this title",
         keeps<0?"not asked":keeps?"keeps fp32 NaN when asked":"does not keep fp32 NaN");
    return v;
}
/* P69 (118.40.123): the module P62 took, made again with the P69 band
 * (mc7_fc_bg_fill.h), then the passes the module hook runs after P62: clip
 * emulation, the loop guard, DenormPreserve and P66. NULL: not taken. */
static uint32_t *p69_chain(VkDevice dev,const uint32_t *w,size_t nw,size_t *on){
    size_t n=0,tn=0;int cls=0;
    uint32_t *cur=mc7_bg_vs_ex(w,nw,&n,&cls,&mc7_bg_band_p69),*t;
    if(!cur)return NULL;
    if(mc7_clip_emu_enabled()&&(t=mc7_clip_emu_apply(cur,n,&tn))){free(cur);cur=t;n=tn;}
    const unsigned cap=p64_loop_cap();
    if(cap){struct mc7_lg_stats st;if((t=mc7_lg_apply(cur,n,cap,&tn,&st))){
        char msg[96];
        if(st.loops&&mc7_spv_validate(t,tn,msg,sizeof msg)==1){free(cur);cur=t;n=tn;}else free(t);}}
    if(mc7_dn_on()&&(t=mc7_dn_inject(cur,n,&tn))){free(cur);cur=t;n=tn;}
    if(p66_on(dev)){struct mc7_nk_stats ks;if((t=mc7_nk_apply(cur,n,&tn,&ks))){free(cur);cur=t;n=tn;}}
    *on=n;return cur;
}
/* Queried only when creating the two tiled reduction modules. */
static bool mc7_w16_native16(VkDevice dev){
    VkPhysicalDevice pd=VK_NULL_HANDLE;
    (void)r32_etc_device(dev,&pd);
    PFN_vkGetPhysicalDeviceProperties2 fn=atomic_load(&native_props2);
    if(!pd||!fn)return false;
    VkPhysicalDeviceSubgroupProperties sg={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_PROPERTIES};
    VkPhysicalDeviceProperties2 p2={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2,.pNext=&sg};
    fn(pd,&p2);
    const VkSubgroupFeatureFlags need=VK_SUBGROUP_FEATURE_BASIC_BIT|VK_SUBGROUP_FEATURE_ARITHMETIC_BIT;
    return sg.subgroupSize==16 && (sg.supportedStages&VK_SHADER_STAGE_COMPUTE_BIT) &&
           (sg.supportedOperations&need)==need;
}
/* P170 (118.40.230): see mc7_p170_dof.h. The modules (few, looked up when a pipeline is made), the pipelines, and what this thread has bound. */
static pthread_mutex_t p170_mu = PTHREAD_MUTEX_INITIALIZER;
static p170_set p170_pipes; static p170_state p170_now;
static struct { VkShaderModule m; int kind; } p170_mods[64]; static atomic_uint p170_nmods;
static _Thread_local struct { VkCommandBuffer cb; int kind; uint32_t w, h; } p170_cb;
static bool p170_on(void) {
    static atomic_int st = -1; int v = atomic_load_explicit(&st, memory_order_relaxed);
    if (v < 0) { const char *e = getenv("MC7_FC_DOF"); v = nx_compat_mode() && p1_title("/0100C49025D3E000") && !(e && !strcmp(e, "1")); if (getenv("DM_TEMP")) atomic_store(&st, v); }
    return v > 0;
}
static void p170_note(VkShaderModule m, int kind) {   /* kind 0: the module is gone, or is something else */
    if (!m || (!kind && !atomic_load_explicit(&p170_nmods, memory_order_acquire))) return;
    pthread_mutex_lock(&p170_mu);
    unsigned free_ = 64, n = atomic_load(&p170_nmods);
    for (unsigned i = 0; i < n; i++) { if (p170_mods[i].m == m) { free_ = i; break; } if (!p170_mods[i].m && free_ == 64) free_ = i; }
    if (kind) { if (free_ == 64 && n < 64) { free_ = n; atomic_store(&p170_nmods, n + 1); } if (free_ < 64) { p170_mods[free_].m = m; p170_mods[free_].kind = kind; } }
    else if (free_ < 64 && p170_mods[free_].m == m) p170_mods[free_].m = VK_NULL_HANDLE;
    pthread_mutex_unlock(&p170_mu);
}
static void p170_made(uint32_t n, const VkGraphicsPipelineCreateInfo *ci, const VkPipeline *out) {
    if (!atomic_load_explicit(&p170_nmods, memory_order_acquire)) return;
    for (uint32_t i = 0; i < n; i++) {
        if (!out[i] || !ci[i].pStages) continue;
        int kind = P170_NONE;
        pthread_mutex_lock(&p170_mu);
        for (uint32_t k = 0; k < ci[i].stageCount; k++) if (ci[i].pStages[k].stage == VK_SHADER_STAGE_FRAGMENT_BIT)
            for (unsigned j = 0, all = atomic_load(&p170_nmods); j < all; j++) if (p170_mods[j].m == ci[i].pStages[k].module) kind = p170_mods[j].kind;
        const int is = p170_pipeline(kind, ci[i].pColorBlendState);
        if (is) p170_put(&p170_pipes, (uint64_t)(uintptr_t)out[i], is);
        pthread_mutex_unlock(&p170_mu);
        if (kind == P170_BLEND) {
            static atomic_uint said; const VkPipelineColorBlendStateCreateInfo *b = ci[i].pColorBlendState; const VkPipelineColorBlendAttachmentState *x = b && b->attachmentCount ? b->pAttachments : NULL;
            if (atomic_fetch_add(&said, 1) < 4) LOGI("P170 FC depth of field of scenes and replays: its last draw %s (blend %d, factors %d %d; MC7_FC_DOF=1 as the game has it)", is ? "left out" : "not as known, drawn",
                x ? (int)x->blendEnable : -1, x ? (int)x->srcColorBlendFactor : -1, x ? (int)x->dstColorBlendFactor : -1);
        }
    }
}
static void p170_begin(VkCommandBuffer cb, VkExtent2D e) {
    if (!atomic_load_explicit(&p170_pipes.used, memory_order_relaxed)) return;
    if (p170_cb.cb != cb) { p170_cb.cb = cb; p170_cb.kind = P170_NONE; }
    p170_cb.w = e.width; p170_cb.h = e.height;
}
static uint64_t p99_now_ms(void);
static inline bool p170_left_out(VkCommandBuffer cb) {
    if (!p170_cb.kind || p170_cb.cb != cb) return false;
    const bool skip = p170_skip(&p170_now, p170_cb.kind, p170_cb.w, p170_cb.h, p99_now_ms());
    if (skip && p170_cb.kind == P170_BLEND) {
        const unsigned k = atomic_load_explicit(&p170_now.blends, memory_order_relaxed);
        if (k == 1 || (k >= 256 && !(k & (k - 1)))) LOGI("P170 FC scenes and replays sharp: %u pictures of %ux%u without the blur, %u smaller passes left out with it", k, p170_cb.w, p170_cb.h, atomic_load_explicit(&p170_now.others, memory_order_relaxed));
    }
    return skip;
}
/* P40 shader io (mc7_shader_io.h): patches from Download/MC7/patches, dumps
 * and the module-to-hash map the pipeline index uses. */
static VKAPI_ATTR VkResult VKAPI_CALL r63_create_shader(VkDevice dev,const VkShaderModuleCreateInfo *ci,
    const VkAllocationCallbacks *a,VkShaderModule *out){
    size_t bytes=0;uint64_t h=0;
    const VkShaderModuleCreateInfo *original=ci;
    uint32_t *p=mc7_shader_io_pre(ci,&bytes,&h);
    const char *witcher_patch=NULL;
    uint32_t *w18_previous=NULL;
    VkShaderModuleCreateInfo w18_retry={0};
    if(!p&&ci){
        int old=mc7_w15_kind(h,ci->codeSize);
        const struct mc7_w16_rule *rule=mc7_w16_find(h,ci->codeSize);
        int exposure=mc7_w17_kind(h,ci->codeSize);
        bool light=cv3_find(h,ci->codeSize)!=NULL;
        if((old||rule||exposure||light)&&mc7_w5_witcher(getenv("DM_BUILD_COMMIT"))){
            if(light){
                p=cv2_light_apply(ci->pCode,ci->codeSize,h,&bytes);
                if(p)witcher_patch="filmic-output";
            }else if(exposure){
                p=mc7_w17_apply(ci->pCode,ci->codeSize,h,&bytes);
                if(p)witcher_patch="exposure-bounds";
            }else if(old){
                p=mc7_w15_apply(ci->pCode,ci->codeSize,h,&bytes);
                if(p)witcher_patch=old==1?"histogram":"D16";
                if(p&&old==2&&mc7_witcher_wide()&&mc7_uw_on()>0&&
                   mc7_display_20_9(getenv("DM_VK_PICTURE_ASPECT"))&&!mc7_display_plan()){
                    size_t wide_bytes=0;
                    uint32_t *wide=cv5_shadow_x(p,bytes,&wide_bytes);
                    if(wide){
                        w18_previous=p;
                        w18_retry=*ci;w18_retry.pCode=p;w18_retry.codeSize=bytes;
                        p=wide;bytes=wide_bytes;witcher_patch="D16-projection";
                    }
                }
            }else{
                bool native16=rule->kind==W16_REDUCE && mc7_w16_native16(dev);
                p=mc7_w16_apply(ci->pCode,ci->codeSize,h,native16,&bytes);
                if(p){
                    witcher_patch=rule->kind==W16_TILE?"tile-sync":native16?"depth16":"D16";
                    size_t w18_bytes=0;
                    uint32_t *w18=mc7_w18_apply(p,bytes,h,&w18_bytes);
                    if(w18){
                        w18_previous=p;
                        w18_retry=*ci;w18_retry.pCode=p;w18_retry.codeSize=bytes;
                        p=w18;bytes=w18_bytes;witcher_patch="local-atomics";
                    }
                }
            }
        }
    }
    VkShaderModuleCreateInfo m;
    if(p){m=*ci;m.pCode=p;m.codeSize=bytes;ci=&m;}
    /* OpIsNan / OpIsInf as bit tests (mc7_nan_bits.h): opt-in since 118.40.52
     * (MC7_NAN_BITS=1). Decided once the title is known.
     * 118.40.118: on by default for FC 27 on the 0.1.11 family (0.1.11, 2.0).
     * The translator keeps the Switch's NaN rules with OpIsNan / OpIsInf, and
     * Vulkan lets a compiler assume no NaN or Inf without float controls, so
     * the vendor compiler may fold those tests to false; a NaN that gets past
     * them reaches the exposure and lighting (field light flickering on 2.0;
     * MaliPeanutGPT's scan saw FC 27 fragment b8e5d704c13cb6e0 write a 256x1
     * RGBA16F target all NaN in bursts). */
    static atomic_int nb_on=-1;
    int on=atomic_load(&nb_on);
    if(on<0&&nx_compat_mode()){
        const char *e=getenv("MC7_NAN_BITS");
        if(e||getenv("DM_TEMP")){
            on=e?strcmp(e,"0")!=0:   /* 118.40.52: opt-in; it did not fix Hogwarts' shadows */
                cv5_float_profile();
            atomic_store(&nb_on,on);
            LOGI("P40 NaN bit tests: %s (OpIsNan/OpIsInf kept from fast-math folding; FC 27 / Sparking float profile; MC7_NAN_BITS=0/1)",on?"on":"off");
        }
    }
    /* P150 (118.40.234): the materials' grid in the shadow map, asked of the map (mc7_p150_shadow_size.h). Before P140, which joins reads of the constants */
    uint32_t *sg=NULL;
    static atomic_int sg_on=-1;int sgo=atomic_load(&sg_on);
    if(sgo<0&&nx_compat_mode()&&getenv("DM_TEMP")){sgo=p1_title("/0100C49025D3E000")&&p150_size()!=P150_SIDE;atomic_store(&sg_on,sgo);}
    if(sgo>0&&ci&&ci->pCode&&!(ci->codeSize%4)){
        size_t sn=0;unsigned reads=0;sg=p150_lookup(ci->pCode,ci->codeSize/4,&sn,&reads);
        if(sg){m=*ci;m.pCode=sg;m.codeSize=sn*4;ci=&m;
            static atomic_uint mods;const unsigned k=atomic_fetch_add(&mods,1)+1;
            if(k==1||!(k&(k-1)))LOGI("P150 shadow map: %u pixel shaders ask it for its size (%u reads in this one)",k,reads);}
    }
    /* P175 (118.40.235): the shadows of players and goal on the pitch, darker (mc7_p175_shadow_dark.h). On the game's own words: the parts below change their form */
    uint32_t *dk=NULL;
    static atomic_int dk_on=-1;int dko=atomic_load(&dk_on);
    if(dko<0&&nx_compat_mode()&&getenv("DM_TEMP")){
        const bool fc=p1_title("/0100C49025D3E000");dko=fc?(int)p175_percent(getenv("MC7_FC_SHADOW_DARK")):0;atomic_store(&dk_on,dko);
        if(fc)LOGI("P175 shadows on FC's pitch: %d %% darker where no sun comes through (MC7_FC_SHADOW_DARK, 0 to 90, 0 off)",dko);}
    if(dko>0&&ci&&ci->pCode&&!(ci->codeSize%4)){
        size_t dn=0;dk=p175_dark(ci->pCode,ci->codeSize/4,(uint32_t)dko,&dn);
        if(dk){m=*ci;m.pCode=dk;m.codeSize=dn*4;ci=&m;
            static atomic_uint mods;LOGI("P175 shadows on the pitch: shader %u (%016llx)",atomic_fetch_add(&mods,1)+1,(unsigned long long)h);}
    }
    /* P138 (118.40.207): FC 27's pixel shaders read their textures without a test in front (mc7_p138_coords.h) */
    uint32_t *pc=NULL;
    static atomic_int pc_on=-1;int pco=atomic_load(&pc_on);
    if(pco<0&&nx_compat_mode()&&getenv("DM_TEMP")){
        const char *e=getenv("MC7_FC_COORDS");pco=p1_title("/0100C49025D3E000")&&!(e&&!strcmp(e,"0"));atomic_store(&pc_on,pco);
        if(p1_title("/0100C49025D3E000"))LOGI("P138 texture reads of FC's pixel shaders: %s (MC7_FC_COORDS=0 off)",pco?"no test for a number before each":"as the host made them");}
    /* 209: three materials whose registers it pushes past 32, which halves how many pixels are in flight at once (counted offline: the arithmetic stays the same) */
    const bool as_made=h==UINT64_C(0xe8168b95c6eede16),reads_as_made=as_made||h==UINT64_C(0x02a38d2de8db3a9c)||h==UINT64_C(0x42216138837f0759);
    if(pco>0&&!as_made&&ci&&ci->pCode&&!(ci->codeSize%4)){
        unsigned reads=0;pc=p138_coords(ci->pCode,ci->codeSize/4,&reads);
        if(pc){m=*ci;m.pCode=pc;ci=&m;
            static atomic_uint mods,all;const unsigned k=atomic_fetch_add(&mods,1)+1,t=atomic_fetch_add(&all,reads)+reads;
            if(k==1||!(k&(k-1)))LOGI("P138 texture reads: %u pixel shaders, %u reads",k,t);}
    }
    /* P140 (118.40.208): and their buffers four values at a time (mc7_p140_wide_reads.h) */
    uint32_t *wr=NULL;
    static atomic_int wr_on=-1;int wro=atomic_load(&wr_on);
    if(wro<0&&nx_compat_mode()&&getenv("DM_TEMP")){
        const char *e=getenv("MC7_FC_READS");wro=p1_title("/0100C49025D3E000")&&!(e&&!strcmp(e,"0"));atomic_store(&wr_on,wro);
        if(p1_title("/0100C49025D3E000"))LOGI("P140 buffer reads of FC's pixel shaders: %s, records %s (MC7_FC_READS=0 off)",wro?"neighbours joined":"as the host made them",atomic_load(&p140_records)?"too":"not");}
    if(wro>0&&!reads_as_made&&ci&&ci->pCode&&!(ci->codeSize%4)){
        /* two materials need the registers more than the reads (counted offline: 345 -> 360 and 723 -> 855 with their records joined, 327 and 688 without) */
        const bool tight=h==UINT64_C(0xb430be65e675fe4e)||h==UINT64_C(0xc4dad15c68193bc0);
        size_t wn=0;unsigned was=0,now=0;wr=p140_wide_reads(ci->pCode,ci->codeSize/4,atomic_load(&p140_records)&&!tight,&wn,&was,&now);
        if(wr){m=*ci;m.pCode=wr;m.codeSize=wn*4;ci=&m;
            static atomic_uint mods,all,left;const unsigned k=atomic_fetch_add(&mods,1)+1,t=atomic_fetch_add(&all,was)+was,l=atomic_fetch_add(&left,now)+now;
            if(k==1||!(k&(k-1)))LOGI("P140 buffer reads: %u pixel shaders, %u reads made %u",k,t,l);}
    }
    /* P154 (118.40.215, 216): FC 27's vertex shaders, and the two that move its players, reach their buffers in fewer steps (mc7_p154_geometry.h) */
    static atomic_int ge_on=-1;int geo=atomic_load(&ge_on);
    if(geo<0&&nx_compat_mode()&&getenv("DM_TEMP")){
        const bool db=mc7_db114();
        const char *e=getenv(db?"MC7_DB_GEOMETRY":"MC7_FC_GEOMETRY");
        geo=(e&&!strcmp(e,"0"))?P154_OFF:db?P154_DB:p1_title("/0100C49025D3E000")?P154_FC:P154_OFF;
        atomic_store(&ge_on,geo);
        if(db)LOGI("P179 DB vertex rows=%d (compute and fragment unchanged)",geo==P154_DB);
        if(p1_title("/0100C49025D3E000"))LOGI("P154 buffers of FC's vertex shaders and the two that move the players: %s (MC7_FC_GEOMETRY=0 off)",geo?"neighbours in one step":"as the host made them");}
    if(geo>0&&!wr&&ci&&ci->pCode&&!(ci->codeSize%4)){
        const int stage=mc7_spv_stage(ci->pCode,ci->codeSize/4);size_t wn=0;unsigned uses=0,rows=0;
        if(p154_stage(geo,stage))wr=p154_geometry(ci->pCode,ci->codeSize/4,(uint32_t)stage,&wn,&uses,&rows);
        if(wr&&geo==P154_DB){
            char err[160]={0};
            if(mc7_spv_validate(wr,wn,err,sizeof err)!=1){
                LOGI("P179 DB vertex %016llx kept original: %s",(unsigned long long)h,err);
                free(wr);wr=NULL;
            }
        }
        if(wr){m=*ci;m.pCode=wr;m.codeSize=wn*4;ci=&m;
            static atomic_uint mods[2],all,left;const unsigned k=atomic_fetch_add(&mods[stage==5],1)+1,t=atomic_fetch_add(&all,uses)+uses,l=atomic_fetch_add(&left,rows)+rows;
            if(k==1||!(k&(k-1)))LOGI("P154 geometry: %u vertex and %u compute shaders, %u reads and writes in %u rows",atomic_load(&mods[0]),atomic_load(&mods[1]),t,l);}
    }
    /* P155 (118.40.216): and the heavy vertex shaders ask each question once (mc7_p155_one_if.h) */
    uint32_t *oi=NULL;
    static atomic_int oi_on=-1;int oio=atomic_load(&oi_on);
    if(oio<0&&nx_compat_mode()&&getenv("DM_TEMP")){
        const char *e=getenv("MC7_FC_ONE_IF");oio=p1_title("/0100C49025D3E000")&&!(e&&!strcmp(e,"0"));atomic_store(&oi_on,oio);
        if(p1_title("/0100C49025D3E000"))LOGI("P155 ifs of FC's vertex shaders: %s (MC7_FC_ONE_IF=0 off)",oio?"one for each question":"as the host made them");}
    if(oio>0&&ci&&ci->pCode&&!(ci->codeSize%4)&&mc7_spv_stage(ci->pCode,ci->codeSize/4)==0){
        size_t wn=0;unsigned was=0,now=0;oi=p155_one_if(ci->pCode,ci->codeSize/4,&wn,&was,&now);
        if(oi){char err[160]={0};
            if(mc7_spv_validate(oi,wn,err,sizeof err)!=1){LOGI("P155 module %016llx stays as it was: %s",(unsigned long long)h,err);free(oi);oi=NULL;}
            else{m=*ci;m.pCode=oi;m.codeSize=wn*4;ci=&m;
                static atomic_uint mods,all,left;const unsigned k=atomic_fetch_add(&mods,1)+1,t=atomic_fetch_add(&all,was)+was,l=atomic_fetch_add(&left,now)+now;
                if(k==1||!(k&(k-1)))LOGI("P155 one if: %u vertex shaders, %u ifs made %u",k,t,l);}}
    }
    uint32_t *nb=NULL;
    if(on>0&&ci&&ci->pCode&&ci->codeSize>=20&&!(ci->codeSize%4)){
        size_t on_words=0;unsigned rw=0;
        nb=mc7_nan_bits(ci->pCode,ci->codeSize/4,&on_words,&rw);
        if(nb){m=*ci;m.pCode=nb;m.codeSize=on_words*4;ci=&m;
            static atomic_uint mods;static atomic_uint_fast64_t tests;
            unsigned k=atomic_fetch_add(&mods,1)+1;uint64_t t=atomic_fetch_add(&tests,rw)+rw;
            if(k<=2||!(k&255u))LOGI("P40 NaN bit tests: %u modules, %llu tests rewritten",k,(unsigned long long)t);}
    }
    /* P163 (118.40.222): FC 27's pixel shaders without the resolution scale nobody uses, and what hangs on it (mc7_p163_lean.h) */
    uint32_t *le=NULL;
    static atomic_int le_on=-1,le_dir=-1;int leo=atomic_load(&le_on);
    if(leo<0&&nx_compat_mode()&&getenv("DM_TEMP")){
        static pthread_mutex_t mu=PTHREAD_MUTEX_INITIALIZER;pthread_mutex_lock(&mu);leo=atomic_load(&le_on);
        if(leo<0){
            const char *e=getenv("MC7_FC_LEAN");const bool fc=p1_title("/0100C49025D3E000"),one=p163_native(getenv("DM_RES_SCALE"));leo=fc&&one&&!(e&&!strcmp(e,"0"));
            if(leo)atomic_store(&le_dir,r64_open_cache_named("mc7-p163-v1"));
            if(fc)LOGI("P163 FC's pixel shaders: %s (MC7_FC_LEAN=0 off)%s",leo?"the big ones without the resolution scale nobody uses, those of the exposure as they are":one?"as the host made them":"as the host made them, DM_RES_SCALE is in use",
                leo?atomic_load(&le_dir)>=0?", kept for the next start":", not kept":"");
            atomic_store(&le_on,leo);}
        pthread_mutex_unlock(&mu);}
    if(leo>0&&ci&&ci->pCode&&!(ci->codeSize%4)&&p163_wanted(ci->codeSize/4)){
        size_t ln=0;unsigned reads=0;int from=0;struct timespec t0,t1;clock_gettime(CLOCK_MONOTONIC,&t0);
        le=p163_lean(atomic_load(&le_dir),ci->pCode,ci->codeSize/4,&ln,&reads,&from);
        if(le){m=*ci;m.pCode=le;m.codeSize=ln*4;ci=&m;clock_gettime(CLOCK_MONOTONIC,&t1);
            static atomic_uint mods,read;static atomic_uint_fast64_t us;const unsigned k=atomic_fetch_add(&mods,1)+1,q=atomic_fetch_add(&read,from)+(unsigned)from;
            const uint64_t d=(uint64_t)((t1.tv_sec-t0.tv_sec)*1000000ll+(t1.tv_nsec-t0.tv_nsec)/1000),all=atomic_fetch_add(&us,d)+d;
            if(k==1||!(k&(k-1)))LOGI("P163 lean: %u pixel shaders, %u of them as kept, %llu ms in all",k,q,(unsigned long long)(all/1000));}
        else if(reads&&!from)LOGI("P163 module %016llx stays as it was",(unsigned long long)h);
    }
    /* P168 (118.40.228): and read the lights, the shadows and the crowd's people in rows (mc7_p168_pixel_rows.h) */
    uint32_t *pr=NULL;
    static atomic_int pr_on=-1;int pro=atomic_load(&pr_on);
    if(pro<0&&nx_compat_mode()&&getenv("DM_TEMP")){
        const char *e=getenv("MC7_FC_ROWS");pro=p1_title("/0100C49025D3E000")&&!(e&&!strcmp(e,"0"));atomic_store(&pr_on,pro);
        if(p1_title("/0100C49025D3E000"))LOGI("P168 lights and shadows of FC's pixel shaders: %s (MC7_FC_ROWS=0 off)",pro?"read in rows":"read as the host made them");}
    if(pro>0&&ci&&ci->pCode&&!(ci->codeSize%4)&&mc7_spv_stage(ci->pCode,ci->codeSize/4)==4){
        size_t wn=0;unsigned uses=0,rows=0;pr=p168_pixel(ci->pCode,ci->codeSize/4,&wn,&uses,&rows);
        if(pr){char err[160]={0};
            if(mc7_spv_validate(pr,wn,err,sizeof err)!=1){LOGI("P168 module %016llx stays as it was: %s",(unsigned long long)h,err);free(pr);pr=NULL;}
            else{m=*ci;m.pCode=pr;m.codeSize=wn*4;ci=&m;
                static atomic_uint mods,all,left;const unsigned k=atomic_fetch_add(&mods,1)+1,t=atomic_fetch_add(&all,uses)+uses,l=atomic_fetch_add(&left,rows)+rows;
                if(k==1||!(k&(k-1)))LOGI("P168 rows: %u pixel shaders, %u reads in %u rows",k,t,l);}}
    }
    /* P148 (118.40.234): the edge of the game's shadows, less blurred (mc7_p148_shadow_edge.h) */
    uint32_t *ed=NULL;
    static atomic_int ed_on=-1;int edo=atomic_load(&ed_on);
    if(edo<0&&nx_compat_mode()&&getenv("DM_TEMP")){
        const bool fc=p1_title("/0100C49025D3E000");const char *e=getenv("MC7_FC_SHADOW_EDGE");
        edo=!fc?0:(!e||!*e)&&p150_size()>P150_SIDE?P148_EDGE_LARGER:(int)p148_percent(e);atomic_store(&ed_on,edo);
        if(fc)LOGI("P148 edge of FC's shadows: contrast %d %% (MC7_FC_SHADOW_EDGE, 100 to 300, 0 off)",edo?edo:100);}
    if(edo>0&&ci&&ci->pCode&&!(ci->codeSize%4)){
        size_t en=0;unsigned sums=0;ed=p148_edge(ci->pCode,ci->codeSize/4,(uint32_t)edo,&en,&sums);
        if(ed){m=*ci;m.pCode=ed;m.codeSize=en*4;ci=&m;
            static atomic_uint mods,all;const unsigned k=atomic_fetch_add(&mods,1)+1,t=atomic_fetch_add(&all,sums)+sums;
            if(k==1||!(k&(k-1)))LOGI("P148 shadow edges: %u pixel shaders, %u sums",k,t);}
    }
    /* P41 (118.40.74): float texel buffers read only as integer bits,
     * retyped uint (mc7_tbuf_bits.h). Opt-in: MC7_TBUF_BITS=1. */
    static atomic_int tb_on=-1;
    int tbo=atomic_load(&tb_on);
    if(tbo<0&&nx_compat_mode()){
        const char *e=getenv("MC7_TBUF_BITS");
        if(e||getenv("DM_TEMP")){
            /* 118.40.74: default for Hogwarts. The probe showed a uint read
             * of a float view keeps the bits, so the retype is safe whatever
             * view is bound, and it covers 8/16-bit integer views the float
             * twins (mc7_tbuf_twin.h) cannot. */
            tbo=e?strcmp(e,"0")!=0:p40_hogwarts_host(getenv("DM_BUILD_COMMIT"));atomic_store(&tb_on,tbo);
            LOGI("P41 integer-bit texel buffer reads retyped uint: %s (MC7_TBUF_BITS=0/1)",tbo?"on":"off");
        }
    }
    /* 118.40.74: the store side (mc7_sbits_scan), opt-in MC7_SBUF_BITS=1 */
    static atomic_int sb_on=-1;
    int sbo=atomic_load(&sb_on);
    if(sbo<0&&nx_compat_mode()){
        const char *e=getenv("MC7_SBUF_BITS");
        if(e||getenv("DM_TEMP")){
            sbo=e&&!strcmp(e,"1");atomic_store(&sb_on,sbo);
            LOGI("P41 integer-bit texel buffer stores retyped uint: %s (MC7_SBUF_BITS=1)",sbo?"on":"off");
        }
    }
    uint32_t *sb=NULL;VkShaderModuleCreateInfo sbm;const VkShaderModuleCreateInfo *pre_sb=ci;
    if(sbo>0&&ci&&ci->pCode&&ci->codeSize>=20&&!(ci->codeSize%4)){
        size_t sn=0;int sc=0;
        sb=mc7_sbits_apply(ci->pCode,ci->codeSize/4,&sn,&sc);
        if(sb){sbm=*ci;sbm.pCode=sb;sbm.codeSize=sn*4;ci=&sbm;
            static atomic_uint sbk;unsigned k=atomic_fetch_add(&sbk,1)+1;
            if(k<=16||!(k&63u))LOGI("P41 integer-bit texel buffer stores: %u modules retyped uint (last %016llx, %d bindings)",k,(unsigned long long)h,sc);}
    }
    uint32_t *tb=NULL;const VkShaderModuleCreateInfo *pre_tb=ci;VkShaderModuleCreateInfo tbm;
    if(tbo>0&&ci&&ci->pCode&&ci->codeSize>=20&&!(ci->codeSize%4)){
        size_t tn=0;int tc=0;
        tb=mc7_tbits_apply(ci->pCode,ci->codeSize/4,&tn,&tc);
        if(tb){tbm=*ci;tbm.pCode=tb;tbm.codeSize=tn*4;ci=&tbm;
            static atomic_uint tbk;static atomic_uint tbb;
            unsigned k=atomic_fetch_add(&tbk,1)+1,bb=atomic_fetch_add(&tbb,(unsigned)tc)+(unsigned)tc;
            if(k<=8||!(k&127u))LOGI("P41 integer-bit texel buffers: %u modules, %u bindings retyped uint (last %016llx)",k,bb,(unsigned long long)h);}
    }
    /* P41 (118.40.76): storage texel buffer atomics past element 65535 split
     * into a load, the operation and a store there (mc7_tbuf_atom.h). */
    uint32_t *ta=NULL;const VkShaderModuleCreateInfo *pre_ta=ci;VkShaderModuleCreateInfo tam;
    const bool ta_skip=mc7_ta_excluded(getenv("MC7_TBUF_ATOMIC_NATIVE"),h);
    if(ta_skip)LOGI("P44 atomic native bypass: %016llx",(unsigned long long)h);
    if(!ta_skip&&mc7_ta_on()>0&&ci&&ci->pCode&&ci->codeSize>=20&&!(ci->codeSize%4)){
        size_t an=0;int ac=0;
        ta=mc7_ta_apply(ci->pCode,ci->codeSize/4,&an,&ac);
        if(ta){tam=*ci;tam.pCode=ta;tam.codeSize=an*4;ci=&tam;
            static atomic_uint tak;static atomic_uint tas;
            unsigned k=atomic_fetch_add(&tak,1)+1,ss=atomic_fetch_add(&tas,(unsigned)ac)+(unsigned)ac;
            if(k<=64||!(k&63u))LOGI("P41 texel buffer atomics split: %u modules, %u atomics (last %016llx)",k,ss,(unsigned long long)h);}
    }
    /* P42 (118.40.78): ultrawide test, vertex shaders squeezed by a
     * specialization constant the pipeline sets (mc7_uw.h) */
    uint32_t *uw=NULL;const VkShaderModuleCreateInfo *pre_uw=ci;VkShaderModuleCreateInfo uwm;int uw_cls=0;
    if(mc7_uw_on()>0&&ci&&ci->pCode&&ci->codeSize>=20&&!(ci->codeSize%4)){
        size_t un=0;uw=mc7_uw_vs(ci->pCode,ci->codeSize/4,&un,&uw_cls);
        /* 118.40.82: fragment shaders that rebuild a position from the pixel */
        if(!uw){unsigned nc=0;uw=mc7_uw_fs(ci->pCode,ci->codeSize/4,&un,&nc);
            if(uw){uw_cls=3;static atomic_uint fsn;unsigned q=atomic_fetch_add(&fsn,1)+1;
                if(q<=16||!(q&63u))LOGI("P42 ultrawide: %u fragment shaders take the pixel's x back by 1/k on squeezed passes (last %016llx, %u values)",q,(unsigned long long)h,nc);}}
        if(uw){uwm=*ci;uwm.pCode=uw;uwm.codeSize=un*4;ci=&uwm;}
    }
    /* P62 (118.40.114): FC 27's 16:9 pictures fitted in its 20:9 frame drawn
     * to the frame's sides (mc7_fc_bg_fill.h); baked into the module, so it
     * has no twin (uw_cls stays 0). The crowd's shader is left as drawn. */
    bool bg=false,uw_back=false;
    if(!uw&&h!=0xe38404aa6d2bcaa9ull&&mc7_bg_on()>0&&ci&&ci->pCode&&ci->codeSize>=20&&!(ci->codeSize%4)){
        if(mc7_b19_menu_variant_only(getenv("DM_BUILD_COMMIT"))){
            /* No throwaway P62 SPIR-V. Classify only when a P69
             * variant is requested; base module remains unmodified. */
            if(mc7_bg69_on()>0){
                int bc=mc7_bg_classify(ci->pCode,ci->codeSize/4);
                if(bc){mc7_bg_note(h,bc);bg=true;}
            }
        }else{
            size_t un=0;int bc=0;uw=mc7_bg_vs(ci->pCode,ci->codeSize/4,&un,&bc);
            if(uw){uwm=*ci;uwm.pCode=uw;uwm.codeSize=un*4;ci=&uwm;mc7_bg_note(h,bc);bg=true;}
        }
    }
    uint32_t *ce=NULL;const VkShaderModuleCreateInfo *pre_ce=ci;VkShaderModuleCreateInfo cem;
    if(mc7_clip_emu_enabled()&&ci&&ci->pCode&&ci->codeSize>=20&&!(ci->codeSize%4)){
        size_t cn=0;ce=mc7_clip_emu_apply(ci->pCode,ci->codeSize/4,&cn);
        if(ce){cem=*ci;cem.pCode=ce;cem.codeSize=cn*4;ci=&cem;
            static atomic_uint cek;unsigned k=atomic_fetch_add(&cek,1)+1;
            if(k<=16||!(k&63u))LOGI("MaliPeanutGPT ClipDistance[0] VS lowering: %u modules (last %016llx)",k,(unsigned long long)h);}
    }
    /* P64 (118.40.115): loops bounded, on top of every pass above */
    uint32_t *lg=NULL;const VkShaderModuleCreateInfo *pre_lg=ci;VkShaderModuleCreateInfo lgm;
    const unsigned lg_cap=p64_loop_cap();
    if(lg_cap&&ci&&ci->pCode&&ci->codeSize>=20&&!(ci->codeSize%4)){
        size_t ln=0;lg=p64_guard_module(ci->pCode,ci->codeSize/4,lg_cap,h,&ln);
        if(lg){lgm=*ci;lgm.pCode=lg;lgm.codeSize=ln*4;ci=&lgm;}
    }
    uint32_t *dn=NULL;size_t dn_n=0;VkShaderModuleCreateInfo dm;const VkShaderModuleCreateInfo *use=ci;
    if(mc7_dn_on()&&ci&&ci->pCode&&ci->codeSize>=20&&!(ci->codeSize%4)){
        dn=mc7_dn_inject(ci->pCode,ci->codeSize/4,&dn_n);
        if(dn){dm=*ci;dm.pCode=dn;dm.codeSize=dn_n*4;use=&dm;}
    }
    /* P66 (118.40.120): last, so it covers every pass above */
    uint32_t *nk=NULL;VkShaderModuleCreateInfo nkm;const VkShaderModuleCreateInfo *pre_nk=use;
    if(use&&use->pCode&&use->codeSize>=20&&!(use->codeSize%4)&&p66_on(dev)){
        struct mc7_nk_stats ks;size_t kn=0;
        nk=mc7_nk_apply(use->pCode,use->codeSize/4,&kn,&ks);
        if(nk){nkm=*use;nkm.pCode=nk;nkm.codeSize=kn*4;use=&nkm;
            unsigned k=atomic_fetch_add(&p66_mods,1)+1,md=atomic_fetch_add(&p66_modes,ks.modes)+ks.modes,
                     mm=atomic_fetch_add(&p66_minmax,ks.minmax)+ks.minmax;
            unsigned rm=ks.relaxed?atomic_fetch_add(&p66_relaxed_mods,1)+1:atomic_load(&p66_relaxed_mods),
                     rd=atomic_fetch_add(&p66_relaxed,ks.relaxed)+ks.relaxed,fh=ks.f16?atomic_fetch_add(&p66_f16,1)+1:atomic_load(&p66_f16);
            if(k<=4||!(k&255u))
                LOGI("P66 NaN kept: %u modules, %u entry points, %u min/max/clamp made NaN-exact; %u modules with RelaxedPrecision (%u decorations), %u with Float16 (last %016llx)",
                     k,md,mm,rm,rd,fh,(unsigned long long)h);
        }
    }
    VkResult r=r63_create_shader_inner(dev,use,a,out);
    if(nk){
        if(r!=VK_SUCCESS&&r!=VK_ERROR_DEVICE_LOST){
            unsigned k=atomic_fetch_add(&p66_refused,1)+1;
            if(k<=8||!(k&63u))LOGI("P66 NaN kept: module %016llx refused by the driver (%d; %u refused), made again without it",(unsigned long long)h,r,k);
            use=pre_nk;r=r63_create_shader_inner(dev,use,a,out);
        }
        free(nk);nk=NULL;
    }
    if(dn){
        static atomic_uint dnk;unsigned k=atomic_fetch_add(&dnk,1)+1;
        if(k<=4||!(k&1023u))LOGI("P41 DenormPreserve: %u modules, last result %d",k,r);
        if(r!=VK_SUCCESS)r=r63_create_shader_inner(dev,ci,a,out);
        free(dn);
    }
    if(lg&&r!=VK_SUCCESS&&r!=VK_ERROR_DEVICE_LOST){LOGI("P64 loop guard: module %016llx refused by the driver (%d), original kept",(unsigned long long)h,r);
        ci=pre_lg;r=r63_create_shader_inner(dev,ci,a,out);}
    if(ce&&r!=VK_SUCCESS&&r!=VK_ERROR_DEVICE_LOST){LOGI("MaliPeanutGPT ClipDistance: module %016llx refused (%d), original kept",(unsigned long long)h,r);
        ci=pre_ce;r=r63_create_shader_inner(dev,ci,a,out);}
    if(uw&&r!=VK_SUCCESS&&r!=VK_ERROR_DEVICE_LOST){LOGI("P42/P62 vertex pass: module %016llx refused (%d), original kept",(unsigned long long)h,r);
        ci=pre_uw;r=r63_create_shader_inner(dev,ci,a,out);uw_back=true;}
    if(uw&&r==VK_SUCCESS&&out&&(ci==&uwm||(ci==&lgm&&pre_lg==&uwm)))mc7_uw_remember(*out,uw_cls);
    if(r==VK_SUCCESS&&out&&mc7_uw_on()>0)mc7_uw_gate_module(*out,h);
    if(ta&&r!=VK_SUCCESS&&r!=VK_ERROR_DEVICE_LOST){LOGI("P41 texel buffer atomics: module %016llx refused (%d), original kept",(unsigned long long)h,r);
        ci=pre_ta;r=r63_create_shader_inner(dev,ci,a,out);}
    if(tb&&r!=VK_SUCCESS&&r!=VK_ERROR_DEVICE_LOST){LOGI("P41 integer-bit texel buffers: module %016llx refused (%d), original kept",(unsigned long long)h,r);
        ci=pre_tb;r=r63_create_shader_inner(dev,ci,a,out);}
    if(sb&&r!=VK_SUCCESS&&r!=VK_ERROR_DEVICE_LOST){LOGI("P41 integer-bit texel buffer stores: module %016llx refused (%d), original kept",(unsigned long long)h,r);
        ci=pre_sb;r=r63_create_shader_inner(dev,ci,a,out);}
    if(w18_previous&&r!=VK_SUCCESS&&r!=VK_ERROR_DEVICE_LOST&&
       r!=VK_ERROR_OUT_OF_DEVICE_MEMORY&&r!=VK_ERROR_OUT_OF_HOST_MEMORY){
        LOGI("CV2P11 specialization %016llx rejected (%d), retrying previous module",(unsigned long long)h,r);
        ci=&w18_retry;
        r=r63_create_shader_inner(dev,ci,a,out);
        witcher_patch="previous-fallback";
    }
    if(witcher_patch){
        if(r!=VK_SUCCESS&&r!=VK_ERROR_DEVICE_LOST&&r!=VK_ERROR_OUT_OF_DEVICE_MEMORY&&r!=VK_ERROR_OUT_OF_HOST_MEMORY){
            LOGI("W18 shader %016llx rejected (%d), retrying host module",(unsigned long long)h,r);
            ci=original;
            r=r63_create_shader_inner(dev,ci,a,out);
        }else if(r==VK_SUCCESS){
            LOGI("CV2P11 accepted %s %016llx",witcher_patch,(unsigned long long)h);
        }
    }
    if(r==VK_SUCCESS&&out&&ci&&ci->pCode&&!(ci->codeSize%4))mc7_nr_remember(*out,ci->pCode,ci->codeSize);
    if(r==VK_SUCCESS&&out&&ci&&ci->pCode&&!(ci->codeSize%4))mc7_ds_remember(*out,ci->pCode,ci->codeSize);
    /* P69 (118.40.123): the stretch kept for the pipelines that draw into the 8-bit frame */
    if(bg&&!uw_back&&r==VK_SUCCESS&&out&&*out&&pre_uw&&pre_uw->pCode&&mc7_bg69_on()>0){
        size_t pn=0;uint32_t *pw=p69_chain(dev,pre_uw->pCode,pre_uw->codeSize/4,&pn);
        if(pw)mc7_bg69_put(*out,h,pw,pn);
    }
    free(lg);free(ce);free(uw);free(ta);free(tb);free(sb);   /* (after the last use of ci, which may point at them) */
    free(ed);free(pr);free(le);free(nb);free(oi);free(wr);free(pc);free(dk);free(sg);
    free(p);free(w18_previous);
    if(r==VK_SUCCESS&&h&&out&&((atomic_load(&mc7_io_state)&1)||mc7_dd_init()>0||p1_title("/0100C49025D3E000")))mc7_mod_remember(*out,h);
    if(r==VK_SUCCESS&&out&&original&&p170_on())p170_note(*out,p170_module(original->pCode,original->codeSize/4));
    return r;
}
static VKAPI_ATTR void VKAPI_CALL p40_io_destroy_module(VkDevice dev,VkShaderModule m,const VkAllocationCallbacks *a){
    p84_forget(dev,m);
    p170_note(m,P170_NONE);mc7_mod_forget(m);mc7_nr_forget(m);mc7_uw_forget(m);mc7_ds_forget(m);mc7_bg69_forget(m);
    PFN_vkDestroyShaderModule fn=(PFN_vkDestroyShaderModule)r56_cached_proc(dev,"vkDestroyShaderModule");
    if(fn)fn(dev,m,a);
}
static _Atomic(PFN_vkCreateGraphicsPipelines) p40_io_pipes_next;
/* P40 (118.40.52): FC 27's crowd blends with a second source (SRC1) whose
 * dual-source module the host's library lacks for 1.8d.f570 ("a SRC1 blend
 * factor with no dual-source module ... the second source reads as zero").
 * With zero, the crowd's coverage factor erases or keeps the background
 * wrongly. Approximation: the second output taken as the transmittance of
 * a premultiplied sprite, 1 - alpha of output 0:
 *   SRC1_COLOR / SRC1_ALPHA -> ONE_MINUS_SRC_ALPHA,
 *   ONE_MINUS_SRC1_COLOR / ONE_MINUS_SRC1_ALPHA -> SRC_ALPHA.
 * FC 27 by default; MC7_FC_DUAL=0 off, 1 every title. Each blend seen is
 * logged once (the first 16) so the real factors can be read back. */
static bool p40_dual_approx_on(void){
    static atomic_int on=-1;
    int o=atomic_load(&on);
    if(o>=0)return o;
    pthread_once(&android_once,init_android);
    if(!nx_compat_mode()&&!p30_mali_process)return false;
    const char *e=getenv("MC7_FC_DUAL");
    if(!e&&!getenv("DM_TEMP"))return false;
    /* Do not overwrite valid MOD_DUAL SRC1_COLOR pipelines by default
     * (vka_draw.c only emits SRC1 when MOD_DUAL is active); MC7_FC_DUAL=1 opts in. */
    o=(e&&!strcmp(e,"1"))?1:0;
    atomic_store(&on,o);
    LOGI("P40 dual-source approximation: %s (MC7_FC_DUAL=0/1)",o?"on":"off");
    return o;
}
static bool p40_dual_f(VkBlendFactor f){
    return f==VK_BLEND_FACTOR_SRC1_COLOR||f==VK_BLEND_FACTOR_ONE_MINUS_SRC1_COLOR||
           f==VK_BLEND_FACTOR_SRC1_ALPHA||f==VK_BLEND_FACTOR_ONE_MINUS_SRC1_ALPHA;
}
static bool p40_dual_any(uint32_t n,const VkGraphicsPipelineCreateInfo *ci){
    for(uint32_t i=0;i<n;i++){
        const VkPipelineColorBlendStateCreateInfo *b=ci[i].pColorBlendState;
        for(uint32_t k=0;b&&b->pAttachments&&k<b->attachmentCount;k++){
            const VkPipelineColorBlendAttachmentState *t=&b->pAttachments[k];
            if(t->blendEnable&&(p40_dual_f(t->srcColorBlendFactor)||p40_dual_f(t->dstColorBlendFactor)||
               p40_dual_f(t->srcAlphaBlendFactor)||p40_dual_f(t->dstAlphaBlendFactor)))return true;
        }
    }
    return false;
}
static VkBlendFactor p40_dual_one(VkBlendFactor f){
    switch(f){
    /* 118.40.52: FC 27's crowd blends colour ONE, ONE_MINUS_SRC1_COLOR and
     * alpha ONE, ONE_MINUS_SRC_ALPHA (its log): output 1 is the coverage,
     * the same as output 0's alpha, so SRC1 reads as SRC_ALPHA. */
    case VK_BLEND_FACTOR_SRC1_COLOR:case VK_BLEND_FACTOR_SRC1_ALPHA:return VK_BLEND_FACTOR_SRC_ALPHA;
    case VK_BLEND_FACTOR_ONE_MINUS_SRC1_COLOR:case VK_BLEND_FACTOR_ONE_MINUS_SRC1_ALPHA:return VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    default:return f;
    }
}
static VkPipelineColorBlendAttachmentState p40_dual_map(VkPipelineColorBlendAttachmentState t){
    if(!t.blendEnable||!(p40_dual_f(t.srcColorBlendFactor)||p40_dual_f(t.dstColorBlendFactor)||
       p40_dual_f(t.srcAlphaBlendFactor)||p40_dual_f(t.dstAlphaBlendFactor)))return t;
    static atomic_uint logged;
    if(atomic_fetch_add(&logged,1)<16)
        LOGI("P40 dual-source approximation: blend color %d,%d op %d alpha %d,%d op %d (SRC1 factors replaced)",
            t.srcColorBlendFactor,t.dstColorBlendFactor,t.colorBlendOp,t.srcAlphaBlendFactor,t.dstAlphaBlendFactor,t.alphaBlendOp);
    t.srcColorBlendFactor=p40_dual_one(t.srcColorBlendFactor);t.dstColorBlendFactor=p40_dual_one(t.dstColorBlendFactor);
    t.srcAlphaBlendFactor=p40_dual_one(t.srcAlphaBlendFactor);t.dstAlphaBlendFactor=p40_dual_one(t.dstAlphaBlendFactor);
    return t;
}
static VkResult p40_dual_create(PFN_vkCreateGraphicsPipelines next,VkDevice dev,VkPipelineCache cache,uint32_t n,
    const VkGraphicsPipelineCreateInfo *ci,const VkAllocationCallbacks *a,VkPipeline *out);
/* P41 (118.40.52): MaliPeanutGPT is the host now. Its device dispatch stays
 * native except vkCreateGraphicsPipelines and vkBeginCommandBuffer (thread affinity).
 * MC7_FORK_HOOKS=0 returns the raw native dispatch as before. */
static _Atomic(PFN_vkCreateGraphicsPipelines) p41_pipes_native;
static _Atomic(PFN_vkBeginCommandBuffer) p41_begin_native;
static VKAPI_ATTR VkResult VKAPI_CALL p41_fork_begin(VkCommandBuffer cb,const VkCommandBufferBeginInfo *bi){
    p22_thread_policy();
    PFN_vkBeginCommandBuffer next=atomic_load(&p41_begin_native);
    return next?next(cb,bi):VK_ERROR_INITIALIZATION_FAILED;
}
static VKAPI_ATTR VkResult VKAPI_CALL p41_fork_pipelines(VkDevice dev,VkPipelineCache cache,uint32_t n,
    const VkGraphicsPipelineCreateInfo *ci,const VkAllocationCallbacks *a,VkPipeline *out){
    PFN_vkCreateGraphicsPipelines next=atomic_load(&p41_pipes_native);
    if(!next)return VK_ERROR_INITIALIZATION_FAILED;
    VkResult dr=p40_dual_create(next,dev,cache,n,ci,a,out);
    if(dr==VK_SUCCESS)mc7_dd_notes(n,ci,out);
    if(dr==VK_SUCCESS)p170_made(n,ci,out);
    return dr;
}
static VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL p41_fork_gdpa(VkDevice dev,const char *name){
    PFN_vkGetDeviceProcAddr g=atomic_load(&native_gdpa);
    if(!g||!name)return NULL;
    PFN_vkVoidFunction real=g(dev,name);
    if(!real)return NULL;
    if(!strcmp(name,"vkGetDeviceProcAddr"))return (PFN_vkVoidFunction)p41_fork_gdpa;
    if(!strcmp(name,"vkBeginCommandBuffer")){
        atomic_store(&p41_begin_native,(PFN_vkBeginCommandBuffer)real);
        return (PFN_vkVoidFunction)p41_fork_begin;
    }
    if(!strcmp(name,"vkCreateGraphicsPipelines")){
        atomic_store(&p41_pipes_native,(PFN_vkCreateGraphicsPipelines)real);
        return (PFN_vkVoidFunction)p41_fork_pipelines;
    }
    return mc7_tr_wrap(name,mc7_df_wrap(name,mc7_dd_wrap(name,real)));
}
static bool p41_fork_hooks(void){
    const char *e=getenv("MC7_FORK_HOOKS");
    return p30_mali_process&&(!e||strcmp(e,"0"));
}
static VKAPI_ATTR VkResult VKAPI_CALL p40_io_pipelines(VkDevice dev,VkPipelineCache cache,uint32_t n,
    const VkGraphicsPipelineCreateInfo *ci,const VkAllocationCallbacks *a,VkPipeline *out){
    for(uint32_t i=0;i<n;i++)mc7_pipeline_note(&ci[i]);
    PFN_vkCreateGraphicsPipelines next=atomic_load(&p40_io_pipes_next);
    if(!next)next=(PFN_vkCreateGraphicsPipelines)r56_cached_proc(dev,"vkCreateGraphicsPipelines");
    if(!next)return VK_ERROR_INITIALIZATION_FAILED;
    VkResult dr=p40_dual_create(next,dev,cache,n,ci,a,out);
    if(dr==VK_SUCCESS)mc7_dd_notes(n,ci,out);
    if(dr==VK_SUCCESS)p170_made(n,ci,out);
    return dr;
}
static VkResult p40_dual_create2(PFN_vkCreateGraphicsPipelines next,VkDevice dev,VkPipelineCache cache,uint32_t n,
    const VkGraphicsPipelineCreateInfo *ci,const VkAllocationCallbacks *a,VkPipeline *out);
static VKAPI_ATTR VkResult VKAPI_CALL mc7_nr_create_rp(VkDevice dev,const VkRenderPassCreateInfo *ci,const VkAllocationCallbacks *a,VkRenderPass *out){
    PFN_vkCreateRenderPass fn=(PFN_vkCreateRenderPass)r56_cached_proc(dev,"vkCreateRenderPass");
    if(!fn)return VK_ERROR_INITIALIZATION_FAILED;
    (void)p80_light_a();
    VkResult r=(p40_fbl_emu()&&p1_title("/0100C49025D3E000"))?p40_fbl_create_rp(fn,dev,ci,a,out):fn(dev,ci,a,out);   /* classic passes: FC 27 only (Hogwarts keeps the dynamic-rendering split) */
    if(r==VK_SUCCESS&&out)mc7_nr_note_rp1(*out,ci);
    return r;
}
static VKAPI_ATTR VkResult VKAPI_CALL mc7_nr_create_rp2(VkDevice dev,const VkRenderPassCreateInfo2 *ci,const VkAllocationCallbacks *a,VkRenderPass *out){
    PFN_vkCreateRenderPass2 fn=(PFN_vkCreateRenderPass2)r56_cached_proc(dev,"vkCreateRenderPass2");
    if(!fn)fn=(PFN_vkCreateRenderPass2)r56_cached_proc(dev,"vkCreateRenderPass2KHR");
    if(!fn)return VK_ERROR_INITIALIZATION_FAILED;
    (void)p80_light_a();   /* mc7_nr_expand before the note classifies the targets */
    VkResult r=fn(dev,ci,a,out);
    if(r==VK_SUCCESS&&out)mc7_nr_note_rp2(*out,ci);
    return r;
}
static VKAPI_ATTR void VKAPI_CALL mc7_nr_destroy_rp(VkDevice dev,VkRenderPass rp,const VkAllocationCallbacks *a){
    mc7_nr_rp_del(rp);
    PFN_vkDestroyRenderPass fn=(PFN_vkDestroyRenderPass)r56_cached_proc(dev,"vkDestroyRenderPass");
    if(p40_fbl_emu())p40_fbl_destroy_rp(fn,dev,rp,a);
    if(fn)fn(dev,rp,a);
}
/* P68: the module the game made, with DenormPreserve and P66 as in the
 * module hook, then the NaN hold. NULL: not taken. */
static uint32_t *p68_hold_words(VkDevice dev,const uint32_t *w,size_t nw,size_t *on,unsigned *held,unsigned *sites,bool hold_inf){
    uint32_t *dn=NULL,*nk=NULL;size_t dn_n=0,kn=0;
    const uint32_t *cur=w;size_t cn=nw;
    if(mc7_dn_on()&&(dn=mc7_dn_inject(cur,cn,&dn_n))){cur=dn;cn=dn_n;}
    if(p66_on(dev)){struct mc7_nk_stats ks;if((nk=mc7_nk_apply(cur,cn,&kn,&ks))){cur=nk;cn=kn;}}
    const uint32_t hold_base=cn>=4?cur[3]:0;
    uint32_t *o=mc7_nan_hold(cur,cn,on,held,sites);
    free(nk);free(dn);
    if(o){
        /* Newly inserted OpIsNan must receive the same bitwise lowering
         * as the original module hook. The prior pass ran before these
         * instructions existed. Upgrade P68's own checks (result >= hold_base)
         * to >= 0x7f800000 (OpUGreaterThanEqual) on 256x1 exposure targets
         * only, so 2D R32_SFLOAT depth/AO targets keep valid +Inf sky depth. */
        size_t bn=0;unsigned rewritten=0;
        uint32_t *bits=mc7_nan_bits(o,*on,&bn,&rewritten);
        if(bits){
            free(o);o=bits;*on=bn;
            if(hold_inf&&hold_base){
                for(size_t k=5;k<*on;){
                    uint32_t wc=o[k]>>16,op=o[k]&0xffffu;
                    if(!wc||wc>*on-k)break;
                    if(op==172u&&wc==5u&&o[k+2]>=hold_base)o[k]=(wc<<16)|174u;
                    k+=wc;
                }
            }
        }
        else{free(o);o=NULL;return NULL;}
        char err[160]="";
        if(mc7_spv_validate(o,*on,err,sizeof err)!=1){
            LOGI("CV2P15 P68 float target patch refused: %s",err);
            free(o);o=NULL;
        }
    }
    return o;
}
struct p68_twin_ent { VkPipeline orig, hold; };
enum { P68_TWIN_CAP = 1024, P68_CB_CAP = 256 };   /* 118.40.134: 1024 again (the handheld set makes about 256 twins) */
static struct p68_twin_ent p68_twin_tab[P68_TWIN_CAP];
static pthread_mutex_t p68_mu = PTHREAD_MUTEX_INITIALIZER;
static atomic_uint p68_twin_cnt;
static struct { VkCommandBuffer cb; uint8_t in256; } p68_cb_tab[P68_CB_CAP];

static unsigned p68_ptr_hash(uintptr_t v, unsigned mask) {
    v ^= v >> 17; v *= (uintptr_t)0x9e3779b97f4a7c15ull; return (unsigned)(v >> 16) & mask;
}
static void p68_twin_put(VkPipeline orig, VkPipeline hold) {
    if (!orig || !hold) return;
    pthread_mutex_lock(&p68_mu);
    unsigned s = p68_ptr_hash((uintptr_t)orig, P68_TWIN_CAP - 1);
    for (unsigned i = 0; i < P68_TWIN_CAP; i++, s = (s + 1) & (P68_TWIN_CAP - 1)) {
        if (!p68_twin_tab[s].orig || p68_twin_tab[s].orig == orig) {
            if (!p68_twin_tab[s].orig) atomic_fetch_add_explicit(&p68_twin_cnt, 1, memory_order_relaxed);
            p68_twin_tab[s].orig = orig; p68_twin_tab[s].hold = hold; break;
        }
    }
    pthread_mutex_unlock(&p68_mu);
}
static VkPipeline p68_twin_find(VkPipeline orig) {
    if (!orig || !atomic_load_explicit(&p68_twin_cnt, memory_order_relaxed)) return VK_NULL_HANDLE;
    VkPipeline out = VK_NULL_HANDLE;
    pthread_mutex_lock(&p68_mu);
    unsigned s = p68_ptr_hash((uintptr_t)orig, P68_TWIN_CAP - 1);
    for (unsigned i = 0; i < P68_TWIN_CAP; i++, s = (s + 1) & (P68_TWIN_CAP - 1)) {
        if (p68_twin_tab[s].orig == orig) { out = p68_twin_tab[s].hold; break; }
        if (!p68_twin_tab[s].orig) break;
    }
    pthread_mutex_unlock(&p68_mu);
    return out;
}
static VkPipeline p68_twin_take(VkPipeline orig) {
    if (!orig || !atomic_load_explicit(&p68_twin_cnt, memory_order_relaxed)) return VK_NULL_HANDLE;
    VkPipeline hold = VK_NULL_HANDLE;
    pthread_mutex_lock(&p68_mu);
    unsigned s = p68_ptr_hash((uintptr_t)orig, P68_TWIN_CAP - 1), found = P68_TWIN_CAP;
    for (unsigned i = 0; i < P68_TWIN_CAP; i++, s = (s + 1) & (P68_TWIN_CAP - 1)) {
        if (p68_twin_tab[s].orig == orig) { found = s; hold = p68_twin_tab[s].hold; break; }
        if (!p68_twin_tab[s].orig) break;
    }
    if (found < P68_TWIN_CAP) {
        unsigned hole = found;
        for (unsigned j = (found + 1) & (P68_TWIN_CAP - 1); p68_twin_tab[j].orig; j = (j + 1) & (P68_TWIN_CAP - 1)) {
            unsigned home = p68_ptr_hash((uintptr_t)p68_twin_tab[j].orig, P68_TWIN_CAP - 1);
            int in = hole <= j ? (home > hole && home <= j) : (home > hole || home <= j);
            if (!in) { p68_twin_tab[hole] = p68_twin_tab[j]; hole = j; }
        }
        p68_twin_tab[hole].orig = VK_NULL_HANDLE; p68_twin_tab[hole].hold = VK_NULL_HANDLE;
    }
    pthread_mutex_unlock(&p68_mu);
    return hold;
}
static void p68_cb_set(VkCommandBuffer cb, bool in256) {
    if (!cb) return;
    pthread_mutex_lock(&p68_mu);
    unsigned s = p68_ptr_hash((uintptr_t)cb, P68_CB_CAP - 1);
    for (unsigned i = 0; i < P68_CB_CAP; i++, s = (s + 1) & (P68_CB_CAP - 1)) {
        if (!p68_cb_tab[s].cb || p68_cb_tab[s].cb == cb) {
            p68_cb_tab[s].cb = cb; p68_cb_tab[s].in256 = in256 ? 1 : 0; break;
        }
    }
    pthread_mutex_unlock(&p68_mu);
}
static bool p68_cb_get(VkCommandBuffer cb) {
    if (!cb || !atomic_load_explicit(&p68_twin_cnt, memory_order_relaxed)) return false;
    bool res = false;
    pthread_mutex_lock(&p68_mu);
    unsigned s = p68_ptr_hash((uintptr_t)cb, P68_CB_CAP - 1);
    for (unsigned i = 0; i < P68_CB_CAP; i++, s = (s + 1) & (P68_CB_CAP - 1)) {
        if (p68_cb_tab[s].cb == cb) { res = p68_cb_tab[s].in256 != 0; break; }
        if (!p68_cb_tab[s].cb) break;
    }
    pthread_mutex_unlock(&p68_mu);
    return res;
}
static bool p68_is_static_256x1(const VkGraphicsPipelineCreateInfo *c) {
    if (c->pDynamicState && c->pDynamicState->pDynamicStates) {
        for (uint32_t i = 0; i < c->pDynamicState->dynamicStateCount; i++) {
            VkDynamicState ds = c->pDynamicState->pDynamicStates[i];
            if (ds == VK_DYNAMIC_STATE_VIEWPORT || ds == VK_DYNAMIC_STATE_VIEWPORT_WITH_COUNT) return false;
        }
    }
    if (!c->pViewportState || c->pViewportState->viewportCount != 1 || !c->pViewportState->pViewports) return false;
    const VkViewport *vp = &c->pViewportState->pViewports[0];
    return vp->width > 0.0f && vp->width <= 256.0f && (vp->height == 1.0f || vp->height == -1.0f);
}
static bool p68_is_256x1_candidate(const VkGraphicsPipelineCreateInfo *c) {
    if (c->pColorBlendState && c->pColorBlendState->attachmentCount &&
        (c->pColorBlendState->attachmentCount != 1 || !c->pColorBlendState->pAttachments))
        return false;
    if (c->pDepthStencilState && (c->pDepthStencilState->depthTestEnable || c->pDepthStencilState->depthWriteEnable))
        return false;
    return true;
}

static _Atomic(PFN_vkBeginCommandBuffer) p68_n_begin;
static _Atomic(PFN_vkResetCommandBuffer) p68_n_reset;
static _Atomic(PFN_vkCmdBeginRenderPass) p68_n_rp;
static _Atomic(PFN_vkCmdBeginRenderPass2) p68_n_rp2, p68_n_rp2khr;
static _Atomic(PFN_vkCmdBeginRendering) p68_n_rend, p68_n_rendkhr;
static _Atomic(PFN_vkCmdEndRenderPass) p68_n_erp;
static _Atomic(PFN_vkCmdEndRenderPass2) p68_n_erp2, p68_n_erp2khr;
static _Atomic(PFN_vkCmdEndRendering) p68_n_erend, p68_n_erendkhr;
static _Atomic(PFN_vkCmdBindPipeline) p68_n_bind;
static _Atomic(PFN_vkDestroyPipeline) p68_n_dp;

static bool p68_area_256x1(VkRect2D area) {
    return area.extent.width > 0 && area.extent.width <= 256 && area.extent.height == 1;
}
static VKAPI_ATTR VkResult VKAPI_CALL p68_begin_cb(VkCommandBuffer cb, const VkCommandBufferBeginInfo *bi) {
    if (p170_cb.cb == cb) p170_cb.kind = P170_NONE;
    p68_cb_set(cb, false);
    PFN_vkBeginCommandBuffer f = atomic_load(&p68_n_begin);
    return f ? f(cb, bi) : VK_ERROR_INITIALIZATION_FAILED;
}
static VKAPI_ATTR VkResult VKAPI_CALL p68_reset_cb(VkCommandBuffer cb, VkCommandBufferResetFlags fl) {
    p68_cb_set(cb, false);
    PFN_vkResetCommandBuffer f = atomic_load(&p68_n_reset);
    return f ? f(cb, fl) : VK_ERROR_INITIALIZATION_FAILED;
}
/* P99 (118.40.177): see mc7_p99_scene_size.h. FC 27 on Native 0.2.2.1. */
static bool p99_on(void) {
    const char *b = getenv("DM_BUILD_COMMIT");
    return nx_compat_mode() && b && p1_host_0221(b) && p1_title("/0100C49025D3E000");
}
/* 118.40.195: the light of FC 27 is the game's own. What the driver did to it since 178 (P97's metering on the pitch, P103's curve, P106's level, 194's dark tones) is off:
 * beside a recording of the same match in the same host on another phone, which the user named as the target, close shots here had a mean of 65 of 255 and light
 * tones at 151, there 90 and 219; build 176, with the exposure repaired (P97's mean, P98) and nothing else, had 94 and 229. The repairs stay. MC7_FC_LIGHT=1: as in 193,
 * with MC7_FC_LEVEL, MC7_FC_SCENE, MC7_FC_HILIGHT, MC7_FC_REPLAY and MC7_FC_DIM, which do nothing without it. */
static bool p195_light(void) { const char *e = getenv("MC7_FC_LIGHT"); return e && !strcmp(e, "1"); }
/* 118.40.197: but no shot brighter than play. The game's own light has the pitch at 118 of 255 in play and at 138 and more in others (corners, goals: the user of 196 saw
 * a goal "very bright"). P106's measurement holds those at play's level, the same for every kind of shot; play and darker shots stay as the game has them, and no
 * bend for the whites. MC7_FC_EVEN=<percent, 40 to 160>, 115 unless set (120 to 198), 0 off. With MC7_FC_LIGHT=1: MC7_FC_LEVEL and MC7_FC_SCENE as in 193. */
static uint32_t p197_level(void) {   /* 199: with what a dark pitch is brought up to (P124) in the upper half */
    if (p195_light()) return p106_level(getenv("MC7_FC_LEVEL"));
    const uint32_t even = p119_even(getenv("MC7_FC_EVEN"));
    return even ? even | P106_LIFT(p124_raise(getenv("MC7_FC_RAISE"))) : 0;
}
static uint32_t p197_scene(void) { return p195_light() ? p106_scene(getenv("MC7_FC_SCENE")) : p161_percent(getenv("MC7_FC_SCENE"), 60, 110, P161_SCENE_DEFAULT); }   /* 221: 90 (P161) */
static uint64_t p99_now_ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint64_t)t.tv_sec * 1000u + (uint64_t)t.tv_nsec / 1000000u; }
static void p99_area(VkRect2D a) {
    static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER; static p99_size t[P99_SIZES]; static uint64_t last; static unsigned n;
    if (!p99_scene(a.extent.width, a.extent.height) || pthread_mutex_trylock(&mu)) return;
    p99_note(t, a.extent.width, a.extent.height);
    if (!(++n & 63u)) {
        const uint64_t now = p99_now_ms();
        if (now - last >= 10000) {
            char l[400]; size_t o = 0;
            for (unsigned j = 0; j < 8; j++) {
                unsigned b = 0;
                for (unsigned i = 1; i < P99_SIZES; i++) if (t[i].n > t[b].n) b = i;
                if (!t[b].n) break;
                const int w = snprintf(l + o, sizeof l - o, " %ux%u x%u;", t[b].w, t[b].h, t[b].n);
                if (w < 0 || (size_t)w >= sizeof l - o) break;
                o += (size_t)w; t[b].n = 0;
            }
            if (last && o) LOGI("P99 FC scene passes by size, last %u s:%s", (unsigned)((now - last) / 1000), l);
            memset(t, 0, sizeof t); last = now;
        }
    }
    pthread_mutex_unlock(&mu);
}
/* P101 (118.40.179): see mc7_p101_scene.h. */
static _Atomic(PFN_vkCmdSetViewport) p101_n_vp;
static _Atomic(PFN_vkCmdDraw) p101_n_draw;
static _Thread_local struct { VkCommandBuffer cb; bool vp, show, present; int scene; VkViewport v; } p101_cb;   /* a command buffer has one recorder at a time */
static uint32_t p101_menu_zoom(void) {
    static atomic_uint v;
    unsigned z = atomic_load_explicit(&v, memory_order_relaxed);
    if (z) return z;
    if (mc7_bg69_on() <= 0) return 100;   /* not decided yet, or no 20:9 picture to fill */
    const char *e = getenv("MC7_FC_MENU_FILL3");
    z = e && !strcmp(e, "0") ? 100u : p101_zoom_percent(getenv("MC7_FC_MENU_ZOOM"));
    unsigned u = 0;
    if (atomic_compare_exchange_strong(&v, &u, z)) LOGI("P101 FC 27 menu scene shown at %u %% over the 20:9 frame, players and room together (MC7_FC_MENU_FILL3=0 off)", z);
    return z;
}
/* P103 (118.40.182): see mc7_p103_present.h. What was shown last, for the present on its own thread. */
static pthread_mutex_t p103_mu = PTHREAD_MUTEX_INITIALIZER;
static atomic_uint p106_kinds;   /* play to replay or close shot, or back */
static float p103_weight; static int p103_scene; static uint64_t p103_ms; static unsigned p103_since;   /* pictures since the last scene */
static atomic_uint p103_top, p103_replay, p103_made, p103_plain;   /* percent, 0 off; host shaders with the curve; those left as they are (195) */
static void p156_kind(int scene);
static void p101_begin(VkCommandBuffer cb, const VkRenderPassBeginInfo *bi) {
    if (p101_cb.cb == cb) p101_cb.show = p101_cb.present = false;
    if (!bi || !p99_scene(bi->renderArea.extent.width, bi->renderArea.extent.height) || !p99_on()) return;
    static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER; static p101_seq q;
    const uint32_t kind = mc7_nr_rp_kind(bi->renderPass);
    if (!kind) return;
    pthread_mutex_lock(&mu);
    const int k = p101_step(&q, kind, bi->renderArea.extent.width), scene = q.shown;
    pthread_mutex_unlock(&mu);
    if (k != P101_SHOW) return;
    const uint64_t now = p99_now_ms();
    pthread_mutex_lock(&p103_mu);
    if ((scene == P101_SCENE_CLOSE) != (p103_scene == P101_SCENE_CLOSE)) atomic_fetch_add_explicit(&p106_kinds, 1, memory_order_relaxed);
    p103_weight = p101_weight(p103_weight, scene); p103_scene = scene; p103_ms = now; p103_since = 0;
    pthread_mutex_unlock(&p103_mu);
    if (p101_cb.cb != cb) { p101_cb.cb = cb; p101_cb.vp = false; }
    p101_cb.show = true; p101_cb.scene = scene; p101_cb.present = false;
    p156_kind(scene);
}
/* The host's picture on its way to the swapchain image: one colour target cleared to opaque black (the bars), nothing else. */
static void p103_begin(VkCommandBuffer cb, const VkRenderingInfo *ri) {
    if (p101_cb.cb == cb) p101_cb.show = p101_cb.present = false;
    if (!ri || !(atomic_load_explicit(&p103_made, memory_order_relaxed) || atomic_load_explicit(&p103_plain, memory_order_relaxed)) || ri->colorAttachmentCount != 1 || ri->pDepthAttachment || ri->pStencilAttachment || !ri->pColorAttachments) return;
    const VkRenderingAttachmentInfo *c = ri->pColorAttachments;
    const float *v = c->clearValue.color.float32;
    if (c->loadOp != VK_ATTACHMENT_LOAD_OP_CLEAR || v[0] != 0 || v[1] != 0 || v[2] != 0 || v[3] != 1) return;
    if (p101_cb.cb != cb) { p101_cb.cb = cb; p101_cb.vp = false; }
    p101_cb.show = false; p101_cb.present = true;
}
/* P105 (118.40.184): long gaps between two pictures of FC 27, with what the process did meanwhile: pages read back from storage or zram,
 * nothing else. The display log alone then says where a stutter came from. MC7_FC_LONG=0 off. */
static void p105_picture(uint64_t now) {   /* the present thread only */
    static int on = -1; static uint64_t last, sum; static long faults; static unsigned logged, n, over[3];
    if (on < 0) { const char *e = getenv("MC7_FC_LONG"); on = !(e && !strcmp(e, "0")); }
    if (!on) return;
    struct rusage ru; if (getrusage(RUSAGE_SELF, &ru)) return;
    if (last) {
        const uint64_t gap = now - last; n++; sum += gap;
        over[0] += gap >= 50; over[1] += gap >= 100; over[2] += gap >= 250;
        if (gap >= 150 && logged < 200) { logged++; LOGI("P105 long frame: %llu ms; %ld pages read back", (unsigned long long)gap, ru.ru_majflt - faults); }
        if (n == 1500) { LOGI("P105 last 1500 pictures: %.1f a second; %u took 50 ms or more, %u 100, %u 250", sum ? 1500000.0 / (double)sum : 0.0, over[0], over[1], over[2]); n = over[0] = over[1] = over[2] = 0; sum = 0; }
    }
    last = now; faults = ru.ru_majflt;
}
static _Atomic(PFN_vkCreateShaderModule) p103_n_sm;
/* P106 (118.40.185): see mc7_p103_present.h. The host's present sets hold one image at binding 0, for the pixel shader only: opened to
 * the vertex stage as well, where the picture is measured. The host makes a pipeline's two modules one after the other on one thread. */
static _Atomic(PFN_vkCreateDescriptorSetLayout) p106_n_dsl;
static atomic_uint p106_open;
static _Thread_local bool p106_measured;   /* the vertex module made last here gives the level */
/* 188: where the level is left between pictures. 16 bytes, 32 since 207, 64 since 214, for each pair of modules, in one small buffer the pixel shader writes and the
 * vertex shader reads, by address. Host visible, so the log can say how steady it was. Kept until the process ends. */
enum { P106_SLOTS = 64, P106_EACH = 80, P106_STAGES = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_COMPUTE_BIT };
static _Thread_local unsigned p106_slot;
static _Thread_local bool p106_lit;   /* 190: that module only hands on what the compute shader left */
static atomic_bool p106_can;   /* the device was made with both features */
static atomic_bool p106_can_light;   /* with bufferDeviceAddress, all that the compute shader needs */
static pthread_mutex_t p106_mu = PTHREAD_MUTEX_INITIALIZER;
static _Atomic(float *) p156_seen;   /* P156's state, after the slots: mc7_p156_eye.h */
static VkDevice p106_dev; static uint64_t p106_at; static float *p106_seen; static unsigned p106_used;
static void p106_features(const VkDeviceCreateInfo *ci) {
    bool store = ci->pEnabledFeatures && ci->pEnabledFeatures->fragmentStoresAndAtomics, address = false;
    for (const VkBaseInStructure *p = ci->pNext; p; p = p->pNext) {
        if (p->sType == VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2) store |= ((const VkPhysicalDeviceFeatures2 *)p)->features.fragmentStoresAndAtomics;
        if (p->sType == VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES) address |= ((const VkPhysicalDeviceVulkan12Features *)p)->bufferDeviceAddress;
        if (p->sType == VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_BUFFER_DEVICE_ADDRESS_FEATURES) address |= ((const VkPhysicalDeviceBufferDeviceAddressFeatures *)p)->bufferDeviceAddress;
    }
    atomic_store(&p106_can, store && address); atomic_store(&p106_can_light, address);
}
static bool p106_memory(VkDevice dev) {   /* p106_mu held */
    PFN_vkCreateBuffer cb = (PFN_vkCreateBuffer)r56_cached_proc(dev, "vkCreateBuffer");
    PFN_vkGetBufferMemoryRequirements gr = (PFN_vkGetBufferMemoryRequirements)r56_cached_proc(dev, "vkGetBufferMemoryRequirements");
    PFN_vkAllocateMemory am = (PFN_vkAllocateMemory)r56_cached_proc(dev, "vkAllocateMemory");
    PFN_vkBindBufferMemory bm = (PFN_vkBindBufferMemory)r56_cached_proc(dev, "vkBindBufferMemory");
    PFN_vkMapMemory mm = (PFN_vkMapMemory)r56_cached_proc(dev, "vkMapMemory");
    PFN_vkGetBufferDeviceAddress ga = (PFN_vkGetBufferDeviceAddress)r56_cached_proc(dev, "vkGetBufferDeviceAddress");
    PFN_vkDestroyBuffer db = (PFN_vkDestroyBuffer)r56_cached_proc(dev, "vkDestroyBuffer");
    PFN_vkFreeMemory fm = (PFN_vkFreeMemory)r56_cached_proc(dev, "vkFreeMemory");
    PFN_vkGetPhysicalDeviceMemoryProperties mp = atomic_load(&native_memory_props);
    VkPhysicalDevice pd = VK_NULL_HANDLE; (void)r32_etc_device(dev, &pd);
    if (!cb || !gr || !am || !bm || !mm || !ga || !db || !fm || !mp || !pd) return false;
    VkBuffer b = VK_NULL_HANDLE; VkDeviceMemory m = VK_NULL_HANDLE; void *p = NULL;
    VkBufferCreateInfo bi = { .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = P106_SLOTS * P106_EACH + P156_BYTES, .usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT };
    if (cb(dev, &bi, NULL, &b) != VK_SUCCESS) return false;
    VkMemoryRequirements r; gr(dev, b, &r);
    VkPhysicalDeviceMemoryProperties t; mp(pd, &t);
    const VkMemoryPropertyFlags want = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    uint32_t k = 0; while (k < t.memoryTypeCount && !((r.memoryTypeBits >> k & 1u) && (t.memoryTypes[k].propertyFlags & want) == want)) k++;
    VkMemoryAllocateFlagsInfo fi = { .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO, .flags = VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT };
    VkMemoryAllocateInfo ai = { .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .pNext = &fi, .allocationSize = r.size, .memoryTypeIndex = k };
    uint64_t at = 0;
    if (k < t.memoryTypeCount && am(dev, &ai, NULL, &m) == VK_SUCCESS && bm(dev, b, m, 0) == VK_SUCCESS && mm(dev, m, 0, VK_WHOLE_SIZE, 0, &p) == VK_SUCCESS) {
        VkBufferDeviceAddressInfo di = { .sType = VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO, .buffer = b };
        at = ga(dev, &di);
    }
    if (!at || at & 15u) { db(dev, b, NULL); if (m) fm(dev, m, NULL); return false; }
    memset(p, 0, P106_SLOTS * P106_EACH + P156_BYTES);
    p106_dev = dev; p106_at = at; p106_seen = p; p106_used = 0;
    atomic_store_explicit(&p156_seen, p106_seen + P106_SLOTS * P106_EACH / 4, memory_order_release);
    return true;
}
/* The next free P106_EACH bytes, or 0: then the level is measured afresh for each picture. */
static uint64_t p106_state(VkDevice dev, unsigned *slot) {
    uint64_t at = 0;
    if (!atomic_load(&p106_can) && !atomic_load(&p106_can_light)) return 0;
    pthread_mutex_lock(&p106_mu);
    if ((p106_dev == dev || p106_memory(dev)) && p106_used < P106_SLOTS) { *slot = p106_used++; at = p106_at + (uint64_t)P106_EACH * *slot; }
    pthread_mutex_unlock(&p106_mu);
    return at;
}
/* P156 (118.40.217): see mc7_p156_eye.h. What the driver takes the scene for, which only decides where play's light is learned and used. */
static void p156_kind(int scene) {
    float *e = atomic_load_explicit(&p156_seen, memory_order_acquire);
    if (e) ((volatile float *)e)[P156_KIND] = scene == P101_SCENE_PLAY ? 1.0f : scene == P101_SCENE_MENU ? 2.0f : 0.0f;
}
/* P158 (118.40.218): how far a white shirt or a face in the sun is held back, before light becomes the picture. MC7_FC_WHITE=0 (off) to 80, 40 when not set. */
static unsigned p158_white(void) {
    static atomic_int v = -1; int k = atomic_load_explicit(&v, memory_order_relaxed);
    if (k < 0) {
        const char *e = getenv("MC7_FC_WHITE"); k = e && *e >= '0' && *e <= '9' ? atoi(e) : 40; k = k > 80 ? 80 : k;
        atomic_store(&v, k); LOGI("P158 FC whites in the sun held back by %d (MC7_FC_WHITE=0 to 80)", k);
    }
    return (unsigned)k;
}
/* P159 (118.40.220): see mc7_p159_steady.h. */
static uint32_t *p159_module(VkDevice dev, const uint32_t *w, size_t n, size_t *on) {
    static atomic_uint made; const char *e = getenv("MC7_FC_STEADY"); char err[160] = ""; uint64_t at = 0;
    const bool want = !(e && !strcmp(e, "0"));
    if (want && atomic_load(&p106_can_light)) { pthread_mutex_lock(&p106_mu); if (p106_dev == dev || p106_memory(dev)) at = p106_at + (uint64_t)P106_SLOTS * P106_EACH; pthread_mutex_unlock(&p106_mu); }
    uint32_t *o = at ? p159_steady(w, n, at, on) : NULL;
    if (o && mc7_spv_validate(o, *on, err, sizeof err) != 1) { free(o); o = NULL; }
    if (atomic_fetch_add(&made, 1) < 4) LOGI("P159 FC exposure: what the game measures %s (MC7_FC_STEADY=0 off)%s%s", o ? "holds still inside a shot, boards that change count for little; the exposure stays the game's" : want ? "is left as it is: not possible here" : "is left as it is", *err ? ", " : "", err);
    return o;
}
/* The module to make in the place of w (malloc'd), NULL to make w. */
static uint32_t *p156_module(VkDevice dev, const uint32_t *w, size_t n, size_t *on) {
    static atomic_int told; static atomic_uint made[P156_PICTURE + 1];
    p156_parts parts; int what = p156_what(w, n, &parts);
    if (!what || !p99_on()) return NULL;
    const char *e = getenv("MC7_FC_EYE"); char err[160] = "";
    const bool eye = e && !strcmp(e, "1");   /* 219: off unless asked for, see mc7_p156_eye.h */
    if (!eye && !atomic_exchange(&told, 1)) LOGI("P156 FC exposure: the game's own, untouched (219); P158 whites in the sun held back by %u (MC7_FC_WHITE)", p158_white());
    if (!eye && what == P156_MEAN) return p159_module(dev, w, n, on);
    if (!eye && (what != P156_PICTURE || !p158_white())) return NULL;
    const bool store = atomic_load(&p106_can); uint64_t at = 0;
    if (eye && atomic_load(&p106_can_light)) { pthread_mutex_lock(&p106_mu); if (p106_dev == dev || p106_memory(dev)) at = p106_at + (uint64_t)P106_SLOTS * P106_EACH; pthread_mutex_unlock(&p106_mu); }
    uint32_t *o = at || !eye ? p156_eye(w, n, at, store, p158_white(), &what, on) : NULL;
    const int ok = o ? mc7_spv_validate(o, *on, err, sizeof err) : 0;
    if (o && ok != 1) { free(o); o = NULL; }
    const unsigned k = atomic_fetch_add(&made[what], 1) + 1;
    static const char *const name[] = {"", "what measures a tile", "what adds the tiles up", "what adds the tiles up", "a picture shader"};
    if (k <= 8) LOGI("%s: %s, no. %u: %s (%zu -> %zu words)%s%s%s", eye ? "P156 FC exposure without the game's delay" : "P158 FC whites", name[what], k, o ? "in place" : "left as it is", n, o ? *on : n, eye && !store ? "; the game's last factor not read" : "", *err ? ", " : "", err);
    return o;
}
/* For the log, from the present thread: how often what was measured jumped inside a shot, and how often what the game was told did. */
static void p159_watch(const volatile float *e, unsigned total) {
    static float last[3]; static unsigned seen, cuts, jumps, told; static float most;
    if (!e || !(e[P159_VALID] >= 3)) return;
    const float now[3] = { e[P159_SCENE], e[P159_HELD], e[P159_AGE] };
    if (now[2] != last[2]) {
        seen++;
        if (now[2] < last[2]) cuts++;
        else if (now[2] - last[2] < 2) {
            const float g = fabsf(now[0] - last[0]);
            if (g > 0.1f) { jumps++; if (g > most) most = g; }
            if (fabsf(now[1] - last[1]) > 0.1f) told++;
        }
        memcpy(last, now, sizeof last);
    }
    if (!(total % 1500) && seen) LOGI("P159 exposure: in %u pictures and %u cuts the light measured jumped %u times inside a shot (by up to %.2f), what the game was told %u times; now %.2f measured, %.2f told", seen, cuts, jumps, most, told, now[0], now[1]);
}
/* For the log, from the present thread: how often the game's exposure jumped inside a shot, and how often what is shown did. */
static void p156_watch(unsigned total) {
    static float last[3]; static unsigned game, ours, cuts, seen; static float most;
    const volatile float *e = atomic_load_explicit(&p156_seen, memory_order_acquire);
    static int eye = -1; if (eye < 0) { const char *x = getenv("MC7_FC_EYE"); eye = x && !strcmp(x, "1"); }
    if (!eye) { p159_watch(e, total); return; }
    if (!e || !(e[P156_VALID] >= 3)) return;
    const float now[3] = { e[P156_EXPOSURE], e[P156_WANT], e[P156_AGE] };
    if (now[2] != last[2]) {
        seen++;
        if (now[2] < last[2]) cuts++;
        else if (now[2] > last[2] && now[2] - last[2] < 3) {
            const float g = fabsf(now[0] - last[0]), o = fabsf(now[1] - last[1]);
            if (g > 0.1f) { game++; if (g > most) most = g; }
            if (o > 0.1f * (now[2] - last[2])) ours++;
        }
        memcpy(last, now, sizeof last);
    }
    if (!(total % 1500) && seen) LOGI("P156 exposure: in %u pictures and %u cuts the game's jumped %u times inside a shot (by up to %.0f %%), what is shown %u times; now %.2f by the game, %.2f shown, play %.2f, light %.2f, factor %.2f",
        seen, cuts, game, 100.0 * (exp(most) - 1.0), ours, now[0], now[1], e[P156_PLAYS] >= 10 ? e[P156_PLAY] : 0.0f, e[P156_LIGHT], e[P156_POST]);
}
/* At each picture, the present thread, one or two pictures late: the changes of light inside a shot that an eye may take for a flash. */
static void p106_watch(unsigned total) {
    static float last[P106_SLOTS][4], field[P106_SLOTS]; static float own[2]; static unsigned moved, cuts, slot, logged, blazes;
    pthread_mutex_lock(&p106_mu);
    const float *all = p106_seen; const unsigned used = p106_used;
    pthread_mutex_unlock(&p106_mu);
    if (!all) return;
    for (unsigned i = 0; i < used; i++) {   /* the pairs drawn since the last look */
        float v[4]; memcpy(v, all + P106_EACH / 4 * i, sizeof v);
        if (!(v[0] > 0) || !memcmp(v, last[i], sizeof v)) continue;
        const float was = last[i][0]; memcpy(last[i], v, sizeof v); slot = i;
        /* 207: a flash of the game's own (a card or a light that fills the picture), so that the log tells it from the level's */
        static uint64_t white; static unsigned whites; const float *asked = all + P106_EACH / 4 * i + 4;   /* 0: the compute shader has not been here */
        if (asked[0] > 0 && asked[1] < 0.12f) { if (!white) white = p99_now_ms(); }
        else if (white) { if (whites < 60) { whites++; LOGI("P106 the game's picture was nearly white for %llu ms; level %.3f", (unsigned long long)(p99_now_ms() - white), v[0]); } white = 0; }
        /* 212: a pitch far above play's light, so that the log tells whether it was seen */
        const float pitch = asked[2]; if (pitch > 0 && pitch < 0.6f && !(field[i] < 0.6f) && blazes < 60) { blazes++; LOGI("P147 a pitch far too bright: it at %.2f, players and stands at %.2f", pitch, v[0]); }
        field[i] = pitch;
        /* 214 (P153): the pitch's light in this match, as the game made it; and the last picture of a match, held by the game while it draws nothing */
        if (asked[5] >= 90) { own[0] = asked[4]; own[1] = pitch; }
        if (v[1] < 2) { cuts++; continue; }
        /* 216: a level that goes with the game's exposure is no flash; one that this picture asks to be lower is */
        if (!(was > 0) || !(asked[0] > 0) || v[0] - asked[0] <= 0.05f) continue;
        moved++;
        if (logged < 200) { logged++; const unsigned n = (unsigned)(v[1] * 0.5f); LOGI("P106 too light inside a shot: level %.3f, asked for %.3f, %u pictures after the cut, %.0f %% replay or close shot", v[0], asked[0], n, 100.0 * (v[1] - 2.0f * n)); }
    }
    if (!(total % 1500)) LOGI("P106 level held at %.3f; since the start %u pictures too light inside a shot, about %u cuts, %u changes between play and close shots; P153 this match's pitch: light %.3f by the game, level %.2f; P171 its red %.2f and blue %.2f of green in play, now taken by %.2f and %.2f", all[P106_EACH / 4 * slot], moved, cuts, atomic_load(&p106_kinds), own[0], own[1], all[P106_EACH / 4 * slot + 16], all[P106_EACH / 4 * slot + 17], all[P106_EACH / 4 * slot + 18], all[P106_EACH / 4 * slot + 19]);
}
static VKAPI_ATTR VkResult VKAPI_CALL p106_layout(VkDevice dev, const VkDescriptorSetLayoutCreateInfo *ci, const VkAllocationCallbacks *a, VkDescriptorSetLayout *out) {
    PFN_vkCreateDescriptorSetLayout f = atomic_load_explicit(&p106_n_dsl, memory_order_relaxed);
    if (!f) return VK_ERROR_INITIALIZATION_FAILED;
    const VkDescriptorSetLayoutBinding *b = ci && !ci->pNext && !ci->flags && ci->bindingCount == 1 ? ci->pBindings : NULL;
    if (!b || b->binding || b->descriptorType != VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER || b->descriptorCount != 1 || b->stageFlags != VK_SHADER_STAGE_FRAGMENT_BIT || b->pImmutableSamplers || !p99_on() || !p197_level()) return f(dev, ci, a, out);
    VkDescriptorSetLayoutBinding w = *b; w.stageFlags |= P106_STAGES;
    VkDescriptorSetLayoutCreateInfo c = *ci; c.pBindings = &w;
    const VkResult r = f(dev, &c, a, out);
    if (r == VK_SUCCESS) atomic_fetch_add(&p106_open, 1);
    return r;
}
/* 190: the light measured by a compute shader between the host's barrier and its pass, see mc7_p103_present.h. One pipeline, one place for the
 * level; the set is the host's own, whose layout is made just like this one (p106_layout), so it can be bound to either. */
static struct { VkDevice dev; bool tried; uint64_t at; unsigned slot; VkPipelineLayout layout; VkPipeline pipe;
    PFN_vkCmdBindPipeline bind; PFN_vkCmdBindDescriptorSets sets; PFN_vkCmdPushConstants push; PFN_vkCmdDispatch dispatch; PFN_vkCmdPipelineBarrier barrier; } p106_cs;   /* p106_cs_mu until made */
static pthread_mutex_t p106_cs_mu = PTHREAD_MUTEX_INITIALIZER;
static atomic_bool p106_cs_on;
static uint64_t p106_light_at(VkDevice dev, uint32_t percent, uint32_t scene, unsigned *slot) {
    uint64_t at = 0;
    const char *e = getenv("MC7_FC_LIGHT_CS");
    if ((e && !strcmp(e, "0")) || !atomic_load(&p106_can_light)) return 0;
    pthread_mutex_lock(&p106_cs_mu);
    if (!p106_cs.tried) {
        p106_cs.tried = true; p106_cs.dev = dev;
        PFN_vkCreateShaderModule sm = (PFN_vkCreateShaderModule)r56_cached_proc(dev, "vkCreateShaderModule");
        PFN_vkDestroyShaderModule ds = (PFN_vkDestroyShaderModule)r56_cached_proc(dev, "vkDestroyShaderModule");
        PFN_vkCreatePipelineLayout pl = (PFN_vkCreatePipelineLayout)r56_cached_proc(dev, "vkCreatePipelineLayout");
        PFN_vkCreateComputePipelines cp = (PFN_vkCreateComputePipelines)r56_cached_proc(dev, "vkCreateComputePipelines");
        PFN_vkCreateDescriptorSetLayout sl = atomic_load(&p106_n_dsl);   /* the host's way, so that both layouts are the same */
        p106_cs.bind = (PFN_vkCmdBindPipeline)r56_cached_proc(dev, "vkCmdBindPipeline");
        p106_cs.sets = (PFN_vkCmdBindDescriptorSets)r56_cached_proc(dev, "vkCmdBindDescriptorSets");
        p106_cs.push = (PFN_vkCmdPushConstants)r56_cached_proc(dev, "vkCmdPushConstants");
        p106_cs.dispatch = (PFN_vkCmdDispatch)r56_cached_proc(dev, "vkCmdDispatch");
        p106_cs.barrier = (PFN_vkCmdPipelineBarrier)r56_cached_proc(dev, "vkCmdPipelineBarrier");
        VkResult r = VK_ERROR_INITIALIZATION_FAILED; VkShaderModule m = VK_NULL_HANDLE; VkDescriptorSetLayout set = VK_NULL_HANDLE; size_t n = 0;
        unsigned mine = P106_SLOTS; const uint64_t to = p106_state(dev, &mine);
        uint32_t *w = to ? p106_light(percent, scene, to, &n) : NULL;
        if (w && sm && ds && pl && cp && sl && p106_cs.bind && p106_cs.sets && p106_cs.push && p106_cs.dispatch && p106_cs.barrier) {
            const VkShaderModuleCreateInfo mi = { .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, .codeSize = n * 4, .pCode = w };
            const VkDescriptorSetLayoutBinding b = { 0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT | P106_STAGES, NULL };
            const VkDescriptorSetLayoutCreateInfo si = { .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, .bindingCount = 1, .pBindings = &b };
            const VkPushConstantRange pc = { VK_SHADER_STAGE_COMPUTE_BIT, 0, 4 };
            const VkPipelineLayoutCreateInfo li = { .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, .setLayoutCount = 1, .pSetLayouts = &set, .pushConstantRangeCount = 1, .pPushConstantRanges = &pc };
            r = sm(dev, &mi, NULL, &m);
            if (!r) r = sl(dev, &si, NULL, &set);
            if (!r) r = pl(dev, &li, NULL, &p106_cs.layout);
            const VkComputePipelineCreateInfo ci = { .sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO, .stage = { .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_COMPUTE_BIT, .module = m, .pName = "main" }, .layout = p106_cs.layout };
            if (!r) r = cp(dev, VK_NULL_HANDLE, 1, &ci, NULL, &p106_cs.pipe);
            if (m) ds(dev, m, NULL);
        }
        free(w);
        if (!r && p106_cs.pipe) { p106_cs.at = to; p106_cs.slot = mine; atomic_store_explicit(&p106_cs_on, true, memory_order_release); }
        LOGI("P106 the light measured by a compute shader of its own: result %d, %zu words%s (MC7_FC_LIGHT_CS=0: in the vertex stage)", r, n, p106_cs.at ? "" : "; in the vertex stage instead");
    }
    if (p106_cs.dev == dev) { at = p106_cs.at; *slot = p106_cs.slot; }
    pthread_mutex_unlock(&p106_cs_mu);
    return at;
}
/* The host's pass begun a little later: at its first set, which names the picture. Pipelines, sets and constants may be given before a pass. */
static _Thread_local struct { VkCommandBuffer cb; PFN_vkCmdBeginRendering f; VkRenderingInfo ri; VkRenderingAttachmentInfo c; } p106_wait;
static bool p106_later(VkCommandBuffer cb, const VkRenderingInfo *ri, PFN_vkCmdBeginRendering f) {
    if (!f || p101_cb.cb != cb || !p101_cb.present || !atomic_load_explicit(&p106_cs_on, memory_order_acquire) || ri->pNext || ri->pColorAttachments->pNext) return false;
    p106_wait.cb = cb; p106_wait.f = f; p106_wait.ri = *ri; p106_wait.c = ri->pColorAttachments[0]; p106_wait.ri.pColorAttachments = &p106_wait.c;
    return true;
}
static void p106_begin_now(VkCommandBuffer cb) {
    if (!p106_wait.cb || p106_wait.cb != cb) return;
    p106_wait.cb = VK_NULL_HANDLE; p106_wait.f(cb, &p106_wait.ri);
}
static _Atomic(PFN_vkCmdBindDescriptorSets) p106_n_sets;
static VKAPI_ATTR void VKAPI_CALL p106_sets(VkCommandBuffer cb, VkPipelineBindPoint point, VkPipelineLayout layout, uint32_t first, uint32_t n, const VkDescriptorSet *sets, uint32_t dn, const uint32_t *d) {
    PFN_vkCmdBindDescriptorSets f = atomic_load_explicit(&p106_n_sets, memory_order_relaxed);
    if (p106_wait.cb && p106_wait.cb == cb) {
        if (point == VK_PIPELINE_BIND_POINT_GRAPHICS && !first && n == 1 && !dn && sets) {
            const uint64_t now = p99_now_ms(); pthread_mutex_lock(&p103_mu); const uint32_t is = p103_is(p103_scene, p103_ms, now, p103_since); pthread_mutex_unlock(&p103_mu);
            p106_cs.bind(cb, VK_PIPELINE_BIND_POINT_COMPUTE, p106_cs.pipe);
            p106_cs.sets(cb, VK_PIPELINE_BIND_POINT_COMPUTE, p106_cs.layout, 0, 1, sets, 0, NULL);
            p106_cs.push(cb, p106_cs.layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, 4, &is);
            p106_cs.dispatch(cb, 1, 1, 1);
            const VkMemoryBarrier b = { .sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT, .dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT };
            p106_cs.barrier(cb, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &b, 0, NULL, 0, NULL);
        }
        p106_begin_now(cb);
    }
    if (f) f(cb, point, layout, first, n, sets, dn, d);
}
static VKAPI_ATTR VkResult VKAPI_CALL p103_shader(VkDevice dev, const VkShaderModuleCreateInfo *ci, const VkAllocationCallbacks *a, VkShaderModule *out) {
    PFN_vkCreateShaderModule f = atomic_load_explicit(&p103_n_sm, memory_order_relaxed);
    if (!f) return VK_ERROR_INITIALIZATION_FAILED;
    const bool measured = p106_measured, lit = p106_lit; const unsigned slot = p106_slot; p106_measured = p106_lit = false;
    if (ci && ci->pCode && !(ci->codeSize % 4)) {
        size_t en = 0; uint32_t *eye = p156_module(dev, ci->pCode, ci->codeSize / 4, &en);
        if (eye) { VkShaderModuleCreateInfo m = *ci; m.pCode = eye; m.codeSize = en * 4; const VkResult r = f(dev, &m, a, out); free(eye); if (r == VK_SUCCESS) return r; }
    }
    const char *what = ci && ci->pCode && !(ci->codeSize % 4) ? p103_present(ci->pCode, ci->codeSize / 4) : NULL;
    if (!what && ci && ci->pCode && !(ci->codeSize % 4) && atomic_load_explicit(&p106_open, memory_order_relaxed) && p99_on()) {
        const uint32_t percent = p197_level(), scene = p197_scene();
        size_t vn = 0; uint32_t *v = p106_vertex(ci->pCode, ci->codeSize / 4, percent, scene, 0, &vn);
        unsigned mine = P106_SLOTS; bool light = false;
        if (v) {   /* one of the host's two: its own place to keep the level, if the device can */
            uint64_t at = p106_light_at(dev, percent, scene | P171_SAME(p195_light() ? 0 : p171_same(getenv("MC7_FC_SAME"))), &mine);
            size_t hn = 0; uint32_t *h = at ? p106_vertex_seen(ci->pCode, ci->codeSize / 4, at, &hn) : NULL;
            light = h != NULL;
            if (!h && atomic_load(&p106_can)) { at = p106_state(dev, &mine); h = at ? p106_vertex(ci->pCode, ci->codeSize / 4, percent, scene, at, &hn) : NULL; }
            if (h) { free(v); v = h; vn = hn; } else mine = P106_SLOTS;
        }
        if (v) {
            VkShaderModuleCreateInfo m = *ci; m.pCode = v; m.codeSize = vn * 4;
            const VkResult r = f(dev, &m, a, out); free(v);
            LOGI("P106 the finished picture is measured %s: %zu -> %zu words, result %d; every shot at most as bright as play, %u %% (MC7_FC_EVEN; MC7_FC_LEVEL with MC7_FC_LIGHT=1), replays and close shots %u %% of that (MC7_FC_SCENE); P124 a darker pitch brought up to %u %% of play's light (MC7_FC_RAISE, 0 off); level %s", light ? "just before the host's covering triangle" : "in the host's covering triangle", ci->codeSize / 4, vn, r, percent & 0xffffu, scene, percent >> 16, mine < P106_SLOTS ? "held from picture to picture" : "measured afresh");
            if (r == VK_SUCCESS) { p106_measured = true; p106_slot = mine; p106_lit = light; return r; }
        }
    }
    if (!what || !p99_on()) return f(dev, ci, a, out);
    if (!p195_light()) {
        /* 197: no shot brighter than play (P106), then P119 (118.40.196): dark tones a little lighter, by the pixel alone */
        const uint32_t shade = p119_percent(getenv("MC7_FC_SHADE")), look = p122_percent(getenv("MC7_FC_LOOK")), skin = p145_skin_percent(getenv("MC7_FC_SKIN")), soft = lit ? p161_percent(getenv("MC7_FC_SOFT"), 0, P161_MOST, P161_SOFT_DEFAULT) : 0; const bool first = !strcmp(what, "FSR 1 EASU"), said = atomic_fetch_add(&p103_plain, 1) >= 5;
        size_t n = 0; char err[160] = ""; bool even = false;
        /* 212: with two levels EASU stays the host's own: RCAS, which always follows it, measures what it left, and each would lower the light by half of what is too much */
        uint32_t *w = measured && !(lit && first) ? p119_last(ci->pCode, ci->codeSize / 4, lit ? 2 : 1, !lit && slot < P106_SLOTS ? p106_at + (uint64_t)P106_EACH * slot : 0, first ? 0 : shade, first ? 0 : look | P145_SKIN(skin) | P161_SOFT(soft), &n) : NULL;
        if (w && mc7_spv_validate(w, n, err, sizeof err) != 1) { free(w); w = NULL; }
        even = w != NULL;
        if (!w && !first) w = p119_shade(ci->pCode, ci->codeSize / 4, shade, &n);
        if (w && mc7_spv_validate(w, n, err, sizeof err) != 1) { free(w); w = NULL; }
        VkResult r = VK_ERROR_INITIALIZATION_FAILED;
        if (w) { VkShaderModuleCreateInfo m = *ci; m.pCode = w; m.codeSize = n * 4; r = f(dev, &m, a, out); free(w); }
        if (r == VK_SUCCESS && even) atomic_fetch_add(&p103_made, 1);
        if (!said) LOGI("P119 FC light: the game's own; shots brighter than play %s; dark tones in the host's last step (%s): %s, %u %% (MC7_FC_EVEN, MC7_FC_SHADE, 0 off; MC7_FC_LIGHT=1: the driver's curves of 193)", r == VK_SUCCESS && even ? "held at its level" : "as they are", what,
            r == VK_SUCCESS && !first && shade ? "a little lighter" : first ? "as they are, the pass after it does it" : !shade ? "as they are" : *err ? err : "as they are, not this shape", shade);
        if (!said) LOGI("P122 FC light: play, replays and scenes in the light of the Switch 2 version, the dark tones opened (199); P145 what is not green (players, kits, stands) lighter than the pitch (211); P147 the pitch has its own level (%s), bright skin up to %u %% less (MC7_FC_SKIN, 0 to 20) (212): %s, %u %% (MC7_FC_LOOK, 0 to 100, 0 off)", lit ? "yes" : "no, measured in the triangle", skin, r == VK_SUCCESS && even && !first && look ? "on" : first ? "the pass after it does it" : !look ? "off" : "not without P106's level", look);
        if (!said) LOGI("P161 FC replays and scenes softer: their light at %u %% of what it was (MC7_FC_SCENE, 60 to 110), the sun on players and stands up to %u %% less (MC7_FC_SOFT, 0 to 20); play as it was; P171 the pitch of a match made play's in them, %u %% (MC7_FC_SAME, 0 off)", p197_scene(), soft, lit ? p171_same(getenv("MC7_FC_SAME")) : 0);
        return r == VK_SUCCESS ? r : f(dev, ci, a, out);
    }
    const uint32_t top = p101_top(getenv("MC7_FC_HILIGHT")), replay = p101_replay(getenv("MC7_FC_REPLAY"));
    size_t n = 0; char err[160] = ""; uint32_t *w = p103_curve_level(ci->pCode, ci->codeSize / 4, top, replay, measured ? lit ? 2 : 1 : 0, measured && !lit && slot < P106_SLOTS ? p106_at + (uint64_t)P106_EACH * slot : 0, &n);
    if (w && mc7_spv_validate(w, n, err, sizeof err) != 1) { free(w); w = NULL; }
    if (w) {
        VkShaderModuleCreateInfo m = *ci; m.pCode = w; m.codeSize = n * 4;
        const VkResult r = f(dev, &m, a, out); free(w);
        LOGI("P103 host's last step (%s): %zu -> %zu words, result %d; play ends at %.0f %% of the screen's white (MC7_FC_HILIGHT), replays and close shots at %u %% (MC7_FC_REPLAY); level %s", what, ci->codeSize / 4, n, r,
            (double)(top ? p101_screen((float)top / 100.0f) * 100.0f : 100.0f), replay ? replay : top ? (unsigned)(p101_screen((float)top / 100.0f) * 100.0f) : 100u, measured ? "on (P106)" : "off");
        if (r == VK_SUCCESS) { atomic_store(&p103_top, top); atomic_store(&p103_replay, replay); atomic_fetch_add(&p103_made, 1); return r; }
        if (r == VK_ERROR_DEVICE_LOST || r == VK_ERROR_OUT_OF_HOST_MEMORY || r == VK_ERROR_OUT_OF_DEVICE_MEMORY) return r;
    } else LOGI("P103 host's last step (%s): as the host has it, %s", what, !top && !replay ? "off" : *err ? err : "not this shape");
    return f(dev, ci, a, out);
}
static VKAPI_ATTR void VKAPI_CALL p101_set_viewport(VkCommandBuffer cb, uint32_t first, uint32_t n, const VkViewport *v) {
    PFN_vkCmdSetViewport f = atomic_load_explicit(&p101_n_vp, memory_order_relaxed);
    if (v && !first && n) {
        if (p101_cb.cb != cb) { p101_cb.cb = cb; p101_cb.show = p101_cb.present = false; }
        p101_cb.v = *v; p101_cb.vp = true;
    }
    if (f) f(cb, first, n, v);
}
static VKAPI_ATTR void VKAPI_CALL p101_draw(VkCommandBuffer cb, uint32_t vc, uint32_t ic, uint32_t fv, uint32_t fi) {
    PFN_vkCmdDraw f = atomic_load_explicit(&p101_n_draw, memory_order_relaxed);
    PFN_vkCmdSetViewport s = atomic_load_explicit(&p101_n_vp, memory_order_relaxed);
    p106_begin_now(cb);
    if (!f || p170_left_out(cb)) return;
    if (p101_cb.cb != cb || !p101_cb.vp || vc != 3 || ic != 1 || !s || !(p101_cb.show || p101_cb.present)) { f(cb, vc, ic, fv, fi); return; }
    const bool present = p101_cb.present;
    p101_cb.show = p101_cb.present = false;
    const VkViewport was = p101_cb.v; VkViewport z = was;
    if (present) {
        const uint64_t now = p99_now_ms();
        atomic_fetch_add_explicit(&p172_pics, 1, memory_order_relaxed);   /* P172 */
        p199_present();
        p105_picture(now);
        if (!atomic_load_explicit(&p103_made, memory_order_relaxed)) { f(cb, vc, ic, fv, fi); return; }
        pthread_mutex_lock(&p103_mu);
        const int scene = p103_scene;
        const float w = p103_weight; if (p103_since < 1000000u) p103_since++;
        /* 214: nothing drawn for half a second: the compute shader has seen whether the picture is still the last scene's, the vertex shader takes one end of the two depths by it */
        const bool rest = atomic_load_explicit(&p106_cs_on, memory_order_acquire) && p103_lapsed(p103_ms, now, p103_since);
        const float d = p103_depth(p103_scene, w, p103_ms, rest ? p103_ms : now, p103_since);
        pthread_mutex_unlock(&p103_mu);
        static atomic_uint shown[3], all;
        const unsigned as = d == 0 ? 0u : w > 0 ? 2u : 1u, k = atomic_fetch_add_explicit(&shown[as], 1, memory_order_relaxed) + 1, t = atomic_fetch_add_explicit(&all, 1, memory_order_relaxed) + 1;
        if (k == 1 || !(t % 3000)) LOGI("P103 pictures put on the screen so far: menus and videos as they were %u, play's curve %u, replays' and close shots' %u", atomic_load(&shown[0]), atomic_load(&shown[1]), atomic_load(&shown[2]));
        p106_watch(t);
        p156_watch(t);
        if (d == 0) { f(cb, vc, ic, fv, fi); return; }
        z.minDepth = rest ? 0 : d; z.maxDepth = d;   /* which curve; no depth image here */
        /* the first instance, 0 in the host and not read by its shaders, says replay or close shot to P106's */
        s(cb, 0, 1, &z); f(cb, vc, ic, fv, !fi && scene == P101_SCENE_CLOSE ? 1u : fi); s(cb, 0, 1, &was);
        return;
    }
    if (p101_cb.scene != P101_SCENE_MENU || p101_menu_zoom() <= 100) { f(cb, vc, ic, fv, fi); return; }
    z = p101_zoom(was, p101_menu_zoom());
    s(cb, 0, 1, &z); f(cb, vc, ic, fv, fi); s(cb, 0, 1, &was);
    static atomic_uint n; const unsigned k = atomic_fetch_add_explicit(&n, 1, memory_order_relaxed) + 1;
    if (k == 1 || k == 1000 || k == 100000) LOGI("P101 menu scene: %u frames zoomed (viewport %.0f,%.0f %.0fx%.0f -> %.0f,%.0f %.0fx%.0f)", k, was.x, was.y, was.width, was.height, z.x, z.y, z.width, z.height);
}
static _Atomic(PFN_vkCmdDrawIndexed) p170_n_drawi;
static VKAPI_ATTR void VKAPI_CALL p170_draw_indexed(VkCommandBuffer cb, uint32_t n, uint32_t ic, uint32_t fi, int32_t vo, uint32_t first) {
    PFN_vkCmdDrawIndexed f = atomic_load_explicit(&p170_n_drawi, memory_order_relaxed);
    if (f && !p170_left_out(cb)) f(cb, n, ic, fi, vo, first);
}
/* P131 (118.40.203): see mc7_p131_gather.h. Sparking! ZERO's temporal filter, one module; everything else goes on as it came. */
static _Atomic(PFN_vkCreateShaderModule) p131_n_sm;
static VKAPI_ATTR VkResult VKAPI_CALL p131_shader(VkDevice dev, const VkShaderModuleCreateInfo *ci, const VkAllocationCallbacks *a, VkShaderModule *out) {
    PFN_vkCreateShaderModule f = atomic_load_explicit(&p131_n_sm, memory_order_relaxed);
    if (!f) return VK_ERROR_INITIALIZATION_FAILED;
    if (ci && ci->pCode && ci->codeSize == P131_WORDS * 4u) {
        size_t n = 0; char err[160] = ""; uint32_t *w = p131_direct(ci->pCode, P131_WORDS, &n);
        if (w && mc7_spv_validate(w, n, err, sizeof err) != 1) { free(w); w = NULL; }
        VkResult r = VK_ERROR_INITIALIZATION_FAILED;
        if (w) { VkShaderModuleCreateInfo m = *ci; m.pCode = w; m.codeSize = n * 4; r = f(dev, &m, a, out); free(w); }
        LOGI("P131 DB temporal filter: %s (%u -> %zu words, result %d%s%s; MC7_DB_GATHER=1 asks)", r == VK_SUCCESS ? "neighbours read from the textures, no copies in shared memory" : "as the game has it", P131_WORDS, n, r, *err ? ", " : "", err);
        if (r == VK_SUCCESS || r == VK_ERROR_DEVICE_LOST || r == VK_ERROR_OUT_OF_HOST_MEMORY || r == VK_ERROR_OUT_OF_DEVICE_MEMORY) return r;
    }
    return f(dev, ci, a, out);
}
static PFN_vkVoidFunction p131_wrap(const char *name, PFN_vkVoidFunction real) {
    const char *e = getenv("MC7_DB_GATHER");
    if (!real || !name || strcmp(name, "vkCreateShaderModule") || !e || strcmp(e, "1")) return real;   /* 239: only when asked for */
    PFN_vkCreateShaderModule none = NULL, t = (PFN_vkCreateShaderModule)real;
    return atomic_compare_exchange_strong(&p131_n_sm, &none, t) || none == t ? (PFN_vkVoidFunction)p131_shader : real;
}
static PFN_vkVoidFunction p101_wrap(const char *name, PFN_vkVoidFunction real) {
    if (!real || !name) return real;
    if (!strcmp(name, "vkCmdSetViewport")) { atomic_store(&p101_n_vp, (PFN_vkCmdSetViewport)real); return (PFN_vkVoidFunction)p101_set_viewport; }
    if (!strcmp(name, "vkCmdDraw")) { atomic_store(&p101_n_draw, (PFN_vkCmdDraw)real); return (PFN_vkVoidFunction)p101_draw; }
    if (!strcmp(name, "vkCmdDrawIndexed") && p170_on()) { atomic_store(&p170_n_drawi, (PFN_vkCmdDrawIndexed)real); return (PFN_vkVoidFunction)p170_draw_indexed; }
    if (!strcmp(name, "vkCmdBindDescriptorSets")) { atomic_store(&p106_n_sets, (PFN_vkCmdBindDescriptorSets)real); return (PFN_vkVoidFunction)p106_sets; }
    if (!strcmp(name, "vkCreateDescriptorSetLayout")) { atomic_store(&p106_n_dsl, (PFN_vkCreateDescriptorSetLayout)real); return (PFN_vkVoidFunction)p106_layout; }
    if (!strcmp(name, "vkCreateShaderModule")) { atomic_store(&p103_n_sm, (PFN_vkCreateShaderModule)real); return (PFN_vkVoidFunction)p103_shader; }
    return real;
}
static VKAPI_ATTR void VKAPI_CALL p68_begin_rp(VkCommandBuffer cb, const VkRenderPassBeginInfo *bi, VkSubpassContents sc) {
    p68_cb_set(cb, bi && p68_area_256x1(bi->renderArea));
    if (bi) p99_area(bi->renderArea);
    p170_begin(cb, bi ? bi->renderArea.extent : (VkExtent2D){0, 0});
    p101_begin(cb, bi);
    PFN_vkCmdBeginRenderPass f = atomic_load(&p68_n_rp);
    if (f) f(cb, bi, sc);
}
static VKAPI_ATTR void VKAPI_CALL p68_begin_rp2(VkCommandBuffer cb, const VkRenderPassBeginInfo *bi, const VkSubpassBeginInfo *si) {
    p68_cb_set(cb, bi && p68_area_256x1(bi->renderArea));
    p170_begin(cb, bi ? bi->renderArea.extent : (VkExtent2D){0, 0});
    PFN_vkCmdBeginRenderPass2 f = atomic_load(&p68_n_rp2);
    if (f) f(cb, bi, si);
}
static VKAPI_ATTR void VKAPI_CALL p68_begin_rp2khr(VkCommandBuffer cb, const VkRenderPassBeginInfo *bi, const VkSubpassBeginInfo *si) {
    p68_cb_set(cb, bi && p68_area_256x1(bi->renderArea));
    p170_begin(cb, bi ? bi->renderArea.extent : (VkExtent2D){0, 0});
    PFN_vkCmdBeginRenderPass2 f = atomic_load(&p68_n_rp2khr);
    if (f) f(cb, bi, si);
}
static VKAPI_ATTR void VKAPI_CALL p68_begin_rend(VkCommandBuffer cb, const VkRenderingInfo *ri) {
    p68_cb_set(cb, ri && p68_area_256x1(ri->renderArea));
    p170_begin(cb, ri ? ri->renderArea.extent : (VkExtent2D){0, 0});
    p103_begin(cb, ri);
    PFN_vkCmdBeginRendering f = atomic_load(&p68_n_rend);
    if (p106_later(cb, ri, f)) return;
    if (f) f(cb, ri);
}
static VKAPI_ATTR void VKAPI_CALL p68_begin_rendkhr(VkCommandBuffer cb, const VkRenderingInfo *ri) {
    p68_cb_set(cb, ri && p68_area_256x1(ri->renderArea));
    p170_begin(cb, ri ? ri->renderArea.extent : (VkExtent2D){0, 0});
    p103_begin(cb, ri);
    PFN_vkCmdBeginRendering f = atomic_load(&p68_n_rendkhr);
    if (p106_later(cb, ri, f)) return;
    if (f) f(cb, ri);
}
static VKAPI_ATTR void VKAPI_CALL p68_end_rp(VkCommandBuffer cb) {
    p68_cb_set(cb, false);
    PFN_vkCmdEndRenderPass f = atomic_load(&p68_n_erp);
    if (f) f(cb);
}
static VKAPI_ATTR void VKAPI_CALL p68_end_rp2(VkCommandBuffer cb, const VkSubpassEndInfo *ei) {
    p68_cb_set(cb, false);
    PFN_vkCmdEndRenderPass2 f = atomic_load(&p68_n_erp2);
    if (f) f(cb, ei);
}
static VKAPI_ATTR void VKAPI_CALL p68_end_rp2khr(VkCommandBuffer cb, const VkSubpassEndInfo *ei) {
    p68_cb_set(cb, false);
    PFN_vkCmdEndRenderPass2 f = atomic_load(&p68_n_erp2khr);
    if (f) f(cb, ei);
}
static VKAPI_ATTR void VKAPI_CALL p68_end_rend(VkCommandBuffer cb) {
    p68_cb_set(cb, false);
    p106_begin_now(cb);
    PFN_vkCmdEndRendering f = atomic_load(&p68_n_erend);
    if (f) f(cb);
}
static VKAPI_ATTR void VKAPI_CALL p68_end_rendkhr(VkCommandBuffer cb) {
    p68_cb_set(cb, false);
    p106_begin_now(cb);
    PFN_vkCmdEndRendering f = atomic_load(&p68_n_erendkhr);
    if (f) f(cb);
}
static VKAPI_ATTR void VKAPI_CALL p68_bind_pipe(VkCommandBuffer cb, VkPipelineBindPoint point, VkPipeline pipe) {
    if (point == VK_PIPELINE_BIND_POINT_GRAPHICS && atomic_load_explicit(&p170_pipes.used, memory_order_relaxed)) {
        if (p170_cb.cb != cb) { p170_cb.cb = cb; p170_cb.w = p170_cb.h = 0; }
        p170_cb.kind = p170_kind(&p170_pipes, (uint64_t)(uintptr_t)pipe);
    }
    if (point == VK_PIPELINE_BIND_POINT_GRAPHICS && p68_cb_get(cb)) {
        VkPipeline twin = p68_twin_find(pipe);
        if (twin) {
            static atomic_uint act;
            unsigned k = atomic_fetch_add_explicit(&act, 1, memory_order_relaxed) + 1;
            if (k <= 8 || !(k & 1023u))
                LOGI("P68 NaN hold: active on 256x1 exposure/lighting pass (bind #%u, pipe %p -> %p)", k, (void *)pipe, (void *)twin);
            pipe = twin;
        }
    }
    PFN_vkCmdBindPipeline f = atomic_load(&p68_n_bind);
    if (f) f(cb, point, pipe);
}
static VKAPI_ATTR void VKAPI_CALL p68_destroy_pipe(VkDevice dev, VkPipeline pipe, const VkAllocationCallbacks *a) {
    if (p170_kind(&p170_pipes, (uint64_t)(uintptr_t)pipe)) { pthread_mutex_lock(&p170_mu); p170_put(&p170_pipes, (uint64_t)(uintptr_t)pipe, P170_NONE); pthread_mutex_unlock(&p170_mu); }
    VkPipeline twin = p68_twin_take(pipe);
    PFN_vkDestroyPipeline f = atomic_load(&p68_n_dp);
    if (twin && f) f(dev, twin, a);
    if (f) f(dev, pipe, a);
}
static PFN_vkVoidFunction mc7_p68_wrap(const char *name, PFN_vkVoidFunction real) {
    if (!real || !name || !p68_hold_on() || !p1_title("/0100C49025D3E000")) return real;
#define P68_W(N, P, F) if (!strcmp(name, #N)) { atomic_store(&P, (PFN_##N)real); return (PFN_vkVoidFunction)F; }
    P68_W(vkBeginCommandBuffer, p68_n_begin, p68_begin_cb)
    P68_W(vkResetCommandBuffer, p68_n_reset, p68_reset_cb)
    P68_W(vkCmdBeginRenderPass, p68_n_rp, p68_begin_rp)
    P68_W(vkCmdBeginRenderPass2, p68_n_rp2, p68_begin_rp2)
    if (!strcmp(name, "vkCmdBeginRenderPass2KHR")) { atomic_store(&p68_n_rp2khr, (PFN_vkCmdBeginRenderPass2)real); return (PFN_vkVoidFunction)p68_begin_rp2khr; }
    P68_W(vkCmdBeginRendering, p68_n_rend, p68_begin_rend)
    if (!strcmp(name, "vkCmdBeginRenderingKHR")) { atomic_store(&p68_n_rendkhr, (PFN_vkCmdBeginRendering)real); return (PFN_vkVoidFunction)p68_begin_rendkhr; }
    P68_W(vkCmdEndRenderPass, p68_n_erp, p68_end_rp)
    P68_W(vkCmdEndRenderPass2, p68_n_erp2, p68_end_rp2)
    if (!strcmp(name, "vkCmdEndRenderPass2KHR")) { atomic_store(&p68_n_erp2khr, (PFN_vkCmdEndRenderPass2)real); return (PFN_vkVoidFunction)p68_end_rp2khr; }
    P68_W(vkCmdEndRendering, p68_n_erend, p68_end_rend)
    if (!strcmp(name, "vkCmdEndRenderingKHR")) { atomic_store(&p68_n_erendkhr, (PFN_vkCmdEndRendering)real); return (PFN_vkVoidFunction)p68_end_rendkhr; }
    P68_W(vkCmdBindPipeline, p68_n_bind, p68_bind_pipe)
    P68_W(vkDestroyPipeline, p68_n_dp, p68_destroy_pipe)
#undef P68_W
    return real;
}

/* Narrow integer RT wrapping (mc7_narrow_rt.h): pixel modules of pipelines
 * with an 8/16-bit integer colour target are replaced by a rewritten copy
 * for the one vkCreateGraphicsPipelines call. Supports both dynamic rendering
 * and classic VkRenderPass (DM_VK_CLASSIC_RP=1). 118.40.122: also the P68
 * NaN hold, for pipelines with a 32-bit float colour target (not those with
 * a dual-source blend, whose module P45 makes) and any 256x1 float exposure
 * pass on FC 27. 118.40.123: also P69, the vertex module of a pipeline
 * drawing into 8-bit UNORM / sRGB targets only. */
static VkResult p40_dual_create(PFN_vkCreateGraphicsPipelines next,VkDevice dev,VkPipelineCache cache,uint32_t n,
    const VkGraphicsPipelineCreateInfo *ci,const VkAllocationCallbacks *a,VkPipeline *out){
    const int nr_on=mc7_nr_on(),fill_on=mc7_bg69_on()>0;
    const bool expand=p80_light_a();   /* P80: the 118.40.130 hold / twin selection (handheld) or baa800a's */
    if((!nr_on&&!fill_on)||!n||!ci)return p40_dual_create2(next,dev,cache,n,ci,a,out);
    const bool hold_on=nr_on&&p68_hold_on();
    uint32_t held=0,filled=0;uint64_t fill_last=0;
    VkGraphicsPipelineCreateInfo *c=NULL;VkPipelineShaderStageCreateInfo *st=NULL;VkShaderModule *tmp=NULL;
    uint8_t *twin_cand=NULL;
    PFN_vkCreateShaderModule mk=(PFN_vkCreateShaderModule)r56_cached_proc(dev,"vkCreateShaderModule");
    PFN_vkDestroyShaderModule rm=(PFN_vkDestroyShaderModule)r56_cached_proc(dev,"vkDestroyShaderModule");
    uint32_t made=0;
    for(uint32_t i=0;i<n&&mk&&rm;i++){
        if(ci[i].stageCount>6||!ci[i].pStages)continue;
        uint32_t mask=0;int f32=0,u8=0;
        for(const VkBaseInStructure *b=(const VkBaseInStructure *)ci[i].pNext;b;b=b->pNext)
            if(b->sType==VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO){
                const VkPipelineRenderingCreateInfo *r=(const VkPipelineRenderingCreateInfo *)b;
                if(r->pColorAttachmentFormats){
                    if(nr_on){mask=mc7_nr_mask(r->pColorAttachmentFormats,r->colorAttachmentCount);
                        f32=mc7_nr_f32(r->pColorAttachmentFormats,r->colorAttachmentCount);}
                    u8=mc7_nr_u8(r->pColorAttachmentFormats,r->colorAttachmentCount);}
            }
        if(!mask&&!f32&&!u8&&ci[i].renderPass){
            if(nr_on){mask=mc7_nr_rp_mask(ci[i].renderPass,ci[i].subpass);f32=mc7_nr_rp_f32(ci[i].renderPass,ci[i].subpass);}
            u8=mc7_nr_rp_u8(ci[i].renderPass,ci[i].subpass);
        }
        /* P69 (118.40.123): every colour target 8-bit UNORM / sRGB: the vertex
         * module P62 took gets its P69 copy (mc7_fc_bg_fill.h) */
        const bool fill=fill_on&&u8&&!mask&&!f32&&
            (!mc7_b19_menu_variant_only(getenv("DM_BUILD_COMMIT"))||mc7_b20_flat_fill(ci+i));
        bool hold16=false,want_twin=false;
        if((f32&2)&&hold_on&&p1_title("/0100C49025D3E000")){
            for(uint32_t k=0;k<ci[i].stageCount;k++)
                if(ci[i].pStages[k].stage==VK_SHADER_STAGE_FRAGMENT_BIT&&
                   mc7_mod_hash(ci[i].pStages[k].module)==UINT64_C(0xb8e5d704c13cb6e0))hold16=true;
            if(!hold16&&!mask&&!p40_dual_any(1,ci+i)){
                if(p68_is_static_256x1(ci+i))hold16=true;
                else if(p68_is_256x1_candidate(ci+i))want_twin=true;
            }
        }
        const bool hold=!mask&&((f32&1)||hold16)&&hold_on&&!p40_dual_any(1,ci+i);
        const bool hold_inf=(f32&4)!=0||hold16||p68_is_static_256x1(ci+i);
        if(expand&&hold&&!hold_inf&&p1_title("/0100C49025D3E000")&&p68_is_256x1_candidate(ci+i))want_twin=true;
        if(hold_on&&f32){
            static atomic_uint seen;
            const unsigned ix=atomic_fetch_add_explicit(&seen,1,memory_order_relaxed);
            if(ix<64u||(!(ix&255u)&&ix<4096u)){
                uint64_t fs=0;
                for(uint32_t k=0;k<ci[i].stageCount;k++)if(ci[i].pStages[k].stage==VK_SHADER_STAGE_FRAGMENT_BIT){fs=mc7_mod_hash(ci[i].pStages[k].module);break;}
                LOGI("MC7 b2 exposure pipeline #%u fs=%016llx float_kinds=%d narrow_mask=%x hold=%d twin=%d stages=%u",ix,(unsigned long long)fs,f32,mask,hold,want_twin,ci[i].stageCount);
            }
        }
        if(want_twin&&(expand?(!fill&&!mask):(!hold&&!fill&&!mask))){
            if(!twin_cand)twin_cand=calloc(n,1);
            if(twin_cand){
                unsigned half=mc7_nr_rp_half(ci[i].renderPass,ci[i].subpass);
                twin_cand[i]=(uint8_t)(half?half:1);
            }
            if(!expand||!hold)continue;
        }
        if(!mask&&!hold&&!fill)continue;
        for(uint32_t k=0;k<ci[i].stageCount;k++){
            if(ci[i].pStages[k].stage!=(fill?VK_SHADER_STAGE_VERTEX_BIT:VK_SHADER_STAGE_FRAGMENT_BIT))continue;
            size_t on=0;uint32_t *o=NULL;uint64_t vh=0;
            if(fill){
                o=mc7_bg69_words(ci[i].pStages[k].module,&on,&vh);
                if(o&&vh&&vh!=mc7_mod_hash(ci[i].pStages[k].module)){free(o);o=NULL;}   /* a handle made again without us: as drawn */
                if(!o)break;
            }else{
                size_t bytes=0;uint32_t *w=mc7_nr_words(ci[i].pStages[k].module,&bytes);
                if(!w){
                    if(hold){static atomic_uint miss;if(atomic_fetch_add(&miss,1)<8)LOGI("CV2P18 exposure module unavailable hash=%016llx",(unsigned long long)mc7_mod_hash(ci[i].pStages[k].module));}
                    break;
                }
                char err[96]="";unsigned hv=0,hs=0;
                o=mask?mc7_nr_patch(w,bytes/4,mask,&on,err,sizeof(err)):p68_hold_words(dev,w,bytes/4,&on,&hv,&hs,hold_inf);
                free(w);
                if(!o)break;
                if(hold){
                    static atomic_uint nlog;
                    if(atomic_fetch_add_explicit(&nlog,1,memory_order_relaxed)<16)
                        LOGI("P68 NaN hold: fs=%016llx, %u float outputs checked before %u returns",(unsigned long long)mc7_mod_hash(ci[i].pStages[k].module),hv,hs);
                }
            }
            if(!c){c=malloc(n*sizeof(*c));st=malloc((size_t)n*6*sizeof(*st));tmp=calloc(n,sizeof(*tmp));
                if(!c||!st||!tmp){free(c);free(st);free(tmp);free(o);c=NULL;st=NULL;tmp=NULL;break;}
                memcpy(c,ci,n*sizeof(*c));}
            VkShaderModuleCreateInfo mi={VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,NULL,0,on*4,o};
            VkShaderModule nm=VK_NULL_HANDLE;
            if(p84_native_shader(mk,dev,&mi,NULL,&nm)==VK_SUCCESS){
                memcpy(&st[(size_t)i*6],ci[i].pStages,ci[i].stageCount*sizeof(*st));
                st[(size_t)i*6+k].module=nm;c[i].pStages=&st[(size_t)i*6];tmp[i]=nm;
                if(fill){filled++;fill_last=vh;}else if(hold)held++;else made++;
            }
            free(o);break;
        }
    }
    VkResult r=p40_dual_create2(next,dev,cache,n,c?c:ci,a,out);
    if(c&&r<0&&r!=VK_ERROR_DEVICE_LOST&&r!=VK_ERROR_OUT_OF_HOST_MEMORY&&r!=VK_ERROR_OUT_OF_DEVICE_MEMORY){
        /* 118.40.123: a pipeline the driver refused with our copy is made again as the game asked */
        PFN_vkDestroyPipeline dp=(PFN_vkDestroyPipeline)r56_cached_proc(dev,"vkDestroyPipeline");
        for(uint32_t i=0;i<n;i++)if(out[i]){if(dp)dp(dev,out[i],a);out[i]=VK_NULL_HANDLE;}
        LOGI("P41/P68/P69 pipeline copy refused by the driver (%d, %u pipelines), made again as asked",r,n);
        r=p40_dual_create2(next,dev,cache,n,ci,a,out);
        made=held=filled=0;
    }
    if(c){for(uint32_t i=0;i<n;i++)if(tmp[i]){p84_forget(dev,tmp[i]);rm(dev,tmp[i],NULL);}free(c);free(st);free(tmp);}
    if(twin_cand&&r==VK_SUCCESS&&mk&&rm){
        for(uint32_t i=0;i<n;i++){
            if(!twin_cand[i]||!out[i]||ci[i].stageCount>6||!ci[i].pStages)continue;
            for(uint32_t k=0;k<ci[i].stageCount;k++){
                if(ci[i].pStages[k].stage!=VK_SHADER_STAGE_FRAGMENT_BIT)continue;
                size_t bytes=0;uint32_t *w=mc7_nr_words(ci[i].pStages[k].module,&bytes);
                if(!w)break;
                const bool exact_half=twin_cand[i]>1&&p1_title("/0100C49025D3E000")&&
                    p1_host_0221(getenv("DM_BUILD_COMMIT"))&&fc169_target(w,bytes/4)==twin_cand[i];
                /* 173: the game's own factors again. 171 (1.0) and 172 (0.5)
                 * are opt-in: MC7_FC_FIXED_EXPOSURE=1 / MC7_FC_HALF_EXPOSURE=1.
                 * The 169 finite FP16 guard stays, then original P68.
                 * Never retry device loss or exhaustion. */
                const char *fixed_env=getenv("MC7_FC_FIXED_EXPOSURE");
                const char *half_env=getenv("MC7_FC_HALF_EXPOSURE");
                const bool half_want=half_env&&!strcmp(half_env,"1");
                const bool fixed=exact_half&&twin_cand[i]==4&&fc171_target(w,bytes/4)&&
                    (half_want||(fixed_env&&!strcmp(fixed_env,"1")));
                const bool half=fixed&&half_want;
                for(unsigned attempt=0;attempt<(exact_half?2u+(unsigned)fixed+(unsigned)half:1u);attempt++){
                    size_t on=0;unsigned hv=0,hs=0;
                    bool half_try=half&&attempt==0;
                    bool fixed_try=fixed&&attempt==(unsigned)half;
                    bool extra=exact_half&&attempt<(1u+(unsigned)fixed+(unsigned)half);
                    uint32_t *o=half_try?fc172_half_hold(w,bytes/4,&on,&hv,&hs):
                        fixed_try?fc171_fixed_hold(w,bytes/4,&on,&hv,&hs):
                        extra?fc169_half_hold(w,bytes/4,&on,&hv,&hs,false):
                        p68_hold_words(dev,w,bytes/4,&on,&hv,&hs,true);
                    if(o&&extra){char err[160]="";if(mc7_spv_validate(o,on,err,sizeof err)!=1){free(o);o=NULL;}}
                    if(!o){if(extra)continue;break;}
                    VkShaderModuleCreateInfo mi={VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,NULL,0,on*4,o};
                    VkShaderModule nm=VK_NULL_HANDLE;
                    VkResult tr=p84_native_shader(mk,dev,&mi,NULL,&nm);
                    VkPipeline hp=VK_NULL_HANDLE;
                    if(tr==VK_SUCCESS){
                        VkPipelineShaderStageCreateInfo tst[6];
                        memcpy(tst,ci[i].pStages,ci[i].stageCount*sizeof(*tst));
                        tst[k].module=nm;
                        VkGraphicsPipelineCreateInfo tci=ci[i];tci.pStages=tst;
                        tr=p40_dual_create2(next,dev,cache,1,&tci,a,&hp);
                        p84_forget(dev,nm);rm(dev,nm,NULL);
                    }
                    free(o);
                    if(tr==VK_SUCCESS&&hp){
                        p68_twin_put(out[i],hp);held++;
                        if(half_try)LOGI("FC172 half exposure: fs=%016llx factors=0.5 orig=%p twin=%p",(unsigned long long)mc7_mod_hash(ci[i].pStages[k].module),(void*)out[i],(void*)hp);
                        else if(fixed_try)LOGI("FC171 fixed exposure: exact normalization shader fs=%016llx, two reciprocal factors set to 1.0",(unsigned long long)mc7_mod_hash(ci[i].pStages[k].module));
                        else if(extra)LOGI("FC169 half exposure guard: fs=%016llx lanes=%u (finite FP16 range)",(unsigned long long)mc7_mod_hash(ci[i].pStages[k].module),(unsigned)twin_cand[i]);
                        static atomic_uint tlog;
                        if(atomic_fetch_add_explicit(&tlog,1,memory_order_relaxed)<8)
                            LOGI("P68 NaN hold twin ready: fs=%016llx (%u outputs, %u returns)",(unsigned long long)mc7_mod_hash(ci[i].pStages[k].module),hv,hs);
                        break;
                    }
                    if(hp){PFN_vkDestroyPipeline dp=(PFN_vkDestroyPipeline)r56_cached_proc(dev,"vkDestroyPipeline");if(dp)dp(dev,hp,a);}
                    if(!extra||tr==VK_ERROR_DEVICE_LOST||tr==VK_ERROR_OUT_OF_HOST_MEMORY||tr==VK_ERROR_OUT_OF_DEVICE_MEMORY)break;
                    LOGI("FC171/169 variant refused (%d); retry previous guard",tr);
                }
                free(w);break;
            }
        }
    }
    free(twin_cand);
    if(made){static atomic_uint cnt;unsigned k=atomic_fetch_add(&cnt,made)+made;
        if(k<=8||!(k&255u))LOGI("P41 narrow integer RT wrapping: %u pixel modules rewritten so far",k);}
    if(held){static atomic_uint hc;unsigned k=atomic_fetch_add(&hc,held)+held;
        if(k<=8||!(k&63u))LOGI("P68 NaN hold: %u pipelines with 32-bit/256x1 float colour targets so far (last result %d)",k,r);}
    if(filled){static atomic_uint fc;unsigned k=atomic_fetch_add(&fc,filled)+filled;
        if(k<=16||!(k&63u))LOGI("P69 menu fill: %u pipelines into the 8-bit frame with the stretch so far (last vs %016llx, result %d)",k,(unsigned long long)fill_last,r);}
    return r;
}
/* P54 (118.40.105): the host's SRC1 blend put back. A pixel shader the pack has no dual-source module for (not in the profile's
 * dual_want.tsv; the 104 test: "[RED] vk: a SRC1 blend factor with no dual-source module ... the second source reads as zero", 38 s in, the
 * pre-match scenes) reaches the driver with its SRC1 factor already turned into ZERO: FC 27's blends of that family are colour ONE, SRC1_COLOR
 * / alpha ONE, ONE_MINUS_SRC_ALPHA (P44 audit), so the scene behind such a draw is replaced instead of multiplied (darker lighting than on
 * MaliPeanutGPT). A pipeline with one colour target blending colour ONE, ZERO (ADD) and alpha ONE, ONE_MINUS_SRC_ALPHA (ADD) whose pixel
 * module writes exactly colours 0 and 1 (P45 keeps those) gets SRC1_COLOR back; P45 then makes output 1 its second source. FC 27 only;
 * MC7_FC_SRC1_RESTORE=0 off. */
/* 173: with P95's library the host passes the real SRC1 factors, so ONE, ZERO is what the game asked for: P54 must not guess. */
static atomic_bool p95_ready;
static bool p54_src1_on(void){
    if(atomic_load_explicit(&p95_ready,memory_order_acquire))return false;
    static atomic_int st=-1;int v=atomic_load(&st);
    if(v<0){const char *e=getenv("MC7_FC_SRC1_RESTORE");v=!(e&&!strcmp(e,"0"))&&p1_title("/0100C49025D3E000")&&mc7_ds_on()>0;atomic_store(&st,v);
        LOGI("P54 FC SRC1 blends zeroed by the host put back (dual-source): %s (MC7_FC_SRC1_RESTORE=0 off)",v?"on":"off");}
    return v;
}
static bool p54_src1_match(const VkGraphicsPipelineCreateInfo *c,uint64_t *fs){
    const VkPipelineColorBlendStateCreateInfo *b=c->pColorBlendState;
    if(!b||!b->pAttachments||b->attachmentCount!=1||b->logicOpEnable)return false;
    const VkPipelineColorBlendAttachmentState *x=b->pAttachments;
    if(!x->blendEnable||x->srcColorBlendFactor!=VK_BLEND_FACTOR_ONE||x->dstColorBlendFactor!=VK_BLEND_FACTOR_ZERO||x->colorBlendOp!=VK_BLEND_OP_ADD||
       x->srcAlphaBlendFactor!=VK_BLEND_FACTOR_ONE||x->dstAlphaBlendFactor!=VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA||x->alphaBlendOp!=VK_BLEND_OP_ADD)return false;
    if(!c->pStages||c->stageCount>6)return false;
    for(uint32_t k=0;k<c->stageCount;k++){
        if(c->pStages[k].stage!=VK_SHADER_STAGE_FRAGMENT_BIT)continue;
        size_t dn=0;uint32_t *dw=mc7_ds_words(c->pStages[k].module,&dn);
        if(!dw)return false;
        free(dw);*fs=mc7_mod_hash(c->pStages[k].module);return true;
    }
    return false;
}
static VkResult p40_dual_create3(PFN_vkCreateGraphicsPipelines next,VkDevice dev,VkPipelineCache cache,uint32_t n,
    const VkGraphicsPipelineCreateInfo *ci,const VkAllocationCallbacks *a,VkPipeline *out);
static VkResult p40_dual_create2(PFN_vkCreateGraphicsPipelines next,VkDevice dev,VkPipelineCache cache,uint32_t n,
    const VkGraphicsPipelineCreateInfo *ci,const VkAllocationCallbacks *a,VkPipeline *out){
    if(!ci||!n||!p54_src1_on())return p40_dual_create3(next,dev,cache,n,ci,a,out);
    VkGraphicsPipelineCreateInfo *c=NULL;VkPipelineColorBlendStateCreateInfo *bs=NULL;VkPipelineColorBlendAttachmentState *at=NULL;
    unsigned got=0;
    for(uint32_t i=0;i<n;i++){
        uint64_t fs=0;
        if(!p54_src1_match(&ci[i],&fs))continue;
        if(!c){c=malloc(n*sizeof(*c));bs=malloc(n*sizeof(*bs));at=malloc(n*sizeof(*at));
            if(!c||!bs||!at){free(c);free(bs);free(at);return p40_dual_create3(next,dev,cache,n,ci,a,out);}
            memcpy(c,ci,n*sizeof(*c));}
        bs[i]=*ci[i].pColorBlendState;at[i]=ci[i].pColorBlendState->pAttachments[0];
        at[i].dstColorBlendFactor=VK_BLEND_FACTOR_SRC1_COLOR;
        bs[i].pAttachments=&at[i];c[i].pColorBlendState=&bs[i];got++;
        static atomic_uint nlog;
        if(atomic_fetch_add_explicit(&nlog,1,memory_order_relaxed)<32)LOGI("P54 FC SRC1 put back: fs=%016llx colour ONE,SRC1_COLOR alpha ONE,ONE_MINUS_SRC_ALPHA",(unsigned long long)fs);
    }
    if(!c)return p40_dual_create3(next,dev,cache,n,ci,a,out);
    static atomic_uint tot;unsigned k=atomic_fetch_add(&tot,got)+got;
    if(k<=8||!(k&63u))LOGI("P54 FC SRC1 blends put back: %u pipelines so far",k);
    VkResult r=p40_dual_create3(next,dev,cache,n,c,a,out);
    free(c);free(bs);free(at);
    return r;
}
static VkResult p40_dual_create3(PFN_vkCreateGraphicsPipelines next,VkDevice dev,VkPipelineCache cache,uint32_t n,
    const VkGraphicsPipelineCreateInfo *ci,const VkAllocationCallbacks *a,VkPipeline *out){
    const bool uses_dual=ci&&p40_dual_any(n,ci);
    if(uses_dual&&p1_title("/0100C49025D3E000")){
        static atomic_uint budget;
        for(uint32_t i=0;i<n;i++){
            if(!p40_dual_any(1,ci+i))continue;
            if(atomic_fetch_add(&budget,1)>=64)break;
            uint64_t fs=0;
            for(uint32_t j=0;ci[i].pStages&&j<ci[i].stageCount;j++)
                if(ci[i].pStages[j].stage==VK_SHADER_STAGE_FRAGMENT_BIT)fs=mc7_mod_hash(ci[i].pStages[j].module);
            const VkPipelineColorBlendStateCreateInfo *b=ci[i].pColorBlendState;
            for(uint32_t j=0;b&&b->pAttachments&&j<b->attachmentCount;j++){
                const VkPipelineColorBlendAttachmentState *x=b->pAttachments+j;
                if(x->blendEnable&&(p40_dual_f(x->srcColorBlendFactor)||p40_dual_f(x->dstColorBlendFactor)||p40_dual_f(x->srcAlphaBlendFactor)||p40_dual_f(x->dstAlphaBlendFactor)))
                    LOGI("P44 FC SRC1 audit fs=%016llx attachment=%u color=%d,%d alpha=%d,%d approx=%d dual_spv=%d",(unsigned long long)fs,j,x->srcColorBlendFactor,x->dstColorBlendFactor,x->srcAlphaBlendFactor,x->dstAlphaBlendFactor,p40_dual_approx_on(),mc7_ds_on());
            }
        }
    }
    const bool ds_on=uses_dual&&mc7_ds_on()>0;
    const bool approx_on=uses_dual&&p40_dual_approx_on();
    if(!uses_dual||(!ds_on&&!approx_on))return p84_graphics(next,dev,cache,n,ci,a,out);
    VkGraphicsPipelineCreateInfo *c=malloc(n*sizeof(*c));
    VkPipelineColorBlendStateCreateInfo *bs=approx_on?malloc(n*sizeof(*bs)):NULL;
    VkPipelineColorBlendAttachmentState *at=approx_on?malloc((size_t)n*8*sizeof(*at)):NULL;
    VkPipelineShaderStageCreateInfo *st=ds_on?malloc((size_t)n*6*sizeof(*st)):NULL;
    VkShaderModule *tmp=ds_on?calloc(n,sizeof(*tmp)):NULL;
    if(!c||(approx_on&&(!bs||!at))||(ds_on&&(!st||!tmp))){
        free(c);free(bs);free(at);free(st);free(tmp);
        return p84_graphics(next,dev,cache,n,ci,a,out);
    }
    PFN_vkCreateShaderModule mk=ds_on?(PFN_vkCreateShaderModule)r56_cached_proc(dev,"vkCreateShaderModule"):NULL;
    PFN_vkDestroyShaderModule rm=ds_on?(PFN_vkDestroyShaderModule)r56_cached_proc(dev,"vkDestroyShaderModule"):NULL;
    uint32_t ds_made=0;
    for(uint32_t i=0;i<n;i++){
        c[i]=ci[i];
        bool ds_patched=false;
        if(ds_on&&mk&&rm&&p40_dual_any(1,ci+i)&&ci[i].pStages&&ci[i].stageCount<=6){
            for(uint32_t k=0;k<ci[i].stageCount;k++){
                if(ci[i].pStages[k].stage!=VK_SHADER_STAGE_FRAGMENT_BIT)continue;
                size_t dn=0;uint32_t *dw=mc7_ds_words(ci[i].pStages[k].module,&dn);
                if(!dw)break;
                VkShaderModuleCreateInfo mi={VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,NULL,0,dn*4,dw};
                VkShaderModule nm=VK_NULL_HANDLE;
                if(p84_native_shader(mk,dev,&mi,NULL,&nm)==VK_SUCCESS){
                    memcpy(&st[(size_t)i*6],ci[i].pStages,ci[i].stageCount*sizeof(*st));
                    st[(size_t)i*6+k].module=nm;c[i].pStages=&st[(size_t)i*6];tmp[i]=nm;
                    ds_patched=true;ds_made++;
                }
                free(dw);break;
            }
        }
        if(!ds_patched&&approx_on){
            const VkPipelineColorBlendStateCreateInfo *b=ci[i].pColorBlendState;
            if(!b||!b->pAttachments||b->attachmentCount>8)continue;
            bs[i]=*b;
            for(uint32_t k=0;k<b->attachmentCount;k++)at[i*8+k]=p40_dual_map(b->pAttachments[k]);
            bs[i].pAttachments=&at[i*8];c[i].pColorBlendState=&bs[i];
        }
    }
    VkResult r=p84_graphics(next,dev,cache,n,c,a,out);
    if(tmp&&rm){for(uint32_t i=0;i<n;i++)if(tmp[i]){p84_forget(dev,tmp[i]);rm(dev,tmp[i],NULL);}}
    if(ds_made){
        static atomic_uint ds_cnt;unsigned k=atomic_fetch_add(&ds_cnt,ds_made)+ds_made;
        if(k<=16||!(k&63u))LOGI("P45 dual-source pipelines patched with Location 0 Index 1: %u total",k);
    }
    free(c);free(bs);free(at);free(st);free(tmp);
    return r;
}
#include "mc7_p82_position.h"
static VKAPI_ATTR VkResult VKAPI_CALL r63_create_shader_base(VkDevice dev,const VkShaderModuleCreateInfo *ci,
    const VkAllocationCallbacks *a,VkShaderModule *out);
/* P82: the already-rewritten module enters the existing optimizer/cache
 * under its own byte-exact key. No original-hash or crowd-table mutation. */
static VKAPI_ATTR VkResult VKAPI_CALL r63_create_shader_inner(VkDevice dev,const VkShaderModuleCreateInfo *ci,
    const VkAllocationCallbacks *a,VkShaderModule *out){
    if(nx_compat_mode()&&p82_position_profile(getenv("DM_BUILD_COMMIT"))&&
       ci&&ci->pCode&&!ci->pNext&&!ci->flags&&!a&&!(ci->codeSize%4)){
        const char *off=getenv("MC7_POS_INVARIANT");
        if(off&&!strcmp(off,"1")){
            size_t n=0;uint32_t *w=p82_invariant(ci->pCode,ci->codeSize/4,&n);
            if(w){
                char err[160]={0};
                if(mc7_spv_validate(w,n,err,sizeof err)==1){
                    VkShaderModuleCreateInfo m=*ci;m.pCode=w;m.codeSize=n*4;
                    VkResult r=r63_create_shader_base(dev,&m,a,out);free(w);
                    if(r==VK_SUCCESS){static atomic_uint count;unsigned k=atomic_fetch_add(&count,1)+1;
                        if(k<=4||!(k&255u))LOGI("P82 position invariant: %u accepted vertex modules",k);
                        return r;
                    }
                    if(r==VK_ERROR_DEVICE_LOST||r==VK_ERROR_OUT_OF_HOST_MEMORY||r==VK_ERROR_OUT_OF_DEVICE_MEMORY)return r;
                    LOGI("P82 position invariant HAL rejection %d, original module retained",r);
                }else{free(w);LOGI("P82 position invariant refused by validator: %s",err);}
            }
        }
    }
    return r63_create_shader_base(dev,ci,a,out);
}
static VKAPI_ATTR VkResult VKAPI_CALL r63_create_shader_base(VkDevice dev,const VkShaderModuleCreateInfo *ci,
    const VkAllocationCallbacks *a,VkShaderModule *out){
    PFN_vkCreateShaderModule fn=(PFN_vkCreateShaderModule)r56_cached_proc(dev,"vkCreateShaderModule");
    if(!fn)return VK_ERROR_INITIALIZATION_FAILED;
    if(ci&&ci->pCode&&!(ci->codeSize%4)&&p40_nan_guard_on()){
        size_t gn=0;unsigned g=0;
        uint32_t *gw=mc7_nan_guard(ci->pCode,ci->codeSize/4,&gn,&g);
        if(gw){
            VkShaderModuleCreateInfo m=*ci;m.pCode=gw;m.codeSize=gn*4;
            VkResult r=p84_native_shader(fn,dev,&m,a,out);
            free(gw);
            static atomic_uint_fast64_t modules,stores;
            uint64_t k=atomic_fetch_add_explicit(&modules,1,memory_order_relaxed)+1;
            uint64_t st=atomic_fetch_add_explicit(&stores,g,memory_order_relaxed)+g;
            if(k<=4||!(k&1023u))LOGI("P40 NaN guard: %llu fragment modules, %llu output stores guarded (last result %d; MC7_NAN_GUARD=0 disables)",
                (unsigned long long)k,(unsigned long long)st,r);
            if(r==VK_SUCCESS)return r;
        }
    }
    if(!r63_opt_enabled()||!ci||ci->pNext||ci->flags||a||ci->codeSize%4)return p84_native_shader(fn,dev,ci,a,out);
    uint32_t *words=NULL;size_t n=0;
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
    /* Non-graphics modules must go straight to the vendor, without
     * running the optimizer or touching its cache. */
    if(!candidate)return p84_native_shader(fn,dev,ci,a,out);
    /* P15: defer disk index setup until the first eligible graphics shader. */
    pthread_once(&r64_cache_once,r64_cache_init);
    p83_pressure_poll();
    static atomic_uint_fast64_t ram_hits,ram_negative;
    bool fresh=false,from_disk=false;
    int memo=r103_ram_get(ci->pCode,input_n,&words,&n);
    if(memo){
        uint64_t hits=atomic_fetch_add_explicit(&ram_hits,1,memory_order_relaxed)+1;
        if(memo==2)atomic_fetch_add_explicit(&ram_negative,1,memory_order_relaxed);
        if(hits<=4||!(hits&255u))LOGI("R118 RAM shader cache hits=%llu negative=%llu",
            (unsigned long long)hits,(unsigned long long)atomic_load(&ram_negative));
        opt=memo==1?1:0;
    }else if(candidate&&r64_shader_dir>=0&&(memo=r64_cache_get(r64_shader_dir,ci->pCode,input_n,&words,&n))){
        opt=memo==1?1:0;
        atomic_fetch_add_explicit(&r64_cache_hits,1,memory_order_relaxed);
        from_disk=true;
        if(opt==0)r103_ram_put(ci->pCode,input_n,NULL,0);
    }else{
        if(candidate)atomic_fetch_add_explicit(&r64_cache_misses,1,memory_order_relaxed);
        opt=mc7_r63_optimize(ci->pCode,input_n,&words,&n,r64_deep);
        if(candidate&&opt==0){
            r103_ram_put(ci->pCode,input_n,NULL,0);
            if(r64_shader_dir>=0&&r64_cache_put(r64_shader_dir,ci->pCode,input_n,NULL,0))
                atomic_fetch_add_explicit(&r64_cache_writes,1,memory_order_relaxed);
        }
        fresh=opt==1;
    }
    if(opt<0)atomic_fetch_add_explicit(&r63_shader_fallback,1,memory_order_relaxed);
    if(opt!=1)return p84_native_shader(fn,dev,ci,a,out);
    uint64_t k=atomic_fetch_add_explicit(&r63_shader_attempts,1,memory_order_relaxed)+1;
    VkShaderModuleCreateInfo tuned=*ci;tuned.pCode=words;tuned.codeSize=n*4;
    VkResult r=p84_native_shader(fn,dev,&tuned,a,out);
    if(r==VK_SUCCESS){
        /* Publish optimized bytes only after successful native creation.
         * Existing validated cache entries retain their original namespace. */
        if(fresh||from_disk)r103_ram_put(ci->pCode,input_n,words,n);
        if(fresh&&r64_shader_dir>=0&&r64_cache_put(r64_shader_dir,ci->pCode,input_n,words,n))
            atomic_fetch_add_explicit(&r64_cache_writes,1,memory_order_relaxed);
        atomic_fetch_add_explicit(&r63_shader_used,1,memory_order_relaxed);
        atomic_fetch_add_explicit(&r63_shader_saved,ci->codeSize-tuned.codeSize,memory_order_relaxed);
    }else{
        atomic_fetch_add_explicit(&r63_shader_fallback,1,memory_order_relaxed);
        /* Do not retry resource exhaustion or device loss as if the
         * shader transform were responsible for the failure. */
        if(r!=VK_ERROR_OUT_OF_HOST_MEMORY&&r!=VK_ERROR_OUT_OF_DEVICE_MEMORY&&r!=VK_ERROR_DEVICE_LOST)
            r=p84_native_shader(fn,dev,ci,a,out);
    }
    free(words);
    if(k<=8||!(k&511u))LOGI("R118 graphics shader opt attempts=%llu accepted=%llu fallback=%llu bytes_removed=%llu last_bytes=%zu->%zu cache_hits=%llu cache_writes=%llu cache_misses=%llu mesa_index_skipped=%llu",
        (unsigned long long)k,(unsigned long long)atomic_load(&r63_shader_used),
        (unsigned long long)atomic_load(&r63_shader_fallback),(unsigned long long)atomic_load(&r63_shader_saved),
        ci->codeSize,tuned.codeSize,(unsigned long long)atomic_load(&r64_cache_hits),
        (unsigned long long)atomic_load(&r64_cache_writes),(unsigned long long)atomic_load(&r64_cache_misses),
        (unsigned long long)__atomic_load_n(&p12_index_skipped,__ATOMIC_RELAXED));
    return r;
}
/* P3: diagnostics only, confined to Faux Vulkan Test. Forward all arguments
 * and return native results unchanged. Do not shorten waits or fake success. */
static pthread_once_t p3_sample_once=PTHREAD_ONCE_INIT;
static bool p3_sample_process;
static void p3_sample_init(void){
    char cmd[256]={0};
    int fd=open("/proc/self/cmdline",O_RDONLY|O_CLOEXEC);
    if(fd<0)return;
    ssize_t n=read(fd,cmd,sizeof(cmd)-1);close(fd);
    static const char pkg[]="com.faux.vktest";
    const char *trace=getenv("MC7_SAMPLE_TRACE");
    p3_sample_process=trace&&!strcmp(trace,"1")&&n>0&&!strncmp(cmd,pkg,sizeof(pkg)-1)&&
        (cmd[sizeof(pkg)-1]=='\0'||cmd[sizeof(pkg)-1]==':');
}
static bool p3_sample_mode(void){
    pthread_once(&p3_sample_once,p3_sample_init);return p3_sample_process;
}
static atomic_uint_fast64_t p3_seq;
static uint64_t p3_begin(const char *api,uint64_t detail,bool *emit){
    uint64_t k=atomic_fetch_add_explicit(&p3_seq,1,memory_order_relaxed)+1;
    *emit=k<=48||!(k&63u);
    if(*emit)LOGI("P3 sample begin %s seq=%llu detail=%llu",api,(unsigned long long)k,(unsigned long long)detail);
    return k;
}
static void p3_end(const char *api,uint64_t k,uint64_t start,bool emit,VkResult r){
    uint64_t elapsed=r101_now_us()-start;
    if(emit||r<0||elapsed>=50000u)
        LOGI("P3 sample end %s seq=%llu result=%d elapsed_us=%llu",api,(unsigned long long)k,r,(unsigned long long)elapsed);
}
static VKAPI_ATTR VkResult VKAPI_CALL p3_graphics(VkDevice dev,VkPipelineCache cache,uint32_t n,
    const VkGraphicsPipelineCreateInfo *ci,const VkAllocationCallbacks *a,VkPipeline *out){
    PFN_vkCreateGraphicsPipelines fn=(PFN_vkCreateGraphicsPipelines)vendor_device_proc(dev,"vkCreateGraphicsPipelines");
    if(!fn)return VK_ERROR_INITIALIZATION_FAILED;
    bool emit;uint64_t k=p3_begin("CreateGraphicsPipelines",n,&emit);
    if(!emit){emit=true;LOGI("P3 sample begin CreateGraphicsPipelines seq=%llu detail=%u",(unsigned long long)k,n);}
    uint64_t t=r101_now_us();
    VkResult r=fn(dev,cache,n,ci,a,out);p3_end("CreateGraphicsPipelines",k,t,emit,r);return r;
}
static VKAPI_ATTR VkResult VKAPI_CALL p3_cache_create(VkDevice dev,const VkPipelineCacheCreateInfo *ci,
    const VkAllocationCallbacks *a,VkPipelineCache *out){
    PFN_vkCreatePipelineCache fn=(PFN_vkCreatePipelineCache)vendor_device_proc(dev,"vkCreatePipelineCache");
    if(!fn)return VK_ERROR_INITIALIZATION_FAILED;
    bool emit;uint64_t k=p3_begin("CreatePipelineCache",ci?ci->initialDataSize:0,&emit),t=r101_now_us();
    VkResult r=fn(dev,ci,a,out);p3_end("CreatePipelineCache",k,t,emit,r);return r;
}
static VKAPI_ATTR VkResult VKAPI_CALL p3_cache_data(VkDevice dev,VkPipelineCache cache,size_t *size,void *data){
    PFN_vkGetPipelineCacheData fn=(PFN_vkGetPipelineCacheData)vendor_device_proc(dev,"vkGetPipelineCacheData");
    if(!fn)return VK_ERROR_INITIALIZATION_FAILED;
    bool emit;uint64_t k=p3_begin("GetPipelineCacheData",data&&size?*size:0,&emit),t=r101_now_us();
    VkResult r=fn(dev,cache,size,data);p3_end("GetPipelineCacheData",k,t,emit,r);return r;
}
static VKAPI_ATTR VkResult VKAPI_CALL p3_wait_fences(VkDevice dev,uint32_t n,const VkFence *fences,VkBool32 all,uint64_t timeout){
    PFN_vkWaitForFences fn=(PFN_vkWaitForFences)vendor_device_proc(dev,"vkWaitForFences");
    if(!fn)return VK_ERROR_INITIALIZATION_FAILED;
    bool emit;uint64_t k=p3_begin("WaitForFences",timeout,&emit);
    if(!emit&&timeout>=UINT64_C(1000000000)){
        emit=true;
        LOGI("P3 sample begin WaitForFences seq=%llu detail=%llu",(unsigned long long)k,(unsigned long long)timeout);
    }
    uint64_t t=r101_now_us();
    VkResult r=fn(dev,n,fences,all,timeout);p3_end("WaitForFences",k,t,emit,r);return r;
}
static VKAPI_ATTR VkResult VKAPI_CALL p3_wait_device(VkDevice dev){
    PFN_vkDeviceWaitIdle fn=(PFN_vkDeviceWaitIdle)vendor_device_proc(dev,"vkDeviceWaitIdle");
    if(!fn)return VK_ERROR_INITIALIZATION_FAILED;
    bool emit;uint64_t k=p3_begin("DeviceWaitIdle",0,&emit);
    if(!emit){emit=true;LOGI("P3 sample begin DeviceWaitIdle seq=%llu detail=0",(unsigned long long)k);}
    uint64_t t=r101_now_us();
    VkResult r=fn(dev);p3_end("DeviceWaitIdle",k,t,emit,r);return r;
}
/* Optional native feedback. No artificial library handles, cache hits
 * or fast-link claims. Only augment single ordinary pipeline requests
 * when the application explicitly enabled the native feedback extension. */
static bool p7_pipeline_feedback_requested(void){
    const char *v=getenv("MC7_PIPELINE_FEEDBACK");
    return p1_reviewed_host(getenv("DM_BUILD_COMMIT"))&&(!v||strcmp(v,"0"));
}
static VKAPI_ATTR VkResult VKAPI_CALL p7_create_graphics(VkDevice dev,VkPipelineCache cache,uint32_t n,
    const VkGraphicsPipelineCreateInfo *ci,const VkAllocationCallbacks *a,VkPipeline *out){
    PFN_vkCreateGraphicsPipelines fn=(PFN_vkCreateGraphicsPipelines)r56_cached_proc(dev,"vkCreateGraphicsPipelines");
    if(!fn)return VK_ERROR_INITIALIZATION_FAILED;
    if(n!=1||!ci||ci->pNext||!out)return fn(dev,cache,n,ci,a,out);
    bool enabled=false;
    pthread_mutex_lock(&memory_lock);
    for(struct tracked_device *d=devices;d;d=d->next)
        if(d->device==dev){enabled=d->pipeline_feedback;break;}
    pthread_mutex_unlock(&memory_lock);
    if(!enabled)return fn(dev,cache,n,ci,a,out);
    VkPipelineCreationFeedback result={0};
    VkPipelineCreationFeedbackCreateInfo fb={
        .sType=VK_STRUCTURE_TYPE_PIPELINE_CREATION_FEEDBACK_CREATE_INFO,
        .pPipelineCreationFeedback=&result
    };
    VkGraphicsPipelineCreateInfo copy=*ci;copy.pNext=&fb;
    VkResult r=fn(dev,cache,n,&copy,a,out);
    if(r==VK_SUCCESS&&(result.flags&VK_PIPELINE_CREATION_FEEDBACK_VALID_BIT)){
        static atomic_uint_fast64_t total,hits;
        uint64_t k=atomic_fetch_add_explicit(&total,1,memory_order_relaxed)+1;
        if(result.flags&VK_PIPELINE_CREATION_FEEDBACK_APPLICATION_PIPELINE_CACHE_HIT_BIT)
            atomic_fetch_add_explicit(&hits,1,memory_order_relaxed);
        if(k<=8||!(k&255u)||result.duration>=50000000u)
            LOGI("P7 native pipeline feedback count=%llu app_cache_hits=%llu duration_ns=%llu",
                (unsigned long long)k,(unsigned long long)atomic_load_explicit(&hits,memory_order_relaxed),
                (unsigned long long)result.duration);
    }
    return r;
}

extern int mc7_p37_retype(const uint32_t *,size_t,uint64_t,uint64_t,uint32_t **,size_t *);
static bool p37_enabled(void){
    const char *e=getenv("MC7_TEXEL_COMPAT");
    return e&&!strcmp(e,"1");
}
static bool p37_hex(const char *key,uint64_t *out){
    const char *s=getenv(key);if(!s||!*s||*s=='-'||*s=='+')return false;
    char *end=NULL;errno=0;unsigned long long v=strtoull(s,&end,16);
    if(errno||end==s||*end)return false;
    *out=(uint64_t)v;return true;
}
static VKAPI_ATTR VkResult VKAPI_CALL p37_shader(VkDevice dev,const VkShaderModuleCreateInfo *ci,
    const VkAllocationCallbacks *a,VkShaderModule *out){
    PFN_vkCreateShaderModule fn=(PFN_vkCreateShaderModule)vendor_device_proc(dev,"vkCreateShaderModule");
    if(!fn)return VK_ERROR_INITIALIZATION_FAILED;
    /* Unmatched shaders must retain the existing graphics optimizer and
     * shader cache on standard NXNative; raw native elsewhere. */
    PFN_vkCreateShaderModule fallback=nx_compat_mode()?r63_create_shader:fn;
    if(!p37_enabled()||!ci||ci->pNext||ci->flags||a||!ci->pCode||ci->codeSize%4||
       ci->codeSize<20||ci->codeSize>262144)return fallback(dev,ci,a,out);
    uint64_t hash=UINT64_C(14695981039346656037);
    for(size_t i=0;i<ci->codeSize/4;i++){hash^=ci->pCode[i];hash*=UINT64_C(1099511628211);}
    uint64_t wanted=0,um=0,sm=0;
    static atomic_uint trace_count;
    if(atomic_fetch_add_explicit(&trace_count,1,memory_order_relaxed)<64)
        LOGI("P37 shader fingerprint=%016llx words=%zu",(unsigned long long)hash,ci->codeSize/4);
    if(!p37_hex("MC7_TEXEL_SHADER",&wanted)||wanted!=hash||
       !p37_hex("MC7_TEXEL_UINT_MASK",&um)||!p37_hex("MC7_TEXEL_SINT_MASK",&sm))
        return fallback(dev,ci,a,out);
    uint32_t *code=NULL;size_t n=0;
    if(!mc7_p37_retype(ci->pCode,ci->codeSize/4,um,sm,&code,&n)){
        LOGI("P37 texel retype rejected; original shader retained");return fallback(dev,ci,a,out);
    }
    VkShaderModuleCreateInfo changed=*ci;changed.pCode=code;changed.codeSize=n*4;
    VkResult r=fn(dev,&changed,a,out);free(code);
    LOGI("P37 texel retype native result=%d uint=%llx sint=%llx",r,(unsigned long long)um,(unsigned long long)sm);
    /* A native device loss or OOM is not a rejected shader transform. */
    if(r==VK_SUCCESS||r==VK_ERROR_DEVICE_LOST||r==VK_ERROR_OUT_OF_HOST_MEMORY||r==VK_ERROR_OUT_OF_DEVICE_MEMORY)return r;
    return fallback(dev,ci,a,out);
}

#include "mc7_p40_texel_auto.h"
#include "mc7_witcher_fb.h"

static VKAPI_ATTR VkResult VKAPI_CALL mc7_create_framebuffer(
        VkDevice dev,const VkFramebufferCreateInfo *ci,const VkAllocationCallbacks *a,VkFramebuffer *out){
    PFN_vkCreateFramebuffer fn=(PFN_vkCreateFramebuffer)r56_cached_proc(dev,"vkCreateFramebuffer");
    if(!fn)return VK_ERROR_INITIALIZATION_FAILED;
    VkFramebufferCreateInfo plain;
    if(!mc7_witcher_plain_fb(ci,&plain))return fn(dev,ci,a,out);
    VkResult r=fn(dev,&plain,a,out);
    static atomic_uint mapped;
    unsigned n=atomic_fetch_add_explicit(&mapped,1,memory_order_relaxed);
    if(n<4||r!=VK_SUCCESS)
        LOGI("W2 Witcher 4.04b: empty framebuffer %ux%u layers=%u imageless -> ordinary result=%d",
             plain.width,plain.height,plain.layers,(int)r);
    return r;
}


/* P173 (118.40.232) & P186 (118.40.242): keep Mali AFBC on FC 27 2D optimal render targets by stripping Peanuts 0.2.3's Adreno Turnip
 * UBWC_RAWVIEW VK_IMAGE_COMPRESSION_DISABLED_EXT wrapper while preserving VkImageFormatListCreateInfo for Mali's own AFBC validator. */
static VKAPI_ATTR VkResult VKAPI_CALL p173_create_image(VkDevice dev, const VkImageCreateInfo *ci, const VkAllocationCallbacks *a, VkImage *out) {
    p178_start(dev);
    VkImageCreateInfo ci_afbc;
    VkImageFormatListCreateInfo fli_afbc;
    /* P195 (246): only keep AFBC on 2D render targets (<4096 wide, >=64 tall); never strip
     * VK_IMAGE_COMPRESSION_DISABLED_EXT on 16384xN crowd/skinning texel-buffer images. */
    if (ci && ci->extent.width < 4096u && ci->extent.height >= 64u &&
        (ci->usage & (VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT)) &&
        ci->tiling == VK_IMAGE_TILING_OPTIMAL && ci->pNext) {
        const VkBaseInStructure *b0 = (const VkBaseInStructure *)ci->pNext;
        if (b0->sType == VK_STRUCTURE_TYPE_IMAGE_FORMAT_LIST_CREATE_INFO && b0->pNext) {
            const VkBaseInStructure *b1 = b0->pNext;
            const VkImageCompressionControlEXT *icc = (const VkImageCompressionControlEXT *)b1;
            if (b1->sType == VK_STRUCTURE_TYPE_IMAGE_COMPRESSION_CONTROL_EXT &&
                icc->flags == VK_IMAGE_COMPRESSION_DISABLED_EXT && !icc->compressionControlPlaneCount) {
                const char *ar = getenv("MC7_AFBC_RAWVIEW");
                if ((ar && !strcmp(ar, "all")) || (!(ar && !strcmp(ar, "0")) && p1_title("/0100C49025D3E000"))) {
                    fli_afbc = *(const VkImageFormatListCreateInfo *)b0;
                    fli_afbc.pNext = b1->pNext;
                    ci_afbc = *ci;
                    ci_afbc.pNext = &fli_afbc;
                    ci = &ci_afbc;
                    static atomic_uint n186;
                    const unsigned c = atomic_fetch_add_explicit(&n186, 1, memory_order_relaxed) + 1u;
                    if (c <= 8u || !(c & (c - 1u)))
                        LOGI("P186 FC AFBC kept on %ux%u format %d (view formats %u; %u so far, MC7_AFBC_RAWVIEW=0 off)",
                             ci->extent.width, ci->extent.height, (int)ci->format, fli_afbc.viewFormatCount, c);
                }
            }
        }
    }
    const VkResult r = bc_create_image(dev, ci, a, out);
    const unsigned pic = atomic_load_explicit(&p172_pics, memory_order_relaxed);
    if (r == VK_SUCCESS && pic > 3000u && (ci->usage & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT) && (ci->format == VK_FORMAT_R8G8B8A8_UNORM || ci->format == VK_FORMAT_R8G8B8A8_SRGB)) {
        static atomic_uint n;
        if (atomic_fetch_add_explicit(&n, 1, memory_order_relaxed) < 40u) LOGI("P173 picture %u: 8-bit target %ux%u made", pic, ci->extent.width, ci->extent.height);
    }
    return r;
}
static PFN_vkVoidFunction intercept_device(const char *name, PFN_vkVoidFunction real)
{
    if (!real) return NULL;
    if (!strcmp(name, "vkGetDeviceProcAddr")) return (PFN_vkVoidFunction)bridge_gdpa;
    if(p37_enabled()&&!strcmp(name,"vkCreateShaderModule"))return (PFN_vkVoidFunction)p37_shader;
    if(p40_auto())return p40_route(name,real);
    if(p3_sample_mode()){
        if(!strcmp(name,"vkCreateGraphicsPipelines"))return (PFN_vkVoidFunction)p3_graphics;
        if(!strcmp(name,"vkCreatePipelineCache"))return (PFN_vkVoidFunction)p3_cache_create;
        if(!strcmp(name,"vkGetPipelineCacheData"))return (PFN_vkVoidFunction)p3_cache_data;
        if(!strcmp(name,"vkWaitForFences"))return (PFN_vkVoidFunction)p3_wait_fences;
        if(!strcmp(name,"vkDeviceWaitIdle"))return (PFN_vkVoidFunction)p3_wait_device;
    }
    /* No custom memory ownership or command rewriting in Samples/CTS. */
    if(!nx_compat_mode())return real;
    if(!strcmp(name,"vkGetDeviceQueue"))return (PFN_vkVoidFunction)p40_get_device_queue;
    if(!strcmp(name,"vkCreateSemaphore"))return (PFN_vkVoidFunction)p40_create_semaphore;
    if(!strcmp(name,"vkWaitForFences")&&p1_new_host(getenv("DM_BUILD_COMMIT")))return (PFN_vkVoidFunction)p23_wait_fences;
    if(!strcmp(name,"vkWaitSemaphores")&&p40_totk_upload_host(getenv("DM_BUILD_COMMIT")))return (PFN_vkVoidFunction)p40_wait_semaphores;
    if(!strcmp(name,"vkCreateGraphicsPipelines")&&p7_pipeline_feedback_requested())return (PFN_vkVoidFunction)p7_create_graphics;
    {
        if(p40_push_emu()){
            if(!strcmp(name,"vkCmdPushDescriptorSetKHR")||!strcmp(name,"vkCmdPushDescriptorSet")){
                atomic_store(&r48_other_descriptor_api,true);
                return (PFN_vkVoidFunction)p40_push_set;
            }
            if(!strcmp(name,"vkCmdPushDescriptorSetWithTemplateKHR")||!strcmp(name,"vkCmdPushDescriptorSetWithTemplate"))return NULL;
            if(!strcmp(name,"vkCreateDescriptorSetLayout"))return (PFN_vkVoidFunction)p40e_create_dsl;
            if(!strcmp(name,"vkDestroyDescriptorSetLayout"))return (PFN_vkVoidFunction)p40e_destroy_dsl;
            if(!strcmp(name,"vkCreatePipelineLayout"))return (PFN_vkVoidFunction)p40e_create_pl;
            if(!strcmp(name,"vkDestroyPipelineLayout"))return (PFN_vkVoidFunction)p40e_destroy_pl;
        }
        if(!p40_push_emu()&&!strcmp(name,"vkCreateDescriptorSetLayout"))return (PFN_vkVoidFunction)p60_create_dsl;   /* P60 */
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
    {
#define BC_ROUTE(n,f) if(!strcmp(name,#n))return (PFN_vkVoidFunction)f
#define BC_RECORD(n,f,p) if(!strcmp(name,#n)){atomic_store(&p,(PFN_##n)real);return (PFN_vkVoidFunction)f;}
        BC_ROUTE(vkCreateShaderModule,r63_create_shader);
        BC_ROUTE(vkCreateFramebuffer,mc7_create_framebuffer);
        BC_ROUTE(vkCreateRenderPass,mc7_nr_create_rp);
        BC_ROUTE(vkCreateRenderPass2,mc7_nr_create_rp2);
        BC_ROUTE(vkCreateRenderPass2KHR,mc7_nr_create_rp2);
        BC_ROUTE(vkDestroyRenderPass,mc7_nr_destroy_rp);
        BC_ROUTE(vkCreateDescriptorPool,r60_create_desc_pool);
        BC_ROUTE(vkAllocateDescriptorSets,p40_alloc_desc);
        BC_ROUTE(vkResetDescriptorPool,r60_reset_desc_pool);
        BC_ROUTE(vkDestroyDescriptorPool,r60_destroy_desc_pool);
        BC_ROUTE(vkDestroyDescriptorSetLayout,r60_destroy_desc_layout);
        BC_ROUTE(vkCreateImage,p173_create_image);
        BC_ROUTE(vkDestroyImage,bc_destroy_image);
        BC_ROUTE(vkGetImageMemoryRequirements,mc7_img_req);
        BC_ROUTE(vkCreateBufferView,mc7_bview_log);
        BC_ROUTE(vkBindBufferMemory,mc7_lg_bind1);
        BC_ROUTE(vkBindBufferMemory2,mc7_lg_bind2);
        BC_ROUTE(vkBindBufferMemory2KHR,mc7_lg_bind2);
        BC_ROUTE(vkDestroyBufferView,mc7_tw_destroy_view);
        BC_ROUTE(vkUpdateDescriptorSets,p48_update_sets);
        BC_ROUTE(vkDestroyImageView,p48_destroy_view);
        BC_ROUTE(vkGetImageMemoryRequirements2,mc7_img_req2);
        BC_ROUTE(vkGetImageMemoryRequirements2KHR,mc7_img_req2);
        BC_ROUTE(vkCreateImageView,bc_create_view);
        BC_ROUTE(vkAllocateCommandBuffers,bc_alloc_cmd);
        BC_ROUTE(vkFreeCommandBuffers,bc_free_cmd);
        BC_ROUTE(vkBeginCommandBuffer,p48_begin);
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
        if(real){   /* P52 (118.40.98): mc7_menu_fill.h */
            BC_RECORD(vkCmdSetViewport,p52_set_viewport,p52_native_vp)
            BC_RECORD(vkCmdSetScissor,p52_set_scissor,p52_native_sc)
        }
        if(real){   /* P41 (118.40.75): mc7_serial.h */
            BC_RECORD(vkCmdDispatch,mc7_sd_dispatch,mc7_sd_native_dispatch)
            BC_RECORD(vkCmdDispatchIndirect,mc7_sd_indirect,mc7_sd_native_indirect)
            BC_RECORD(vkCmdDispatchBase,mc7_sd_base,mc7_sd_native_base)
            if(!strcmp(name,"vkCmdDispatchBaseKHR")){atomic_store(&mc7_sd_native_base,(PFN_vkCmdDispatchBase)real);return (PFN_vkVoidFunction)mc7_sd_base;}
        }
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
static PFN_vkVoidFunction bridge_gdpa_inner(VkDevice dev, const char *name);
#include "mc7_p88_upload_route.h"
/* P42 (118.40.78): the ultrawide squeeze sits in front of whatever the
 * bridge returns for pipeline and swapchain creation; 118.40.79: also for
 * the pipeline binds and rendering scopes that pick the 2D twins (mc7_uw.h). */
static VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL bridge_gdpa(VkDevice dev, const char *name)
{
    return p125_route(name,p110_route(dev,name,p111_route(name,p77_route(dev,name,p76_route(dev,name,mc7_uw_route(name,bridge_gdpa_inner(dev,name)))))),p1_title("/0100C49025D3E000"));   /* P125 (118.40.200) */   /* P110 (118.40.192) sees every command first, P111 (118.40.193) what it records */
}
static PFN_vkVoidFunction bridge_gdpa_inner(VkDevice dev, const char *name)
{
    if (!name) return NULL;
    if (!strcmp(name, "vkGetDeviceProcAddr")) return (PFN_vkVoidFunction)bridge_gdpa;
    PFN_vkVoidFunction real = p126_route(name,vendor_device_proc(dev, name));
    if(nx_compat_mode()){
        if(real&&!strcmp(name,"vkCreateGraphicsPipelines")){
            atomic_store(&p40_io_pipes_next,(PFN_vkCreateGraphicsPipelines)intercept_device(name,real));
            PFN_vkVoidFunction pipes=(PFN_vkVoidFunction)p40_io_pipelines;
            if(p40_fbl_emu()){
                atomic_store(&p40_fbl_pipes_next,p40_io_pipelines);
                pipes=(PFN_vkVoidFunction)p40_fbl_pipelines;
            }
            return pipes;
        }
        if(real&&!strcmp(name,"vkDestroyShaderModule"))return (PFN_vkVoidFunction)p40_io_destroy_module;
    }else if(p40_fbl_emu()&&real&&!strcmp(name,"vkCreateGraphicsPipelines")){
        PFN_vkVoidFunction next=intercept_device(name,real);
        atomic_store(&p40_fbl_pipes_next,(PFN_vkCreateGraphicsPipelines)next);
        return (PFN_vkVoidFunction)p40_fbl_pipelines;
    }
    if(p40_fbl_emu()&&!strcmp(name,"vkCmdSetAttachmentFeedbackLoopEnableEXT"))
        return (PFN_vkVoidFunction)p40_fbl_enable;
    if (nx_compat_mode()&&(strstr(name, "MapMemory2") || strstr(name, "UnmapMemory2")))
        LOGI("R118 GDPA route %s native=%p", name, (void *)real);
    PFN_vkVoidFunction base = intercept_device(name, real);
    if(p40_fbl_emu()) base = p40_fbl_wrap(name, base);
    base=mc7_dt_wrap(name,p88_wrap(name,mc7_tm_wrap(name,mc7_tr_wrap(name,mc7_df_wrap(name,mc7_dd_wrap(name,base))))));
    base=mc7_p68_wrap(name,base);
    if(p1_title("/0100C49025D3E000"))return p101_wrap(name,p132_wrap(name,base));
    return p1_title("/010035F022078000")?p131_wrap(name,p132_wrap(name,base)):base;
}
/* P41 (118.40.74): MC7_SG32 (opt-in). The host's Hogwarts shader library is
 * built for 64-lane subgroups (right on 32 or 64); the Mali's fixed 16 makes
 * the host rewrite every subgroup shader as one-invocation subgroups, which
 * breaks warp-wide work (tile light lists, reductions, quad shuffles).
 * Reported here as a fixed 32 so the host runs the modules as built in the
 * chosen stages (others keep one lane), and its quad-shuffle rewrite
 * (DM_VK_QUAD_SHFL) is turned on for pixel shaders.
 *   MC7_SG32=1 fragment, 2 fragment+compute, 3 compute */
static int mc7_sg32_mode(void){
    static int m=-1;
    if(m<0){const char *e=getenv("MC7_SG32");m=e?atoi(e):0;if(m<0||m>3)m=0;
        if(m){setenv("DM_VK_QUAD_SHFL","1",0);
            LOGI("P41 subgroups reported as 32 lanes in %s (MC7_SG32=%d); DM_VK_QUAD_SHFL=%s",m==1?"fragment":m==2?"fragment+compute":"compute",m,getenv("DM_VK_QUAD_SHFL"));}}
    return m;
}
static void mc7_sg32_props(VkPhysicalDeviceProperties2 *out){
    int m=mc7_sg32_mode();if(!m||!out)return;
    VkShaderStageFlags keep=(m==1?VK_SHADER_STAGE_FRAGMENT_BIT:m==2?(VK_SHADER_STAGE_FRAGMENT_BIT|VK_SHADER_STAGE_COMPUTE_BIT):VK_SHADER_STAGE_COMPUTE_BIT);
    for(VkBaseOutStructure *p=(VkBaseOutStructure *)out->pNext;p;p=p->pNext){
        if(p->sType==VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_PROPERTIES){
            VkPhysicalDeviceVulkan11Properties *d=(VkPhysicalDeviceVulkan11Properties *)p;
            d->subgroupSize=32;d->subgroupSupportedStages&=keep;
        }else if(p->sType==VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_PROPERTIES){
            VkPhysicalDeviceSubgroupProperties *d=(VkPhysicalDeviceSubgroupProperties *)p;
            d->subgroupSize=32;d->supportedStages&=keep;
        }else if(p->sType==VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_PROPERTIES){
            VkPhysicalDeviceVulkan13Properties *d=(VkPhysicalDeviceVulkan13Properties *)p;
            d->minSubgroupSize=d->maxSubgroupSize=32;d->requiredSubgroupSizeStages=0;
        }else if(p->sType==VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_SIZE_CONTROL_PROPERTIES){
            VkPhysicalDeviceSubgroupSizeControlProperties *d=(VkPhysicalDeviceSubgroupSizeControlProperties *)p;
            d->minSubgroupSize=d->maxSubgroupSize=32;d->requiredSubgroupSizeStages=0;
        }
    }
}
static VKAPI_ATTR void VKAPI_CALL bridge_props2(VkPhysicalDevice pd, VkPhysicalDeviceProperties2 *out)
{
    PFN_vkGetPhysicalDeviceProperties2 fn = atomic_load(&native_props2);
    if (!fn) return;
    fn(pd, out);
    if(!nx_compat_mode())return;
    static atomic_uint p2_diag_count;
    unsigned p2_diag=atomic_fetch_add_explicit(&p2_diag_count,1,memory_order_relaxed)+1;
    if(p2_diag<=16||!(p2_diag&255u))LOGI("R118 diagnostic P%d/E%d X%d/R%d/N%u S%d/R%d/C%x A%d",atomic_load(&placed_stage),atomic_load(&placed_errno),atomic_load(&export_stage),atomic_load(&export_result),atomic_load(&export_count),atomic_load(&standalone_stage),atomic_load(&standalone_result),atomic_load(&standalone_caps),atomic_load(&ahb_stage));
    mc7_sg32_props(out);
    for (VkBaseOutStructure *p = (VkBaseOutStructure *)out->pNext; p; p = p->pNext) {
        if (p->sType == VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES) {
            VkPhysicalDeviceDriverProperties *d = (VkPhysicalDeviceDriverProperties *)p;
            char suffix[160];
            snprintf(suffix,sizeof(suffix)," [MC7 CV2P11 P%d/E%d X%d/R%d/N%u S%d/R%d/C%x A%d]",atomic_load(&placed_stage),atomic_load(&placed_errno),atomic_load(&export_stage),atomic_load(&export_result),atomic_load(&export_count),atomic_load(&standalone_stage),atomic_load(&standalone_result),atomic_load(&standalone_caps),atomic_load(&ahb_stage));
            size_t n = strnlen(d->driverInfo, sizeof(d->driverInfo));
            if (n + strlen(suffix) + 1 <= sizeof(d->driverInfo))
                memcpy(d->driverInfo + n, suffix, strlen(suffix) + 1);
        } else if (p->sType == VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_PROPERTIES) {
            VkPhysicalDeviceVulkan12Properties *d = (VkPhysicalDeviceVulkan12Properties *)p;
            char suffix[160];
            snprintf(suffix,sizeof(suffix)," [MC7 CV2P11 P%d/E%d X%d/R%d/N%u S%d/R%d/C%x A%d]",atomic_load(&placed_stage),atomic_load(&placed_errno),atomic_load(&export_stage),atomic_load(&export_result),atomic_load(&export_count),atomic_load(&standalone_stage),atomic_load(&standalone_result),atomic_load(&standalone_caps),atomic_load(&ahb_stage));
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
    if(!n){*count=0;return VK_SUCCESS;}
    VkExtensionProperties *props=calloc(n,sizeof(*props));
    if(!props)return VK_ERROR_OUT_OF_HOST_MEMORY;
    r=fn(pd,NULL,&n,props);
    if(r!=VK_SUCCESS){free(props);return r;}
    uint32_t total=0,capacity=out?*count:0;
    bool native_push=false,allow_push=r58_push_requested()||p40_push_emu();
    for(uint32_t i=0;i<n;i++){
        if(!strcmp(props[i].extensionName,VK_KHR_PUSH_DESCRIPTOR_EXTENSION_NAME)){native_push=true;if(!allow_push)continue;}
        if(out&&total<capacity)out[total]=props[i];
        total++;
    }
    if(p40_fbl_emu()){
        const char *add[2]={VK_EXT_ATTACHMENT_FEEDBACK_LOOP_LAYOUT_EXTENSION_NAME,VK_EXT_ATTACHMENT_FEEDBACK_LOOP_DYNAMIC_STATE_EXTENSION_NAME};
        for(unsigned k=0;k<2;k++){
            bool have=false;
            for(uint32_t i=0;i<n&&!have;i++)have=!strcmp(props[i].extensionName,add[k]);
            if(have)continue;
            if(out&&total<capacity){memset(&out[total],0,sizeof(out[total]));
                snprintf(out[total].extensionName,sizeof(out[total].extensionName),"%s",add[k]);out[total].specVersion=1;}
            total++;
        }
    }
    static atomic_uint r58_push_reports;
    static atomic_int r58_push_state=-1;
    /* The launcher readiness check enumerates first, without DM_TEMP, so
     * also report when the game's own enumeration changes the answer. */
    int state=(int)native_push*2+(int)(native_push&&allow_push);
    bool changed=atomic_exchange(&r58_push_state,state)!=state;
    if(atomic_fetch_add(&r58_push_reports,1)<4||changed)
        LOGI("R118 native push descriptor extension=%d exposed=%d (experimental)",native_push,native_push&&allow_push);
    free(props);
    *count=out&&capacity<total?capacity:total;
    return out&&capacity<total?VK_INCOMPLETE:VK_SUCCESS;
}
/* P32: observe native device creation without changing the caller's
 * feature chain, extensions or allocator. This also catches startup
 * after the launcher has populated the real game environment. */
static VKAPI_ATTR VkResult VKAPI_CALL p32_mali_create_device(VkPhysicalDevice pd,
    const VkDeviceCreateInfo *info,const VkAllocationCallbacks *alloc,VkDevice *out){
    PFN_vkCreateDevice fn=atomic_load(&native_create_device);
    if(!fn)return VK_ERROR_INITIALIZATION_FAILED;
    p30_mali_defaults();
    VkResult result=fn(pd,info,alloc,out);
    PFN_vkGetPhysicalDeviceProperties query=atomic_load(&p35_native_props);
    if(result==VK_SUCCESS)p39_native_audit(pd,query,atomic_load(&native_enum_ext));
    if(query&&result==VK_SUCCESS){
        VkPhysicalDeviceProperties props={0};
        query(pd,&props);
        LOGI("P35 native GPU=%.255s vendor=0x%x device=0x%x Vulkan=%u.%u.%u driver=0x%x enabled_extensions=%u",
            props.deviceName,props.vendorID,props.deviceID,VK_VERSION_MAJOR(props.apiVersion),
            VK_VERSION_MINOR(props.apiVersion),VK_VERSION_PATCH(props.apiVersion),props.driverVersion,info->enabledExtensionCount);
    }
    const char *build=getenv("DM_BUILD_COMMIT"),*temp=getenv("DM_TEMP");
#define P32_ENV(k) (getenv(k)?getenv(k):"unset")
    LOGI("P34 Mali native CreateDevice result=%d revision=%.64s game_env=%d staging=%s robust=%s readback=%s upload=%s arch=%s cached=%s async=%s floor=%s",
        result,build?build:"unavailable",temp&&temp[0]=='/',
        P32_ENV("DM_VK_MALI_STAGING"),P32_ENV("DM_VK_MALI_ROBUST_ACCESS"),
        P32_ENV("DM_VK_MALI_READBACK_OPT"),P32_ENV("DM_VK_MALI_UPLOAD_OPT"),
        P32_ENV("DM_VK_MALI_ARCH_OPT"),P32_ENV("DM_VK_MALI_HOST_CACHED"),
        P32_ENV("DM_VK_PSO_ASYNC"),P32_ENV("DM_VK_GPU_FLOOR"));
#undef P32_ENV
    return result;
}
/* Read-only startup inventory for the proposed Core v2 shell. Native
 * create info is forwarded unchanged. No emulated capabilities or env
 * defaults from 0.2.x. The host owns pooling, framegen and memory policy. */
static VKAPI_ATTR VkResult VKAPI_CALL core2_create_device(
    VkPhysicalDevice pd,const VkDeviceCreateInfo *ci,
    const VkAllocationCallbacks *a,VkDevice *out){
    PFN_vkCreateDevice create=atomic_load(&native_create_device);
    if(!create)return VK_ERROR_INITIALIZATION_FAILED;
    VkResult r=create(pd,ci,a,out);
    LOGI("CV2P11 native device create result=%d; caller owns configuration",r);
    static atomic_uint reports;
    if(r!=VK_SUCCESS||atomic_fetch_add(&reports,1)>=2)return r;
    p39_native_audit(pd,atomic_load(&p35_native_props),atomic_load(&native_enum_ext));
    p5_ext_audit(pd,ci);
    PFN_vkGetPhysicalDeviceProperties2 qp=atomic_load(&native_props2);
    PFN_vkGetPhysicalDeviceProperties basic=atomic_load(&p35_native_props);
    VkPhysicalDeviceProperties info={0};
    if(basic)basic(pd,&info);
    if(qp&&info.apiVersion>=VK_API_VERSION_1_1){
        VkPhysicalDeviceSubgroupProperties sub={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_PROPERTIES};
        VkPhysicalDeviceProperties2 p={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2,.pNext=&sub};
        qp(pd,&p);
        const VkSubgroupFeatureFlags required=VK_SUBGROUP_FEATURE_BASIC_BIT|VK_SUBGROUP_FEATURE_ARITHMETIC_BIT;
        const int reduce16=sub.subgroupSize==16&&(sub.supportedStages&VK_SHADER_STAGE_COMPUTE_BIT)&&
            (sub.supportedOperations&required)==required;
        LOGI("CV2P11 computeReduce16=%d ballot=%d shuffle=%d maxStorageRange=%u storageAlignment=%llu",
            reduce16,!!(sub.supportedOperations&VK_SUBGROUP_FEATURE_BALLOT_BIT),
            !!(sub.supportedOperations&VK_SUBGROUP_FEATURE_SHUFFLE_BIT),p.properties.limits.maxStorageBufferRange,
            (unsigned long long)p.properties.limits.minStorageBufferOffsetAlignment);
        LOGI("CV2P11 native vendor=%04x device=%04x subgroup=%u stages=0x%x ops=0x%x maxComputeShared=%u maxComputeInvocations=%u",
            p.properties.vendorID,p.properties.deviceID,sub.subgroupSize,sub.supportedStages,sub.supportedOperations,
            p.properties.limits.maxComputeSharedMemorySize,p.properties.limits.maxComputeWorkGroupInvocations);
    }
    PFN_vkGetPhysicalDeviceFeatures2 q=atomic_load(&native_features2);
    if(q){
        VkPhysicalDeviceFeatures2 f={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
        q(pd,&f);
        LOGI("CV2P11 native BC=%u ETC2=%u ASTC_LDR=%u vertexAtomics=%u fragmentAtomics=%u geometry=%u tessellation=%u",
            f.features.textureCompressionBC,f.features.textureCompressionETC2,f.features.textureCompressionASTC_LDR,
            f.features.vertexPipelineStoresAndAtomics,f.features.fragmentStoresAndAtomics,
            f.features.geometryShader,f.features.tessellationShader);
    }
    return r;
}
static VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL bridge_gipa(VkInstance inst, const char *name)
{
    PFN_vkGetInstanceProcAddr gipa = atomic_load(&native_gipa);
    if (!gipa || !name) return NULL;
    pthread_once(&android_once,init_android);
    if(core2_candidate){
        PFN_vkVoidFunction real=gipa(inst,name);
        if(!real)return NULL;
        if(!strcmp(name,"vkGetInstanceProcAddr"))return (PFN_vkVoidFunction)bridge_gipa;
        if(!strcmp(name,"vkCreateDevice")&&inst){
            atomic_store(&native_create_device,(PFN_vkCreateDevice)real);
            atomic_store(&p35_native_props,(PFN_vkGetPhysicalDeviceProperties)gipa(inst,"vkGetPhysicalDeviceProperties"));
            atomic_store(&native_enum_ext,(PFN_vkEnumerateDeviceExtensionProperties)gipa(inst,"vkEnumerateDeviceExtensionProperties"));
            PFN_vkVoidFunction props=gipa(inst,"vkGetPhysicalDeviceProperties2");
            PFN_vkVoidFunction features=gipa(inst,"vkGetPhysicalDeviceFeatures2");
            if(!props)props=gipa(inst,"vkGetPhysicalDeviceProperties2KHR");
            if(!features)features=gipa(inst,"vkGetPhysicalDeviceFeatures2KHR");
            atomic_store(&native_props2,(PFN_vkGetPhysicalDeviceProperties2)props);
            atomic_store(&native_features2,(PFN_vkGetPhysicalDeviceFeatures2)features);
            return (PFN_vkVoidFunction)core2_create_device;
        }
        return real;
    }
    /* The Mali fork owns the shadow buffers, GPU authority and BCN
     * conversion. Return raw native dispatch even for format queries,
     * create-device and get-device-proc-addr. No synthetic placed maps. */
    if(p30_mali_process){
        p30_mali_defaults();
        PFN_vkVoidFunction native=gipa(inst,name);
        if(!native)return NULL;
        if(!strcmp(name,"vkGetInstanceProcAddr"))return (PFN_vkVoidFunction)bridge_gipa;
        if(p37_enabled()){
            if(inst){
                PFN_vkGetDeviceProcAddr gdpa=(PFN_vkGetDeviceProcAddr)gipa(inst,"vkGetDeviceProcAddr");
                if(gdpa)atomic_store(&native_gdpa,gdpa);
            }
            if(!strcmp(name,"vkGetDeviceProcAddr"))return (PFN_vkVoidFunction)bridge_gdpa;
            if(!strcmp(name,"vkCreateShaderModule"))return (PFN_vkVoidFunction)p37_shader;
        }
        if(!p37_enabled()&&p41_fork_hooks()){
            if(inst){
                PFN_vkGetDeviceProcAddr gdpa=(PFN_vkGetDeviceProcAddr)gipa(inst,"vkGetDeviceProcAddr");
                if(gdpa)atomic_store(&native_gdpa,gdpa);
            }
            if(!strcmp(name,"vkGetDeviceProcAddr"))return (PFN_vkVoidFunction)p41_fork_gdpa;
        }
        if(!strcmp(name,"vkCreateDevice")){
            atomic_store(&native_create_device,(PFN_vkCreateDevice)native);
            if(inst){
                atomic_store(&p35_native_props,(PFN_vkGetPhysicalDeviceProperties)gipa(inst,"vkGetPhysicalDeviceProperties"));
                atomic_store(&native_enum_ext,(PFN_vkEnumerateDeviceExtensionProperties)gipa(inst,"vkEnumerateDeviceExtensionProperties"));
            }
            return (PFN_vkVoidFunction)p32_mali_create_device;
        }
        return native;
    }
    PFN_vkVoidFunction real = gipa(inst, name);
    if (inst) {
        PFN_vkGetDeviceProcAddr gdpa = (PFN_vkGetDeviceProcAddr)gipa(inst, "vkGetDeviceProcAddr");
        if (gdpa) atomic_store(&native_gdpa, gdpa);
    }
    if (!real) return NULL;
    if (!strcmp(name, "vkGetInstanceProcAddr")) return (PFN_vkVoidFunction)bridge_gipa;
    if (!strcmp(name, "vkGetDeviceProcAddr")) return (PFN_vkVoidFunction)bridge_gdpa;
    /* For every non-Native application, preserve native instance dispatch.
     * Explicitly requested diagnostic tracing is the only exception. */
    if(!nx_compat_mode()){
        if(p40_auto()&&!strcmp(name,"vkCreateDevice")){
            atomic_store(&native_create_device,(PFN_vkCreateDevice)real);
            return (PFN_vkVoidFunction)p40_create_dev;
        }
        return (p3_sample_mode()||p37_enabled()||p40_auto())?intercept_device(name,real):real;
    }
    {
        const char *t=getenv("DM_TEMP"),*b=getenv("DM_BUILD_COMMIT");
        if(t&&t[0]=='/'&&b&&*b){
            static atomic_bool gipa_title_done;
            if(!atomic_exchange_explicit(&gipa_title_done,true,memory_order_acq_rel)){
                mc7_peanut_gpt_apply_defaults(false);
                (void)mc7_cv6_performance(b);
                (void)mc7_alt021_start(b,r105_available_mib());
            }
        }
    }
    if(!strcmp(name,"vkGetPhysicalDeviceFormatProperties")){
        atomic_store(&bc_native_format,(PFN_vkGetPhysicalDeviceFormatProperties)real);
        return (PFN_vkVoidFunction)bc_format;
    }
    if(!strcmp(name,"vkGetPhysicalDeviceImageFormatProperties")){
        atomic_store(&bc_native_image_format,(PFN_vkGetPhysicalDeviceImageFormatProperties)real);
        return (PFN_vkVoidFunction)bc_image_format;
    }
    if(!strcmp(name,"vkGetPhysicalDeviceFormatProperties2")||!strcmp(name,"vkGetPhysicalDeviceFormatProperties2KHR")){
        atomic_store(&bc_native_format2,(PFN_vkGetPhysicalDeviceFormatProperties2)real);
        return (PFN_vkVoidFunction)cv12_format2;
    }
    if(!strcmp(name,"vkGetPhysicalDeviceImageFormatProperties2")||!strcmp(name,"vkGetPhysicalDeviceImageFormatProperties2KHR")){
        atomic_store(&bc_native_image_format2,(PFN_vkGetPhysicalDeviceImageFormatProperties2)real);
        return (PFN_vkVoidFunction)cv12_image_format2;
    }
    if (!strcmp(name,"vkEnumerateDeviceExtensionProperties")) {
        atomic_store(&native_enum_ext,(PFN_vkEnumerateDeviceExtensionProperties)real);
        return (PFN_vkVoidFunction)bridge_enum_ext;
    }
    if(!strcmp(name,"vkGetPhysicalDeviceFeatures2")||!strcmp(name,"vkGetPhysicalDeviceFeatures2KHR")){
        if(!real)return NULL;
        atomic_store(&p40_native_feat2,(PFN_vkGetPhysicalDeviceFeatures2)real);
        return (PFN_vkVoidFunction)p40_features2;
    }
    if (!strcmp(name, "vkGetPhysicalDeviceProperties2") || !strcmp(name, "vkGetPhysicalDeviceProperties2KHR")) {
        atomic_store(&native_props2, (PFN_vkGetPhysicalDeviceProperties2)real);
        return (PFN_vkVoidFunction)bridge_props2;
    }
    if (!strcmp(name, "vkCreateDevice")) {
        atomic_store(&native_create_device, (PFN_vkCreateDevice)real);
        if(inst)atomic_store(&p35_native_props,(PFN_vkGetPhysicalDeviceProperties)gipa(inst,"vkGetPhysicalDeviceProperties"));
        PFN_vkGetPhysicalDeviceFeatures2 f2=(PFN_vkGetPhysicalDeviceFeatures2)gipa(inst,"vkGetPhysicalDeviceFeatures2");
        if(!f2)f2=(PFN_vkGetPhysicalDeviceFeatures2)gipa(inst,"vkGetPhysicalDeviceFeatures2KHR");
        atomic_store(&native_features2,f2);
        PFN_vkGetPhysicalDeviceProperties2 p2=(PFN_vkGetPhysicalDeviceProperties2)gipa(inst,"vkGetPhysicalDeviceProperties2");
        if(!p2)p2=(PFN_vkGetPhysicalDeviceProperties2)gipa(inst,"vkGetPhysicalDeviceProperties2KHR");
        if(p2)atomic_store(&native_props2,p2);
        atomic_store(&r31_queue_props,(PFN_vkGetPhysicalDeviceQueueFamilyProperties)gipa(inst,"vkGetPhysicalDeviceQueueFamilyProperties"));
        PFN_vkGetPhysicalDeviceMemoryProperties props =
            (PFN_vkGetPhysicalDeviceMemoryProperties)gipa(inst, "vkGetPhysicalDeviceMemoryProperties");
        if (props) atomic_store(&native_memory_props, props);
        atomic_store(&native_enum_ext,(PFN_vkEnumerateDeviceExtensionProperties)gipa(inst,"vkEnumerateDeviceExtensionProperties"));
        atomic_store(&native_extbuf,(PFN_vkGetPhysicalDeviceExternalBufferProperties)gipa(inst,"vkGetPhysicalDeviceExternalBufferProperties"));
        return (PFN_vkVoidFunction)bridge_create_device;
    }
    return p88_wrap(name,mc7_tm_wrap(name,mc7_tr_wrap(name,mc7_df_wrap(name,mc7_dd_wrap(name,intercept_device(name, real))))));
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
static pthread_mutex_t perf_mu=PTHREAD_MUTEX_INITIALIZER;
static bool perf_applied;
static atomic_bool p30_defaults_done;
/* Startup snapshot; the host's own memory gates continue to operate.
 * No sysfs writes, privileged power settings or HyperOS-specific services. */
static unsigned r105_available_mib(void)
{
    FILE *fp=fopen("/proc/meminfo","r");
    if(!fp)return 0;
    char line[160];unsigned long kb=0;
    while(fgets(line,sizeof(line),fp)){
        if(sscanf(line,"MemAvailable: %lu kB",&kb)==1)break;
    }
    fclose(fp);
    return (unsigned)(kb/1024ul);
}
/* HyperOS-inspired startup resource classification. Read only; no
 * vendor HAL requests, system properties, sysfs writes or privilege changes.
 * PSI may be denied; the original MemAvailable policy remains usable. */
static double r106_psi_avg10(const char *path,const char *kind){
    FILE *fp=fopen(path,"r");if(!fp)return -1.0;
    char line[192],label[16];double avg=-1.0,v;
    while(fgets(line,sizeof(line),fp)){
        if(sscanf(line,"%15s avg10=%lf",label,&v)==2&&!strcmp(label,kind)&&v>=0.0&&v<=100.0){avg=v;break;}
    }
    fclose(fp);return avg;
}
/* Apply only documented controls for the reviewed fork. Preserve the
 * launcher's Basic/FlowState/M6G selection; do not force two memory
 * backends active simultaneously. The real driver reports its features. */
static void p30_mali_defaults(void){
    if(atomic_load_explicit(&p30_defaults_done,memory_order_acquire))return;
    pthread_mutex_lock(&perf_mu);
    if(atomic_load_explicit(&p30_defaults_done,memory_order_relaxed))goto done;
    const char *build=getenv("DM_BUILD_COMMIT");
    /* P31: the fork's native readiness reports staging only from the
     * explicit environment, not from the runtime auto-selection.
     * Readiness may run before DM_BUILD_COMMIT exists. Known Mali fork
     * packages on the installed vendor path default to their own
     * shadow/staging backend; do not fake Vulkan placed-map support.
     * Respect explicit overrides for diagnostic comparisons. */
    if(!build||!*build||p30_mali_reviewed(build)||p30_mc7_process){
        mc7_peanut_gpt_apply_defaults(true);
        setenv("DM_VK_MALI_STAGING","1",0);
        setenv("DM_VK_PLACED_PROBE","0",0);
        setenv("DM_VK_FD_ALIAS","0",0);
        /* Same documented defaults for the known fork package before
         * revision is available. Existing Basic/FlowState selections
         * and extra environment overrides win. */
        setenv("DM_VK_MALI_ROBUST_ACCESS","1",0);
        setenv("DM_VK_MALI_READBACK_OPT","1",0);
        setenv("DM_VK_MALI_UPLOAD_OPT","1",0);
        setenv("DM_VK_MALI_ARCH_OPT","1",0);
        setenv("DM_VK_MALI_HOST_CACHED","1",0);
        setenv("DM_VK_PSO_ASYNC","0",0);
        setenv("DM_VK_PACE_LOG","5000",0);
    }
    if(!build||!*build)goto done;
    if(p30_mali_reviewed(build)||p30_mc7_process){
        const char *temp=getenv("DM_TEMP");
        /* Readiness is not gameplay. Defer the policy until the actual
         * title environment is present, even if revision appeared earlier. */
        if(!temp||temp[0]!='/')goto done;
        const char *power=getenv("MC7_POWER_PROFILE"),*fl_ovr=getenv("MC7_GPU_FLOOR"),*sp_ovr=getenv("MC7_ADPF_SPAN"),*fp_ovr=getenv("MC7_FLOOR_PERIOD");
        bool cool=power&&(!strcmp(power,"cool")||!strcmp(power,"battery"));
        bool max_floor=!cool&&((power&&!strcmp(power,"performance"))||(fl_ovr&&!strcmp(fl_ovr,"1")));
        if(cool){
            setenv("DM_VK_GPU_FLOOR","0",1);
            setenv("DM_VK_GPU_FLOOR_ADPF","0",1);
            setenv("DM_VK_ADPF_SPAN","0",1);
        }else{
            setenv("DM_VK_GPU_FLOOR",max_floor?"1":"0",0);
            setenv("DM_VK_GPU_FLOOR_ADPF",max_floor?"1":"0",0);
            setenv("DM_VK_ADPF_SPAN",(sp_ovr&&*sp_ovr)?sp_ovr:"100",0);
            setenv("DM_VK_GPU_FLOOR_PERIOD",(fp_ovr&&*fp_ovr)?fp_ovr:(max_floor?"0":"26"),0);
            setenv("DM_VK_REPLAY_NICE","-8",0);
        }
        setenv("DM_VK_ENC_SPIN","8",0);
        /* P33: exact reviewed fork, tested title IDs, M6G staging only.
         * Do not enable bridge BC/ETC, alter sync, or force native capabilities.
         * Keep Basic/FlowState and other games untouched. */
        const char *arch=getenv("DM_VK_MALI_ARCH_OPT");
        const char *staging=getenv("DM_VK_MALI_STAGING");
        const char *tune=getenv("MC7_M6G_P90");
        bool fc=p1_title("/0100C49025D3E000"),totk=p1_title("/0100F2C0115B6000");
        if(fc||totk){
            const char *aff=getenv("MC7_THREAD_POLICY");
            atomic_store_explicit(&p40_fc_replay_affinity,fc,memory_order_relaxed);
            atomic_store_explicit(&p22_thread_affinity,!aff||strcmp(aff,"0"),memory_order_relaxed);
            atomic_store_explicit(&p22_thread_audit,true,memory_order_release);
        }
        if((fc||totk)&&arch&&!strcmp(arch,"1")&&staging&&!strcmp(staging,"1")&&(!tune||strcmp(tune,"0"))){
            unsigned avail=r105_available_mib();
            double mem=r106_psi_avg10("/proc/pressure/memory","some");
            double cpu=r106_psi_avg10("/proc/pressure/cpu","some");
            struct mc7_p33_budget budget=mc7_p33_budget(avail,mem,cpu);
            bool balanced=!power||strcmp(power,"performance");
            /* Pass-boundary chunks only; do not split active render passes.
             * FC27 on MaliPeanutGPT benefits from 300-draw boundary chunks and
             * 16 KiB encoder batches (150/8192 caused 80 part submits and 6-8 ms
             * encoder core waits in v5 logs). */
            setenv("DM_VK_CHUNK",fc?"300":"150",0);
            setenv("DM_VK_CHUNK_PASS","0",1);
            setenv("DM_THERMAL_CAP","1",0);
            setenv("DM_VK_ADPF","1",0);
            setenv("DM_VK_ADPF_GPU","1",0);
            /* P34: exact reviewed M6G host; earlier producer handoff and
             * fewer consumer fences. API 36 ADPF falls back to plain session.
             * MC7_FC60=0 restores P33 defaults. */
            const char *fc60_opt=getenv("MC7_FC60");
            bool fc60=fc&&(!fc60_opt||strcmp(fc60_opt,"0"));
            setenv("DM_VK_ADPF_PIPELINE",(totk||fc60)?"1":"0",0);
            setenv("DM_VK_ENC_BATCH",totk?"8192":"16384",0);
            setenv("DM_VK_ENC_TAIL",totk?"8192":fc60?"32768":"16384",0);
            /* Keep DM_VK_TEX_MEMO=1 by default: disabling it cost 10-14 ms/frame
             * CPU in sets (31-44 FPS) without affecting crowd correctness.
             * Opt-in MC7_FC_CROWD_MEMO_OFF=1 disables memo for A/B. */
            const char *crowd_off=getenv("MC7_FC_CROWD_MEMO_OFF");
            if(fc)setenv("DM_VK_TEX_MEMO",(crowd_off&&!strcmp(crowd_off,"1"))?"0":"1",0);
            /* P36: native r49p1 converts a mismatched integer texel
             * buffer numerically. Use the reviewed host's binding-aware
             * shader retyping (not a global VkFormat substitution).
             * Host defaults already enable these; preserve explicit A/B
             * overrides. Optional bounded diagnostics only. */
            if(fc){
                setenv("DM_VK_TEX_RETYPE","1",0);
                setenv("DM_VK_IMG_RETYPE","1",0);
                const char *diag=getenv("MC7_FC_TEXEL_DIAG");
                if(diag&&!strcmp(diag,"1"))setenv("DM_VK_TBUF_LOG","64",0);
                LOGI("P36 FC texel compatibility: graphics_retype=%s compute_retype=%s texel_log=%s; native mismatched-type behavior unchanged",
                    getenv("DM_VK_TEX_RETYPE"),getenv("DM_VK_IMG_RETYPE"),
                    getenv("DM_VK_TBUF_LOG")?getenv("DM_VK_TBUF_LOG"):"off");
            }
            if(fc)LOGI("P34 FC60 enabled=%d batch=%s tail=%s graphics_adpf=%s crowd_tex_memo=%s",
                fc60,getenv("DM_VK_ENC_BATCH"),getenv("DM_VK_ENC_TAIL"),getenv("DM_VK_ADPF_PIPELINE"),
                getenv("DM_VK_TEX_MEMO")?getenv("DM_VK_TEX_MEMO"):"host");
            if(balanced)setenv("DM_VK_ENC_SPIN","25",0);
            setenv("DM_VK_PSO_SLOTS",budget.compile_slots,0);
            setenv("DM_VK_PREWARM",budget.compile_slots,0);
            setenv("DM_VK_PSO_PREP_THREADS",budget.compile_slots,0);
            setenv("DM_VK_PREWARM_OVERLAP","0",0);
            setenv("DM_VK_PREWARM_HEAVY_MS","500",0);
            setenv("DM_VK_UPLOAD_MT",budget.upload_workers,0);
            setenv("DM_VK_UPLOAD_MT_MIN",budget.upload_min,0);
            setenv("DM_VK_UPLOAD_BATCH_MB",budget.upload_batch,0);
            setenv("DM_VK_UPLOAD_INFLIGHT_MB",budget.upload_inflight,0);
            setenv("DM_VK_IMG_PSI","1",0);
            setenv("DM_VK_PRUNE_MS","2",0);
            setenv("DM_VK_IMG_DIAG","10",0);
            setenv("DM_VK_PCACHE_SAVE_S","60",0);
            setenv("DM_VK_PCACHE_SAVE_SLOW_S","5",0);
            /* FC's missing draws with async=2 are a correctness risk.
             * Explicit MC7_P2_FC_SYNC=0 restores the chosen async mode. */
            const char *sync=getenv("MC7_P2_FC_SYNC");
            if(fc&&(!sync||strcmp(sync,"0")))setenv("DM_VK_PSO_ASYNC","0",1);
            /* Native shader cache is tied to custom driver tag. Keep the
             * exact P32 cache name on the same vendor/host; existing
             * host UUID + shader stamp checks remain authoritative. */
            if(!getenv("DM_VK_PCACHE")&&!getenv("DM_VK_PREWARM_FILE")){
                char cache[1024];
                int n=snprintf(cache,sizeof(cache),"%s/vk_pipelines-MC7_Mali_Vendor_HAL_Bridge_R118_P32_M6G_RUNTIME_ID9-fp0.bin",temp);
                if(n>0&&(size_t)n<sizeof(cache))setenv("DM_VK_PCACHE",cache,0);
            }
            LOGI("P34 M6G p90 policy game=%s avail=%u MiB mem_psi=%.2f cpu_psi=%.2f ample=%d constrained=%d slots=%s prewarm=%s upload_mt=%s batch=%s inflight=%s spin=%s async=%s thermal=%s cache=%s",
                fc?"FC":"TOTK",avail,mem,cpu,budget.ample,budget.constrained,
                getenv("DM_VK_PSO_SLOTS"),getenv("DM_VK_PREWARM"),getenv("DM_VK_UPLOAD_MT"),
                getenv("DM_VK_UPLOAD_BATCH_MB"),getenv("DM_VK_UPLOAD_INFLIGHT_MB"),
                getenv("DM_VK_ENC_SPIN")?getenv("DM_VK_ENC_SPIN"):"host",getenv("DM_VK_PSO_ASYNC"),
                getenv("DM_THERMAL_CAP"),getenv("DM_VK_PCACHE")?getenv("DM_VK_PCACHE"):"host");
        }
        LOGI("P34 Mali fork revision=%.64s native dispatch; staging=%s readback=%s upload=%s arch=%s cached=%s floor=%s; no bridge BC/ETC or placed-map emulation",build,
            getenv("DM_VK_MALI_STAGING")?getenv("DM_VK_MALI_STAGING"):"auto",
            getenv("DM_VK_MALI_READBACK_OPT"),getenv("DM_VK_MALI_UPLOAD_OPT"),
            getenv("DM_VK_MALI_ARCH_OPT"),getenv("DM_VK_MALI_HOST_CACHED"),
            getenv("DM_VK_GPU_FLOOR")?getenv("DM_VK_GPU_FLOOR"):"host");
    }else LOGI("P30 Mali fork unreviewed revision=%.64s native dispatch; no forced defaults",build);
    atomic_store_explicit(&p30_defaults_done,true,memory_order_release);
done:
    pthread_mutex_unlock(&perf_mu);
}
static void mc7_fc_cache_limit(void){
    /* 118.40.94: FC 27's crowd reads textures only through the pool tables, and on this
     * device the host's pool-read feedback reports nothing, so those textures counted as
     * unused and were evicted after 9 frames (110 prunes in a match); the crowd then read a
     * dead or zero slot. A fixed image cache limit keeps them; MC7_IMG_LIMIT_MB=<MiB> sets it,
     * 0 leaves the host's own limit. */
    if(p1_title("/0100C49025D3E000")&&!getenv("DM_VK_IMG_LIMIT_MB")){
        const char *il=getenv("MC7_IMG_LIMIT_MB");
        /* 118.40.133: 1600 MiB as in build 114 and b5 on every device (b23 had 1536 under 9 GiB, the Builder's baa800a 1024): the limit is
         * what keeps the crowd's pool textures (and the 16384-wide row images P47 follows) from being evicted as "unused"; the images of a match are
         * 0.2-0.5 GiB, so a cap this high costs no memory until a long session fills it. */
        if(!il||!*il)il="1600";
        if(strcmp(il,"0"))setenv("DM_VK_IMG_LIMIT_MB",il,1);
        LOGI("P49 FC 27 image cache limit: %s MiB (MC7_IMG_LIMIT_MB; 0 = the host's limit)",strcmp(il,"0")?il:"host");
    }
}
/* P104 (118.40.183): a new image costs a stutter. Its guest storage is uncached here (P58), and
 * before the image is made the host reads all of it, eight bytes at a time and up to twice,
 * to learn whether it is empty: 667 ms for one 1080p target, 11.7 s of new images in the 180
 * host log, 4.6 s of them in the match. The host can keep an image for two frames after the
 * game gives its texture up, and hand it to the next texture of that storage and shape,
 * without the read. For images made but not drawn yet it does so by default only in games
 * whose profile has epoch 2, and FC 27's has none. DM_VK_TEX_LINGER_FRESH=0 or MC7_FC_KEEP=0:
 * as the profile has it. The sweep of superseded images stays off:
 * it makes images anew. (204 turned it on, DM_VK_IMG_DEAD=1: it let go up to 240 MiB again and again, 62 times in one run, images the GPU had drawn and that come
 * back empty.) */
static void mc7_fc_image_keep(const char *build){
    const char *e=getenv("MC7_FC_KEEP");
    if(!p1_host_0221(build)||!p1_title("/0100C49025D3E000"))return;
    if(!e||strcmp(e,"0"))setenv("DM_VK_TEX_LINGER_FRESH","1",0);
    LOGI("P104 FC images kept for the next texture of the same place and shape: %s (MC7_FC_KEEP=0 off)",
        getenv("DM_VK_TEX_LINGER_FRESH")?getenv("DM_VK_TEX_LINGER_FRESH"):"host");
}
/* P38: stock NXNative 0.1.11 has these same live encoder and
 * graphics ADPF options. Do not inject Mali-fork-only staging switches.
 * Unknown versions may consume the stable optional host defaults but
 * never enter the native compatibility hooks solely on that basis. */
static void p38_fc_defaults(const char *build,bool reviewed){
    const char *off=getenv("MC7_FC_FRAME");
    if(!p1_title("/0100C49025D3E000")||(off&&!strcmp(off,"0")))return;
    const bool exact=(reviewed||p1_host_portable(build))&&p1_is_0111(build);
    if(p1_host_portable(build))mc7_fc_cache_limit();
    mc7_fc_image_keep(build);
    setenv("DM_VK_ADPF","1",0);
    setenv("DM_VK_ADPF_PIPELINE","1",0);
    setenv("DM_VK_ADPF_GPU","1",0);
    setenv("DM_VK_ENC_BATCH","8192",0);
    setenv("DM_VK_ENC_TAIL","32768",0);
    setenv("DM_VK_TEX_RETYPE","1",0);
    setenv("DM_VK_IMG_RETYPE","1",0);
    setenv("DM_VK_PACE_LOG","5000",0);
    setenv("DM_THERMAL_CAP","1",0);
    if(exact){
        unsigned avail=r105_available_mib();
        int sdk=android_get_device_api_level();
        struct mc7_p38_budget b=mc7_b2_fc_budget(avail,sdk>=37,p1_host_portable(build));
        atomic_store_explicit(&p38_fc_pressure,true,memory_order_relaxed);
        /* The FC trace moved a saturated replay thread onto the slower
         * cluster. Keep it mobile across the allowed high-capacity cores. */
        atomic_store_explicit(&p40_fc_replay_affinity,true,memory_order_relaxed);
        setenv("DM_VK_IMG_RESERVE_MB",b.reserve,0);
        setenv("DM_VK_UPLOAD_BATCH_MB",b.batch,0);
        setenv("DM_VK_UPLOAD_INFLIGHT_MB",b.inflight,0);
        setenv("DM_VK_PREWARM_MAX",b.prewarm,0);
        setenv("DM_VK_PREWARM","2",0);
        setenv("DM_VK_PSO_SLOTS","2",0);
        setenv("DM_VK_PREWARM_OVERLAP","0",0);
        if(p1_host_portable(build)){
            /* Feed the encoder earlier (4K/16K on 0.2.2+) and avoid splitting
             * 500-1100 draw cutscenes into mid-frame part_submits that block on V.qmu. */
            const bool h022=p1_host_022(build);
            const char *chk=getenv("MC7_FC_CHUNK");
            setenv("DM_VK_ENC_BATCH",h022?"4096":"8192",1);
            setenv("DM_VK_ENC_TAIL",h022?"16384":"32768",1);
            if(h022)setenv("DM_VK_CHUNK",(chk&&*chk)?chk:"2048",(chk&&*chk)?1:0);
            LOGI("CV2P15 FC encoder=%s/%s chunk=%s prune_ms=%s table_premake=%s pool_feedback=%s",
                getenv("DM_VK_ENC_BATCH"),getenv("DM_VK_ENC_TAIL"),
                getenv("DM_VK_CHUNK")?getenv("DM_VK_CHUNK"):"host",
                getenv("DM_VK_PRUNE_MS")?getenv("DM_VK_PRUNE_MS"):"host",
                getenv("DM_VK_TABLE_PREMAKE")?getenv("DM_VK_TABLE_PREMAKE"):"host",
                getenv("DM_VK_POOL_FB")?getenv("DM_VK_POOL_FB"):"host");
        }
        /* 118.40.23: the crowd test (DM_VK_BAR_KEEP=0, one GPU-timed frame
         * in 600) did not restore the stands; both cost frame time, so the
         * host defaults are back (BAR_KEEP=1 from the reviewed-host block).
         * MC7_FC_CROWD_TEST=1 repeats the test. */
        const char *crowd_test=getenv("MC7_FC_CROWD_TEST");
        if(crowd_test&&!strcmp(crowd_test,"1")){
            setenv("DM_VK_BAR_KEEP","0",0);
            setenv("DM_VK_GPUPROF","600",0);
        }
        LOGI("P40 FC crowd test=%d bar_keep=%s pass_profile=%s",
            crowd_test&&!strcmp(crowd_test,"1"),
            getenv("DM_VK_BAR_KEEP")?getenv("DM_VK_BAR_KEEP"):"host",
            getenv("DM_VK_GPUPROF")?getenv("DM_VK_GPUPROF"):"off");
        /* Keep sampled-view memo enabled for 60 FPS (disabling it added
         * 7.8-10.6 ms/frame in texture prepare without fixing the crowd);
         * MC7_FC_CROWD_MEMO_OFF=1 opts in to TEX_MEMO=0. */
        const char *crowd=getenv("MC7_FC_CROWD_MEMO_OFF");
        setenv("DM_VK_TEX_MEMO",(crowd&&!strcmp(crowd,"1"))?"0":"1",0);
        LOGI("P38 FC memory menu profile SDK=%d avail=%u reserve=%s batch=%s inflight=%s prewarm=%s texture_memo=%s",
            sdk,avail,getenv("DM_VK_IMG_RESERVE_MB"),getenv("DM_VK_UPLOAD_BATCH_MB"),
            getenv("DM_VK_UPLOAD_INFLIGHT_MB"),getenv("DM_VK_PREWARM_MAX"),getenv("DM_VK_TEX_MEMO"));
    }
    LOGI("P38 FC frame profile revision=%.64s mode=%s batch=%s tail=%s graphics_adpf=%s tex_retype=%s img_retype=%s; guest cadence and thermal policy retained",
        build,exact?"reviewed-0.1.11":"portable-host-defaults",getenv("DM_VK_ENC_BATCH"),getenv("DM_VK_ENC_TAIL"),
        getenv("DM_VK_ADPF_PIPELINE"),getenv("DM_VK_TEX_RETYPE"),getenv("DM_VK_IMG_RETYPE"));
}

/* Do not depend on successful optional robustness enablement just to
 * activate the reviewed FC host defaults. Never enable other bridge
 * features on this path. Retry later when the real game env exists. */
static void p39_fc_defaults_fallback(void){
    static bool applied;
    pthread_mutex_lock(&perf_mu);
    const char *build=getenv("DM_BUILD_COMMIT");
    if(!perf_applied&&!applied&&build&&*build&&p1_title("/0100C49025D3E000")){
        mc7_peanut_gpt_apply_defaults(false);
        p38_fc_defaults(build,p1_reviewed_host(build));
        applied=true;
        LOGI("P39 FC profile fallback: native device succeeded without optional robustness chain");
        mc7_env_snapshot_log();
    }
    pthread_mutex_unlock(&perf_mu);
}
/* P58 (118.40.109): the guest's pools are placed in memory type 0
 * (0x7: device-local, host-visible, coherent, not cached), the only
 * coherent host-visible type this Mali has, so the host's texture
 * uploads read guest storage uncached: FC 27's 108 log has 167 first
 * uploads, 30.2 MB in 585 ms (about 52 MB/s) in one frame, and the
 * loading frames of all three titles spend seconds on the replay thread.
 * Uncached reads are bound by the loads one core keeps in flight, so
 * more deswizzle helpers read more at once: five helpers (the host
 * allows six) and the parallel path from 128 KiB. Batch and in-flight
 * staging sizes, which hold memory, are unchanged. FC 27, Sparking!
 * ZERO and Hogwarts Legacy on 0.1.11; MC7_UPLOAD_WIDE=0 off, explicit
 * MC7_UPLOAD_MT / MC7_UPLOAD_MT_MIN values win. 118.40.110: also on the
 * compatibility fallback, where Sparking! ZERO and Hogwarts Legacy end
 * (109 had it on for FC 27 only). */
static void p58_wide_upload(const char *build){
    {
        const char *wide=getenv("MC7_UPLOAD_WIDE");
        bool p58=nx_compat_mode()&&p1_is_0111(build)&&(!wide||strcmp(wide,"0"))&&
            (p1_title("/0100C49025D3E000")||p1_title("/010035F022078000")||p1_title("/0100F7E00C70E000"));
        if(p58){
            const char *mt=getenv("MC7_UPLOAD_MT"),*mn=getenv("MC7_UPLOAD_MT_MIN");
            const bool fc114=mc7_b5_fc_upload(build);
            const bool stock=fc114||p1_host_022(build);
            setenv("DM_VK_UPLOAD_MT",mt&&*mt?mt:(stock?"3":"5"),1);
            setenv("DM_VK_UPLOAD_MT_MIN",mn&&*mn?mn:(stock?"262144":"131072"),1);
            if(fc114)LOGI("MC7 b5 FC: exact 114 P47 source, stock upload worker threshold; compare loading, team selection and replays");
        }
        LOGI("P58 wider texture upload for uncached guest memory: %s (helpers %s, from %s bytes; MC7_UPLOAD_WIDE=0 off)",
            p58?"on":"off",getenv("DM_VK_UPLOAD_MT")?getenv("DM_VK_UPLOAD_MT"):"host",
            getenv("DM_VK_UPLOAD_MT_MIN")?getenv("DM_VK_UPLOAD_MT_MIN"):"host");
    }
}
/* P59 (118.40.111): GPU time by pass. Hogwarts Legacy is GPU-bound (busy
 * 20-21 ms p50, 37 ms p90 in 109), Sparking! ZERO's battles 18-20 ms and
 * FC 27's heavy scenes 18-23 ms. The host's step profiler (DM_VK_GPUPROF=n:
 * one frame in n gets a timestamp after each full barrier) lists the costliest
 * passes with their attachments and shaders, and the dispatches by compute
 * shader, the bridge's BC decoder and P42 copies among them. One frame in 900
 * (15-25 s); that frame waits for its timestamps. Three titles on 0.1.11;
 * MC7_GPU_PROF=0 off, MC7_GPU_PROF=<n> another interval.
 * 118.40.118: off unless asked (MC7_GPU_PROF=<n>): the profiled frame is a
 * hitch every 15 s, and the profile has been read (112). */
/* P78 (118.40.129): the host's big temporary blocks (the crowd's 8.9 MB texture copy, 20 times a second) wait in a pool instead of being mapped and unmapped
 * each time (50,000 page faults a second on the replay thread in the 118.40.126 log); mc7_host_pool.h. FC 27 on the host revisions known to the FC policies
 * only; MC7_HOST_POOL=0 leaves the allocator alone. */
static void p78_host_pool(const char *build){
    static atomic_int once;
    const char *e=getenv("MC7_HOST_POOL");
    if(!nx_compat_mode()||!(p1_title("/0100C49025D3E000")||mc7_every_game(build))||atomic_exchange(&once,1))return;   /* 211: any game (P146) */
    if((e&&!strcmp(e,"0"))||!(p1_host_recognized(build)||mc7_every_game(build))){LOGI("P78 host pool: left alone (%s)",e&&!strcmp(e,"0")?"MC7_HOST_POOL=0":"host revision not known to the FC policies");return;}
    int rc=mc7_hp_install("libnxhost");
    static const char *const why[]={"patched","no library named libnxhost* is loaded","the library does not import both malloc and free","a page of its GOT would not become writable","malloc is not libc's","already patched"};
    LOGI("P78 host pool: %s (libnxhost* found %u, malloc words %u, free words %u); blocks of %u to %u MiB the host frees wait in %u slots, %u MiB at most",why[rc<6?rc:4],
        mc7_hp_nlibs,mc7_hp_nm,mc7_hp_nf,(unsigned)(MC7_HP_MIN>>20),(unsigned)(MC7_HP_MAX>>20),MC7_HP_SLOTS,(unsigned)(MC7_HP_CAP>>20));
}
/* P108 (118.40.191): the host's look for data in every new texture's storage, 8 uncached bytes at a time, held Sparking! ZERO's replay thread for 16.3 s of the 190 log
 * and FC 27's for 2.6 s; mc7_p108_host_scan.h puts a faster one with the same answer in its place. Both titles, reviewed hosts; MC7_HOST_SCAN=0 leaves the host alone. */
static void p108_line(const char *s){LOGI("%s",s);}
static void p199_tick5_cb(void){p199_tick(p108_line);}
/* On the thread of mc7_p114_free_cores.h, every 30 s. */
static void p194_window(void){
    char s[640];
    if(mc7_hx_format(s,sizeof s)>0)LOGI("%s",s);
    if(mc7_hs_format(s,sizeof s)>0)LOGI("%s",s);
    if(!mc7_db114()&&!p1_title("/0100C49025D3E000"))return;
    const unsigned avail=r105_available_mib();
    p83_pressure_observe(avail);
    mc7_hp_trim(false);
    struct rusage ru={0};getrusage(RUSAGE_SELF,&ru);
    LOGI("P181 %s available=%u MiB, idle staging=%zu/%zu KiB, hits=%llu/%llu, trims=%llu, major faults=%ld, peak RSS=%ld KiB; P180 merged=%llu saved=%llu KiB",
         mc7_db114()?"DB":"FC",avail,atomic_load(&mc7_hp_bytes)>>10,atomic_load(&mc7_hp_limit)>>10,
         atomic_load(&mc7_hp_n_hit),atomic_load(&mc7_hp_n_big),atomic_load(&mc7_hp_n_trim),ru.ru_majflt,ru.ru_maxrss,
         atomic_load(&mc7_tm_joined),atomic_load(&mc7_tm_saved_bytes)>>10);
}
/* P118 (118.40.196): see mc7_p118_host_paths.h. The question and the walk are Sparking! ZERO's: FC 27's records are in memory the CPU caches, and it has few stores. */
static void p118_host_paths(void){
    static const struct{const char *env;unsigned bit;bool db;}k[]={{"MC7_HOST_READ",MC7_HX_WANT_READ,false},{"MC7_HOST_PENDING",MC7_HX_WANT_PENDING,true},{"MC7_HOST_WALK",MC7_HX_WANT_WALK,true},{"MC7_HOST_HASH",MC7_HX_WANT_HASH,false}};
    const bool db=p1_title("/010035F022078000");unsigned want=0;
    for(unsigned i=0;i<4;i++){const char *e=getenv(k[i].env);if((db||!k[i].db)&&!(e&&!strcmp(e,"0")))want|=k[i].bit;else LOGI("P118 host paths: %s left as the host has it",k[i].env);}
    if(want)mc7_hx_install(want,p108_line);
}
static void p108_host_scan(const char *build){
    static atomic_int once;
    if(!nx_compat_mode()||!(p1_title("/0100C49025D3E000")||p1_title("/010035F022078000")||mc7_every_game(build))||atomic_exchange(&once,1))return;   /* 211: any game (P146) */
    { const char *own=getenv("MC7_OWN_CORE");   /* P174 / P198 (248): measure prime-core (0x80) isolation for vk-replay in FC 27 too */
      p174_trial=!(own&&!strcmp(own,"0"));
      if(!(own&&!strcmp(own,"0"))&&!getenv("DM_VK_AFF_ALL")&&!getenv("DM_VK_AFF_REPLAY"))p174_cap=p22_cpu_capacity; }
    if(p1_title("/0100C49025D3E000"))p114_tick5=p199_tick5_cb;
    p114_say=p108_line;p114_every=p194_window;p114_start();
    const char *e=getenv("MC7_HOST_SCAN");
    const bool off=e&&!strcmp(e,"0");
    if(off||!(p1_host_recognized(build)||mc7_every_game(build))){LOGI("P108 host scan: left alone (%s)",off?"MC7_HOST_SCAN=0":"host revision not known");return;}
    static const char *const why[]={"replaced","no library named libnxhost* is loaded","the host's function is not in the library as known: left alone","more than one place fits: left alone",
        "the page did not become writable: left alone","not this processor"};
    p118_host_paths();
    struct mc7_hs_lib l;int err;
    mc7_hs_say=p108_line;
    const uint64_t t0=mc7_hs_now();
    const int r=mc7_hs_install(&l,&err);
    LOGI("P108 host scan: %s (libraries %u, places %u, at %#llx, errno %d, build ID %s, %.1f ms; MC7_HOST_SCAN=0 off)",why[r],l.libs,l.hits,
        l.fn?(unsigned long long)((uintptr_t)l.fn-l.base):0ull,err,l.id[0]?l.id:"none",(double)(mc7_hs_now()-t0)/1e6);
}
#include "mc7_p95_dual_all.h"
#include "mc7_p144_pack.h"
#include "mc7_p96_warp32.h"
#include "mc7_p97_exposure.h"
static uint32_t *p91_fc_transform(const uint32_t *w,size_t n,size_t *on){
    uint32_t *d=mc7_ds_patch(w,n,on);
    if(d){char err[160]="";if(mc7_spv_validate(d,*on,err,sizeof err)!=1){
        LOGI("P91 FC shader variant refused: %s",err);free(d);return NULL;}}
    return d;
}
/* A last full-screen pass of FC 27 with P127's sky (mc7_p127_sky.h) and P112's short way (mc7_p112_picture.h), or with the one of them that can be made. */
static uint32_t *p127_picture(const uint32_t *w,size_t n,uint64_t hash,size_t *on,bool *sky,const char **why){
    char err[160]="";size_t sn=0;
    const uint32_t bind=p127_bind(hash,n);
    if(!bind){*sky=false;return NULL;}
    uint32_t *s=p127_on?p127_sky(w,n,bind,&sn,why):NULL;
    if(s&&mc7_spv_validate(s,sn,err,sizeof err)!=1){free(s);s=NULL;*why="refused by the validator";}
    *sky=s!=NULL;
    if(p112_on){uint32_t *d=p112_cut(s?s:w,s?sn:n,bind,on,why);if(d){free(s);return d;}}
    if(s)*on=sn;
    return s;
}
/* P97 (mc7_p97_exposure.h) for the two shaders it knows, else P96 (mc7_p96_warp32.h); the validator has the last word, as for P91. */
static uint32_t *p96_fc_transform(const uint32_t *w,size_t n,size_t *on,uint32_t shared,uint32_t *added){
    const char *e=NULL;char err[160]="";bool sky;
    const uint64_t hash=p95_hash((const uint8_t *)w,n*4);
    uint32_t *d=p97_exposure(hash,n,on,shared,added);
    if(!d)d=p127_picture(w,n,hash,on,&sky,&e);
    if(!d)d=p96_warp(w,n,on,shared,added,&e);
    if(d&&mc7_spv_validate(d,*on,err,sizeof err)!=1){LOGI("P96 FC shader %016llx left as it was: %s",(unsigned long long)hash,err);free(d);d=NULL;}
    return d;
}
/* Where FC 27's shader library is (P144). */
static bool p144_fc_pack(const char *temp,char *src,size_t cap){
    char dir[4096],v[24]="";const int a=snprintf(dir,sizeof dir,"%s/../../packs/0100C49025D3E000/shaders",temp);
    if(a<0||(size_t)a>=sizeof dir)return false;
    const int n=p144_pack(dir,"0100C49025D3E000",src,cap,v);
    if(n)LOGI("P144 FC shader library: version %s, of %d that can be read here",v,n);
    else LOGI("P144 FC shader library: none in the pack that can be read here: the light stays the game's");
    return n>0;
}
static void p91_fc_prepare(const char *build){
    static atomic_int once;
    const char *temp=getenv("DM_TEMP"),*off=getenv("MC7_FC_DUAL_LIB");
    if(!nx_compat_mode()||!p1_host_0221(build)||!p1_title("/0100C49025D3E000")||
       !temp||temp[0]!='/'||getenv("DM_VK_SHLIB")||!(off&&!strcmp(off,"1"))||   /* 146: FC back to 142 (user: 143-145 FC worse); MC7_FC_DUAL_LIB=1 opt-in */
       
       atomic_exchange(&once,1))return;
    char src[4096],dst[4096];
    int b=snprintf(dst,sizeof dst,"%s/mc7-fc-p91-dual.lib",temp);
    if(b<0||(size_t)b>=sizeof dst||!p144_fc_pack(temp,src,sizeof src))return;
    int r=p91_rewrite(src,dst,p91_fc_transform);
    if(r==1&&setenv("DM_VK_SHLIB",dst,0)==0)LOGI("P91 FC exact missing SRC1 variant bb5a9abd45b6e603 supplied in private library");
    else LOGI("P91 FC SRC1 original pack retained, status=%d",r);
}
/* P95 (118.40.173): see mc7_p95_dual_all.h. FC 27 on Native 0.2.2.1 by default;
 * MC7_FC_DUAL_ALL=0 keeps the pack's own library. An explicit DM_VK_SHLIB wins. */
static void p95_fc_prepare(const char *build){
    static atomic_int once;
    const char *temp=getenv("DM_TEMP"),*e=getenv("MC7_FC_DUAL_ALL");
    if(!nx_compat_mode()||!p1_host_0221(build)||!p1_title("/0100C49025D3E000")||
       !temp||temp[0]!='/'||getenv("DM_VK_SHLIB")||(e&&!strcmp(e,"0"))||atomic_exchange(&once,1))return;
    char src[4096],dst[4096],old[4096];
    int b=snprintf(dst,sizeof dst,"%s/mc7-fc-p95-dual.lib",temp);
    int c=snprintf(old,sizeof old,"%s/mc7-fc-p91-dual.lib",temp);
    if(b<0||c<0||(size_t)b>=sizeof dst||(size_t)c>=sizeof old||!p144_fc_pack(temp,src,sizeof src))return;
    struct timespec t0,t1;uint32_t made=0,refused=0,warped=0;bool fresh=false;
    const char *q=getenv("MC7_FC_WARP32");   /* 0 off, all = every compute shader with subgroup operations */
    const uint32_t mode=q&&!strcmp(q,"0")?0u:q&&!strcmp(q,"all")?2u:1u;
    const char *dim=getenv("MC7_FC_DIM");p97_grass=p195_light()&&!(dim&&!strcmp(dim,"0"));
    const char *pic=getenv("MC7_FC_PIC");p112_on=!(pic&&!strcmp(pic,"0"));
    const char *blue=getenv("MC7_FC_SKY");p127_on=!(blue&&!strcmp(blue,"0"));
        clock_gettime(CLOCK_MONOTONIC,&t0);
    int r=p95_rewrite(src,dst,p91_fc_transform,p96_fc_transform,mode|(p112_on?4u:0u)|(p127_on?8u:0u)|(p97_grass?0x100u:0u),&made,&refused,&warped,&fresh);
    clock_gettime(CLOCK_MONOTONIC,&t1);
    const long ms=(long)((t1.tv_sec-t0.tv_sec)*1000+(t1.tv_nsec-t0.tv_nsec)/1000000);
    if(r==1&&setenv("DM_VK_SHLIB",dst,0)==0){
        unlink(old);   /* P91's one-shader copy of the same library (145), about 118 MB */
        if(made)atomic_store_explicit(&p95_ready,true,memory_order_release);
        LOGI("P95 FC dual-source modules: %u pixel shaders can now read SRC1 (%u refused), library %s in %ld ms (MC7_FC_DUAL_ALL=0 off)",
            made,refused,fresh?"built":"reused",ms);
    }else LOGI("P95 FC dual-source modules: pack library kept, status=%d refused=%u errno=%d (%ld ms)",r,refused,errno,ms);
    LOGI("P97 FC shaders without one-lane subgroups: %s, %u modules replaced, those of P112 and P127 with them (MC7_FC_WARP32=0 off, all = every one)",
        mode==0?"off":mode==2?"all":"exposure pair and histogram",r==1?warped:0u);
    LOGI("P97 FC exposure: %s (MC7_FC_LIGHT=1 with MC7_FC_DIM=1 changes it)",mode&&p97_grass?"metered on the pitch in every shot that shows it; without grass, darker by up to 1.2 stops in high-contrast shots outdoors":"as metered");
    LOGI("P112 FC picture shaders: %s (MC7_FC_PIC=0 off)",p112_on?"without the contrast and colour filter steps while both are off":"as the game has them");
    LOGI("P127 FC sky: %s (MC7_FC_SKY=0 off)",p127_on?"its own blue where the game's table ends at white":"as the game has it");
}
static void p59_gpu_prof(const char *build){
    if(nx_compat_mode()&&p160_on()){   /* P160: here, where every game on every host comes by (220 had it among the settings of the reviewed hosts, which 0.2.3 is not: it was never set) */
        setenv("DM_VK_DEFER_FREE","1",0);
        LOGI("P160 pools the game gives back: DM_VK_DEFER_FREE=%s (MC7_POOL_ROOM=0 off)",getenv("DM_VK_DEFER_FREE"));
    }
    /* P162 (118.40.221), P184 (241), P187 (242): zero-prewait present handoff and native 120 Hz panel-grid pacing when launched offline. */
    if(nx_compat_mode()&&p1_host_0221(build)){
        const char *pw=getenv("MC7_PRESENT_PREWAIT");
        if(!(pw&&!strcmp(pw,"1")))setenv("DM_VK_PRESENT_PREWAIT","0",0);
        LOGI("P162 picture handed over without waiting for it: DM_VK_PRESENT_PREWAIT=%s (MC7_PRESENT_PREWAIT=1 waits on CPU)",getenv("DM_VK_PRESENT_PREWAIT")?getenv("DM_VK_PRESENT_PREWAIT"):"host");
        const char *coop=getenv("DM_COOP"),*mc_coop=getenv("MC7_COOP");
        if(!(mc_coop&&!strcmp(mc_coop,"1"))&&coop&&!strcmp(coop,"auto")){
            const char *disc=getenv("DM_COOP_DISCOVERY"),*inet=getenv("DM_COOP_INTERNET"),*join=getenv("DM_COOP_JOIN"),*room=getenv("DM_COOP_ROOM");
            if((!disc||!*disc||!strcmp(disc,"0"))&&(!inet||!*inet||!strcmp(inet,"0"))&&(!join||!*join)&&(!room||!*room)){
                setenv("DM_COOP","0",1);
                LOGI("P187 panel-grid frame pacing: DM_COOP=0 while offline (unlocks 120 Hz 2-refresh acquire pacer; Link Play rooms/discovery unaffected, MC7_COOP=1 keeps idle node)");
            }
        }
    }
    if(nx_compat_mode()&&p1_title("/0100C49025D3E000")&&p1_host_0221(build)){
        /* P167 (118.40.227): the mirror of the crowd's tables leaves those of 4-byte texels, its colours, to the host (mc7_tbuf_mirror.h) */
        setenv("MC7_TM_FOUR","0",0);
        LOGI("P167 FC crowd's colour tables: %s (MC7_TM_FOUR=1 as before)",strcmp(getenv("MC7_TM_FOUR"),"0")?"mirrored where they are found":"the host's own bytes");
        /* P188-P190 (242): keep vka_psosync-guarded background pipelines (eliminates 100-385 ms cutscene stalls),
         * single-submit 2048-draw chunking (eliminates mid-frame V.qmu lock contention), and unchanged-page skip + incremental UBOs. */
        const char *fpa=getenv("MC7_FC_PSO_ASYNC"),*chk=getenv("MC7_FC_CHUNK"),*rs=getenv("MC7_REUP_SAME"),*ui=getenv("MC7_UB_INC");
        if(fpa&&*fpa)setenv("DM_VK_PSO_ASYNC",fpa,1);
        else setenv("DM_VK_PSO_ASYNC","2",0);
        setenv("DM_VK_PSO_SLOTS","2",0);
        if(chk&&*chk)setenv("DM_VK_CHUNK",chk,1);
        else setenv("DM_VK_CHUNK","2048",0);
        if(!(rs&&!strcmp(rs,"0")))setenv("DM_VK_REUP_SAME","1",0);
        if(!(ui&&!strcmp(ui,"0")))setenv("DM_VK_UB_INC","1",0);
        setenv("DM_VK_IMG_GPU_ONCE","1",0);
        LOGI("P188-P190 FC 0.2.2+ pacing & upload pipeline: async_pso=%s slots=%s chunk=%s reup_same=%s ub_inc=%s img_gpu_once=%s",
            getenv("DM_VK_PSO_ASYNC")?getenv("DM_VK_PSO_ASYNC"):"host",
            getenv("DM_VK_PSO_SLOTS")?getenv("DM_VK_PSO_SLOTS"):"host",
            getenv("DM_VK_CHUNK")?getenv("DM_VK_CHUNK"):"host",
            getenv("DM_VK_REUP_SAME")?getenv("DM_VK_REUP_SAME"):"host",
            getenv("DM_VK_UB_INC")?getenv("DM_VK_UB_INC"):"host",
            getenv("DM_VK_IMG_GPU_ONCE")?getenv("DM_VK_IMG_GPU_ONCE"):"host");
    }
    p78_host_pool(build);
    p108_host_scan(build);
    p95_fc_prepare(build);
    p91_fc_prepare(build);
    if(mc7_p92_db_defaults(build,r105_available_mib()))
        LOGI("P92 DB: texel GPU visibility=%s SSBO=%s fileback=%s chunk=%s encoder=%s/%s",
            getenv("DM_VK_TBUF_GW"),getenv("DM_VK_SB_GW")?getenv("DM_VK_SB_GW"):"host",
            getenv("DM_MEM_FILEBACK")&&!strcmp(getenv("DM_MEM_FILEBACK"),"0")?"none (P164; MC7_DB_FILEBACK_KINDS=shader as before)":getenv("DM_MEM_FILEBACK_KINDS")?getenv("DM_MEM_FILEBACK_KINDS"):"host",
            getenv("DM_VK_CHUNK"),getenv("DM_VK_ENC_BATCH"),getenv("DM_VK_ENC_TAIL"));
    /* Profiling disables encoder overlap and adds full barriers. Default off
     * after the 143 capture; explicit MC7_GPU_PROF remains available. */
    const char *o=getenv("MC7_GPU_PROF");
    /* 177 to 189 had one frame in 1200 profiled for FC on 0.2.2.1. Read (190), and that frame is held up: off again unless asked. */
    bool on=nx_compat_mode()&&o&&atoi(o)>0&&
        ((p1_is_0111(build)&&(p1_title("/0100C49025D3E000")||p1_title("/010035F022078000")||p1_title("/0100F7E00C70E000")))||
         (p1_host_recognized(build)&&(p1_title("/0100C49025D3E000")||p1_title("/010035F022078000"))));
    if(on){setenv("DM_VK_GPUPROF",o,0);setenv("DM_VK_GPUPROF_LIST","1",0);}
    /* 206: Sparking! ZERO's one frame in 600 is off too (it is recorded without the encoder and with full barriers: a hitch every ten seconds or so), and with it the host's
     * reading of every thread's time four times a second and its timing of one draw in 16. */
    if(nx_compat_mode()&&p1_host_0221(build)&&(p1_title("/0100C49025D3E000")||p1_title("/010035F022078000")||mc7_every_game(build))){setenv("DM_LONGFRAME_THREADS","0",0);setenv("DM_VK_PACE_PROF","0",0);}
    /* 192: the host closes the game when one submission takes 6 s. The one that did (1961 uploads, P110) was slow, not stuck: 20 s before that. */
    if(nx_compat_mode()&&p1_host_0221(build)&&(p1_title("/0100C49025D3E000")||p1_title("/010035F022078000")||mc7_every_game(build)))setenv("DM_VK_HANG_S","20",0);
    LOGI("P59 GPU time by pass: %s (one frame in %s; MC7_GPU_PROF=<n> on)",getenv("DM_VK_GPUPROF")?"on":"off",
        getenv("DM_VK_GPUPROF")?getenv("DM_VK_GPUPROF"):"none");
}
static void mc7_performance_defaults(void)
{
    if(!nx_compat_mode())return;
    pthread_mutex_lock(&perf_mu);
    if(perf_applied)goto done;
    const char *build=getenv("DM_BUILD_COMMIT");
    if(!build||!*build){LOGI("P25 defaults deferred: host revision unavailable");goto done;}
    mc7_peanut_gpt_apply_defaults(false);
    const char *boost_opt=getenv("MC7_BOOST");
    bool boost=!boost_opt||strcmp(boost_opt,"0");
    bool frame_profile=p40_frame_host(build);
    bool totk_pacing=p40_totk_upload_host(build);
    /* P55 (118.40.106): Dragon Ball Sparking! ZERO and Hogwarts Legacy on 0.1.11 took the balanced fallback (105 test: "GPU clock floor
     * through ADPF: off"; Hogwarts GPU-bound at 20-25 ms a frame, Sparking! ZERO's scenes at 5-37 fps) while FC 27 runs with the host's ADPF
     * work reports, GPU floor and replay priority. They get FC 27's. MC7_ADPF_TITLES=0 keeps the old fallback. */
    const char *p55_opt=getenv("MC7_ADPF_TITLES");
    const bool every=mc7_every_game(build);   /* 211 (P146) */
    const bool p55=(!p55_opt||strcmp(p55_opt,"0"))&&((p1_is_0111(build)&&(p1_title("/010035F022078000")||p1_title("/0100F7E00C70E000")))||
        (every&&!p1_title("/0100C49025D3E000")&&!mc7_w5_witcher(build)));   /* those two have theirs */
    const char *pwr_prof=getenv("MC7_POWER_PROFILE"),*fl_ovr=getenv("MC7_GPU_FLOOR"),*sp_ovr=getenv("MC7_ADPF_SPAN"),*fp_ovr=getenv("MC7_FLOOR_PERIOD");
    const bool max_floor=(pwr_prof&&!strcmp(pwr_prof,"performance"))||(fl_ovr&&!strcmp(fl_ovr,"1"));
    const char *span_def=(sp_ovr&&*sp_ovr)?sp_ovr:"100";
    const char *period_def=(fp_ovr&&*fp_ovr)?fp_ovr:((max_floor||mc7_w5_witcher(build))?"0":"26");
    bool frame_work=boost&&(p40_fc_etc_host(build)||totk_pacing||p55||mc7_w5_witcher(build));
    if(frame_work&&p55){   /* over what an earlier call without DM_TEMP set (the fallback forces the floor off) */
        setenv("DM_VK_GPU_FLOOR",max_floor?"1":"0",max_floor?1:0);
        setenv("DM_VK_GPU_FLOOR_ADPF",max_floor?"1":"0",max_floor?1:0);
        setenv("DM_VK_ADPF","1",1);
        setenv("DM_VK_ADPF_GPU","1",1);
        setenv("DM_VK_ADPF_SPAN",span_def,1);
        setenv("DM_VK_GPU_FLOOR_PERIOD",period_def,(fp_ovr&&*fp_ovr)||max_floor?1:0);
        setenv("DM_VK_REPLAY_NICE","-8",0);
        LOGI("P55/P185 ADPF %s mode, floor=%s span=%s period=%s ms and replay priority for %s (MC7_ADPF_TITLES=0 off)",
             max_floor?"performance":"26ms-span",getenv("DM_VK_GPU_FLOOR"),getenv("DM_VK_ADPF_SPAN"),getenv("DM_VK_GPU_FLOOR_PERIOD"),
             p1_title("/010035F022078000")?"Sparking! ZERO":p1_title("/0100F7E00C70E000")?"Hogwarts Legacy":"this game");
    }
    if(frame_work){
        /* Report actual completed work to Android's governor against the 2-stage span target. */
        setenv("DM_VK_ADPF","1",0);
        setenv("DM_VK_ADPF_GPU","1",0);
        setenv("DM_VK_ADPF_SPAN",span_def,0);
        setenv("DM_VK_GPU_FLOOR_PERIOD",period_def,0);
        LOGI("P40 frame timing: ADPF span=%s period=%s (26 = 2-stage 60fps span target; 0 = host frame limit)",
            getenv("DM_VK_ADPF_SPAN"),getenv("DM_VK_GPU_FLOOR_PERIOD"));
    }
    /* Unknown revisions keep native feature checks and no forced host
     * command rewriting. Report the exact revision instead of silently
     * pretending the tuned path was active. */
    if(!p1_reviewed_host(build)){
        if(p1_021_profile(build))LOGI("%s: portable title profiles enabled; legacy command hooks disabled",p1_host_022(build)?"N022":"N021");
        const char *profile=getenv("MC7_POWER_PROFILE");
        if((!profile||strcmp(profile,"performance"))&&!p55&&!(boost&&mc7_w6_witcher(build))&&
           !(boost&&p1_host_portable(build)&&p1_title("/0100C49025D3E000"))){
            setenv("DM_VK_GPU_FLOOR","0",1);
            setenv("DM_VK_GPU_FLOOR_ADPF","0",1);
            if(!frame_work)setenv("DM_VK_ADPF_SPAN","0",1);
        }
        setenv("DM_THERMAL_CAP","1",0);
        setenv("DM_VK_PACE_LOG","5000",0);
        LOGI("P25 host revision=%.64s: %s; balanced power=%d",build?build:"unknown",
             p1_host_newer(build)?"not one known here, taken for a version after 0.2.3: the newest version's profile (MC7_HOST_NEW=0: without it)":
             p1_host_0221(build)?"0.2.2 or later, the newest version's profile":p1_host_portable(build)?"an older one with its own profile":"no profile for it",
             !profile||strcmp(profile,"performance"));
        if(every)LOGI("P146 in every game: uploads grouped, geometry not held up by the pass before it, any fast core for the replay and encoder threads, the host's slow searches and big blocks, frame times told to Android (MC7_ALL_GAMES=0: only in the games each was made for)");
        if(boost&&p1_host_portable(build)){
            const bool fc=p1_title("/0100C49025D3E000"),hog=p1_title("/0100F7E00C70E000"),
                db=p1_title("/010035F022078000"),w3=p1_title("/01003D100E9C6000");
            if(fc){
                /* P185 (242): 26 ms 2-stage ADPF span target with GPU floor off by default. */
                if(max_floor){
                    setenv("DM_VK_GPU_FLOOR","1",1);
                    setenv("DM_VK_GPU_FLOOR_ADPF","1",1);
                    setenv("DM_VK_GPU_FLOOR_VIA","adpf",1);
                }else{
                    /* P191 (243): 242 log showed GPU busy 15-29 ms with CPU 1000-2200 MHz under
                     * 26 ms span only; keep the ADPF floor on for FC (MC7_GPU_FLOOR=0 turns it off). */
                    const char *fo=getenv("MC7_GPU_FLOOR");
                    const char *on=(fo&&!strcmp(fo,"0"))?"0":"1";
                    setenv("DM_VK_GPU_FLOOR",on,1);
                    setenv("DM_VK_GPU_FLOOR_ADPF",on,1);
                    if(*on=='1')setenv("DM_VK_GPU_FLOOR_VIA","adpf",1);
                }
                /* P199 (250): 120 Hz window (DM_VK_FRAME_RATE=0 skips ANativeWindow_setFrameRate(60)),
                 * supported plain ADPF session (DM_VK_ADPF_PIPELINE=0; device reports graphics_pipeline=0),
                 * and 8.33 ms (120 Hz) ADPF/floor period so 10-14 ms CPU & 13-28 ms GPU trigger max boost. */
                const char *hz120=getenv("MC7_120HZ_BOOST"),*apl=getenv("MC7_ADPF_PIPELINE"),*vfr=getenv("MC7_VK_FRAME_RATE");
                const bool boost120=!(hz120&&!strcmp(hz120,"0"));
                if(boost120){
                    if(!(apl&&!strcmp(apl,"1")))setenv("DM_VK_ADPF_PIPELINE","0",1);
                    if(!(vfr&&!strcmp(vfr,"1")))setenv("DM_VK_FRAME_RATE","0",0);
                }
                setenv("DM_VK_GPU_FLOOR_PERIOD",(fp_ovr&&*fp_ovr)?fp_ovr:(boost120?"8.33":"0"),1);
                LOGI("P199 120Hz ADPF mode (FC 27): floor=%s span=%s period=%s ms pipeline=%s win_rate=%s (MC7_120HZ_BOOST=0 off)",
                    getenv("DM_VK_GPU_FLOOR"),getenv("DM_VK_ADPF_SPAN"),getenv("DM_VK_GPU_FLOOR_PERIOD"),
                    getenv("DM_VK_ADPF_PIPELINE")?getenv("DM_VK_ADPF_PIPELINE"):"host",
                    getenv("DM_VK_FRAME_RATE")?getenv("DM_VK_FRAME_RATE"):"host");
            }
            if(fc||hog||db||w3||every){
                /* Use the existing capacity-aware scheduler only within
                 * the app's allowed CPUs and honor host affinity controls. */
                const char *aff=getenv("MC7_THREAD_POLICY");
                atomic_store_explicit(&p40_fc_replay_affinity,true,memory_order_relaxed);
                atomic_store_explicit(&p22_thread_affinity,!aff||strcmp(aff,"0"),memory_order_relaxed);
                const char *cores=getenv("MC7_CORES");
                if((fc||db||every)&&p1_host_0221(build))atomic_store_explicit(&p113_wide,!cores||strcmp(cores,"0"),memory_order_relaxed);
                atomic_store_explicit(&p22_thread_audit,true,memory_order_release);
                LOGI("P113 replay and encoder threads: %s (MC7_CORES=0/1)",atomic_load_explicit(&p113_wide,memory_order_relaxed)?"any fast core":"two cores each");
                LOGI("CV2P13 replay scheduler exact host: FC=%d Hogwarts=%d DB=%d Witcher=%d other=%d; thermal protection retained",fc,hog,db,w3,every&&!fc&&!hog&&!db&&!w3);
            }
        }
        const char *fallback_temp=getenv("DM_TEMP");
        if(fallback_temp&&fallback_temp[0]=='/'){
            p38_fc_defaults(build,false);
            p58_wide_upload(build);
            p59_gpu_prof(build);
            mc7_env_snapshot_log();
            perf_applied=true;
        }
        goto done;
    }
    const char *temp=getenv("DM_TEMP");
    if(!temp||temp[0]!='/'){
        LOGI("R118 defaults deferred: DM_TEMP not available in native environment");
        goto done;
    }
    p38_fc_defaults(build,true);
    const char *power=getenv("MC7_POWER_PROFILE");
    bool balanced=!power||strcmp(power,"performance");
    /* Keep the host's map counts and pressure responses, but avoid
     * building its large diagnostic histogram during TOTK replay. */
    if(totk_pacing)setenv("DM_VK_MAPS_HIST","0",0);
    /* Explicit MC7 performance opt-in is the only way to restore the
     * aggressive floor. Launcher defaults may otherwise request it. */
    if(balanced&&!frame_work){
        setenv("DM_VK_GPU_FLOOR","0",1);
        setenv("DM_VK_GPU_FLOOR_ADPF","0",1);
        setenv("DM_VK_ADPF_SPAN","0",1);
        setenv("DM_VK_ENC_SPIN","8",1);
        setenv("DM_VK_CHUNK_PASS","0",1);
        setenv("DM_THERMAL_CAP","1",1);
    }else if(balanced){
        setenv("DM_VK_CHUNK_PASS","0",1);
        setenv("DM_THERMAL_CAP","1",1);
    }
    LOGI("P25 compatibility reviewed revision=%.64s power=%s floor=%s; native resolution retained",build,balanced?"balanced":"performance",getenv("DM_VK_GPU_FLOOR")?getenv("DM_VK_GPU_FLOOR"):"host");
    if(p1_new_host(build)&&(p1_title("/0100F2C0115B6000")||p1_title("/0100C49025D3E000"))){
        const char *aff=getenv("MC7_THREAD_POLICY");
        atomic_store_explicit(&p22_thread_affinity,!aff||strcmp(aff,"0"),memory_order_relaxed);
        atomic_store_explicit(&p22_thread_audit,true,memory_order_release);
        setenv("DM_VK_PACE_LOG","5000",0);
        LOGI("P24 auto encoder policy=%d game=%s; host may subsequently change affinity; summary every 5s on command activity",atomic_load_explicit(&p22_thread_affinity,memory_order_relaxed),p1_title("/0100F2C0115B6000")?"TOTK":"FC");
    }
    char dir[800];
    int nd=snprintf(dir,sizeof(dir),"%s",temp);
    if(nd<=0||(size_t)nd>=sizeof(dir))goto done;
    /* FC #1035: R116 immediate uniforms and R117 shader A/B did not
     * resolve the crowd. Isolate the host's per-draw view/sampler memo.
     * Keep normal image allocation, texture pool feedback, graphics
     * optimization and the existing R115 pipeline cache. */
    const char *fc_title=strstr(temp,"/0100C49025D3E000");
    const char *fc_lookup=getenv("MC7_FC_TEXTURE_LOOKUP");
    bool fc_fresh=p1_reviewed_host(build)&&fc_title&&
        (fc_title[17]=='\0'||fc_title[17]=='/')&&(!fc_lookup||strcmp(fc_lookup,"0"));
    if(fc_fresh&&!p1_new_host(build)){
        setenv("DM_VK_TEX_MEMO","0",0);
        LOGI("R118 FC texture lookup A/B: TEX_MEMO=%s; graphics optimizer=%d; existing pipeline cache retained",
            getenv("DM_VK_TEX_MEMO"),r63_opt_enabled());
    }
    /* P11: opt into the reviewed host's guest-aware soft texture path.
     * Never trim mip levels inside Vulkan image creation: the host owns
     * remapping, views and copy/hardening. Respect explicit host overrides.
     * Keep FC unchanged unless the user independently selects its option. */
    if(p1_new_host(build)&&p1_title("/0100F2C0115B6000")){
        setenv("DM_VK_TEX_SOFT","1",0);
        setenv("DM_VK_TEX_SOFT_LEVELS","1",0);
        LOGI("P11 TOTK soft textures host option=%s levels=%s (guest-aware; finest mip omitted)",
            getenv("DM_VK_TEX_SOFT")?getenv("DM_VK_TEX_SOFT"):"host",
            getenv("DM_VK_TEX_SOFT_LEVELS")?getenv("DM_VK_TEX_SOFT_LEVELS"):"host");
    }
    /* P2: retain the successful P1 cache names and strict stamp checks.
     * FC missed 65 draws in P1 with launcher PSO_ASYNC=2. Use synchronous
     * misses for the FC correctness test, with an explicit escape hatch.
     * Async is otherwise unchanged, including TOTK. */
    if(p1_new_host(build)&&p1_title("/0100C49025D3E000")){
        const char *sync=getenv("MC7_P2_FC_SYNC");
        if(!sync||strcmp(sync,"0"))setenv("DM_VK_PSO_ASYNC","0",1);
        /* P29: restore P26 uniform deferral; the P28 image test failed.
         * Test ordering at guest render-pass barriers instead. Preserve
         * the existing texture representation, descriptor lifetime and
         * native shader cache. These switches exist in 0.1.11; Mali fork
         * staging/readback switches require host code and are NOT injected. */
        const char *strict_order=getenv("MC7_FC_STRICT_ORDER");
        if(strict_order&&!strcmp(strict_order,"1")){
            setenv("DM_VK_BAR_SCOPED","0",1);
            setenv("DM_VK_BAR_KEEP","0",1);
            setenv("DM_VK_BAR_NARROW","0",1);
        }
        LOGI("P29 FC strict ordering scoped=%s keep=%s narrow=%s; uniform deferral host default; texture format unchanged",
            getenv("DM_VK_BAR_SCOPED")?getenv("DM_VK_BAR_SCOPED"):"host",
            getenv("DM_VK_BAR_KEEP")?getenv("DM_VK_BAR_KEEP"):"host",
            getenv("DM_VK_BAR_NARROW")?getenv("DM_VK_BAR_NARROW"):"host");
        char dual[1024];
        int dl=snprintf(dual,sizeof(dual),"%s/mc7-fc-dual-want.tsv",dir);
        if(dl>0&&(size_t)dl<sizeof(dual))setenv("DM_NVN_DUAL_WANT",dual,0);
        LOGI("R118-P2 FC pipeline policy async=%s dual_want=%s (capture request, not shader generation)",
            getenv("DM_VK_PSO_ASYNC")?getenv("DM_VK_PSO_ASYNC"):"host",
            getenv("DM_NVN_DUAL_WANT")?getenv("DM_NVN_DUAL_WANT"):"off");
    }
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
        if(r58_push_requested())snprintf(chosen,sizeof(chosen),"%s/%s",dir,
            p3_shader_deep_requested()?"vk_pipelines-MC7-p5-push-deep.bin":"vk_pipelines-MC7-p5-push.bin");
        else if(r63_opt_enabled())snprintf(chosen,sizeof(chosen),"%s/%s",dir,p3_shader_deep_requested()?"vk_pipelines-MC7-r63-deep-v1.bin":"vk_pipelines-MC7-r63-graphics-opt.bin");
        else if(!chosen[0])snprintf(chosen,sizeof(chosen),"%s/vk_pipelines-MC7-native-r15-fp0.bin",dir);
        int k=snprintf(keys,sizeof(keys),"%s/%s",dir,
            r58_push_requested()?"vk_pipelines-MC7-p5-push.keys":"vk_pipelines.keys");
        if(k>0&&(size_t)k<sizeof(keys)&&!setenv("DM_VK_PREWARM_FILE",keys,0)){
            if(setenv("DM_VK_PCACHE",chosen,0))unsetenv("DM_VK_PREWARM_FILE");
            else LOGI("R118 native cache selected: %s",chosen);
        }
    }
    /* R27 candidate: encoder batching, not the lower upload limits.
     * Retain host/user overrides and limit to the inspected host revision. */
    if(p1_reviewed_host(build)){
        /* R118: opt-in by default for this exact host, never changes sysfs,
         * thermal policy, SELinux, CPU affinity or system power settings.
         * Use the existing host ADPF session (no competing driver session).
         * All explicit user environment settings take precedence. */
        if(boost){
            setenv("DM_VK_ADPF","1",0);
            setenv("DM_VK_ADPF_GPU","1",0);
            pthread_once(&p17_adpf_once,p17_adpf_audit);
            /* P16: try the host API 36 graphics session on reviewed TOTK only.
             * Host falls back to a plain session if rejected. */
            setenv("DM_VK_ADPF_PIPELINE",p1_new_host(build)&&p1_title("/0100F2C0115B6000")?"1":"0",0);
            /* R118: use standard ADPF CPU/GPU reports, not the forced
             * 30-fps span target on a workload already missing that target.
             * Let the vendor governor choose clocks; overrides remain possible. */
            setenv("DM_VK_ADPF_SPAN","100",0);
            /* P14: restore the documented ADPF GPU performance hint on
             * the reviewed TOTK host. No direct clock or thermal override;
             * any positive floor requests ADPF on Mali, not a percentage.
             * Preserve explicit host/user settings and FC policy. */
            bool p14_totk_floor=p1_new_host(build)&&p1_title("/0100F2C0115B6000");
            const char *floor_opt=getenv("MC7_GPU_HINT");
            bool request_floor=!balanced&&p14_totk_floor&&(!floor_opt||strcmp(floor_opt,"0"));
            setenv("DM_VK_GPU_FLOOR",request_floor?"100":"0",0);
            setenv("DM_VK_GPU_FLOOR_ADPF",request_floor?"1":"0",0);
            setenv("DM_VK_GPU_FLOOR_PERIOD",frame_work?"0":"33.3",0);
            setenv("DM_VK_REPLAY_NICE","-8",0);
            setenv("DM_THERMAL_CAP","1",0);
            /* A presentation limit only; do not change guest simulation timing.
             * Launcher/user-supplied limits always take precedence. */
            LOGI("R118 presentation cap left to launcher: %s",getenv("DM_FPS_LIMIT")?getenv("DM_FPS_LIMIT"):"host");
            setenv("DM_VK_PREWARM_HEAVY_MS","500",0);
            unsigned available=r105_available_mib();
            p26_sample_pressure(available);
            double mem_psi=r106_psi_avg10("/proc/pressure/memory","some");
            double cpu_psi=r106_psi_avg10("/proc/pressure/cpu","some");
            bool critical=(available>0&&available<1024u)||mem_psi>=10.0;
            bool constrained=critical||(available>0&&available<1536u)||mem_psi>=5.0;
            /* Recover R103 concurrency only with enough startup memory.
             * The host's live compile gate can still reduce it. */
            /* Unknown PSI is not evidence of spare CPU/memory capacity. */
            bool ample=available>=3584u&&!constrained&&mem_psi>=0.0&&cpu_psi>=0.0&&cpu_psi<10.0;
            /* P24: compile_pair was equivalent to ample: its unknown-PSI
             * exception was immediately canceled. One source of truth. */
            setenv("DM_VK_PSO_SLOTS",!balanced&&ample?"2":"1",0);
            setenv("DM_VK_PREWARM",!balanced&&ample?"2":"1",0);
            bool low_headroom=available>0&&available<2560u&&mem_psi<0.0;
            /* The fixed 48 MiB TOTK limit did not shorten the loading spike.
             * Leave the smaller staging caps for genuinely low headroom. */
            setenv("DM_VK_UPLOAD_INFLIGHT_MB",critical?"32":(constrained||low_headroom)?"48":ample?"96":"64",0);
            /* The app cannot always read PSI. Keep a real RAM reserve in
             * that case without replacing the host's image limit/working set. */
            /* R107: fixed 768 MiB reserve coincided with image churn.
             * Retain the host's live working-set and memory-budget checks.
             * Only impose a higher reserve on a constrained startup. */
            /* FC uses uncompressed BC fallback and hit 296 MiB available.
             * Give the live image budget more RAM headroom without capping
             * the working set or discarding recent/GPU-written resources. */
            const char *fc_path=strstr(temp,"/0100C49025D3E000");
            bool fc_memory=fc_path&&(fc_path[17]=='\0'||fc_path[17]=='/');
            /* The 768 MiB and earlier helper trial had longer streaming
             * stalls and reached 303 MiB available. Restore the .16 tier. */
            if(totk_pacing&&android_get_device_api_level()>=37)
                setenv("DM_VK_IMG_RESERVE_MB","896",0);
            else if(fc_memory||(mem_psi<0.0&&constrained))
                setenv("DM_VK_IMG_RESERVE_MB","768",0);
            /* P3 long run fell below 400 MiB and incurred major faults.
             * Try a modest 128 MiB extra reserve only on reviewed TOTK
             * hosts without PSI; retain host working-set/lifetime checks. */
            else if(p1_new_host(build)&&p1_title("/0100F2C0115B6000")&&mem_psi<0.0)
                setenv("DM_VK_IMG_RESERVE_MB",low_headroom?"704":"640",0);
            if(fc_memory)setenv("DM_VK_UPLOAD_BATCH_MB","24",0);
            /* FC visual regression: restore full host barrier scopes as a
             * targeted A/B, not a proven crowd fix. Keep tile passes intact.
             * For TOTK only, an explicit strict diagnostic waits for feedback
             * before consuming it (can increase frame latency). */
            if(fc_memory)setenv("DM_VK_BAR_SCOPED","0",0);
            const char *strict=getenv("MC7_TEXTURE_STRICT");
            bool strict_tex=strict&&!strcmp(strict,"1");
            setenv("DM_VK_POOL_EAGER",strict_tex?"1":"0",0);
            if(strict_tex)setenv("DM_VK_BAR_SCOPED","0",0);
            LOGI("R118 texture ordering: scoped=%s eager=%s strict=%d",
                getenv("DM_VK_BAR_SCOPED")?getenv("DM_VK_BAR_SCOPED"):"host",
                getenv("DM_VK_POOL_EAGER"),strict_tex);
            /* 118.40.96: FC 27 keeps P50's DM_VK_EAGER_TEX=1 (set below); 95's
             * default here came first and kept it 0. */
            setenv("DM_VK_EAGER_TEX","0",0);
            setenv("DM_VK_DRV_STAMP","1",0);
            /* Coarsen dirty tracking before the mapping count reaches its
             * previous 30-46% peaks. Still track and upload every dirty block.
             * No change to partial release or fence correctness. */
            setenv("DM_DIRTY_BLOCK_AT","4096",0);
            setenv("DM_DIRTY_BLOCK_KB","64",0);
            setenv("DM_VK_MAPS_CACHE","1",0);
            setenv("DM_VK_RELEASE_PART","1",0);
            setenv("DM_VK_UNPLACE_REMAP","0",0);
            /* Shader pools only used ~71 MiB in the R107 trace; when memory
             * is available avoid file-backed copying and storage page-ins.
             * Preserve the stock memory saver when startup is constrained. */
            /* P16: avoid shader-only storage round trips when measured startup
             * headroom is at least 2304 MiB; explicit RAM saver takes precedence. */
            if((ample||(p1_new_host(build)&&p1_title("/0100F2C0115B6000")&&available>=2304u&&!constrained)||(p1_new_host(build)&&fc_memory&&available>=3072u&&!constrained))&&!getenv("DM_MEM_FILEBACK_KINDS"))
                setenv("DM_MEM_FILEBACK","0",0);
            LOGI("R118 memory: reserve=%s dirty_at=%s dirty_kib=%s fileback=%s",
                getenv("DM_VK_IMG_RESERVE_MB")?getenv("DM_VK_IMG_RESERVE_MB"):"host",
                getenv("DM_DIRTY_BLOCK_AT"),getenv("DM_DIRTY_BLOCK_KB"),
                getenv("DM_MEM_FILEBACK")?getenv("DM_MEM_FILEBACK"):"host");
            setenv("DM_VK_PCACHE_SAVE_S","180",0);
            setenv("DM_VK_PCACHE_SAVE_SLOW_S","10",0);
            if(critical)setenv("DM_VK_UPLOAD_BATCH_MB","16",0);
            /* The measured 32 MiB batch shortened the large TOTK upload
             * when there was headroom for the 64 MiB in-flight tier. */
            if(totk_pacing&&!constrained&&!low_headroom&&available>=2560u)
                setenv("DM_VK_UPLOAD_BATCH_MB","32",0);
            if(p1_new_host(build)&&p1_title("/0100F2C0115B6000")&&(low_headroom||mem_psi<0.0))
                setenv("DM_VK_UPLOAD_BATCH_MB","16",0);
            if(constrained)setenv("DM_VK_PREWARM_MAX",critical?"1024":"2048",0);
            /* Existing host working-set and lifetime guards remain active.
             * Earlier pressure response, with hysteresis and a bounded prune. */
            setenv("DM_VK_IMG_PSI","1",0);
            setenv("DM_VK_IMG_PSI_HOLD","5",0);
            setenv("DM_VK_IMG_PSI_EASE","2",0);
            setenv("DM_VK_IMG_PSI_SHRINK","25",0);
            setenv("DM_VK_PCACHE_SAVE_BIG_S","360",0);
            LOGI("R118 resource tier=%s mem_some10=%.2f cpu_some10=%.2f available=%u MiB",
                critical?"critical":constrained?"constrained":"normal",mem_psi,cpu_psi,available);
            /* CPU PSI is diagnostic only; it is system-wide, not a per-thread stall. */
            /* Budget cache eviction on the replay thread; keep the host's
             * eviction target and lifetime checks, no forced texture scaling. */
            setenv("DM_VK_PRUNE_MS",(critical||fc_memory)?"3":p1_new_host(build)&&p1_title("/0100F2C0115B6000")?"1":"2",0);
            mc7_fc_cache_limit();
            /* 118.40.95: the host's pool-read report is on but no module of this
             * pack reads the pool where it looks, so a crowd texture read only
             * through the pool gets no image until a draw binds it, and its slot
             * can name another one meanwhile (the light flicker left in 94).
             * DM_VK_EAGER_TEX=1 makes the image when its slot is written and keeps
             * it while the slot lives. MC7_EAGER_TEX=0 leaves the host's 0. */
            if(p1_title("/0100C49025D3E000")){
                const char *ee=getenv("MC7_EAGER_TEX");
                if(ee&&!strcmp(ee,"1"))setenv("DM_VK_EAGER_TEX","1",1);
                LOGI("P50 FC 27 pool textures made when their slot is written: DM_VK_EAGER_TEX=%s (118.40.97: off by default, 96 had 60 ms texture prepare a frame; MC7_EAGER_TEX=1 on)",getenv("DM_VK_EAGER_TEX")?getenv("DM_VK_EAGER_TEX"):"0");
            }
            setenv("DM_VK_TEX_MEMO","1",0);
            setenv("DM_VK_IMGMEM","1",0);
            LOGI("R118 memory profile: startup MemAvailable=%u MiB constrained=%d upload=%s prune=%s",
                available,constrained,getenv("DM_VK_UPLOAD_INFLIGHT_MB"),getenv("DM_VK_PRUNE_MS"));
            setenv("DM_VK_UPLOAD_MT",(!balanced&&(ample||(!constrained&&!low_headroom&&p1_new_host(build))))?"3":"2",0);
            /* Avoid waking both upload helpers for smaller jobs on the cool profile. */
            /* P20: retain three helpers for large textures, but avoid waking
             * them on medium jobs when CPU pressure is unknown. */
            setenv("DM_VK_UPLOAD_MT_MIN",ample?"524288":"1048576",0);
            LOGI("R118 boost: ADPF=%s graphics=%s GPU=%s span=%s floor=%s period=%s nice=%s",
                getenv("DM_VK_ADPF"),getenv("DM_VK_ADPF_PIPELINE"),getenv("DM_VK_ADPF_GPU"),
                getenv("DM_VK_ADPF_SPAN"),getenv("DM_VK_GPU_FLOOR"),getenv("DM_VK_GPU_FLOOR_PERIOD"),
                getenv("DM_VK_REPLAY_NICE"));
            LOGI("R118 efficiency profile: ample=%d; conservative startup when PSI unavailable; no fixed clocks or thermal override",ample);
            LOGI("R118 cool profile: thermal cap requested=%s; no fixed clocks; native governor",getenv("DM_THERMAL_CAP"));
            LOGI("R118 boost: host hints requested only; kernel retains thermal and clock authority");
        }else LOGI("R118 boost disabled: R103 defaults");
        /* Smaller first-content batches start GPU uploads earlier and cap
         * staging during the map-entry burst. Host preserves queue order. */
        if(!getenv("DM_VK_UPLOAD_BATCH_MB"))setenv("DM_VK_UPLOAD_BATCH_MB","24",0);
        if(!getenv("DM_VK_UPLOAD_INFLIGHT_MB"))setenv("DM_VK_UPLOAD_INFLIGHT_MB","128",0);
        /* Larger enqueue batches amortize wakeups; a shorter tail and spin
         * test lower feedback latency and CPU contention. Host caps unchanged. */
        /* R118: restore R65 encoder publication granularity to reduce wakeups. */
        if(!getenv("DM_VK_ENC_BATCH"))setenv("DM_VK_ENC_BATCH",p1_new_host(build)&&p1_title("/0100F2C0115B6000")?"8192":"16384",0);
        if(!getenv("DM_VK_ENC_TAIL"))setenv("DM_VK_ENC_TAIL",p1_new_host(build)&&p1_title("/0100F2C0115B6000")?"8192":"16384",0);
        /* P7 retained encoder batching, but lengthy WFE polling spends
         * CPU time during replay stalls. Test a middle spin on new hosts
         * without changing the command journal or synchronization. */
        if(!getenv("DM_VK_ENC_SPIN"))setenv("DM_VK_ENC_SPIN","25",0);
        /* R53 map-entry uploads took up to 299 ms with two helpers.
         * Restore three helpers, only split larger jobs to amortize wakes. */
        if(!getenv("DM_VK_UPLOAD_MT"))setenv("DM_VK_UPLOAD_MT","3",0);
        if(!getenv("DM_VK_UPLOAD_MT_MIN"))setenv("DM_VK_UPLOAD_MT_MIN","524288",0);
        if(!getenv("DM_VK_PSO_SLOTS"))setenv("DM_VK_PSO_SLOTS","2",0);
        /* Host revision 21d8242068b9 documents these equality/hazard checks.
         * Do not override a user's diagnostic choices. */
        if(!getenv("DM_VK_DYN_FILTER"))setenv("DM_VK_DYN_FILTER","1",0);
        if(!getenv("DM_VK_VB_FILTER"))setenv("DM_VK_VB_FILTER","1",0);
        if(!getenv("DM_VK_DRV_MEMO"))setenv("DM_VK_DRV_MEMO","1",0);
        if(!getenv("DM_VK_PASS_KEEP"))setenv("DM_VK_PASS_KEEP","1",0);
        if(!getenv("DM_VK_BAR_NARROW"))setenv("DM_VK_BAR_NARROW","1",0);
        if(!getenv("DM_VK_WORKER"))setenv("DM_VK_WORKER","1",0);
        if(!getenv("DM_VK_WORKER_FRAMES"))setenv("DM_VK_WORKER_FRAMES","1",0);
        if(!getenv("DM_VK_PREWARM_OVERLAP"))setenv("DM_VK_PREWARM_OVERLAP","0",0);
        if(!getenv("DM_VK_PREWARM_MEM_MB"))setenv("DM_VK_PREWARM_MEM_MB",p1_new_host(build)?"2560":"2048",0);
        if(p1_new_host(build)){
            /* Existing host optimizations, with the host's own feature tests
             * and explicit overrides authoritative. Do not force GPL. */
            setenv("DM_VK_VIN_SKIP","1",0);
            setenv("DM_VK_GW_SORT_KEEP","1",0);
            setenv("DM_VK_BAR_KEEP","1",0);
            setenv("DM_VK_UB_DEFER","1",0);
            setenv("DM_VK_UB_DEFER_OUTSIDE","1",0);
            setenv("DM_VK_PSO_LINK_NOW","1",0);
            setenv("DM_VK_PSO_PREFETCH","1",0);
            setenv("DM_VK_PSO_PREP_THREADS",balanced?"1":"2",0);
            /* P15: exact reviewed host only. Force existing guarded state
             * filters in TOTK, while retaining opt-out and all ordering rules. */
            const char *max_opt=getenv("MC7_MAX_PROFILE");
            if(p1_title("/0100F2C0115B6000")&&(!max_opt||strcmp(max_opt,"0"))&&!r58_push_requested()){
                setenv("DM_VK_DYN_FILTER","1",1);
                setenv("DM_VK_VB_FILTER","1",1);
                setenv("DM_VK_DRV_MEMO","1",1);
                setenv("DM_VK_VIN_SKIP","1",1);
                setenv("DM_VK_WORKER","1",1);
                setenv("DM_VK_WORKER_FRAMES","1",1);
                setenv("DM_VK_PSO_PREFETCH","1",1);
                setenv("DM_VK_PREWARM_SEED","1",1);
                setenv("DM_VK_UPLOAD_BATCH","1",0);
                /* P22: original host implements these guarded paths; do
                 * not enable fork-only shadow-memory switches on stock NX. */
                setenv("DM_VK_BAR_SCOPED","1",0);
                setenv("DM_VK_MDI_GPU","1",0);
                setenv("DM_VK_POOL_FB","1",0);
                setenv("DM_VK_POOL_FB_EARLY","1",0);
                setenv("DM_VK_GW_SORT_KEEP","1",0);
                /* P24: thread policy is initialized once for both titles above. */
                LOGI("P24 Mali host policy: scoped barriers=%s indirect=%s feedback=%s early=%s sorted=%s affinity_opt_in=%d; texture feedback not eager-all",getenv("DM_VK_BAR_SCOPED"),getenv("DM_VK_MDI_GPU"),getenv("DM_VK_POOL_FB"),getenv("DM_VK_POOL_FB_EARLY"),getenv("DM_VK_GW_SORT_KEEP"),atomic_load_explicit(&p22_thread_affinity,memory_order_relaxed));
                setenv("DM_VK_ENC","1",1);
                LOGI("P29 P26 BASE: reviewed TOTK state filters, worker, PSO prefetch and conventional encoder forced");
            }
            setenv("DM_VK_PSO_PREP_MIN_AVAIL_MB",balanced?"1792":"1536",0);
            setenv("DM_VK_PREWARM_SEED","1",0);
        }
        /* R58 crashed during encoder record 50 (push descriptors).
         * Diagnostic isolation: no concurrent encoder, no instanced runs.
         * Preserve deliberate user overrides; these are host switches. */
        if(!r58_push_requested()){
            if(!getenv("DM_VK_ENC"))setenv("DM_VK_ENC","1",0);
            if(!getenv("DM_VK_INSTANCE"))setenv("DM_VK_INSTANCE","0",0);
        }else{
            /* Opt-in experiment only. Do not combine the previous encoder
             * crash path, partial writes or instancing with this test. */
            setenv("DM_VK_ENC","0",1);
            setenv("DM_VK_INSTANCE","0",1);
            setenv("DM_VK_PUSH_DELTA","0",1);
            setenv("DM_VK_PUSH_DESC","1",0);
            LOGI("P5 native push A/B requested; conventional path remains default");
        }
        LOGI("R118 native push requested=%d encoder=%s instanced draws=%s delta=%s",r58_push_requested(),
            getenv("DM_VK_ENC")?getenv("DM_VK_ENC"):"host",getenv("DM_VK_INSTANCE")?getenv("DM_VK_INSTANCE"):"host",
            getenv("DM_VK_PUSH_DELTA")?getenv("DM_VK_PUSH_DELTA"):"host");
        LOGI("R118 conventional descriptor batch=%d (adaptive 2/4/8 fresh sets across four layouts, max 7 reserved per pool)",r60_desc_enabled());
        LOGI("R118 NX upload helper minimum=%s bytes",getenv("DM_VK_UPLOAD_MT_MIN")?getenv("DM_VK_UPLOAD_MT_MIN"):"host");
        LOGI("R118 NX upload helpers=%s PSO slots=%s",getenv("DM_VK_UPLOAD_MT")?getenv("DM_VK_UPLOAD_MT"):"host",getenv("DM_VK_PSO_SLOTS")?getenv("DM_VK_PSO_SLOTS"):"host");
        LOGI("R118 NX upload batch=%s MiB in-flight=%s MiB",
             getenv("DM_VK_UPLOAD_BATCH_MB"),getenv("DM_VK_UPLOAD_INFLIGHT_MB"));
        LOGI("P25 replay balance: actual chunk=%s in-pass=%s; native synchronization retained",getenv("DM_VK_CHUNK")?getenv("DM_VK_CHUNK"):"pending default",getenv("DM_VK_CHUNK_PASS")?getenv("DM_VK_CHUNK_PASS"):"pending default");
        LOGI("R118 NX encoder batch=%s tail=%s spin=%s",
             getenv("DM_VK_ENC_BATCH"),getenv("DM_VK_ENC_TAIL"),getenv("DM_VK_ENC_SPIN"));
    }
    /* R54 prewarmed 1536 of 2560 known keys in 1.5 seconds. Allow all
     * known keys on one worker; preserve the host memory/compile gate. */
    if(!getenv("DM_VK_PREWARM_MAX"))setenv("DM_VK_PREWARM_MAX",
        p1_reviewed_host(build)?"3072":"768",0);
    if(!getenv("DM_VK_PREWARM"))setenv("DM_VK_PREWARM",p1_reviewed_host(build)?"2":"1",0);
    /* R38 could not use instanced runs: the inspected host requires push
     * descriptors, which this bridge deliberately leaves disabled.
     * R53 tests earlier submissions (200 draws) at pass boundaries without splitting an open
     * pass: on a tile-based Mali, an in-pass split stores and reloads targets.
     * Keep the host's hazard checks, render-pass ordering, and early submits. */
    if(p1_reviewed_host(build)){
        if(!getenv("DM_VK_CHUNK"))setenv("DM_VK_CHUNK",p1_new_host(build)&&p1_title("/0100F2C0115B6000")?"128":"150",0);
        if(!getenv("DM_VK_CHUNK_PASS"))setenv("DM_VK_CHUNK_PASS","0",0);
        LOGI("R118 NX chunk=%s chunk-pass=%s (in-pass splits disabled)",
             getenv("DM_VK_CHUNK"),getenv("DM_VK_CHUNK_PASS"));
    }
    /* R53 removes the forced classic-pass experiment after the R41 crash.
     * Preserve an explicit user setting; otherwise let NXNative use its default. */
    if(p1_reviewed_host(build))
        LOGI("R118 NX classic render passes=%s (host default unless explicitly configured)",
             getenv("DM_VK_CLASSIC_RP")?getenv("DM_VK_CLASSIC_RP"):"host default");
    /* Capture memory-pressure data to explain the repeated image-cache pruning. */
    if(p1_reviewed_host(build)){
        if(!getenv("DM_VK_IMG_DIAG"))setenv("DM_VK_IMG_DIAG","30",0);
        /* R61 had 43.8 ms in the unclassified draw/replay bucket because
         * draw timing was off. Sample sparsely; GPU-profiling frames use
         * host instrumentation and must be excluded from A/B FPS claims. */
        const char *profile=getenv("MC7_R62_PROFILE");
        bool profile_on=profile&&!strcmp(profile,"1");
        if(!getenv("DM_VK_PACE_PROF"))setenv("DM_VK_PACE_PROF",profile_on?"64":"0",0);
        if(profile_on&&!getenv("DM_VK_GPUPROF"))setenv("DM_VK_GPUPROF","600",0);
        LOGI("R118 graphics SPIR-V optimizer=%d (bounded vertex/fragment, no fast math)",r63_opt_enabled());
        LOGI("R118 profiling pace_sample=%s gpu_every=%s (profiled frames perturb timing; no forced pass splits)",
            getenv("DM_VK_PACE_PROF"),getenv("DM_VK_GPUPROF")?getenv("DM_VK_GPUPROF"):"off");
        /* Coalesce normal full-cache saves; host still saves on suspend/end
         * and retains its slow-pipeline emergency-save policy. */
        if(!getenv("DM_VK_PCACHE_SAVE_S"))setenv("DM_VK_PCACHE_SAVE_S","90",0);
        LOGI("R118 NX pipeline cache normal save interval=%s seconds",getenv("DM_VK_PCACHE_SAVE_S")?getenv("DM_VK_PCACHE_SAVE_S"):"host");
        const char *pool_dedup=getenv("MC7_POOL_BIND_DEDUP");
        const char *pool_keep=getenv("MC7_POOL_KEEP_PIPELINE");
        LOGI("R118 graphics descriptor memo across pipeline binds=%s",frame_profile?"0":pool_keep?pool_keep:"1 (only when dedup enabled)");
        LOGI("R118 graphics pool bind dedup=%s (exact host, identical layouts only)",
             pool_dedup?pool_dedup:"0");
        LOGI("R118 NX pace draw profiling sample=%s ASTC requested mask=%s",
             getenv("DM_VK_PACE_PROF")?getenv("DM_VK_PACE_PROF"):"host",
             getenv("MC7_ASTC_MASK")?getenv("MC7_ASTC_MASK"):"0x0");
    }
    /* Native render target size by default. Explicit host overrides remain
     * authoritative; no forced scaling or classic render passes. */
    LOGI("R118 NX render target scale=%s (no automatic downscale)",
         getenv("DM_RES_SCALE")?getenv("DM_RES_SCALE"):"host/off");
    LOGI("R118 NXNative defaults: prewarm=%s/%s image-diag=%s scale=%s commit=%s",
        getenv("DM_VK_PREWARM_MAX")?getenv("DM_VK_PREWARM_MAX"):"host",
        getenv("DM_VK_PREWARM")?getenv("DM_VK_PREWARM"):"host",
        getenv("DM_VK_IMG_DIAG")?getenv("DM_VK_IMG_DIAG"):"host",
        getenv("DM_RES_SCALE")?getenv("DM_RES_SCALE"):"host/off",
        build&&*build?"matched":"not exported");
    if(p1_new_host(build))LOGI("P14 CSF state audit enabled; compute elision requested=%s (TOTK conventional primary only; default on for TOTK)",getenv("MC7_CSF_COMPUTE_ELIDE")?getenv("MC7_CSF_COMPUTE_ELIDE"):(p1_title("/0100F2C0115B6000")?"1":"0"));
    if(p1_new_host(build))LOGI("R118-P40 MAX Hybrid Mesa CSF: xxHash four-way shader RAM cache, stable disk cache, native extensions, automatic TOTK soft texture default");
    p58_wide_upload(build);
    p59_gpu_prof(build);
    perf_applied=true;
    mc7_env_snapshot_log();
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
    pthread_once(&android_once,init_android);
    if(p30_mali_process)p30_mali_defaults();
    /* Native rows and verified host policies are consumed before game-side device creation. */
    if(nx_compat_mode()){
        (void)mc7_cv6_performance(getenv("DM_BUILD_COMMIT"));
        if(mc7_p86_resolution(getenv("DM_BUILD_COMMIT")))
            LOGI("P86 resolution: native 1x (DM_RES_SCALE=%s), app console mode=%s; default docked on reviewed profiles; explicit handheld kept",getenv("DM_RES_SCALE"),getenv("DM_OPMODE")?getenv("DM_OPMODE"):"profile");
        if(mc7_db114())LOGI("P90 DB textures: %s",mc7_db114_tex()?"114 decoder (MC7_DB_TEX114=1)":"CV2 ASTC + decoded BC7 with sRGB twin");
        if(mc7_db114())LOGI("P87 DB 114 shaders: loop guard and shader rewrites off by default; native 1x; full mips");
        if(p1_host_022(getenv("DM_BUILD_COMMIT"))&&(p1_title("/0100C49025D3E000")||p1_title("/010035F022078000")))
            LOGI("P85 detail: soft textures=%s, render scale=%s, merged instances=%s; P84 alpha freeze=%d (native game resolution still game-controlled)",
                getenv("DM_VK_TEX_SOFT")?getenv("DM_VK_TEX_SOFT"):"host",
                getenv("DM_RES_SCALE")?getenv("DM_RES_SCALE"):"host",
                getenv("DM_VK_INSTANCE")?getenv("DM_VK_INSTANCE"):"host",p84_on());
        (void)mc7_w5_witcher_defaults(getenv("DM_BUILD_COMMIT"));
        (void)mc7_alt021_start(getenv("DM_BUILD_COMMIT"),r105_available_mib());
        p192_fc_16_9();
        (void)mc7_display_prepare();
    }
    /* Let update 655360 keep its native docked mode. */
    if(nx_compat_mode()){
        int cm=mc7_fc_console_prepare();
        if(cm)LOGI("P65/P86 FC 27 console mode at readiness: %s (DM_OPMODE=%s; 2 app choice kept, 4 docked default)",
                   cm==2?"the launcher's":cm==4?"docked / up to 1080p default":"environment failure",
                   getenv("DM_OPMODE")?getenv("DM_OPMODE"):"unset");
    }
    /* P67 (118.40.121): the 114 camera on FC 27's other main builds
     * (mc7_fc_camera_scan.h), at the same readiness point as its rows. */
    bool fc_camera=false;
    p192_fc_16_9();
    if(nx_compat_mode()){
        static atomic_int p200_once;
        struct mc7_p200_report p200={0};
        const int pst=!atomic_exchange(&p200_once,1)?mc7_p200_prepare(&p200):0;
        if(pst==1)
            LOGI("P200 FC 27 30fps regulator reset patched in main %.8s at +0x%llx via DM_OPTION_PATCHES (MC7_FC_30_PATCH=0 off)",
                 p200.build,(unsigned long long)p200.stur_off);
        else if(pst==2)
            LOGI("P200 FC 27 30fps regulator patch: existing DM_OPTION_PATCHES kept");
    }
    if(nx_compat_mode()&&!mc7_fc_camera_selected()){
        static atomic_int p67_once;
        struct mc7_fcs_report rep={0};
        const char *pb=mc7_fcs_build_hint();
        const int st=pb&&!atomic_exchange(&p67_once,1)?mc7_fcs_prepare(&rep):0;
        static const char *const why[]={"the camera code found and its rows set","",
            "a DM_ASPECT_PLAN already there kept","started too late (the modules may be loaded)",
            "another picture shape asked (DM_VK_PICTURE_ASPECT)","environment failure","no pack folder found (MC7_FC_PACK=<dir> names it)",
            "the pack is of another build","the camera code is not in this build","the camera code is in more than one place",
            "the pack's main could not be read"};
        if(st==1){
            if(rep.from_profile)LOGI("P76 FC27 camera: pack %s verified using the launcher profile (PN_BUILD_ID absent)",rep.build);
            LOGI("P67 FC 27 camera of 114 on main build %.8s: found at main+0x%llx (%s; %u places with the 464512b3 words, %u with their shape, %llu float 16/9 pairs; %.0f ms over %llu MiB): 20:9 picture with the game's own 3D view, the players' shadows as on 114; DM_ASPECT_PLAN set (host log: \"main: aspect plan: 5 words\"; MC7_FC_NATIVE_CAMERA=0 off)",
                 rep.build,rep.at_bytes,rep.level==1?"the 464512b3 words":"their shape, other registers",rep.exact,rep.shape,rep.pairs,rep.ms,rep.scanned>>20);
        }else if(st&&st>=-8&&(rep.from_profile||(st!=-4&&st!=-5)||mc7_fc27_build()))
            LOGI("P67 FC 27 camera of 114 on main build %.8s: %s (status %d; %u places with the 464512b3 words, %u with their shape, %llu float 16/9 pairs, %.0f ms over %llu MiB); the picture stays as the launcher sets it, P42 stays off (MC7_UW=1 squeezes)",
                 rep.build[0]?rep.build:pb,why[st==2?2:2-st],st,rep.exact,rep.shape,rep.pairs,rep.ms,rep.scanned>>20);
        fc_camera=st==1;
    }
    if(nx_compat_mode()&&(fc_camera||mc7_fc_camera_selected())){
        if(!fc_camera){
            int camera=mc7_fc_camera_prepare();
            LOGI("FC27 native camera readiness status=%d plan=%d (1 prepared, 2 explicit kept, -1 late, -2 aspect conflict, -3 env failure; verify host aspect plan log)",camera,mc7_fc_camera_plan_active());
        }
        /* 118.40.96: the 20:9 camera draws more of the stadium (GPU p90 22-30 ms
         * in 95's match against 15-17 in 94). Render targets at 0.75 with the
         * launcher's upscaler bring the GPU back under a 60 fps frame. Set at
         * readiness: the host reads it once at start. MC7_FC_RES_SCALE=<f>
         * picks another factor, 1 keeps full size; the launcher's own
         * Resolution scale (DM_RES_SCALE) wins. */
        if(mc7_fc_camera_plan_active()&&!getenv("DM_RES_SCALE")){
            const char *rs=getenv("MC7_FC_RES_SCALE");
            /* 118.40.97: off by default; 96 at 0.75 read scaled images at
             * unscaled coordinates and hung the GPU (fence timeouts). */
            if(rs&&*rs&&strcmp(rs,"1"))setenv("DM_RES_SCALE",rs,1);
        }
        LOGI("P51 FC 27 20:9 render scale DM_RES_SCALE=%s (off by default; MC7_FC_RES_SCALE=<f> sets one)",getenv("DM_RES_SCALE")?getenv("DM_RES_SCALE"):"1");
    }
    LOGI("Vendor HAL R118-P40 MAX Hybrid; NXNative compatibility=%d Mali fork native dispatch=%d",nx_compat_mode(),p30_mali_process);
    return 0;
}

static hw_module_methods_t methods = { .open = bridge_open };
EXPORT hwvulkan_module_t HAL_MODULE_INFO_SYM = {
    .common = {
        .tag = HARDWARE_MODULE_TAG,
        .module_api_version = HWVULKAN_MODULE_API_VERSION_0_1,
        .hal_api_version = HARDWARE_HAL_API_VERSION,
        .id = HWVULKAN_HARDWARE_MODULE_ID,
        .name = "MC7 Vendor HAL Bridge R118",
        .author = "MC7 experimental port",
        .methods = &methods,
    },
};
