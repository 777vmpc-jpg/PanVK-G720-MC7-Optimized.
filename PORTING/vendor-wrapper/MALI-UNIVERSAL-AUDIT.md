# P84 universal: MaliPeanutGPT source integration audit

Reference: [functional preview](https://github.com/Elphari97/MaliPeanutGPT/tree/08647d5c5de8022127a9f423a07401dc8a26509e), base [Peanuts 0.1.11](https://github.com/igawa6/peanuts-native/tree/663e598b3c9381410eae6ba66be1afe7dbf587ce).
The GitHub compare returns 163 commits and its maximum 300 file entries (206 without useful line stats). This is a partial API inventory, not a full implementation audit. The CI audit job generates the unrestricted git diff, names, stats, commit list and pinned source reference; it does not apply or execute upstream code.

## Integration status

| Area | Fork implementation | MC7 decision / state |
|---|---|---|
| Staging and GPU authority | vka_mem.c, vka_tex.c, vka_exec.c | Retain fork implementation by native dispatch; legacy NX placed maps retained. Host memory ownership and guest addresses unavailable to generic Vulkan HAL. Standalone port not complete. |
| Dirty chunk / row-scoped GW | nvn_dirty.c, vka_tex.c gw_content_slice, reconciliation | Host-owned; cannot infer writes from Vulkan commands alone. Retained in fork, not independently ported. |
| Virtual/sparse guest pools | vka_mem.c / vka_memu.c | Host-owned; keep native fork, no synthetic guest mappings in universal route. |
| BC1–BC7 GPU decoders / alias | vka_bc_gpu.c, vka_bc_alias.h, bcn_spv | MC7 already has Mesa-based GPU decoding and scratch reuse; keep until equivalent-output/device A/B can select winner. Host alias tracking requires NVN identity. |
| ASTC 4x4 | vka_astc_gpu.c / astc_spv | Lossy recompression; not forced. MC7 has existing opt-in ASTC/ETC experiments. No automatic quality reduction. |
| Barriers / TBDR | vka_exec.c, vka_draw.c | Fork owns lookahead and dependency proof. Do not remove app barriers from generic HAL. Existing MC7 decoder scratch barriers retained. |
| Descriptor cache / dynamic input | vka_draw.c / vka_pso.c | Keep native fork descriptor flow and feature queries; existing reviewed NX path unchanged. No universal descriptor rewriting by default. |
| Texel-buffer writeback / render passes | vka_draw.c | Fork per-title settings preserved. Do not apply blanket toggles across apps. |
| ClipDistance / G-buffer recovery | vka_spvpatch.c, vka_draw.c, hle_nvn.c | Host shader and guest semantic data required; not blanket Vulkan transforms. |
| Shader prewarm, cache, upload batching | vka_pso.c / vka_shader.c | Existing MC7 reviewed host paths retained; fork handles its own PSOs. No measured cross-implementation winner. |
| ADPF / pacing / CPU affinity | vka_fps.c / CpuAffinity.java / PowerMonitor.java | Host owns frame cadence; no forced cap or affinity in native route. |
| Frame generation / SR | vka_zerofg.cpp, vka_framegen.c, vka_resscale.inc | Host requires motion/depth/history and presentation. No generation or scaling forced in universal driver. |
| Game catalog and per-title settings | RecommendedProfiles.java, COMPATIBILITY.md | Reference lists 153 profiles, only five tested on G925. Host catalog not a Vulkan-driver game list. All titles in Mali fork use native route, no title filter. |
| Future hosts and apps | Native Vulkan ABI and capability discovery | P84 recognizes valid Mali package family except separately tuned legacy MC7; other apps default to raw dispatch, experimental texel route opt-in. Future unknown NX changes require validation; MC7_NATIVE_PARITY=1 is explicit raw escape hatch. |

## Quality / validation
Do not advertise Vulkan version or features beyond real vendor support. Preserve native resolution, no forced FG or lossy compression. Keep game-specific NC3-L1 code available for its reviewed host. No claims that all games or future revisions are validated. Current P84 changes routing and compatibility only, not a completed standalone port of all upstream optimizations.

Reference reports: [release notes](https://github.com/Elphari97/MaliPeanutGPT/blob/08647d5c5de8022127a9f423a07401dc8a26509e/COMMUNITY_PREVIEW_RELEASE_NOTES.md), [game compatibility](https://github.com/Elphari97/MaliPeanutGPT/blob/08647d5c5de8022127a9f423a07401dc8a26509e/GAME_COMPATIBILITY.md), [changelog](https://github.com/Elphari97/MaliPeanutGPT/blob/08647d5c5de8022127a9f423a07401dc8a26509e/docs/mali-port/CHANGELOG.md).
