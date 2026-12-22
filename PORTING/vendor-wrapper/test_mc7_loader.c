/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "mc7_p1_host.h"
#include <assert.h>
#include <dlfcn.h>
#include <pthread.h>
#include <vulkan/vulkan_core.h>
#define RESOLVE(var,t,from) PFN_##t var=(PFN_##t)(from);assert(var)
#define GLOBAL(var,t) RESOLVE(var,t,dlsym(lib,#t))
#define INSTANCE(var,t) RESOLVE(var,t,get(inst,#t))

static void check_routes(void){
    const char *native[]={"com.example.emulator","org.example.port:game","dev.recomp",
        "org.nxnative.recomp","com.peanuts.port","dev.peanuts.androidtest","",NULL};
    for(unsigned i=0;i<sizeof(native)/sizeof(*native);i++){
        const char *p=native[i];
        assert(mc7_use_vendor_dispatch(mc7_nx_package(p),p30_mali_package(p),mc7_core2_candidate(p),false));
    }
    assert(mc7_nx_package("dev.peanuts.android.test:game"));
    assert(mc7_nx_package("dev.nxnative.android.peanuts:game"));
    assert(mc7_nx_package("dev.nxnative.peanutmali.mc7"));
    assert(!mc7_nx_package("dev.nxnative.peanutmali.gpt"));
    assert(!mc7_nx_package("dev.peanuts.app:game"));
    for(unsigned n=1;n<16;n++)
        assert(!mc7_use_vendor_dispatch(n&1,n&2,n&4,n&8));
}
static PFN_vkEnumerateInstanceVersion version;
static void *worker(void *unused){
    (void)unused;
    uint32_t v=0;
    for(unsigned i=0;i<32;i++)assert(version(&v)==VK_SUCCESS&&v>=VK_API_VERSION_1_0);
    return NULL;
}
static void run_device(PFN_vkGetInstanceProcAddr get,PFN_vkGetDeviceProcAddr gdpa,
                       PFN_vkCreateInstance create){
    VkInstanceCreateInfo ci={.sType=VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    VkInstance inst=VK_NULL_HANDLE;
    assert(create(&ci,NULL,&inst)==VK_SUCCESS&&inst);
    INSTANCE(physical,vkEnumeratePhysicalDevices);
    INSTANCE(queues,vkGetPhysicalDeviceQueueFamilyProperties);
    INSTANCE(make,vkCreateDevice);
    INSTANCE(destroy,vkDestroyInstance);
    uint32_t count=0;
    assert(physical(inst,&count,NULL)==VK_SUCCESS&&count);
    VkPhysicalDevice *p=calloc(count,sizeof(*p));assert(p);
    assert(physical(inst,&count,p)==VK_SUCCESS&&count);
    uint32_t n=0;
    queues(p[0],&n,NULL);assert(n);
    VkQueueFamilyProperties *props=calloc(n,sizeof(*props));assert(props);
    queues(p[0],&n,props);
    uint32_t idx=0;
    while(idx<n&&!(props[idx].queueFlags&VK_QUEUE_GRAPHICS_BIT))idx++;
    assert(idx<n);
    float priority=1.0f;
    VkDeviceQueueCreateInfo q={.sType=VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
        .queueFamilyIndex=idx,.queueCount=1,.pQueuePriorities=&priority};
    VkDeviceCreateInfo info={.sType=VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
        .queueCreateInfoCount=1,.pQueueCreateInfos=&q};
    VkDevice dev[2];
    for(unsigned i=0;i<2;i++)assert(make(p[0],&info,NULL,&dev[i])==VK_SUCCESS);
    for(unsigned i=0;i<2;i++){
        assert(!gdpa(dev[i],"vkNoSuchFunctionMC7"));
        RESOLVE(queue,vkGetDeviceQueue,gdpa(dev[i],"vkGetDeviceQueue"));
        RESOLVE(wait,vkQueueWaitIdle,gdpa(dev[i],"vkQueueWaitIdle"));
        RESOLVE(close_device,vkDestroyDevice,gdpa(dev[i],"vkDestroyDevice"));
        VkQueue handle=VK_NULL_HANDLE;
        queue(dev[i],idx,0,&handle);
        assert(handle&&wait(handle)==VK_SUCCESS);
        close_device(dev[i],NULL);
    }
    free(props);free(p);destroy(inst,NULL);
}
int main(int argc,char **argv){
    assert(argc==3);
    check_routes();
    void *lib=dlopen(argv[1],RTLD_NOW|RTLD_LOCAL);assert(lib);
    GLOBAL(get,vkGetInstanceProcAddr);
    GLOBAL(gdpa,vkGetDeviceProcAddr);
    GLOBAL(create,vkCreateInstance);
    GLOBAL(ext,vkEnumerateInstanceExtensionProperties);
    GLOBAL(layers,vkEnumerateInstanceLayerProperties);
    version=(PFN_vkEnumerateInstanceVersion)dlsym(lib,"vkEnumerateInstanceVersion");
    assert(version);
    uint32_t n=0;
    assert(!get(VK_NULL_HANDLE,NULL)&&!gdpa(VK_NULL_HANDLE,"vkCreateBuffer"));
    if(!strcmp(argv[2],"reject")){
        assert(!get(VK_NULL_HANDLE,"vkCreateInstance"));
        assert(version(&n)==VK_ERROR_INITIALIZATION_FAILED);
        assert(ext(NULL,&n,NULL)==VK_ERROR_INITIALIZATION_FAILED);
        assert(layers(&n,NULL)==VK_ERROR_INITIALIZATION_FAILED);
        puts("PASS invalid loader rejected");
    }else{
        pthread_t threads[8];
        for(unsigned i=0;i<8;i++)assert(!pthread_create(&threads[i],NULL,worker,NULL));
        for(unsigned i=0;i<8;i++)assert(!pthread_join(threads[i],NULL));
        assert(get(VK_NULL_HANDLE,"vkCreateInstance"));
        assert(!get(VK_NULL_HANDLE,"vkNoSuchFunctionMC7"));
        assert(layers(&n,NULL)==VK_SUCCESS);
        if(!strcmp(argv[2],"full")){
            assert(ext(NULL,&n,NULL)==VK_SUCCESS);
            run_device(get,gdpa,create);
            puts("PASS public Vulkan loader, instance and 2 independent logical devices");
        }
        puts("PASS application isolation and concurrent initialization");
    }
    dlclose(lib);
    return 0;
}
