#!/usr/bin/env python3
"""MC7 Android release-image diagnostic: consume waits, finish queue, return a signaled native fence."""
from pathlib import Path
import sys

p = Path(sys.argv[1]) / "src/vulkan/runtime/vk_android.c"
s = p.read_text()
marker = "vk_common_QueueSignalReleaseImageANDROID(VkQueue _queue,"
assert s.count(marker) == 1
a, b = s.split(marker, 1)
old = """   VkResult result;

   if (waitSemaphoreCount == 0) {"""
new = """   VkResult result;

   /* Android's native-buffer contract permits fd=-1 only once all waits
    * have completed and the queue is idle. On the MC7, avoid the KCPU
    * sync_file export path while diagnosing present error -13.
    * Never retry already consumed binary semaphores or mask device loss. */
   if (device->physical->properties.driverID == VK_DRIVER_ID_MESA_PANVK &&
       !strcmp(device->physical->properties.deviceName, "Mali-G720 MC7")) {
      if (waitSemaphoreCount) {
         STACK_ARRAY(VkSemaphoreSubmitInfo, mc7_waits, waitSemaphoreCount);
         for (uint32_t i = 0; i < waitSemaphoreCount; i++) {
            mc7_waits[i] = (VkSemaphoreSubmitInfo) {
               .sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO,
               .semaphore = pWaitSemaphores[i],
               .stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
            };
         }
         const VkSubmitInfo2 mc7_submit = {
            .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO_2,
            .waitSemaphoreInfoCount = waitSemaphoreCount,
            .pWaitSemaphoreInfos = mc7_waits,
         };
         result = device->dispatch_table.QueueSubmit2(_queue, 1, &mc7_submit,
                                                       VK_NULL_HANDLE);
         STACK_ARRAY_FINISH(mc7_waits);
         if (result != VK_SUCCESS)
            return result;
      }
      result = device->dispatch_table.QueueWaitIdle(_queue);
      if (result != VK_SUCCESS)
         return result;
      *pNativeFenceFd = -1;
      return VK_SUCCESS;
   }

   if (waitSemaphoreCount == 0) {"""
if b.count(old) != 1:
    raise SystemExit("R96 Android release-image anchor mismatch")
p.write_text(a + marker + b.replace(old, new, 1))
print("R96: MC7-only native release-image queue completion path applied")
