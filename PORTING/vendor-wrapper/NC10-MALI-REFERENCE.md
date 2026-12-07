# NC10 — Mali reference integration
Reference: https://github.com/Elphari97/peanuts-native-mali/tree/89d89b63ae395dd6c7026756c9035d98166a74cf
Driver base: NC3-L1 ce18634c35fc96c7e70ff81003c67636c919b6ab.

The reference host uses NVN guest pools and distinct persistent Vulkan shadow buffers; it is not a Vulkan HAL. The stock NXNative 663e598b3c93 does not contain this backend. Do not set staging variables on that app or claim that copying host code to the HAL activates it. NC10 preserves the NC3 path for that app.

For the official fork package on the reviewed revision, the bridge uses native dispatch, preserves the fork's own memory authority, BCn decoder, texture and depth operations, and prepares the checked FC27 F570 native aspect plan. No new capability fabrication or shader substitution. MC7_NC10_REFERENCE=0 restores previous fork policy. The existing fork's launcher overrides remain authoritative. The camera plan is validated on NC3 with stock host, not yet on the fork.

## Source companion
The independent CI job exports the complete tracked source tree at the pinned public fork revision with its original license and attribution. The FC27 game profile receives the five exact F570 aspect rows from the user's verified NC3 camera plan. The host source artifact is separate from the installable driver ZIP; it is not an APK or a replacement binary, and has not been compiled or tested on device.

## Functional mapping
- vka_mem.c: virtual pools, shadow buffers, GPU-authoritative spans, sync and lifetime.
- vka_tex.c: BCn CPU decoding, GPU-write interval reconciliation, dirty rows and bands, texture upload.
- vka_tbuf.c / vka_draw.c: buffer texture handling, vertex/index/uniform/storage buffers, indirect argument sync.
- vka_exec.c / vka_t2tpath.h: depth-plane copies, fence reconciliation.
- vka_shader.c / vka_spvpatch.c / vka_pso.c: narrow integer outputs, shader variants.
- vka_dev.c: native Mali features and staging selection.

No claim that these host changes are executing in stock NXNative, or that they individually fix the crowd. The reference's M4B integer RT correction passed hardware selftests but did not restore match rendering by itself. 
