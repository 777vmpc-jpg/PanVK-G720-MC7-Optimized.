/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
/* A second, independent API for clients that dlopen a selectable Vulkan
 * library and resolve the global functions. Android's public loader owns
 * WSI, layers, instance dispatch and the system driver on this path.
 * Never call it to implement HMI, or pass it private HAL handles. */
#include <dlfcn.h>
#include <pthread.h>
#include <stdbool.h>
#include <vulkan/vulkan_core.h>

#ifdef __ANDROID__
#define MC7_PUBLIC_VK "/system/lib64/libvulkan.so"
#elif !defined(MC7_PUBLIC_VK)
#define MC7_PUBLIC_VK "libvulkan.so.1"
#endif

struct mc7_public_api {
    PFN_vkGetInstanceProcAddr gipa;
    PFN_vkGetDeviceProcAddr gdpa;
    PFN_vkCreateInstance create;
    PFN_vkEnumerateInstanceExtensionProperties extensions;
    PFN_vkEnumerateInstanceLayerProperties layers;
    PFN_vkEnumerateInstanceVersion version;
};
static struct mc7_public_api mc7_public;
static pthread_once_t mc7_public_once=PTHREAD_ONCE_INIT;
static _Thread_local bool mc7_in_public;

static void mc7_resolve_public(void){
    void *h=dlopen(MC7_PUBLIC_VK,RTLD_LOCAL|RTLD_NOW);
    if(!h)return;
    Dl_info self={0},owner={0};
    void *entry=dlsym(h,"vkGetInstanceProcAddr");
    if(!entry||!dladdr(&mc7_public,&self)||!dladdr(entry,&owner)||
       self.dli_fbase==owner.dli_fbase){
        dlclose(h);
        return;
    }
    struct mc7_public_api api={
        .gipa=(PFN_vkGetInstanceProcAddr)entry,
        .gdpa=(PFN_vkGetDeviceProcAddr)dlsym(h,"vkGetDeviceProcAddr"),
        .create=(PFN_vkCreateInstance)dlsym(h,"vkCreateInstance"),
        .extensions=(PFN_vkEnumerateInstanceExtensionProperties)dlsym(h,"vkEnumerateInstanceExtensionProperties"),
        .layers=(PFN_vkEnumerateInstanceLayerProperties)dlsym(h,"vkEnumerateInstanceLayerProperties"),
        .version=(PFN_vkEnumerateInstanceVersion)dlsym(h,"vkEnumerateInstanceVersion")
    };
    if(!api.gdpa||!api.create||!api.extensions||!api.layers){
        dlclose(h);
        return;
    }
    /* The caller may keep function pointers for the life of the process. */
    mc7_public=api;
}
static bool mc7_public_begin(void){
    if(mc7_in_public)return false;
    mc7_in_public=true;
    pthread_once(&mc7_public_once,mc7_resolve_public);
    if(mc7_public.gipa)return true;
    mc7_in_public=false;
    return false;
}
#define MC7_PUBLIC_ENTRY __attribute__((visibility("default"))) VKAPI_ATTR
MC7_PUBLIC_ENTRY PFN_vkVoidFunction VKAPI_CALL vkGetInstanceProcAddr(VkInstance inst,const char *name){
    if(!name||!mc7_public_begin())return NULL;
    PFN_vkVoidFunction p=mc7_public.gipa(inst,name);
    mc7_in_public=false;
    return p;
}
MC7_PUBLIC_ENTRY PFN_vkVoidFunction VKAPI_CALL vkGetDeviceProcAddr(VkDevice dev,const char *name){
    if(!dev||!name||!mc7_public_begin())return NULL;
    PFN_vkVoidFunction p=mc7_public.gdpa(dev,name);
    mc7_in_public=false;
    return p;
}
MC7_PUBLIC_ENTRY VkResult VKAPI_CALL vkCreateInstance(const VkInstanceCreateInfo *ci,
    const VkAllocationCallbacks *alloc,VkInstance *out){
    if(!ci||!out||!mc7_public_begin())return VK_ERROR_INITIALIZATION_FAILED;
    VkResult r=mc7_public.create(ci,alloc,out);
    mc7_in_public=false;
    return r;
}
MC7_PUBLIC_ENTRY VkResult VKAPI_CALL vkEnumerateInstanceExtensionProperties(
    const char *layer,uint32_t *count,VkExtensionProperties *props){
    if(!count||!mc7_public_begin())return VK_ERROR_INITIALIZATION_FAILED;
    VkResult r=mc7_public.extensions(layer,count,props);
    mc7_in_public=false;
    return r;
}
MC7_PUBLIC_ENTRY VkResult VKAPI_CALL vkEnumerateInstanceLayerProperties(
    uint32_t *count,VkLayerProperties *props){
    if(!count||!mc7_public_begin())return VK_ERROR_INITIALIZATION_FAILED;
    VkResult r=mc7_public.layers(count,props);
    mc7_in_public=false;
    return r;
}
MC7_PUBLIC_ENTRY VkResult VKAPI_CALL vkEnumerateInstanceVersion(uint32_t *out){
    if(!out||!mc7_public_begin())return VK_ERROR_INITIALIZATION_FAILED;
    VkResult r=VK_SUCCESS;
    if(mc7_public.version)r=mc7_public.version(out);
    else *out=VK_API_VERSION_1_0;
    mc7_in_public=false;
    return r;
}
#undef MC7_PUBLIC_ENTRY
