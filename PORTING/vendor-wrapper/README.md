# MC7 vendor Vulkan wrapper — source audit

Target: Mali-G720 MC7, MT6899, Android ARM64; retain the phone's installed ARM driver. No APK, root, system modification or redistribution of vendor binaries.

## Pinned reference
- https://github.com/leegao/bionic-vulkan-wrapper/tree/3abf48704a4d9303967a0811c0dc8ff8567d613b
- src/vulkan/wrapper/wrapper_instance.c opens /system/lib64/libvulkan.so by default and exports vk_icdGetInstanceProcAddr.
- src/vulkan/wrapper/wrapper_device_memory.c implements placed mapping via DMA-BUF/AHardwareBuffer, including MAP_FIXED and reserve-unmap; audit offset, length, alignment, coherency and allocation lifetime before enabling.
- src/vulkan/wrapper/meson.build builds BCn compute shaders and links SPIRV-Tools.
- https://github.com/igawa6/peanuts-native/tree/main/dm/third_party/libadrenotools : custom driver loading uses an isolated Android Vulkan loader and replaces the HAL library.
- https://github.com/zolotvok/blobferry : reference for a vendor HAL bridge, but designed for Linux/glibc/libhybris, not a drop-in Android HAL.

## Acceptance gates
1. Build wrapper for Android AArch64 and verify HMI Android HAL export, SONAME and dynamic dependencies.
2. Ensure the downstream Vulkan loader resolves the actual vendor driver, not this wrapper; detect recursion and fail closed.
3. Verify Android WSI and dispatchable handles end-to-end with NXNative and BOTW Recomp.
4. Verify placed allocation, map/unmap/reserve/remap, CPU/GPU visibility and BC formats in real device tests before claiming support.
5. Generate custom-driver ZIP with meta.json only after compilation and ELF validation. Do not report a fabricated Vulkan version or extension.

Status: source audit only; HAL integration and runtime validation not complete. R16 is preserved on its own branch.

## R40 — NXNative replay-affinity experiment

R40 keeps the R39 ETC2/BC path, placed-memory validation, cache selection, upload batching, encoder batching, prewarm, chunking and 0.75 internal render-target scale unchanged. The only performance-profile change is a default `DM_VK_AFF_REPLAY=192` for NXNative commit `21d8242068b9`, allowing the replay worker to run on CPUs 6–7 on the MT6899 target. An explicit environment override is preserved.

This is an A/B scheduling experiment, not a guaranteed FPS improvement or a CPU-frequency lock. Compare the same TOTK save/scene and settings against R39. Check the `thread placement` line, `pace` recording time, replay-thread wait/preemption, GPU busy time, frame p50/p95 and dropped frames. If affinity is ignored, worse, or unstable, set `DM_VK_AFF_REPLAY=0` to restore host scheduling.

The R39 branch and package remain unchanged. R40 remains an experimental Vendor HAL bridge; it does not patch NXNative's internal image cache, PSO scheduler or replay implementation, and it is not the PanVK ICD.

## R41 — compressed textures and classic passes

Reference: TOTKDroid PR #100 (classic passes) and #112 (compressed alternatives). R41 uses NXNative's existing classic pass option, not copied TOTKDroid runtime code. It extends the existing pinned PanVK-derived ETC2/EAC GPU encoder to unsigned BC3/BC4/BC5, only after per-mode runtime compute probes, and fixes conservative scratch sizing for tight in-place regions. This is lossy transcoding, NOT the ASTC encoder from PR #112. Original BC1 stays supported, signed BC4/5 and other formats keep the decoded path. MC7_ETC_EXTENDED=0 disables new compressed formats; DM_VK_CLASSIC_RP=0 selects host dynamic passes. Transfer/readback restrictions remain. Tests do not prove visual equivalence; compare gameplay and performance. R40 affinity override removed, explicit user values preserved. PR #109/#114/#117/#107/#108/#110 require runtime-level work and are not ported.


## R42 — isolate R41's Mali crash

R41's TOTK run reached 59.5 FPS over the first 300 frames (GPU busy p50/p95 0.88/0.97 ms; 1 dropped frame), but crashed at frame 415 with SIGSEGV in `libGLES_mali.so+0x90c850`, reading address `0x10`. Immediately before the fault, NXNative was downscaling mixed render targets from 240x135 back to 320x180 under the forced `DM_RES_SCALE=0.75` path. This is a strong correlation, not proof of root cause.

R42 removes the bridge's automatic `DM_RES_SCALE=0.75` and automatic `DM_VK_CLASSIC_RP=1` defaults. Explicit user settings are preserved. The goal is a controlled stability run at native render-target resolution while retaining the GPU-probed BC1/BC3/BC4/BC5 ETC2/EAC experiment and its per-mode runtime gates. If the crash persists without resolution scaling and forced classic passes, investigate the ETC upload/command recording path next. The 59.5 FPS result is capped at 60 and does not prove an uncapped performance gain.
