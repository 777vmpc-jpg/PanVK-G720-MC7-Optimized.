# FC 173 lighting
Base 172. Not tested on a device.

- **P95, dual-source modules for every shader of that shape** (`mc7_p95_dual_all.h`). The host reads SRC1 as zero for a pixel shader outside the profile's `dual_want.tsv` (8 keys for FC 27); the device log of 143 has that line 16 times, its limit, for `bb5a9abd45b6e603`. SRC1_COLOR becomes ZERO and ONE_MINUS_SRC1_COLOR becomes ONE, before Vulkan sees the blend. Peanuts' own profile of `010008301AA96000` records the same line as "the match scene washed out to white", resolved by listing every shader that writes exactly float colours 0 and 1. P95 does that on the phone, in a private copy of the library under `DM_TEMP`; the pack is only read. Built once per pack version, checked at each start, needs 512 MiB free afterwards. `MC7_FC_DUAL_ALL=0` off. While it is active P54's guess is off: the host passes the real factors.
- **Exposure factors**: the game's own again. 171 (1.0) and 172 (0.5) are opt-in (`MC7_FC_FIXED_EXPOSURE=1`, `MC7_FC_HALF_EXPOSURE=1`). The 169 FP16 guard stays.
- **Docked light set**: 1 (Inf hold on every multi-channel FP32 target), as handheld, instead of 3. `MC7_LIGHT_SET=3` restores 172's.
- Unchanged: crowd mirror, menus, textures, resolution, camera, host memos, bounded trace.

Log lines to read first: `P95 FC dual-source modules: N pixel shaders can now read SRC1`, `P94 FC lighting set 1`, `P44 FC SRC1 audit`; the host's `SRC1 blend factor with no dual-source module` must be gone.
