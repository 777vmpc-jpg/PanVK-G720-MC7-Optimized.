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
static VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL bridge_gdpa(VkDevice dev, const char *name);
static pthread_mutex_t memory_lock = PTHREAD_MUTEX_INITIALIZER;
struct tracked_device {
    VkDevice device;
    VkPhysicalDeviceMemoryProperties memory;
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
    VkResult r = create(pd, info, alloc, out);
    LOGI("R3 CreateDevice intercepted: %d", r);
    if (r != VK_SUCCESS || !props) return r;
    struct tracked_device *d = calloc(1, sizeof(*d));
    if (!d) return r;
    d->device = *out;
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

static VKAPI_ATTR VkResult VKAPI_CALL bridge_map2(
    VkDevice dev, const VkMemoryMapInfoKHR *info, void **out)
{
    PFN_vkMapMemory2KHR normal = (PFN_vkMapMemory2KHR)vendor_device_proc(dev, "vkMapMemory2KHR");
    if (!normal) normal = (PFN_vkMapMemory2KHR)vendor_device_proc(dev, "vkMapMemory2");
    if (!(info->flags & VK_MEMORY_MAP_PLACED_BIT_EXT))
        return normal ? normal(dev, info, out) : VK_ERROR_EXTENSION_NOT_PRESENT;
    if (!out) return VK_ERROR_MEMORY_MAP_FAILED;
    *out = NULL;
    struct tracked_memory *m = lookup_memory(dev, info->memory);
    LOGI("R3 placed MapMemory2 intercepted: tracked=%d", m != NULL);
    if (!m || m->alias || info->flags != VK_MEMORY_MAP_PLACED_BIT_EXT ||
        info->offset != 0 || (info->size != VK_WHOLE_SIZE && info->size != m->size) ||
        !m->size || m->size > SIZE_MAX) return VK_ERROR_MEMORY_MAP_FAILED;
    const VkBaseInStructure *next = (const VkBaseInStructure *)info->pNext;
    const VkMemoryMapPlacedInfoEXT *placed = NULL;
    for (; next; next = next->pNext)
        if (next->sType == VK_STRUCTURE_TYPE_MEMORY_MAP_PLACED_INFO_EXT)
            placed = (const VkMemoryMapPlacedInfoEXT *)next;
    long page = sysconf(_SC_PAGESIZE);
    if (!placed || !placed->pPlacedAddress || page <= 0 ||
        (uintptr_t)placed->pPlacedAddress % (size_t)page ||
        m->size % (size_t)page) return VK_ERROR_MEMORY_MAP_FAILED;
    PFN_vkMapMemory map = (PFN_vkMapMemory)vendor_device_proc(dev, "vkMapMemory");
    PFN_vkUnmapMemory unmap = (PFN_vkUnmapMemory)vendor_device_proc(dev, "vkUnmapMemory");
    if (!map || !unmap) return VK_ERROR_MEMORY_MAP_FAILED;
    void *native = NULL;
    VkResult r = map(dev, info->memory, 0, VK_WHOLE_SIZE, 0, &native);
    if (r != VK_SUCCESS) return r;
    size_t len = (size_t)m->size;
    uintptr_t src = (uintptr_t)native, dst = (uintptr_t)placed->pPlacedAddress;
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
    if (!source_ok || !target_ok) {
        LOGE("R3 shared VMA validation failed: source=%d target=%d", source_ok, target_ok);
        unmap(dev, info->memory);
        return VK_ERROR_MEMORY_MAP_FAILED;
    }
    /* old_size=0 duplicates a shareable VMA; it must not move the source. */
    void *alias = mremap(native, 0, len, MREMAP_MAYMOVE | MREMAP_FIXED,
                         placed->pPlacedAddress);
    if (alias == MAP_FAILED) {
        int err = errno;
        unmap(dev, info->memory);
        LOGE("R3 placed alias rejected by kernel: errno=%d size=%zu", err, len);
        return VK_ERROR_MEMORY_MAP_FAILED;
    }
    if (alias != placed->pPlacedAddress) {
        munmap(alias, len);
        unmap(dev, info->memory);
        return VK_ERROR_MEMORY_MAP_FAILED;
    }
    m->alias = alias;
    m->alias_size = len;
    *out = alias;
    LOGI("R3 shared VMA alias created, size=%zu; original map retained", len);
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
        LOGI("R3 GDPA route %s native=%p", name, (void *)real);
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
            const char suffix[] = " [MC7 Bridge R3 active]";
            size_t n = strnlen(d->driverInfo, sizeof(d->driverInfo));
            if (n + sizeof(suffix) <= sizeof(d->driverInfo))
                memcpy(d->driverInfo + n, suffix, sizeof(suffix));
        } else if (p->sType == VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_PROPERTIES) {
            VkPhysicalDeviceVulkan12Properties *d = (VkPhysicalDeviceVulkan12Properties *)p;
            const char suffix[] = " [MC7 Bridge R3 active]";
            size_t n = strnlen(d->driverInfo, sizeof(d->driverInfo));
            if (n + sizeof(suffix) <= sizeof(d->driverInfo))
                memcpy(d->driverInfo + n, suffix, sizeof(suffix));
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
    LOGI("Vendor HAL R3 forwarding enabled; unadvertised placed alias probe");
    return 0;
}

static hw_module_methods_t methods = { .open = bridge_open };
EXPORT hwvulkan_module_t HAL_MODULE_INFO_SYM = {
    .common = {
        .tag = HARDWARE_MODULE_TAG,
        .module_api_version = HWVULKAN_MODULE_API_VERSION_0_1,
        .hal_api_version = HARDWARE_HAL_API_VERSION,
        .id = HWVULKAN_HARDWARE_MODULE_ID,
        .name = "MC7 Vendor HAL Bridge R3",
        .author = "MC7 experimental port",
        .methods = &methods,
    },
};
