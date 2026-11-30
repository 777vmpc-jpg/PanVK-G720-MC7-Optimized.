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


## R43 — pass-boundary replay chunking for Mali

R42's device run completed 3,421 frames and ended on application backgrounding (`window 0x0`, `graphics suspended`), with no SIGSEGV or GPU-lost event in the supplied log. Stability improved relative to R41's frame-415 crash, but the heavy TOTK scene remained slow: about 11–15 FPS; at frame 3368, GPU busy p50/p90 was 39.7/69.2 ms and replay recording was 41.5 ms/frame. The final replay summary reported about 4,439 draws, 178 render passes, 359 barriers and 15.3 command-buffer parts per frame. Texture preparation/uploads were near zero in the final pace window, so the steady-state bottleneck is the NVN-to-Vulkan replay plus GPU work, not texture upload.

The R42 bridge log also recorded 23,296 ETC2/EAC uploads across 2,184 images with zero rejected conversions. Its placed-map path completed 1,792 mappings, but the procmap query ioctl was denied (errno 13), leaving 0 fast hits and 1,792 /proc/self/maps fallbacks; cumulative validation time reached 6,232 ms. This is a startup/mapping optimization target, not the measured steady-state frame bottleneck. DMA-HEAP import returned -8; the working placed-map fallback was retained rather than bypassing its safety checks.

R43 preserves R42's native render-target scale, host-default render passes, ETC2/EAC gates, memory behavior and explicit user overrides. Its only performance-profile change is `DM_VK_CHUNK=150` with `DM_VK_CHUNK_PASS=0`: submit earlier at pass boundaries, but do not split an open render pass. The exact NXNative 0.1.9 source documents that an in-pass split stores and reloads render targets on a tiler. The 150-draw chunk matches the host's upstream default; disabling in-pass splits is our Mali-specific experiment, not an upstream default. Compare the same TOTK save/scene and settings against R42 using FPS, GPU busy p50/p90, replay recording time, draws, parts/frame and long-frame waits. No FPS gain is claimed until the device A/B test confirms it.

R43 remains an experimental Vendor HAL bridge forwarding to the installed Mali driver; it is not the PanVK ICD and does not modify NXNative's internal replay implementation.


## R44 — PR112 BC1 ASTC GPU experiment

R43 did not materially improve heavy-scene FPS. R44 ports the BC1 RGBA direct block encoding from [TOTKDroid PR #112](https://github.com/mamcjr/TOTKDroid/pull/112) into a 32-bit GPU compute shader, retaining alpha and sRGB handling. CI builds the pinned upstream fast/reference C encoder and generates 1024 golden blocks; the actual runtime shader must match all blocks and guards before any BC1 image is remapped. Native ASTC LDR support and per-image capabilities are checked. Optional UNORM8 decode uses VK_EXT_astc_decode_mode only for generated LDR UNORM ASTC views. BC1 ASTC doubles the bytes versus ETC2 RGB+A1; this is an experiment, not a guaranteed bandwidth improvement over R43. BC3/BC4/BC5 remain ETC2/EAC: their PR112 ASTC encoders are not yet GPU-ported. MC7_ASTC_BC1=0 restores R43 texture selection; MC7_ASTC_DECODE_MODE=0 disables the optional decode mode. Existing render scale, barriers, placed maps and host settings preserved. The native GPU test and FPS comparison remain pending.

PR112 reference: commit 235d8096d9f2e64338707322a15406bacc23bd5f, runtime/nvn/bc1_astc.c; MIT license (see PR112-LICENSE.txt).


## R45 — hybrid PR112 GPU port

R44 proved BC1 ASTC execution but did not materially improve FPS; BC1 ASTC doubles ETC2 storage. R45 adds the remaining PR112 unsigned BC3/4/5 GPU encoders (32-bit integer GLSL) with independent 1024-block golden probes for all four formats, separate in-place probes for BC3/5, and composed component swizzles for BC4/5. Default mask 0x48 selects ASTC BC3/5 only; BC1 ETC2 and BC4 EAC retain their 8-byte blocks. MC7_ASTC_MASK=0x5a requests all four; MC7_ASTC_MASK=0 restores compressed ETC2/EAC selection; MC7_ASTC=0 disables ASTC probes. MC7_ASTC_DECODE_MODE=0 disables optional UNORM8 decode. A failed mode probe or native capability check retains the prior format. Copy guards prevent raw copies across differing ASTC source semantics. No APK, no resolution reduction or synchronization weakening. Actual FPS, quality and device validation pending; this ports the encoder algorithm and compatible decode/swizzle logic, not TOTKDroid's NVN runtime.


## R46 — all PR112 ASTC formats, recording/upload overhead

User-requested A/B: select ASTC 4x4 for eligible unsigned BC1 RGBA, BC3, BC4 and BC5 (default mask 0x5a), keep per-format probe, swizzle, native capabilities and ETC2/EAC fallback. BC1/4 double compressed storage compared with ETC2/EAC, so pressure can regress. BC2/6H/7 and signed BC4/5 retain existing paths. Keep native render scale and memory safety. Positive command-buffer lookup uses thread-local cache with invalidation on command/pool/device destruction; Vulkan external synchronization is required. Merge source and scratch reuse dependencies without removing access scopes; use exact stripe sizing for same-size in-place conversion. Native ASTC allocation failure retries the previous compressed format. Exact NXNative 0.1.9 pace profiling samples 1/64 rather than 1/16 draws, keeping frame/GPU statistics and explicit settings. None of these changes guarantees improvement in host draw replay; runtime draw batching is not ported. MC7_ASTC_MASK=0x48 restores R45, 0x2 BC1 only, 0 ETC/EAC. Test on device before accepting.


## R47 — BC1 ASTC plus reduced recording and load overhead

R46 all-ASTC did not show a consistent advantage in heavy gameplay. Use BC1 ASTC 4x4 (mask 0x2), BC3 ETC2 RGBA8, BC4 EAC R11, BC5 EAC RG11 by default. All PR112 encoder code remains; MC7_ASTC_MASK=0x5a runs all four, 0x48 restores R45 hybrid, 0 restores ETC/EAC. Only requested ASTC modes are GPU-probed and compiled, with existing fallback on failure. R46 TLS command cache and upload dependency merge preserved. Separate image metadata lock from decoder initialization and command pool tracking; no nested lock between them. Avoid redundant identical last compute-state restore record, but never skip native Vulkan commands. Coalesce contiguous source and destination upload regions without padding or offset changes (10,000 randomized host cases). Keep native scale, alias/placed-map checks, synchronization, explicit host settings. Actual FPS requires device test; this does not implement NXNative internal draw batching or descriptor redesign.


## R48 — graphics pool bind optimization and fresh VMA scan

Keep R47 BC1 ASTC/BC3-5 ETC2/EAC policy and previous correctness gates. Exact NXNative 0.1.9 (21d8242068b9) vka_draw.c sets_push binds set 0 then texture pool set 1 and optional feedback set 2 for each draw. For primary command buffers only, skip an identical pool bind when the layout handle and complete set range are unchanged, set 0 was bound using the same layout, no dynamic offsets, and no intervening state invalidation. Invalidate on graphics pipeline bind, command buffer begin/reset, secondary execution, any unknown set range/layout; disable on alternate descriptor APIs. Set 0 allocation/update/binding is unchanged. Counters report actual skipped calls; MC7_POOL_BIND_DEDUP=0 restores native binds. Fresh proc maps fallback uses read/memchr and a bounded prefix instead of fgets per line; same permissions and coverage checks, no stale snapshot or bypass. No runtime/app change, no shader skips, no resolution reduction. Device FPS and VMA timing pending.


## R50 — memory-first BC1 ETC2 and less cache I/O

R49's TOTK log recorded 571 MiB MemAvailable, 844 MiB cached images, 15.5 fps at frame 2319 with 37.8 ms median GPU busy and 35.6 ms replay recording; normal cache saves wrote 29,860,168 bytes in 53–211 ms. PSI samples were zero; page faults do not prove a particular source of pressure. R50 defaults MC7_ASTC_MASK to zero (BC1 ETC2 RGB+A1 uses 8 bytes per 4x4 block versus ASTC's 16). This changes lossy transcoding quality, not image dimensions. Existing ETC/EAC GPU probes, fallback decoder, barriers and placed-map validation remain. Explicit MC7_ASTC_MASK=0x2 restores R49 BC1 ASTC; other PR112 modes remain opt-in. For exact NXNative host 21d8242068b9, normal cache save interval defaults to 60 seconds instead of 20; explicit overrides, forced suspend/end saves and slow-pipeline save behavior remain. Keep 300-draw pass-boundary chunks, 128 MiB in-flight uploads, 1536 prewarm keys, one prewarm worker, native render scale and adaptive image-cache pressure policy. Compare the same save/scene, memory availability, major faults, texture quality, frame timing and GPU busy before accepting. This is a vendor bridge, not a new native Mali compiler; no host runtime patch or guaranteed FPS increase.


## R51 — combined performance pass

R50 retained ETC2/EAC and reached 412 MiB image cache versus 573 MiB in R49's first content sample; at 7552 conversion batches it avoided 435 MiB cumulative scratch traffic versus 102 MiB on R49. In heavy gameplay R50 measured 11.7–14.7 FPS with 37.4–49.2 ms replay recording, GPU busy p50 35.0–41.6 ms and p90 73.0–92.9 ms, encoder core wait 8.6–13.5 ms. Scenes are not identical; no verified FPS gain. This build combines: value-only 32-entry TLS memo for successful BC image metadata lookups, acquire/release generation invalidation on insert/destroy/device teardown; 48 MiB upload batches (was 32) with unchanged 128 MiB in-flight cap, two upload helpers (host default three), one concurrent background PSO compile, 32 KiB encoder batch and tail (was 16/64 KiB), 25 us encoder spin (was 100). Exact host 21d8242068b9 only for env defaults, explicit overrides respected. Keep 300-draw chunks only at pass boundaries, R50 ETC/EAC, 60 s cache save, native resolution, existing probes and synchronization. No stale VMA cache: target ioctl remains denied and mapping validation is required. No automatic downscale, no forced classic render passes, no unsafe query or barrier removal. The bridge does not control NVN draw generation or native shader compilation. All experimental defaults must be measured on device; no APK.


## R52 — world-entry latency and upload overlap

R51 TOTK capture: frame 1891 lasted 1460.3 ms, 252 first uploads / 95.4 MB / 298.7 ms, 298 new images / 492 ms first-content time, 13082 major page faults, 1342.7 ms fence wait and zero new-pipeline compile time. These timing categories overlap and must not be added. Frame 1896 lasted 1012.9 ms. Heavy gameplay remains around 12.5–14.7 FPS with 38–44 ms recording and GPU median busy 35.5–40.3 ms. R52 keeps ETC2/EAC and native render scale, changes upload batch 48 to 24 MiB (128 MiB in-flight retained), restores 3 helpers with 512 KiB minimum job size, changes pass-boundary chunk 300 to 200 without in-pass split. Scratch reuse after completed command-buffer reset may retain one 2 MiB buffer when aggregate scratch is below 32 MiB, otherwise previous 1 MiB rule below 64 MiB. Retained-reset telemetry is emitted. No change to live allocation cap, Vulkan synchronization or VMA validation. Maintain the R51 encoder settings, PSO gate, cache save interval and 1536-key prewarm: the transition stall did not involve shader compilation. Explicit host overrides remain authoritative. Sources: pinned NXNative docs/env_switches.tsv at 21d8242068b9; Arm Vulkan API Best Practices on Arm GPUs (https://developer.arm.com/mobile-graphics-and-gaming/vulkan-api-best-practices-on-arm-gpus); Khronos tile-based rendering best practices (https://docs.vulkan.org/guide/latest/tile_based_rendering_best_practices.html). Test against R51 with same save, settings and thermal state, focus on longest map-entry frames, first content time, major faults, peak RAM and steady-state FPS; changes are experimental, not guaranteed wins. No APK.


## R53 — render-target scale and descriptor recording

User-requested experiment: default DM_RES_SCALE=0.75 for NXNative host 21d8242068b9 only, keep explicit overrides, DM_RES_SCALE_POT=0, native output size, ETC2/EAC, normal render-pass selection, R52 memory and upload policies. Host supports only 0.5, 0.75, 1, 1.25, 1.5 and 2, so 0.75 is its least aggressive supported reduction. Eligible targets contain 56.25% of their former pixels, not all render work. R41 crashed in the proprietary Mali driver near a scaled-to-native target transition; this remains an unresolved risk. DM_RES_SCALE=1 overrides the experiment at restart. No claim that the previous crash was fixed.

Extend exact-layout, no-dynamic-offset descriptor tracking to duplicate set 0 binds and keep descriptor state across native graphics pipeline binds (Vulkan descriptor state is independent of pipeline binds). Native pipeline binds themselves are never skipped. Reset on command buffer begin/reset, secondary execution, unknown bind ranges and layout changes; conservatively disable the optimization when alternative descriptor or generated-command APIs are obtained. MC7_POOL_BIND_DEDUP=0 disables all dedup; MC7_POOL_KEEP_PIPELINE=0 restores invalidation on pipeline binds. Added host tests for same set 0, changed sets, dynamic offsets and layouts. Cache untracked image lookup misses as values with the same insertion/destruction/device epoch invalidation, reducing repeated lock traffic for ordinary images. No draw removal, push-descriptor emulation, shader rewriting, unsafe synchronization changes or application rebuild. References: https://docs.vulkan.org/spec/latest/chapters/descriptorsets.html ; https://docs.vulkan.org/samples/latest/samples/performance/descriptor_management/README.html ; https://developer.arm.com/community/arm-community-blogs/b/mobile-graphics-and-gaming-blog/posts/vulkan-synchronization-how-pipeline-barriers-map-to-mali-gpu-hardware . Compare same scene, GPU busy and CPU record p50/p90, actual res-scale events, descriptor skip counters, loading hitch and visual output. Device validation pending.


## R54 — native resolution, structural overhead reduction

Supersedes R53's experimental 0.75 resolution default at user request. No driver-forced scaling: host resolution remains authoritative (1x with normal settings). Keep R53 exact-layout descriptor dedup, conservative invalidation and value-only image metadata cache; R52 ETC2/EAC and upload policy remain. Optimize the buffer creation path: non-eligible ordinary buffers bypass tracking mutex and export checks; AHB external-buffer capability for the two exact guest usages is cached per live tracked device, only after the native physical-device query, with no change in export flags or mapping validation. Cache native vkBeginCommandBuffer/vkResetCommandBuffer function addresses per tracked command buffer, whose lifetime is within its device. No draw omission, no shader compiler replacement, no new lossy texture policy, no in-pass splitting or barrier removal. No host runtime modification; device performance and R53-derived descriptor behavior still require testing. If artifacts from R53 were installed, select R54 and ensure NXNative's own resolution scale is 1x. VMA ioctl denial remains unresolved.


## R55 — measured hot-path overhead and prewarm coverage

R54 log: 2,694,962 observed graphics descriptor binds, zero skipped. NXNative 21d8242068b9 vka_draw.c sets_push allocates and updates a fresh conventional set 0 per draw, so comparing handles at the bridge cannot remove those allocations. Disable graphics dedup by default and bypass command tracking lookup on graphics bind hot paths; explicit MC7_POOL_BIND_DEDUP=1 retains the experiment. Compute restoration remains unchanged. Do not expose push descriptors without validating native support and preserving compute descriptor state across internal BC uploads. Prewarm up to 2560 known keys instead of 1536, retain one worker and host memory gate, explicit override and pipeline cache reuse. R54 compiled 1536 keys in 1.5 s, but later missed known keys; additional prewarm may consume memory. On pool reset, detach retired scratch under the tracking mutex and free it after unlocking; native pool reset completes first, resource ownership and synchronization unchanged. Retain original resolution and R54 AHB path. No change in game shader semantics or render passes. References: https://docs.vulkan.org/samples/latest/samples/performance/descriptor_management/README.html and https://developer.arm.com/mobile-graphics-and-gaming/vulkan-api-best-practices-on-arm-gpus . Runtime source changes and device-level validation remain separate; no APK.


## R56 — native dispatch and command tracking hot paths

R55 TOTK log: steady-state 11.3–14.9 FPS, 1792 placed maps and 6566 ms cumulative validation; image cache 718 MiB, working set 302 MiB, 642 MiB available and PSI 0.0%. Do not force a fixed image limit or disable pressure handling. Native dispatch addresses for internal literal names are cached per thread and device, invalidated on device destruction, without caching NULL or application-provided GDPA names. Expand positive command-buffer memo from one to eight slots with existing deletion epoch. Track nonempty command buckets under bc_mu to avoid visiting empty buckets on pool reset; all insertion/removal paths maintain the occupancy mask. Keep native reset and scratch ownership rules. Report the actual native push extension advertisement while keeping it hidden until compute restore with push descriptors is implemented and tested. Time slow placed unmap alias restoration separately from native unmap, capped to 32 reports above 5 ms; no mapping safety check removed. R55 prewarm and native resolution remain. No shader compiler replacement or runtime change. References: https://docs.vulkan.org/samples/latest/samples/performance/descriptor_management/README.html ; https://developer.arm.com/community/arm-community-blogs/b/mobile-graphics-and-gaming-blog/posts/vulkan-synchronization-how-pipeline-barriers-map-to-mali-gpu-hardware . Expect CPU-overhead improvement only if these paths are material; no FPS gain guaranteed. Device validation pending.
