// SPDX-License-Identifier: GPL-3.0-or-later
SD_R(QueuePresentKHR,0,1,
    (VkQueue queue, const VkPresentInfoKHR* pPresentInfo),
    (queue, pPresentInfo))
SD_R(BeginCommandBuffer,0,1,
    (VkCommandBuffer commandBuffer, const VkCommandBufferBeginInfo* pBeginInfo),
    (commandBuffer, pBeginInfo))
#if MC7_SPLIT == 1
SD_R(QueueSubmit,0,submitCount,
    (VkQueue queue, uint32_t submitCount, const VkSubmitInfo* pSubmits, VkFence fence),
    (queue, submitCount, pSubmits, fence))
SD_R(QueueSubmit2,0,submitCount,
    (VkQueue                           queue, uint32_t                            submitCount, const VkSubmitInfo2*              pSubmits, VkFence           fence),
    (queue, submitCount, pSubmits, fence))
SD_R(QueueSubmit2KHR,0,submitCount,
    (VkQueue                           queue, uint32_t                            submitCount, const VkSubmitInfo2*              pSubmits, VkFence           fence),
    (queue, submitCount, pSubmits, fence))
SD_R(WaitForFences,0,fenceCount,
    (VkDevice device, uint32_t fenceCount, const VkFence* pFences, VkBool32 waitAll, uint64_t timeout),
    (device, fenceCount, pFences, waitAll, timeout))
SD_R(WaitSemaphores,0,1,
    (VkDevice device, const VkSemaphoreWaitInfo* pWaitInfo, uint64_t timeout),
    (device, pWaitInfo, timeout))
SD_R(WaitSemaphoresKHR,0,1,
    (VkDevice device, const VkSemaphoreWaitInfo* pWaitInfo, uint64_t timeout),
    (device, pWaitInfo, timeout))
SD_R(AcquireNextImageKHR,0,1,
    (VkDevice device, VkSwapchainKHR swapchain, uint64_t timeout, VkSemaphore semaphore, VkFence fence, uint32_t* pImageIndex),
    (device, swapchain, timeout, semaphore, fence, pImageIndex))
SD_R(AcquireNextImage2KHR,0,1,
    (VkDevice device, const VkAcquireNextImageInfoKHR* pAcquireInfo, uint32_t* pImageIndex),
    (device, pAcquireInfo, pImageIndex))
SD_R(QueueWaitIdle,0,1,
    (VkQueue queue),
    (queue))
SD_R(DeviceWaitIdle,0,1,
    (VkDevice device),
    (device))
SD_R(EndCommandBuffer,0,1,
    (VkCommandBuffer commandBuffer),
    (commandBuffer))
SD_V(CmdDraw,127,vertexCount,
    (VkCommandBuffer commandBuffer, uint32_t vertexCount, uint32_t instanceCount, uint32_t firstVertex, uint32_t firstInstance),
    (commandBuffer, vertexCount, instanceCount, firstVertex, firstInstance))
SD_V(CmdDrawIndexed,127,indexCount,
    (VkCommandBuffer commandBuffer, uint32_t indexCount, uint32_t instanceCount, uint32_t firstIndex, int32_t vertexOffset, uint32_t firstInstance),
    (commandBuffer, indexCount, instanceCount, firstIndex, vertexOffset, firstInstance))
SD_V(CmdDrawIndirect,127,drawCount,
    (VkCommandBuffer commandBuffer, VkBuffer buffer, VkDeviceSize offset, uint32_t drawCount, uint32_t stride),
    (commandBuffer, buffer, offset, drawCount, stride))
SD_V(CmdDrawIndexedIndirect,127,drawCount,
    (VkCommandBuffer commandBuffer, VkBuffer buffer, VkDeviceSize offset, uint32_t drawCount, uint32_t stride),
    (commandBuffer, buffer, offset, drawCount, stride))
SD_V(CmdDispatch,127,(uint64_t)groupCountX*groupCountY*groupCountZ,
    (VkCommandBuffer commandBuffer, uint32_t groupCountX, uint32_t groupCountY, uint32_t groupCountZ),
    (commandBuffer, groupCountX, groupCountY, groupCountZ))
SD_V(CmdPipelineBarrier,127,1,
    (VkCommandBuffer commandBuffer, VkPipelineStageFlags srcStageMask, VkPipelineStageFlags dstStageMask, VkDependencyFlags dependencyFlags, uint32_t memoryBarrierCount, const VkMemoryBarrier* pMemoryBarriers, uint32_t bufferMemoryBarrierCount, const VkBufferMemoryBarrier* pBufferMemoryBarriers, uint32_t imageMemoryBarrierCount, const VkImageMemoryBarrier* pImageMemoryBarriers),
    (commandBuffer, srcStageMask, dstStageMask, dependencyFlags, memoryBarrierCount, pMemoryBarriers, bufferMemoryBarrierCount, pBufferMemoryBarriers, imageMemoryBarrierCount, pImageMemoryBarriers))
SD_V(CmdPipelineBarrier2,127,1,
    (VkCommandBuffer                   commandBuffer, const VkDependencyInfo*                             pDependencyInfo),
    (commandBuffer, pDependencyInfo))
SD_V(CmdPipelineBarrier2KHR,127,1,
    (VkCommandBuffer                   commandBuffer, const VkDependencyInfo*                             pDependencyInfo),
    (commandBuffer, pDependencyInfo))
#else
SD_R(CreateGraphicsPipelines,0,createInfoCount,
    (VkDevice device, VkPipelineCache pipelineCache, uint32_t createInfoCount, const VkGraphicsPipelineCreateInfo* pCreateInfos, const VkAllocationCallbacks* pAllocator, VkPipeline* pPipelines),
    (device, pipelineCache, createInfoCount, pCreateInfos, pAllocator, pPipelines))
SD_R(CreateComputePipelines,0,createInfoCount,
    (VkDevice device, VkPipelineCache pipelineCache, uint32_t createInfoCount, const VkComputePipelineCreateInfo* pCreateInfos, const VkAllocationCallbacks* pAllocator, VkPipeline* pPipelines),
    (device, pipelineCache, createInfoCount, pCreateInfos, pAllocator, pPipelines))
SD_R(CreateShaderModule,0,pCreateInfo->codeSize,
    (VkDevice device, const VkShaderModuleCreateInfo* pCreateInfo, const VkAllocationCallbacks* pAllocator, VkShaderModule* pShaderModule),
    (device, pCreateInfo, pAllocator, pShaderModule))
SD_R(CreatePipelineCache,0,pCreateInfo->initialDataSize,
    (VkDevice device, const VkPipelineCacheCreateInfo* pCreateInfo, const VkAllocationCallbacks* pAllocator, VkPipelineCache* pPipelineCache),
    (device, pCreateInfo, pAllocator, pPipelineCache))
SD_R(GetPipelineCacheData,0,1,
    (VkDevice device, VkPipelineCache pipelineCache, size_t* pDataSize, void* pData),
    (device, pipelineCache, pDataSize, pData))
SD_R(AllocateMemory,0,pAllocateInfo->allocationSize,
    (VkDevice device, const VkMemoryAllocateInfo* pAllocateInfo, const VkAllocationCallbacks* pAllocator, VkDeviceMemory* pMemory),
    (device, pAllocateInfo, pAllocator, pMemory))
SD_V(FreeMemory,0,1,
    (VkDevice device, VkDeviceMemory memory, const VkAllocationCallbacks* pAllocator),
    (device, memory, pAllocator))
SD_R(CreateImage,0,(uint64_t)pCreateInfo->extent.width*pCreateInfo->extent.height*pCreateInfo->extent.depth,
    (VkDevice device, const VkImageCreateInfo* pCreateInfo, const VkAllocationCallbacks* pAllocator, VkImage* pImage),
    (device, pCreateInfo, pAllocator, pImage))
SD_R(CreateImageView,0,1,
    (VkDevice device, const VkImageViewCreateInfo* pCreateInfo, const VkAllocationCallbacks* pAllocator, VkImageView* pView),
    (device, pCreateInfo, pAllocator, pView))
SD_V(DestroyImage,0,1,
    (VkDevice device, VkImage image, const VkAllocationCallbacks* pAllocator),
    (device, image, pAllocator))
SD_R(CreateBuffer,0,pCreateInfo->size,
    (VkDevice device, const VkBufferCreateInfo* pCreateInfo, const VkAllocationCallbacks* pAllocator, VkBuffer* pBuffer),
    (device, pCreateInfo, pAllocator, pBuffer))
SD_V(DestroyBuffer,0,1,
    (VkDevice device, VkBuffer buffer, const VkAllocationCallbacks* pAllocator),
    (device, buffer, pAllocator))
SD_R(MapMemory,0,size,
    (VkDevice device, VkDeviceMemory memory, VkDeviceSize offset, VkDeviceSize size, VkMemoryMapFlags flags, void** ppData),
    (device, memory, offset, size, flags, ppData))
SD_R(FlushMappedMemoryRanges,0,memoryRangeCount,
    (VkDevice device, uint32_t memoryRangeCount, const VkMappedMemoryRange* pMemoryRanges),
    (device, memoryRangeCount, pMemoryRanges))
SD_R(AllocateDescriptorSets,0,pAllocateInfo->descriptorSetCount,
    (VkDevice device, const VkDescriptorSetAllocateInfo* pAllocateInfo, VkDescriptorSet* pDescriptorSets),
    (device, pAllocateInfo, pDescriptorSets))
SD_V(UpdateDescriptorSets,127,descriptorWriteCount,
    (VkDevice device, uint32_t descriptorWriteCount, const VkWriteDescriptorSet* pDescriptorWrites, uint32_t descriptorCopyCount, const VkCopyDescriptorSet* pDescriptorCopies),
    (device, descriptorWriteCount, pDescriptorWrites, descriptorCopyCount, pDescriptorCopies))
SD_V(CmdCopyBufferToImage,127,regionCount,
    (VkCommandBuffer commandBuffer, VkBuffer srcBuffer, VkImage dstImage, VkImageLayout dstImageLayout, uint32_t regionCount, const VkBufferImageCopy* pRegions),
    (commandBuffer, srcBuffer, dstImage, dstImageLayout, regionCount, pRegions))
SD_V(CmdCopyImage,127,regionCount,
    (VkCommandBuffer commandBuffer, VkImage srcImage, VkImageLayout srcImageLayout, VkImage dstImage, VkImageLayout dstImageLayout, uint32_t regionCount, const VkImageCopy* pRegions),
    (commandBuffer, srcImage, srcImageLayout, dstImage, dstImageLayout, regionCount, pRegions))
SD_V(CmdCopyBuffer,127,regionCount,
    (VkCommandBuffer commandBuffer, VkBuffer srcBuffer, VkBuffer dstBuffer, uint32_t regionCount, const VkBufferCopy* pRegions),
    (commandBuffer, srcBuffer, dstBuffer, regionCount, pRegions))
SD_V(CmdBlitImage,127,regionCount,
    (VkCommandBuffer commandBuffer, VkImage srcImage, VkImageLayout srcImageLayout, VkImage dstImage, VkImageLayout dstImageLayout, uint32_t regionCount, const VkImageBlit* pRegions, VkFilter filter),
    (commandBuffer, srcImage, srcImageLayout, dstImage, dstImageLayout, regionCount, pRegions, filter))
#endif
