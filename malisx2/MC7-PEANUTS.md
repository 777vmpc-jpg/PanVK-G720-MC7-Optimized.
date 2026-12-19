# malisx2 for Peanuts Native (MC7)

Base: bmdhacks/malisx2 v0.7.2 (`1a8e3cbe73abcca49870cfa892a3669cb294f291`), MIT (`LICENSE`). Mesa is fetched at the commit `meson.build` pins.

What Peanuts Native needs from a driver (host `android/README.md`) and what v0.7.2 gives on Mali-G720 (v12):

| Host need | v0.7.2 | Plan |
|---|---|---|
| Vulkan 1.3, timeline semaphores, dynamic rendering, push descriptors, vertex input dynamic state, nullDescriptor, update-after-bind | yes | — |
| `VK_KHR_map_memory2` + `VK_EXT_map_memory_placed` (placed maps; the host's first need) | done (P1) | kbase refuses MAP_FIXED on /dev/mali0, so with `memoryMapPlaced` enabled host-visible memory is a dma-buf (dma_heap `system` / `system-uncached`, else a BLOB AHardwareBuffer) imported into kbase; placed map = `mmap(MAP_FIXED)` of the dma-buf; `VK_MEMORY_UNMAP_RESERVE_BIT_EXT` leaves a PROT_NONE reservation. `MALISX2_PLACED=0` turns it off. |
| `textureCompressionBC` (the host never decodes BC) | no on G720 | P2: BC1-7 emulated: decode on the GPU at upload (MC7 vendor HAL's BC layer: ASTC 4x4 / RGBA8) |
| geometry / tessellation shaders | only with `-Dpoly=enabled` (needs Mesa's mesa_clc) | P3: CI builds mesa_clc and enables poly |
| subgroups | fixed 16 | host handles it (one-lane plans) |

Order: P1, P2, P3, then the MC7 game policies (FC crowd, DB) that apply to any driver.
