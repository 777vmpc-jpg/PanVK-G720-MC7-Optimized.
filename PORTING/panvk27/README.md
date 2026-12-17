# MC7 PanVK27 G720 b31

Built from SyaVK v0.0.2, commit `187d67e5ded4ad37e6d0657deb5f1327dccaa35c` in
`adesyaefull/panvk-kbase-android-g925-release`. The workflow applies the overlay
to that checkout and packages the Android arm64 library. The SyaVK BC encoders (except
the BC1-BC3 exact-block cases of b29), render resolution, command pool and clock limits are
unchanged.

## b31: Mali+ / GameNative audit
- Reuse internal image-view pairs for a mip and layer range during one BC transcode
  (bounded eight-entry lookup; the recording command buffer retains ownership).
  Skip descriptor writes when the same pair is already bound. No cached texels
  or mutable GPU state are reused across commands; there is no GPU readback.
- Eliminate consecutive exact duplicate BC regions and merge adjacent explicit
  array layers only when rectangles, mip, aspect and
  depth match exactly. Keep all 3D and ASTC 6x6 exclusions from B30.
- Preserve the existing BC4/BC5 SNORM raw carriers and sRGB rules. Do not
  add a second wrapper or change compression policy, resolution, or frame cap.
- Post-transcode dependency covers all graphics stages, not just vertex and
  fragment shaders. This avoids under-scoping shader consumers.
- Mesa's existing build-ID/GPU keyed shader cache now prefers a validated
  app-private files directory on Android (including secondary users and colon
  process suffixes). Existing explicit Mesa settings still take priority.
  The cache falls back to the old behavior when the directory is unavailable.
- Inspiration: WinlatorMaliPlus 1.2.1 R3, GameNative wrapper 1.3.303 and its
  bundled BCn layer. No APK code or closed binary is linked. DXML was not
  identified in the APK; direct SurfaceControl scanout and frame generation
  belong to the host, and the kernel governor controls require root. A
  cross-command texture-content disk cache needs GPU mutation tracking and
  validation; it is not enabled.
- GPU stability, actual frametime and visual correctness remain unverified
  until the build is tested on G720 MC7.

## b30

- Applies the B114 P47/P53 buffer texture mirror from the same repository
  to the Peanuts b208b0cc8ca4 FC replay stream on G720 MC7 with placed memory.
  The two observed images use format 0x2e (RGBA32F), width 16384 and heights
  34 and 14. Only complete mappings of transfer sources are followed. Pool
  teardown clears old matches. A confirmed GPU upload retires any pending
  copies it already covers. Look for `MC7 FC P47/P53 active`, `P53 mirror` and
  `P47 mirror: refresh` in the MC7 log. Activation alone is insufficient
  evidence of a storage match. `MC7_TBUF_MIRROR=0` disables this path.
- FC on that host uses 512/640 draw thresholds, partial descriptor writes
  and the host's unchanged-page check. The existing adaptive image budget
  and the b27 hotfix for white panels remain enabled. No resolution or
  frame cap changes.
- One transcode can combine adjacent 4x4-aligned strips of the same layer
  and mip. Subsequent dispatches update just the two image views with the
  same pipeline layout. No changes to block encoders, 3D or ASTC 6x6 region
  boundaries. The B29 BC2/BC3 alpha precision trade-off remains.
- The workflow tests mock transfers of both image sizes, a new GPU
  write after a pool upload, teardown, device isolation, BC coverage,
  the original B114 mirror and the existing driver policy. Hardware FPS,
  flicker and colour still need a phone test.

## b29 on top of b28

Taken from the b28 test of FC 27 (host log, MC7 log, four videos). The menu ran at 60 fps with
b28's submit path. In the match the frames went to 100-200 ms: the host log has 2000-6000 major
page faults in those frames (system memory, MemAvailable down to 1.1-1.4 GB of 7.3 GB), a GPU time
of 50 ms where the menu has 13 ms, and 90 ms in frames that upload 10 or more textures.

- BC2 and BC3 ride on ASTC 4x4 (the transcoder already had the path, mali-panvk's b25 used it)
  instead of RGBA8: 393 of the 1486 MiB of images were BC3's RGBA8 carriers, four times the size of
  the blocks, and every sample read four times the bytes. Now the same size as the blocks.
  The alpha of a block is quantised to four levels, as in b25. `PANVK_BC3_RGBA8=1` brings the old
  carrier back.
- The exact-block cases of mali-panvk's BC1/BC2/BC3 transcoders (`patches/mc7-0001`): BC1 with
  black and one colour, transparent BC1 texels, BC2/BC3 with a single alpha value.
- The two barriers around every BC transcode were ALL_COMMANDS to ALL_COMMANDS with MEMORY_READ
  and MEMORY_WRITE: all three subqueues waited for each other, and the host domain in MEMORY_READ
  cleaned the L2 and the load/store caches of every subqueue. Twice per uploaded texture. The copy
  and the transcoder are compute dispatches, so the first now waits for compute and invalidates
  the texture caches, the second lets later work wait for compute. `PANVK_BC_WIDE_BARRIER=1`
  restores the old ones.
- MC7 log: `avail` (MemAvailable) in every image report; `bc3=` and `bc7=` carriers in the GPU
  facts line.

Not tested on a device.

## b28 on top of b27

Taken from the b26 log (both runs) and from wonderkast02/panvk-g720-kbase-csf, whose Mesa
fixes (PR 14, 2026-12) the SyaVK base lacks. wonderkast02's own tree is Mesa 26.3 of September,
has no BC emulation and an X11 swapchain, so it is a source of fixes here, not the base.

- Frame pacing: SyaVK's default pacing sleeps inside vkQueuePresentKHR (10-20 ms in the b26
  log, 1 ms in b25, while the host holds its present lock across the call). Off unless
  `PANVK_PACING=1`.
- Submit path of b25: one cache clean+invalidate per queue and submission instead of one before
  every CALL (b26 frames took about 1.8x the GPU time of b25's for the same draws); a sync file
  only when one is exported (lazy KCPU fence); a payload transfer keeps the CSF group and
  sequence; the sync pool starts zeroed. `KBASE_CSF_FLUSH_EVERY_CALL=1` restores the old flush.
- Mesa fixes of wonderkast02 PR 14 (`patches/`): the timestamp query copy barrier (the fragment
  job could start before the tiler finished; the host reads GPU timestamps every frame),
  descriptor copies of combined image samplers, the sampler descriptor count in the layout
  hash, descriptor-buffer ycbcr strides, the CS function size, null shaders in the variant loops.
- Swapchain gralloc buffers on MediaTek Mali arch 12+ (Android 13+) also ask for CPU write
  usage, so the allocator cannot return a compressed buffer (SyaVK does the same for AHB
  images). `MC7_PANVK_NO_PLAIN_GRALLOC=1` leaves it out. The usage that was asked is in the MC7
  log (`swapchain gralloc usage`).
- Logs: Mesa at info level; the MC7 log has supported_bo_flags, dma-heap and frame pacing state.

## Memory and stability

On kbase product 0xc870, variant 4, shader mask 0x150055, a device-only type
precedes the two host types and lazy type on heap 0. This lets applications that
choose the first matching DEVICE_LOCAL type use regular kbase allocations for
images. A HOST_VISIBLE | HOST_COHERENT request still selects placeable memory
on a device with memoryMapPlaced. No heap is enlarged.

Both test launches of b26 reported queue group exception 0x88. Request inner
shareability for driver and Android dma-buf imports on this GPU. The flag order
follows the CSF path of JimVulkan/mali-panvk at f434375. On EINVAL retry
without IMPORT_SHARED, then with the original flags. Log a legacy fallback.
Only ENOTTY selects the alternate ioctl size. No fence or wait is removed.

## FC 27 on Native b208b0cc8ca4

Let the host size its cache against available memory and pressure and guard
the working set. Keep the sweep of superseded GPU-written images (DM_VK_IMG_DEAD) off, as b27
showed white UI panels and a corrupted scene with it on, and enable the host's
protection of newly created textures. An explicit cache limit still wins.
The host accounts for the full image allocation. The second plane in the
periodic image reports measures the extra carrier of each emulated BC format.
The per-format sizes are logical bindings and can alias. Do not add them to
heap usage.

Feed the encoder every 4 KiB and publish its tail every 16 KiB. Prefer
splitting at pass boundaries after 384 draws and retain an in-pass limit of
512. Large submissions can still overlap with GPU execution. The b23
vendor-specific descriptor, render path and texture overrides stay off.
Keep prewarm and synchronous draw correctness on cache misses.

## Validation

CI runs the original policy comparisons and a second test with the production
draw filters enabled, plus mocked import errors. Test on hardware with two
FC launches through the same scene. Compare equivalent five-second pace
windows, dropped frames, p95, queue contention and visible crowd/lighting.
Check the guest map probe, memory types and per-format plane sizes in the
MC7 logs. Inspect Mesa for 0x88 or an import fallback. Neither performance
nor device stability is established by CI. Keep b23 for rollback.
