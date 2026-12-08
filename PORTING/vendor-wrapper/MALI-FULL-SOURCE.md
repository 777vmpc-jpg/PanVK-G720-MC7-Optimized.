# P85 — full Mali host source integration and native ID9 bridge

## Pinned sources
- Peanuts Native base: 663e598b3c9381410eae6ba66be1afe7dbf587ce
- MaliPeanutGPT functional reference: 08647d5c5de8022127a9f423a07401dc8a26509e
- MC7: NC3-L1 lineage via P83/P84, P85 native bridge and M9B-3 BC decoder dependency.

The reference-audit CI job obtains the complete tracked upstream delta, reconstructs the reference tree from the original Native base using the binary patch, compares the resulting Git tree SHA, and exports the complete tracked host source as a distinct source artifact. It does not build or distribute an APK. This is source integration, not a claim that host C/Java code can be linked into the Vulkan HAL. Submodule entries, if any, are recorded separately; external dependencies and runtime game packs are not included in git archive.

The regular Native APK does not implement Mali shadow/staging. In upstream vka_dev.c (663e598b3c93), neither placed maps nor fd alias means anonymous guest memory and no GPU pool. DM_VK_PLACED_PROBE=0 only disables the unadvertised probe; it does not suppress advertised placed features. Never force these switches off on the original Native path. The full Mali host source provides the necessary fallback; with the P84/P85 native route it retains real vendor capability queries.

## Settings from the functional MaliPeanutGPT UI
| UI | Host implementation | Policy |
|---|---|---|
| Texel Buffer GPU Writeback | DM_VK_TBUF_GW | per game, not globally forced |
| G-buffer Recovery | DM_VK_MALI_PASS_DUP_NULL | per game |
| ClipDistance Emulation | DM_VK_MALI_CLIP_EMU | experimental bounded host lowering |
| Mali backend Auto/Compatibility/Balanced/Performance | DM_VK_MALI_POLICY=auto/compat/balanced/perf; ROBUST_ACCESS, READBACK_OPT, UPLOAD_OPT, ARCH_OPT, HOST_CACHED | keep host capability checks |
| BCn decoder CPU/GPU/Auto | DM_VK_MALI_BC_DECODE | keep host selector |
| BCn Alias | DM_VK_MALI_BC_ALIAS | keep host selector |
| ASTC Compression | DM_VK_MALI_TEX_OUTPUT | optional lossy recompression, do not force |
| GPU timing | DM_NVN_GPU_TS | keep game default |
| Instanced draws | DM_VK_INSTANCE | optional |
| Classic render passes | DM_VK_CLASSIC_RP | per game |
| Background pipelines | DM_VK_PSO_ASYNC=2/0 | optional; can cause temporary missing draws |
| RAM saver | DM_MEM_FILEBACK, DM_MEM_FILEBACK_KINDS | optional host file-backed pools |
| Use fast cores / CPU affinity | Android host scheduler/UI | no universal forced affinity |
| Pause on return | Android lifecycle/UI | host only |
| Extra environment | game-local overrides | preserve firmware/Mii/build-ID paths; never copy device-specific absolute paths into driver |

Recommended profiles are implemented in the full host source (FC27, BOTW, Stray, Demon Slayer 2, Hogwarts). The other 148 catalog entries are not validated. The host reference includes its entire tracked source, not only these profiles. No automatic changes to resolution, FPS cap, generation, compression, or user overrides in the native bridge.

## Actual portable P85 driver change
M9B-3 global memory dependency from vka_bc_gpu_dispatch is adapted to the MC7 compute decoder's scratch-to-image copy: compute shader write -> transfer read, global VkMemoryBarrier instead of suballocated buffer dependency. No HOST_READ needed here. Existing decoder, scratch reuse, copy batching, compute state restoration remain. MC7_BC_GLOBAL_BAR=0 restores the old range barrier for controlled testing. The device result is unverified.

## Limits
A full standalone port of each host optimization into arbitrary Vulkan apps remains incomplete and in some cases cannot be reproduced from Vulkan data alone. Preserve native correctness for unknown apps, do not invent capabilities. The exact-source audit and the driver ZIP are separate; the driver ZIP has only its library and metadata. No promise of compatibility with untested future app versions or Vulkan loaders.
