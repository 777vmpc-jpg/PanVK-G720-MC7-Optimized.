/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include "mc7_native_extensions.h"
int main(void){
    const char *names[1+P8_EXT_COUNT]={"VK_EXT_image_compression_control"};
    VkDeviceCreateInfo ci={.sType=VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,.enabledExtensionCount=1,.ppEnabledExtensionNames=names};
    bool available[P8_EXT_COUNT]={0};
    available[0]=true;available[3]=true;
    p8_add_exts(&ci,names,available);
    assert(ci.enabledExtensionCount==2);
    assert(p8_has_ext(&ci,"VK_EXT_pipeline_creation_feedback"));
    assert(!p8_has_ext(&ci,"VK_EXT_descriptor_buffer"));
    assert(!p8_has_ext(&ci,"VK_EXT_graphics_pipeline_library"));
    p8_add_exts(&ci,names,available);
    assert(ci.enabledExtensionCount==2);
    for(size_t i=0;i<P8_EXT_COUNT;i++)available[i]=true;
    p8_add_exts(&ci,names,available);
    assert(ci.enabledExtensionCount==P8_EXT_COUNT);
    assert(!p8_has_ext(&ci,"VK_KHR_push_descriptor"));
    VkPhysicalDeviceMaintenance6FeaturesKHR m={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MAINTENANCE_6_FEATURES_KHR};
    VkPhysicalDeviceFeatures2 f={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2,.pNext=&m};
    assert(p8_has_feature(&f,m.sType));
    assert(!p8_has_feature(&f,VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_IMAGE_COMPRESSION_CONTROL_FEATURES_EXT));
    assert(!p8_has_feature(NULL,m.sType));
    puts("P8 native extension selection: no duplicates, absent extensions excluded, feature chain checked");
    return 0;
}
