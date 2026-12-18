# B28 — ID9 DXML-inspired native Vulkan policy

Reference: Orion 1.0.0-beta.4, published by GunaCharanTeja, and the
DXML 0.4.0 x64/ARM64EC packages in Orion-Packs release packs-22.
The APK's manifest signature and the package hashes were checked. DXML's
DLLs expose persistent pipeline cache, command-stream workers, descriptor
pools, barrier batching, shader prebuild, and frame-pacing diagnostics.
The Windows DLLs are **not** Android Vulkan drivers and no DLL, binary,
or translated DXML code is incorporated here.

Independent implementation in the existing ARM vendor bridge:
- P76 creates a private default-flags Vulkan pipeline cache only on an
  identified Mali G720 in the NXNative bridge, in the UID-owned Android
  app cache directory, with a real title environment. Explicit host
  caches, compile-required checks, pipeline binaries, and flags2 remain
  untouched. The internal BC decoder and device-routed eligible guest
  pipelines use the cache when the caller supplied NULL.
- Native header, UUID, device/vendor ID, driver version, size, file type,
  ownership, permissions and checksum must agree before a file is loaded.
  Bad/unavailable cache falls back to original Vulkan behavior. Snapshot
  at most 16 MiB, with a low-priority worker every 20 seconds after at
  least 32 new successful pipeline creations. The render thread never
  waits for a snapshot's lock; writes happen outside the lock. Under
  768 MiB MemAvailable, new cache use/snapshots pause (or startup skips).
  The vendor controls the in-memory object size; over-limit snapshots
  stop further cache use rather than truncating vendor data.
- P77 removes only identical global memory barriers in one Vulkan call,
  at most 16 entries; no change to stage/access masks, render-pass,
  image, buffer, ownership, layout, or dependency flags. Unknown pNext
  and excessive sizes pass through.
- P76 logs cache-path pipeline calls taking at least one 60-Hz frame.
  Keep B27 BC batching, the existing shader/descriptor caches, P71
  background decoder, P72 FPS diagnostics, and P74 memory management.
  No forced render resolution, FPS cap, missing draw, new panvk ICD,
  or root configuration. Host frame generation, D3D command translation,
  shader-level DXML prebuild, and presentation scheduling require
  emulation/WSI context and are not ported wholesale.

Tests: native cache file/rejection/lifetime mock, software Vulkan
compute-pipeline cache round-trip, and 4096 randomized legacy/sync2
barrier equivalence cases. Physical Mali frame-time/quality testing
remains necessary.
