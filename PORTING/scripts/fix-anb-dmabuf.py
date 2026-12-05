#!/usr/bin/env python3
"""Swapchain images: find the dma-buf among the gralloc handle's fds.

vk_android_import_anb_memory() takes native_handle->data[0] as the dma-buf.
MediaTek's gralloc puts gralloc_extra first (data[1] is the dma-buf), so on
the MT6899 every vkCreateSwapchainKHR failed with
VK_ERROR_INVALID_EXTERNAL_HANDLE ("GetMemoryFdPropertiesKHR failed").
Same search as patches/android/008 does for AHBs: the first fd that is
seekable, non-empty and accepted by GetMemoryFdPropertiesKHR.
"""
from pathlib import Path

p = Path("source/work/mesa/src/vulkan/runtime/vk_android.c")
s = p.read_text()
old = """   int dma_buf_fd = anb->handle->data[0];

   /* Query image memory requirements for size and supported memory types */
   VkMemoryRequirements mem_reqs;
   device->dispatch_table.GetImageMemoryRequirements(
      (VkDevice)device, (VkImage)image, &mem_reqs);

   VkMemoryFdPropertiesKHR fd_props = {
      .sType = VK_STRUCTURE_TYPE_MEMORY_FD_PROPERTIES_KHR,
   };
   VkResult result = device->dispatch_table.GetMemoryFdPropertiesKHR(
      (VkDevice)device, VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT,
      dma_buf_fd, &fd_props);
   if (result != VK_SUCCESS) {
      mesa_loge("GetMemoryFdPropertiesKHR failed");
      return result;
   }
"""
new = """   int dma_buf_fd = -1;

   /* Query image memory requirements for size and supported memory types */
   VkMemoryRequirements mem_reqs;
   device->dispatch_table.GetImageMemoryRequirements(
      (VkDevice)device, (VkImage)image, &mem_reqs);

   VkMemoryFdPropertiesKHR fd_props = {
      .sType = VK_STRUCTURE_TYPE_MEMORY_FD_PROPERTIES_KHR,
   };
   VkResult result = VK_ERROR_INVALID_EXTERNAL_HANDLE;
   /* MediaTek gralloc: data[0] is gralloc_extra, the dma-buf follows. */
   for (int i = 0; i < anb->handle->numFds; i++) {
      int fd = anb->handle->data[i];
      struct stat st;
      if (fd < 0 || fstat(fd, &st) < 0)
         continue;
      off_t size = lseek(fd, 0, SEEK_END);
      lseek(fd, 0, SEEK_SET);
      if (size <= 0 || (uint64_t)size < mem_reqs.size)
         continue;
      result = device->dispatch_table.GetMemoryFdPropertiesKHR(
         (VkDevice)device, VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT,
         fd, &fd_props);
      if (result == VK_SUCCESS) {
         dma_buf_fd = fd;
         static int logged;
         if (!logged++)
            mesa_logi("[swapchain] ANB dma-buf is fd %d of %d (%lld bytes, image %llu)",
                      i, anb->handle->numFds, (long long)size,
                      (unsigned long long)mem_reqs.size);
         break;
      }
   }
   if (dma_buf_fd < 0) {
      mesa_loge("GetMemoryFdPropertiesKHR failed: no dma-buf among %d fds "
                "(image %llu bytes)", anb->handle->numFds,
                (unsigned long long)mem_reqs.size);
      for (int i = 0; i < anb->handle->numFds; i++) {
         int fd = anb->handle->data[i];
         off_t size = fd >= 0 ? lseek(fd, 0, SEEK_END) : -1;
         if (fd >= 0)
            lseek(fd, 0, SEEK_SET);
         mesa_loge("  fd %d = %d, size %lld", i, fd, (long long)size);
      }
      return result;
   }
"""
assert s.count(old) == 1, "anchor"
s = s.replace(old, new)
if "#include <sys/stat.h>" not in s:
    s = s.replace("#include <unistd.h>\n", "#include <unistd.h>\n#include <sys/stat.h>\n", 1)
p.write_text(s)
print("ANB dma-buf search in vk_android_import_anb_memory")
