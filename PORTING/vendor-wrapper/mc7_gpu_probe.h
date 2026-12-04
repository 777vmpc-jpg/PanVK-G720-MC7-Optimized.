/* SPDX-License-Identifier: MIT
 * Record device address queries without modifying the native result.
 */
static atomic_uint bda_queries;
static bool nx_compat_mode(void);
static VKAPI_ATTR VkDeviceAddress VKAPI_CALL bridge_bda(VkDevice dev,const VkBufferDeviceAddressInfo *info)
{
    PFN_vkGetBufferDeviceAddress fn=(PFN_vkGetBufferDeviceAddress)vendor_device_proc(dev,"vkGetBufferDeviceAddress");
    if(!fn)fn=(PFN_vkGetBufferDeviceAddress)vendor_device_proc(dev,"vkGetBufferDeviceAddressKHR");
    if(!fn)return 0;
    VkDeviceAddress addr=fn(dev,info);
    unsigned n=atomic_fetch_add(&bda_queries,1)+1;
    if(nx_compat_mode()&&info&&info->buffer){
        PFN_vkGetBufferMemoryRequirements req=(PFN_vkGetBufferMemoryRequirements)vendor_device_proc(dev,"vkGetBufferMemoryRequirements");
        VkMemoryRequirements mr={0};if(req)req(dev,info->buffer,&mr);
        const uint64_t fault=0x60cdb8d000ull;
        bool near=addr&&addr<=fault&&fault-addr<mr.size;
        if(n<=24||near||!addr)LOGI("R19 BDA query=%u buffer=%p address=0x%llx requirement=%llu historical_fault_inside=%d",n,(void *)(uintptr_t)info->buffer,(unsigned long long)addr,(unsigned long long)mr.size,near);
    }
    return addr;
}
