# MC7 PanVK27 G720 b27

Built from SyaVK v0.0.2, commit `187d67e5ded4ad37e6d0657deb5f1327dccaa35c` in
`adesyaefull/panvk-kbase-android-g925-release`. The workflow applies the overlay
to that checkout and packages the Android arm64 library. The SyaVK BC encoders,
render resolution, command pool and clock limits are unchanged.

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
the working set. Enable its fence-aware sweep of superseded images and its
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
