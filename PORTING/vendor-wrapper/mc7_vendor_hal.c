#define _GNU_SOURCE
/* SPDX-License-Identifier: MIT
 * Experimental Android HAL forwarding bridge; no vendor binary included.
 */
#include <hardware/hwvulkan.h>
#include <android/log.h>
#include <dlfcn.h>
#include <errno.h>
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

#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "MC7Vendor", __VA_ARGS__)
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "MC7Vendor", __VA_ARGS__)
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
static VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL bridge_gdpa(VkDevice dev, const char *name);
static pthread_mutex_t memory_lock = PTHREAD_MUTEX_INITIALIZER;
struct tracked_device {
    VkDevice device;
    VkPhysicalDeviceMemoryProperties memory;
    VkPhysicalDevice physical;
    bool ahb_enabled;
    struct tracked_device *next;
};
struct tracked_memory {
    VkDevice device;
    VkDeviceMemory memory;
    VkDeviceSize size;
    void *alias;
    size_t alias_size;
    struct tracked_memory *next;
};
static struct tracked_device *devices;
static struct tracked_memory *memories;

static PFN_vkVoidFunction vendor_device_proc(VkDevice device, const char *name)
{
    PFN_vkGetDeviceProcAddr fn = atomic_load(&native_gdpa);
    return fn ? fn(device, name) : NULL;
}
static struct tracked_memory *lookup_memory(VkDevice dev, VkDeviceMemory mem)
{
    pthread_mutex_lock(&memory_lock);
    struct tracked_memory *m = memories;
    while (m && (m->device != dev || m->memory != mem)) m = m->next;
    pthread_mutex_unlock(&memory_lock);
    return m; /* Vulkan requires external synchronization for this memory. */
}
static VKAPI_ATTR VkResult VKAPI_CALL bridge_create_device(
    VkPhysicalDevice pd, const VkDeviceCreateInfo *info,
    const VkAllocationCallbacks *alloc, VkDevice *out)
{
    PFN_vkCreateDevice create = (PFN_vkCreateDevice)atomic_load(&native_create_device);
    PFN_vkGetPhysicalDeviceMemoryProperties props = atomic_load(&native_memory_props);
    if (!create) return VK_ERROR_INITIALIZATION_FAILED;
    bool ahb = false, available = false, map2 = false;
    for (uint32_t i = 0; i < info->enabledExtensionCount; i++) {
        const char *n = info->ppEnabledExtensionNames[i];
        if (!strcmp(n, VK_ANDROID_EXTERNAL_MEMORY_ANDROID_HARDWARE_BUFFER_EXTENSION_NAME)) ahb = true;
        if (!strcmp(n, VK_KHR_MAP_MEMORY_2_EXTENSION_NAME)) map2 = true;
    }
    PFN_vkEnumerateDeviceExtensionProperties en = atomic_load(&native_enum_ext);
    uint32_t count = 0;
    if (map2 && !ahb && en && en(pd, NULL, &count, NULL) == VK_SUCCESS && count && count < 4096) {
        VkExtensionProperties *ex = calloc(count, sizeof(*ex));
        if (ex && en(pd, NULL, &count, ex) == VK_SUCCESS)
            for (uint32_t i = 0; i < count; i++)
                if (!strcmp(ex[i].extensionName, VK_ANDROID_EXTERNAL_MEMORY_ANDROID_HARDWARE_BUFFER_EXTENSION_NAME)) available = true;
        free(ex);
    }
    VkDeviceCreateInfo ci = *info;
    const char **names = NULL;
    if (available && info->enabledExtensionCount < 4096) {
        names = calloc(info->enabledExtensionCount + 1, sizeof(*names));
        if (names) {
            for (uint32_t i = 0; i < info->enabledExtensionCount; i++) names[i] = info->ppEnabledExtensionNames[i];
            names[info->enabledExtensionCount] = VK_ANDROID_EXTERNAL_MEMORY_ANDROID_HARDWARE_BUFFER_EXTENSION_NAME;
            ci.enabledExtensionCount++;
            ci.ppEnabledExtensionNames = names;
        }
    }
    VkResult r = create(pd, &ci, alloc, out);
    if (names && r != VK_SUCCESS) {
        atomic_store(&ahb_result, r);
        r = create(pd, info, alloc, out);
    } else if (names) ahb = true;
    free(names);
    LOGI("R4 CreateDevice intercepted: %d AHB=%d", r, ahb);
    if (r != VK_SUCCESS || !props) return r;
    struct tracked_device *d = calloc(1, sizeof(*d));
    if (!d) return r;
    d->device = *out;
    d->physical = pd;
    d->ahb_enabled = ahb;
    props(pd, &d->memory);
    pthread_mutex_lock(&memory_lock);
    d->next = devices;
    devices = d;
    pthread_mutex_unlock(&memory_lock);
    return r;
}
static VKAPI_ATTR void VKAPI_CALL bridge_destroy_device(
    VkDevice dev, const VkAllocationCallbacks *alloc)
{
    PFN_vkDestroyDevice destroy = (PFN_vkDestroyDevice)vendor_device_proc(dev, "vkDestroyDevice");
    pthread_mutex_lock(&memory_lock);
    struct tracked_memory **m = &memories;
    while (*m) {
        if ((*m)->device != dev) { m = &(*m)->next; continue; }
        struct tracked_memory *old = *m;
        *m = old->next;
        if (old->alias) munmap(old->alias, old->alias_size);
        free(old);
    }
    struct tracked_device **d = &devices;
    while (*d && (*d)->device != dev) d = &(*d)->next;
    if (*d) { struct tracked_device *old = *d; *d = old->next; free(old); }
    pthread_mutex_unlock(&memory_lock);
    if (destroy) destroy(dev, alloc);
}
static VKAPI_ATTR VkResult VKAPI_CALL bridge_allocate(
    VkDevice dev, const VkMemoryAllocateInfo *info,
    const VkAllocationCallbacks *alloc, VkDeviceMemory *out)
{
    PFN_vkAllocateMemory fn = (PFN_vkAllocateMemory)vendor_device_proc(dev, "vkAllocateMemory");
    if (!fn) return VK_ERROR_INITIALIZATION_FAILED;
    VkResult r = fn(dev, info, alloc, out);
    if (r != VK_SUCCESS) return r;
    const VkMemoryPropertyFlags required = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                          VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    pthread_mutex_lock(&memory_lock);
    struct tracked_device *d = devices;
    while (d && d->device != dev) d = d->next;
    if (d && info->memoryTypeIndex < d->memory.memoryTypeCount &&
        (d->memory.memoryTypes[info->memoryTypeIndex].propertyFlags & required) == required) {
        struct tracked_memory *m = calloc(1, sizeof(*m));
        if (m) {
            m->device = dev; m->memory = *out; m->size = info->allocationSize;
            m->next = memories; memories = m;
        }
    }
    pthread_mutex_unlock(&memory_lock);
    return r;
}
static VKAPI_ATTR void VKAPI_CALL bridge_free(
    VkDevice dev, VkDeviceMemory mem, const VkAllocationCallbacks *alloc)
{
    PFN_vkFreeMemory fn = (PFN_vkFreeMemory)vendor_device_proc(dev, "vkFreeMemory");
    pthread_mutex_lock(&memory_lock);
    struct tracked_memory **p = &memories;
    while (*p && ((*p)->device != dev || (*p)->memory != mem)) p = &(*p)->next;
    struct tracked_memory *m = *p;
    if (m) *p = m->next;
    pthread_mutex_unlock(&memory_lock);
    if (m) {
        if (m->alias) munmap(m->alias, m->alias_size);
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
    VkPhysicalDevice pd = d ? d->physical : VK_NULL_HANDLE;
    VkPhysicalDeviceMemoryProperties mp = {0};
    if (d) mp = d->memory;
    pthread_mutex_unlock(&memory_lock);
    if (!enabled) { atomic_store(&ahb_stage, 2); return; }
    PFN_vkGetPhysicalDeviceExternalBufferProperties ext = atomic_load(&native_extbuf);
    PFN_vkCreateBuffer cb = (PFN_vkCreateBuffer)vendor_device_proc(dev, "vkCreateBuffer");
    PFN_vkDestroyBuffer db = (PFN_vkDestroyBuffer)vendor_device_proc(dev, "vkDestroyBuffer");
    PFN_vkGetBufferMemoryRequirements req = (PFN_vkGetBufferMemoryRequirements)vendor_device_proc(dev, "vkGetBufferMemoryRequirements");
    PFN_vkAllocateMemory al = (PFN_vkAllocateMemory)vendor_device_proc(dev, "vkAllocateMemory");
    PFN_vkFreeMemory fr = (PFN_vkFreeMemory)vendor_device_proc(dev, "vkFreeMemory");
    PFN_vkBindBufferMemory bind = (PFN_vkBindBufferMemory)vendor_device_proc(dev, "vkBindBufferMemory");
    PFN_vkMapMemory map = (PFN_vkMapMemory)vendor_device_proc(dev, "vkMapMemory");
    PFN_vkUnmapMemory unmap = (PFN_vkUnmapMemory)vendor_device_proc(dev, "vkUnmapMemory");
    PFN_vkGetMemoryAndroidHardwareBufferANDROID get = (PFN_vkGetMemoryAndroidHardwareBufferANDROID)vendor_device_proc(dev, "vkGetMemoryAndroidHardwareBufferANDROID");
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
    const native_handle_t *h=handle(ahb);
    if (!h || h->numFds!=1 || lseek(h->data[0],0,SEEK_END)<(off_t)mr.size) goto done;
    atomic_store(&ahb_stage, 11);
    if ((r=map(dev,mem,0,VK_WHOLE_SIZE,0,&original))!=VK_SUCCESS || !original) goto done;
    atomic_store(&ahb_stage, 12);
    alias=mmap(NULL,(size_t)mr.size,PROT_READ|PROT_WRITE,MAP_SHARED,h->data[0],0);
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
    LOGI("R4 AHB probe stage=%d result=%d",atomic_load(&ahb_stage),atomic_load(&ahb_result));
}

static VKAPI_ATTR VkResult VKAPI_CALL bridge_map2(
    VkDevice dev, const VkMemoryMapInfoKHR *info, void **out)
{
    PFN_vkMapMemory2KHR normal = (PFN_vkMapMemory2KHR)vendor_device_proc(dev, "vkMapMemory2KHR");
    if (!normal) normal = (PFN_vkMapMemory2KHR)vendor_device_proc(dev, "vkMapMemory2");
    if (!(info->flags & VK_MEMORY_MAP_PLACED_BIT_EXT))
        return normal ? normal(dev, info, out) : VK_ERROR_EXTENSION_NOT_PRESENT;
    atomic_store(&placed_stage, 1);
    atomic_store(&placed_errno, 0);
    probe_ahb(dev);
    if (!out) return VK_ERROR_MEMORY_MAP_FAILED;
    *out = NULL;
    struct tracked_memory *m = lookup_memory(dev, info->memory);
    LOGI("R4 placed MapMemory2 intercepted: tracked=%d", m != NULL);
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
    PFN_vkMapMemory map = (PFN_vkMapMemory)vendor_device_proc(dev, "vkMapMemory");
    PFN_vkUnmapMemory unmap = (PFN_vkUnmapMemory)vendor_device_proc(dev, "vkUnmapMemory");
    if (!map || !unmap) return VK_ERROR_MEMORY_MAP_FAILED;
    void *native = NULL;
    atomic_store(&placed_stage, 5);
    VkResult r = map(dev, info->memory, 0, VK_WHOLE_SIZE, 0, &native);
    if (r != VK_SUCCESS) return r;
    size_t len = (size_t)m->size;
    uintptr_t src = (uintptr_t)native, dst = (uintptr_t)placed->pPlacedAddress;
    atomic_store(&placed_stage, 6);
    if (!native || src % (size_t)page || src > UINTPTR_MAX - len ||
        dst > UINTPTR_MAX - len || (src < dst + len && dst < src + len)) {
        unmap(dev, info->memory);
        return VK_ERROR_MEMORY_MAP_FAILED;
    }
    /* Verify the entire source is one shared VMA and the destination is
     * an existing inaccessible reservation before using MREMAP_FIXED. */
    FILE *maps = fopen("/proc/self/maps", "re");
    bool source_ok = false, target_ok = false;
    if (maps) {
        char line[1024], perms[5];
        unsigned long lo, hi;
        while (fgets(line, sizeof(line), maps)) {
            if (sscanf(line, "%lx-%lx %4s", &lo, &hi, perms) != 3) continue;
            if (lo <= src && src + len <= hi && perms[0] == 'r' &&
                perms[1] == 'w' && perms[3] == 's') source_ok = true;
            if (lo <= dst && dst + len <= hi && perms[0] == '-' &&
                perms[1] == '-' && perms[2] == '-') target_ok = true;
        }
        fclose(maps);
    }
    atomic_store(&placed_stage, !source_ok ? 7 : !target_ok ? 8 : 9);
    if (!source_ok || !target_ok) {
        LOGE("R4 shared VMA validation failed: source=%d target=%d", source_ok, target_ok);
        unmap(dev, info->memory);
        return VK_ERROR_MEMORY_MAP_FAILED;
    }
    /* old_size=0 duplicates a shareable VMA; it must not move the source. */
    void *alias = mremap(native, 0, len, MREMAP_MAYMOVE | MREMAP_FIXED,
                         placed->pPlacedAddress);
    if (alias == MAP_FAILED) {
        int err = errno;
        atomic_store(&placed_errno,err);
        unmap(dev, info->memory);
        LOGE("R4 placed alias rejected by kernel: errno=%d size=%zu", err, len);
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
    LOGI("R4 shared VMA alias created, size=%zu; original map retained", len);
    return VK_SUCCESS;
}
static VKAPI_ATTR VkResult VKAPI_CALL bridge_unmap2(
    VkDevice dev, const VkMemoryUnmapInfoKHR *info)
{
    struct tracked_memory *m = lookup_memory(dev, info->memory);
    if (m && m->alias) {
        if (info->flags & ~VK_MEMORY_UNMAP_RESERVE_BIT_EXT)
            return VK_ERROR_MEMORY_MAP_FAILED;
        PFN_vkUnmapMemory fn = (PFN_vkUnmapMemory)vendor_device_proc(dev, "vkUnmapMemory");
        if (!fn) return VK_ERROR_MEMORY_MAP_FAILED;
        if (info->flags & VK_MEMORY_UNMAP_RESERVE_BIT_EXT) {
            if (mmap(m->alias, m->alias_size, PROT_NONE,
                     MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0) == MAP_FAILED)
                return VK_ERROR_MEMORY_MAP_FAILED;
        } else if (munmap(m->alias, m->alias_size)) {
            return VK_ERROR_MEMORY_MAP_FAILED;
        }
        m->alias = NULL; m->alias_size = 0;
        fn(dev, info->memory);
        return VK_SUCCESS;
    }
    PFN_vkUnmapMemory2KHR fn = (PFN_vkUnmapMemory2KHR)vendor_device_proc(dev, "vkUnmapMemory2KHR");
    if (!fn) fn = (PFN_vkUnmapMemory2KHR)vendor_device_proc(dev, "vkUnmapMemory2");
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
    PFN_vkUnmapMemory fn = (PFN_vkUnmapMemory)vendor_device_proc(dev, "vkUnmapMemory");
    if (fn) fn(dev, mem);
}
static PFN_vkVoidFunction intercept_device(const char *name, PFN_vkVoidFunction real)
{
    if (!real) return NULL;
    if (!strcmp(name, "vkGetDeviceProcAddr")) return (PFN_vkVoidFunction)bridge_gdpa;
    if (!strcmp(name, "vkAllocateMemory")) return (PFN_vkVoidFunction)bridge_allocate;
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
        LOGI("R4 GDPA route %s native=%p", name, (void *)real);
    return intercept_device(name, real);
}
static VKAPI_ATTR void VKAPI_CALL bridge_props2(VkPhysicalDevice pd, VkPhysicalDeviceProperties2 *out)
{
    PFN_vkGetPhysicalDeviceProperties2 fn = atomic_load(&native_props2);
    if (!fn) return;
    fn(pd, out);
    for (VkBaseOutStructure *p = (VkBaseOutStructure *)out->pNext; p; p = p->pNext) {
        if (p->sType == VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES) {
            VkPhysicalDeviceDriverProperties *d = (VkPhysicalDeviceDriverProperties *)p;
            char suffix[100];
            snprintf(suffix,sizeof(suffix)," [MC7 R4 P%d/E%d A%d/R%d]",atomic_load(&placed_stage),atomic_load(&placed_errno),atomic_load(&ahb_stage),atomic_load(&ahb_result));
            size_t n = strnlen(d->driverInfo, sizeof(d->driverInfo));
            if (n + strlen(suffix) + 1 <= sizeof(d->driverInfo))
                memcpy(d->driverInfo + n, suffix, strlen(suffix) + 1);
        } else if (p->sType == VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_PROPERTIES) {
            VkPhysicalDeviceVulkan12Properties *d = (VkPhysicalDeviceVulkan12Properties *)p;
            char suffix[100];
            snprintf(suffix,sizeof(suffix)," [MC7 R4 P%d/E%d A%d/R%d]",atomic_load(&placed_stage),atomic_load(&placed_errno),atomic_load(&ahb_stage),atomic_load(&ahb_result));
            size_t n = strnlen(d->driverInfo, sizeof(d->driverInfo));
            if (n + strlen(suffix) + 1 <= sizeof(d->driverInfo))
                memcpy(d->driverInfo + n, suffix, strlen(suffix) + 1);
        }
    }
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
    if (!strcmp(name, "vkGetPhysicalDeviceProperties2") || !strcmp(name, "vkGetPhysicalDeviceProperties2KHR")) {
        atomic_store(&native_props2, (PFN_vkGetPhysicalDeviceProperties2)real);
        return (PFN_vkVoidFunction)bridge_props2;
    }
    if (!strcmp(name, "vkCreateDevice")) {
        atomic_store(&native_create_device, (PFN_vkCreateDevice)real);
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
    LOGI("Vendor HAL R4 forwarding enabled; unadvertised placed alias probe");
    return 0;
}

static hw_module_methods_t methods = { .open = bridge_open };
EXPORT hwvulkan_module_t HAL_MODULE_INFO_SYM = {
    .common = {
        .tag = HARDWARE_MODULE_TAG,
        .module_api_version = HWVULKAN_MODULE_API_VERSION_0_1,
        .hal_api_version = HARDWARE_HAL_API_VERSION,
        .id = HWVULKAN_HARDWARE_MODULE_ID,
        .name = "MC7 Vendor HAL Bridge R4",
        .author = "MC7 experimental port",
        .methods = &methods,
    },
};
