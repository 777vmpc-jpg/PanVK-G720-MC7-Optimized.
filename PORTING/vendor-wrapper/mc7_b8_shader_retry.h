#pragma once
/* A failed optional shader transformation can fall back to the original
 * only when the failure is not terminal. Repeating allocations on OOM
 * or dispatching more work after device loss cannot repair the failure. */
#include <stdbool.h>
#include <vulkan/vulkan.h>
static inline bool mc7_b8_shader_retry(VkResult r){
    return r!=VK_SUCCESS&&r!=VK_ERROR_DEVICE_LOST&&
        r!=VK_ERROR_OUT_OF_HOST_MEMORY&&r!=VK_ERROR_OUT_OF_DEVICE_MEMORY;
}
