# malisx2 for Peanuts Native (MC7)

Base: bmdhacks/malisx2 v0.7.2 (`1a8e3cbe73abcca49870cfa892a3669cb294f291`), MIT (`LICENSE`). Mesa is fetched at the commit `meson.build` pins.

What Peanuts Native needs from a driver (host `android/README.md`) and what v0.7.2 gives on Mali-G720 (v12):

| Host need | v0.7.2 | Plan |
|---|---|---|
| Vulkan 1.3, timeline semaphores, dynamic rendering, push descriptors, vertex input dynamic state, nullDescriptor, update-after-bind | yes | — |
| `VK_KHR_map_memory2` + `VK_EXT_map_memory_placed` (placed maps; the host's first need) | done (P1) | kbase refuses MAP_FIXED on /dev/mali0, so with `memoryMapPlaced` enabled host-visible memory is a dma-buf (dma_heap `system` / `system-uncached`, else a BLOB AHardwareBuffer) imported into kbase; placed map = `mmap(MAP_FIXED)` of the dma-buf; `VK_MEMORY_UNMAP_RESERVE_BIT_EXT` leaves a PROT_NONE reservation. `MALISX2_PLACED=0` turns it off. |
| `textureCompressionBC` (the host never decodes BC) | done (P2) | BC1-7 emulated on v11/v12: the plane is RGBA8 (sRGB kept; BC4/5 as (r,0\|g,0,1), SNORM for the signed ones) or RGBA16F (BC6H); `vkCmdCopyBufferToImage` decodes on the GPU (`src/vk/shaders/mali_bc_decode.comp`, bit-exact with Mesa/Pillow in `mc7-tests/bc_decode`, run in CI on lavapipe). Not supported: image -> buffer copies of BC, copies between BC and other formats. `MALISX2_BC_EMU=0` turns it off. |
| geometry / tessellation shaders | only with `-Dpoly=enabled` (needs Mesa's mesa_clc) | P3: CI builds mesa_clc and enables poly |
| subgroups | fixed 16 | host handles it (one-lane plans) |

| Game defaults for FC and Sparking ZERO on host `b208b0cc8ca4` | done | `src/vk/mali_peanuts_policy.c`: the `DM_VK_*` defaults (pass chunking, encoder batching, image-cache reserve, give-back, prewarm, pipeline-cache namespace) that gave FC ~56 fps and DB ~59 fps in the B16.2 captures of the same host; set at load and in `vkCreateInstance`, never over an explicit value, nothing about resolution or scale. `MC7_PEANUTS_POLICY=0` turns it off. Test: `mc7-tests/policy_test.c` (CI). |

Order: P1, P2, P3, then the MC7 game policies (FC crowd, DB) that apply to any driver.
