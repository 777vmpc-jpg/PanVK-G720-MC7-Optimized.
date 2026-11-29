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
    b->hal.common.module = (struct hw_module_t *)mod;
    b->hal.common.close = bridge_close;
    b->vendor = raw;
    *out = &b->hal.common;
    LOGI("Vendor HAL forwarding enabled; no emulated extensions");
    return 0;
}

static hw_module_methods_t methods = { .open = bridge_open };
EXPORT hwvulkan_module_t HAL_MODULE_INFO_SYM = {
    .common = {
        .tag = HARDWARE_MODULE_TAG,
        .module_api_version = HWVULKAN_MODULE_API_VERSION_0_1,
        .hal_api_version = HARDWARE_HAL_API_VERSION,
        .id = HWVULKAN_HARDWARE_MODULE_ID,
        .name = "MC7 Vendor HAL Bridge R1",
        .author = "MC7 experimental port",
        .methods = &methods,
    },
};
