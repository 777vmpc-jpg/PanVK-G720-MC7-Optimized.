#ifdef FC27_VK_HOST_TEST
#include <iostream>
#else
#include <jni.h>
#endif
#include <vulkan/vulkan.h>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace {
struct Resources {
    VkInstance instance{};
    VkDevice device{};
    VkBuffer buffer{};
    VkDeviceMemory memory{};
    VkCommandPool pool{};
    void* mapped{};
    ~Resources() {
        if (device) {
            if (mapped) vkUnmapMemory(device, memory);
            if (pool) vkDestroyCommandPool(device, pool, nullptr);
            if (buffer) vkDestroyBuffer(device, buffer, nullptr);
            if (memory) vkFreeMemory(device, memory, nullptr);
            vkDestroyDevice(device, nullptr);
        }
        if (instance) vkDestroyInstance(instance, nullptr);
    }
};
std::string fail(const char* stage, VkResult code) {
    return std::string("Vulkan: ") + stage + " falhou (" + std::to_string(code) + ").";
}
std::string smoke(uint32_t value) {
    constexpr VkDeviceSize bytes = 256;
    Resources r;
    VkApplicationInfo info{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    info.pApplicationName = "FC27 independent diagnostic";
    info.apiVersion = VK_API_VERSION_1_0;
    VkInstanceCreateInfo ic{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    ic.pApplicationInfo = &info;
    VkResult rc = vkCreateInstance(&ic, nullptr, &r.instance);
    if (rc != VK_SUCCESS) return fail("vkCreateInstance", rc);
    uint32_t n = 0;
    rc = vkEnumeratePhysicalDevices(r.instance, &n, nullptr);
    if (rc != VK_SUCCESS) return fail("vkEnumeratePhysicalDevices", rc);
    if (!n) return "Vulkan: nenhuma GPU detectada.";
    std::vector<VkPhysicalDevice> devices(n);
    rc = vkEnumeratePhysicalDevices(r.instance, &n, devices.data());
    if (rc != VK_SUCCESS) return fail("vkEnumeratePhysicalDevices", rc);

    VkPhysicalDevice selected{};
    VkPhysicalDeviceProperties props{};
    uint32_t family = 0;
    for (uint32_t index = 0; index < n; ++index) {
        auto physical = devices[index];
        uint32_t count = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(physical, &count, nullptr);
        std::vector<VkQueueFamilyProperties> qs(count);
        vkGetPhysicalDeviceQueueFamilyProperties(physical, &count, qs.data());
        for (uint32_t i = 0; i < count; ++i) {
            if (!qs[i].queueCount || !(qs[i].queueFlags & VK_QUEUE_GRAPHICS_BIT)) continue;
            VkPhysicalDeviceProperties candidate{};
            vkGetPhysicalDeviceProperties(physical, &candidate);
            if (!selected || (props.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU &&
                              candidate.deviceType != VK_PHYSICAL_DEVICE_TYPE_CPU)) {
                selected = physical;
                props = candidate;
                family = i;
            }
            break;
        }
    }
    if (!selected) return "Vulkan: nenhuma fila gráfica.";
    float priority = 1;
    VkDeviceQueueCreateInfo q{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    q.queueFamilyIndex = family; q.queueCount = 1; q.pQueuePriorities = &priority;
    VkDeviceCreateInfo dc{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    dc.queueCreateInfoCount = 1; dc.pQueueCreateInfos = &q;
    rc = vkCreateDevice(selected, &dc, nullptr, &r.device);
    if (rc != VK_SUCCESS) return fail("vkCreateDevice", rc);

    VkBufferCreateInfo bc{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bc.size = bytes; bc.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    bc.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    rc = vkCreateBuffer(r.device, &bc, nullptr, &r.buffer);
    if (rc != VK_SUCCESS) return fail("vkCreateBuffer", rc);
    VkMemoryRequirements req{};
    vkGetBufferMemoryRequirements(r.device, r.buffer, &req);
    VkPhysicalDeviceMemoryProperties mem{};
    vkGetPhysicalDeviceMemoryProperties(selected, &mem);
    uint32_t type = VK_MAX_MEMORY_TYPES;
    for (uint32_t i = 0; i < mem.memoryTypeCount; ++i) {
        if ((req.memoryTypeBits & (uint32_t{1} << i)) &&
            (mem.memoryTypes[i].propertyFlags & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT)) {
            type = i;
            if (mem.memoryTypes[i].propertyFlags & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT) break;
        }
    }
    if (type == VK_MAX_MEMORY_TYPES) return "Vulkan: memória legível pela CPU não disponível.";
    VkMemoryAllocateInfo ma{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ma.allocationSize = req.size; ma.memoryTypeIndex = type;
    rc = vkAllocateMemory(r.device, &ma, nullptr, &r.memory);
    if (rc != VK_SUCCESS) return fail("vkAllocateMemory", rc);
    rc = vkBindBufferMemory(r.device, r.buffer, r.memory, 0);
    if (rc != VK_SUCCESS) return fail("vkBindBufferMemory", rc);

    VkCommandPoolCreateInfo pc{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    pc.queueFamilyIndex = family;
    rc = vkCreateCommandPool(r.device, &pc, nullptr, &r.pool);
    if (rc != VK_SUCCESS) return fail("vkCreateCommandPool", rc);
    VkCommandBufferAllocateInfo ca{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    ca.commandPool = r.pool; ca.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY; ca.commandBufferCount = 1;
    VkCommandBuffer cmd{};
    rc = vkAllocateCommandBuffers(r.device, &ca, &cmd);
    if (rc != VK_SUCCESS) return fail("vkAllocateCommandBuffers", rc);
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    rc = vkBeginCommandBuffer(cmd, &bi);
    if (rc != VK_SUCCESS) return fail("vkBeginCommandBuffer", rc);
    vkCmdFillBuffer(cmd, r.buffer, 0, bytes, value);
    VkMemoryBarrier barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT; barrier.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0,
                         1, &barrier, 0, nullptr, 0, nullptr);
    rc = vkEndCommandBuffer(cmd);
    if (rc != VK_SUCCESS) return fail("vkEndCommandBuffer", rc);
    VkQueue queue{};
    vkGetDeviceQueue(r.device, family, 0, &queue);
    VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    submit.commandBufferCount = 1; submit.pCommandBuffers = &cmd;
    rc = vkQueueSubmit(queue, 1, &submit, VK_NULL_HANDLE);
    if (rc != VK_SUCCESS) return fail("vkQueueSubmit", rc);
    rc = vkQueueWaitIdle(queue);
    if (rc != VK_SUCCESS) return fail("vkQueueWaitIdle", rc);
    rc = vkMapMemory(r.device, r.memory, 0, VK_WHOLE_SIZE, 0, &r.mapped);
    if (rc != VK_SUCCESS) return fail("vkMapMemory", rc);
    if (!(mem.memoryTypes[type].propertyFlags & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)) {
        VkMappedMemoryRange region{VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE};
        region.memory = r.memory; region.size = VK_WHOLE_SIZE;
        rc = vkInvalidateMappedMemoryRanges(r.device, 1, &region);
        if (rc != VK_SUCCESS) return fail("vkInvalidateMappedMemoryRanges", rc);
    }
    for (size_t i = 0; i < bytes; i += sizeof(value)) {
        uint32_t word = 0;
        std::memcpy(&word, static_cast<const char*>(r.mapped) + i, sizeof(word));
        if (word != value) return "Vulkan: dados gravados e lidos não conferem.";
    }
    return std::string("Vulkan: teste de escrita e leitura OK em ") + props.deviceName
        + ". Nenhum shader ou comando NVN do jogo foi executado.";
}
}
#ifdef FC27_VK_HOST_TEST
int main() {
    const auto result = smoke(42);
    std::cout << result << '\n';
    return result.find("teste de escrita e leitura OK") == std::string::npos;
}
#else
extern "C" JNIEXPORT jstring JNICALL
Java_mc7_fc27_MainActivity_runVulkanSmoke(JNIEnv* env, jclass, jint value) {
    try {
        auto result = smoke(static_cast<uint32_t>(value));
        return env->NewStringUTF(result.c_str());
    } catch (...) {
        return env->NewStringUTF("Vulkan: falha ao preparar o teste.");
    }
}
#endif
