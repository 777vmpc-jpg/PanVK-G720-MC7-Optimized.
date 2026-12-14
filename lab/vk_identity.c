/* Identity check only; never certifies the bridge or game performance. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vulkan/vulkan.h>
int main(int argc,char **argv){
    if(argc!=2||(strcmp(argv[1],"software")&&strcmp(argv[1],"mali")))return 2;
    VkApplicationInfo ai={.sType=VK_STRUCTURE_TYPE_APPLICATION_INFO,.apiVersion=VK_API_VERSION_1_2};
    VkInstanceCreateInfo ci={.sType=VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,.pApplicationInfo=&ai};
    VkInstance instance;
    if(vkCreateInstance(&ci,NULL,&instance)!=VK_SUCCESS)return 3;
    uint32_t n=0;
    int rc=4;
    if(vkEnumeratePhysicalDevices(instance,&n,NULL)!=VK_SUCCESS||n!=1){
        fprintf(stderr,"Expected exactly one selected Vulkan device, got %u\n",n);
        goto done;
    }
    VkPhysicalDevice dev;
    if(vkEnumeratePhysicalDevices(instance,&n,&dev)!=VK_SUCCESS)goto done;
    VkPhysicalDeviceDriverProperties dp={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES};
    VkPhysicalDeviceProperties2 p={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2,.pNext=&dp};
    vkGetPhysicalDeviceProperties2(dev,&p);
    printf("device=%s vendor=0x%x driverID=%d driver=%s type=%d\n",p.properties.deviceName,
           p.properties.vendorID,dp.driverID,dp.driverName,p.properties.deviceType);
    if(!strcmp(argv[1],"software"))
        rc=(p.properties.deviceType==VK_PHYSICAL_DEVICE_TYPE_CPU&&dp.driverID==VK_DRIVER_ID_MESA_LLVMPIPE)?0:5;
    else
        rc=(p.properties.vendorID==0x13b5&&dp.driverID==VK_DRIVER_ID_ARM_PROPRIETARY&&strstr(p.properties.deviceName,"G720")&&p.properties.deviceType!=VK_PHYSICAL_DEVICE_TYPE_CPU)?0:5;
done:
    vkDestroyInstance(instance,NULL);
    return rc;
}
