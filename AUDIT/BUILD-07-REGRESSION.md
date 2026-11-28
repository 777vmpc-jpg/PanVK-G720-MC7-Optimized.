# Build 07 regression acceptance

Source: 0100F2C0115B6000-20261128-191407.log and digest, Build 06, NXNative 0.1.9, TOTK.

Readiness PASS, Vulkan 1.4.363, placed guest buffer map/remap PASS, dynamic vertex input available, swapchain created. Lines 563–565: vkWaitSemaphores -4, timeline 1, fence 2 not reached, submission 2/frame 1 with one draw and one clear/copy, zero skipped. Pipeline cache initially empty; 2354 prewarm keys. Root cause not established. Inspect CSF fault reporting, queue synchronization, descriptor and GPU address lifetime; do not mask device loss or falsely advertise features.

Acceptance: preserve placed maps, BC/ASTC, ARM64 and existing patches; verify first frame and sustained rendering in TOTK, character rendering in BOTW, and Kakarot regression. Record actual device results separately from successful compilation. No claim of runtime fix until tested.
