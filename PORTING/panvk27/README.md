# MC7 PanVK27 G720 b28

Built from SyaVK v0.0.2, commit `187d67e5ded4ad37e6d0657deb5f1327dccaa35c` in
`adesyaefull/panvk-kbase-android-g925-release`. The workflow applies the overlay
to that checkout and packages the Android arm64 library. The SyaVK BC encoders,
render resolution, command pool and clock limits are unchanged.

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
