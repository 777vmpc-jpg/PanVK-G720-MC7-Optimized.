# CV2P12 diagnostic — 13 December 2026

Evidence: Android logs from CV2P2 (165302), CV2P4 (173258) and prior session (120738), candidate CI 49196319327, source at 6e92964e7c5f711c646aeba408ad9fd3c522ebae. These are not CV2P12 device runs.

## Findings and release criteria
- BC1 RGB and BC7 candidate quality gates failed. BC1 solid/pair regression improved but complex black pixels remain. Do not lower gates.
- BC4/5 SNORM require logical channel reconstruction after sampling and descriptor/view swizzle support. BC6H signed dual HDR planes need host/descriptor integration, identical filtering and a device feature check. Current HDR fitter quality is insufficient.
- Strict host image creation rejects unsupported BC formats or unpassed device probes. The current probe is single-queue constrained. Test all 16 format variants and all supported image types before claiming BC compatibility.
- Copy guard may skip incompatible transfers (rather than fail an entire command buffer). This can leave uninitialized mip/atlas content. The old guard omitted ASTC linear/sRGB copy normalization; fix identical guest mode only, and guard invalid mip shift. Raw BC readback remains unsupported. Review alias copies and native atlas transfers independently.
- Existing driver has persistent and in-memory SPIR-V cache, bounded command scratch reuse, descriptor batching and copy coalescing. Preserve them; do not claim PanVK lazy raw store or shader-v3 throughput is implemented.
- Historical measured max image creation 331.3–343.7 ms and allocation 114.9–119.5 ms. Cumulative CPU times are not GPU frame times. Investigate allocation/texture upload stalls, then measure per-frame GPU/CPU durations, p95/p99, thermal state and RSS.
- CV2P4 log shows accepted exposure, histogram, local atomics, filmic and D16 patches; acceptance by shader creation does not establish visual correctness. Do not generalize hash-specific shader rewrites across games.
- Keep ID9, ASTC-only BC backing, original render resolution and existing native aspect policy. No full ZIP until signed/HDR runtime integration, all quality/device gates and per-game test requirements are satisfied. Do not advertise 60 FPS until measured.

## Candidate CI 49196895518
- GLSL/SPIR-V and independent decoder execution succeeded. No LDR candidate qualified (mask 0x0). Exhaustive search reached BC1 30.94 dB and BC7 26.05 dB, but peak and black/alpha errors remain.
- BC4 SNORM RMSE improved from 0.061686 to 0.0233572, with 49 wrong-sign samples. BC5 still had 404 wrong-sign samples. This change adds experimental sign-aware weight selection for nonconstant BC4 and dual-plane BC5, using the original signed palette numerator. All quality gates and runtime blocks remain unchanged. The new candidate is not yet validated.
- The lightweight candidate CI now runs the same ASTC copy compatibility unit test as the Android workflow.

## Candidate CI 49197388500
- Encoded copy compatibility unit test passed. Signed shader compilation failed because `sample` is a reserved GLSL token. Rename the local identifier.
- HDR candidate now retains the original farthest-pair trial and compares up to three additional quantized least-squares endpoint fits. This is an experimental compressor improvement, not HDR device or descriptor integration. Independent decoder gates must still pass.

## Candidate CI 49197548802 and unsigned HDR runtime plumbing
- BC4 SNORM: RMSE 0.0205272, max error 0.0615234, zero wrong-sign samples. Both experimental gates passed. BC5 also had zero wrong-sign samples but failed precision. BC6H unsigned and signed still failed precision (signed also had 99 wrong-sign samples).
- The unsigned HDR path is now wired to a separate ASTC codec ID (9), generated qualified shader and vectors, native core 1.3 ASTC HDR feature enablement, existing hardware converter probe, image/view format mapping, upload dispatch and same-codec copy checks. No ETC dispatch mode is changed. The candidate remains disabled unless independent quality and native probe both pass. Android full compilation of these changes is not yet verified.
- BC4/5 signed still require host-aware sampling and swizzle reconstruction; signed BC6H requires dual planes or another proven representation. Do not enable them by mapping to UNORM. Full package block remains active.

## Signed texture reconstruction and BC5 fitting
- Added a host-facing signed view planning contract covering BC4/BC5 identity and explicit component swizzles, zero/one constants, channel-specific affine decoding and restrictions on dual HDR reduction/compare sampling. Test it independently in both CI workflows. The helper is not connected to live descriptors or a host shader translator; do not enable signed formats on its basis.
- BC5 SNORM candidate now searches 49 bounded endpoint pairs per channel/quantizer, choosing sign-preserving weights and peak/aggregate fit error. Unsigned BC5 is unchanged. The new quality and conversion cost need measurement. No new format is enabled by this commit.

## Consolidated source validation (candidate CI 49198154413)
- Signed-view contract, copy compatibility, shader compilation, and independent decoder test execution passed. BC4 SNORM qualified as a compressor; BC5 sign passed but RMSE 0.053843/max 0.162752 failed. BC1/BC7 LDR quality masks and BC6H quality gates remain zero. No actual Mali game test is implied.
- Expanded opaque/nonopaque generic ASTC candidate tries legal independent channel planes after the partition search. Strict ASTC native image metadata and post-probe format-capability checks were added; neither enables unsupported formats.
- The candidate CI now checks the full Android ARM64 C translation unit against pinned NDK/headers and generated SPIR-V headers with -fsyntax-only, producing no library or ZIP. This checks compile compatibility before the one final packaging run, not real-device performance.
- The accessible repositories contain no NXNative host source owned by this account. Signed descriptor provenance, dynamic indexing/gather and dual HDR sampling are not implemented by the current bridge. No quality gate is bypassed and no final release is claimed.

## Public source research and HDR encoder adaptation
- Pinned PanVK-kbase cf70e02b918e1864cbcd746a7fefa57b96c673ce, csf-v11/202: imported the original MIT block encoder header (preserved notice), adapted to the existing linear SSBO ABI and exact BC6 half decoder. Twelve weight levels, all CEM11 submodes, principal-axis and refined endpoints; existing independent quality gates remain. The old fitter is available with MC7_CV12_PANVK_HDR=0. Signed mode still uses separate positive/negative planes, not csf-v11/208's clamping. Candidate not yet validated.
- Public host source found: igawa6/peanuts-native dm/gfx/tools/dmsh_xlate/Program.cs, dm/third_party/ryujinx/src/Ryujinx.Graphics.Shader/Translation/Transforms/TexturePass.cs and dm/gfx/vk_android/vka_tex.c. TexturePass contains an existing SNORM buffer normalization transformation, not a signed BC-to-ASTC implementation; it is a reference for a new host-aware pass. MaliPeanutGPT M9C-D explicitly excludes signed BC4/5 and HDR; it cannot be a drop-in all-format implementation. Its same-command-buffer alias copy and ASTC hardware sampling checks are useful references.
- PanVK 207 lazy raw storage and 210 per-block decoding are architecture references, not direct ports to the opaque ID9 HAL. 207 can skip early raw readbacks; do not claim bit-exact support. 210's stated ALU improvement is for its exact decode path, not a measured MC7 ASTC throughput.

## Cherry Native 349 review and follow-up
- Source: skoghostz/cherry-native tag cherry-v1.1.3-349, s1/dm/gfx/vk_android_mali/vka_tex.c (mali_bc_alias_sync_locked and vka_astc_eligible), vka_bc_gpu.c. Its alias sync validates source block-grid dimensions and bands the decode, but uses CPU-visible readback and expanded SNORM/SFLOAT targets. Keep the existing ordered GPU-only alias conversion in ID9 rather than port that fallback. ASTC-only alias preflight now validates raw producer texel width, mip/layer/offset bounds, usage and block-grid extent before recording any copy. Scratch reservation is limited to the largest required row band rather than always 8 MiB. Unknown or incompatible producers are rejected, not interpreted as raw BC blocks. Test on real game aliases still required.
- CI 49198843824: syntax ARM64 passed; new HDR encoder did not meet quality gates (UFLOAT relative RMSE .267804/log RMSE .460964; SFLOAT wrong sign 180). The imported encoder used signed int squared-error accumulation that can overflow even for a single texel. Adapt it to float before multiplication and throughout candidate comparison. No change to quality thresholds. The updated encoder still needs validation.

## Split-plane BC5 and quality reference
- BC5 single-varying-channel cases now use sign-aware palette weight selection rather than unsigned nearest weights. Unsigned mode is unchanged.
- Measure a second BC5 signed representation with two independent BC4 ASTC blocks, preserving the 32-level per-channel weights. Costs 32 bytes per 4x4 pair, versus 16 for single ASTC and 64 for RGBA8. This is a candidate measurement only; two descriptors and matching sampling are still required. No expanded texture fallback is enabled.
- Compare the exact LDR corpus with Arm astcenc thorough as an independent quality reference. The reference is not shipped or selected by the driver, and quality gates remain unchanged. If the reference also fails exact black/peak constraints, distinguish ASTC representability from implementation errors before further tuning.

## Exact BC6 decoder isolation
- Added a diagnostic-only SPIR-V path that outputs raw RGB half bits before ASTC encoding. All texels of the existing 1,036-block corpus are checked against independent bcdec half output, unsigned and signed separately, with mismatch per source mode. The diagnostic is not shipped; it uses the existing linear scratch test ABI.
- Unsigned HDR activation requires the exact decoder gate as well as the existing ASTC quality gate. The signed runtime remains blocked. Prior CI 49199584998 passed ARM64 syntax but HDR quality failed (unsigned relative RMSE .262365, signed .261904 with 137 wrong-sign samples). No tolerance has been relaxed.

## Candidate CI 49200117431 and physical HDR fit
- Exact BC6 half decode passed for both signed and unsigned (1,036 blocks each; zero mismatches). HDR compression is the remaining error source. UFLOAT log RMSE .449273; SFLOAT .499841 and 137 wrong-sign samples. Neither runtime is qualified.
- BC4 SNORM candidate passed (.0205272 RMSE, .0615234 max, zero wrong-sign); split-plane BC5 mode 12 also passed (.0170376 RMSE, .0615234 max, zero wrong-sign). Single-block BC5 failed. Host descriptor and sampling integration is still required.
- Arm reference BC1 PSNR 40.18 dB, black error 28; BC7 30.22 dB, alpha error 116. Both illustrate the limitations of single-block 4x4 lossy encoding; do not waive quality gates. LDR mask remains zero.
- New HDR experiment scores decoded physical values with log and normalized linear error, penalizes zero leakage, preserves the previous candidate under the new internal score, and tries range/farthest-texel and least-squares seeds. Independent quality measurements and device throughput remain unverified. No format is enabled, no threshold is changed, no ZIP is built.

## Candidate CI 49202690360 and signed plane leakage
- ARM64 syntax and exact BC6 half decoding passed. Physical HDR fitting reduced UFLOAT log RMSE from .449273 to .383037 and SFLOAT from .499841 to .356925, but SFLOAT wrong-sign count increased from 137 to 419. Both HDR gates remain failed. BC4 mode 5 and split BC5 mode 12 remain compressor-qualified only; BC1/BC7 LDR mask is still zero.
- Add an experimental signed-only objective using exact opposite-plane magnitude to penalize cross-plane leakage and excessive attenuation. Unsigned HDR and the strict independent gate are unchanged. This candidate needs CI measurement and Mali device validation; it does not integrate signed descriptors or enable a new runtime path.

## Candidate CI 49203928501 and plane integration preparation
- Signed leakage objective reduced wrong-sign samples 419 -> 196 but regressed log RMSE .356925 -> .397705. Unsigned remains .383037; exact half decode and ARM64 syntax still pass. Neither HDR mode qualifies. Do not claim that this improves overall HDR quality.
- Decode BC6 once per texel in each encoder invocation, precompute opposite-plane magnitudes outside the weight loop, and test a zero-anchored endpoint seed for signed HDR only. Candidate throughput and independent quality remain unverified.
- Add and exercise an explicit split BC5 / dual BC6 signed swizzle and reconstruction contract. No live descriptor allocation, image mapping or shader rewriting is enabled by this helper. The conservative sampler contract rejects non-matched sampling, compare/reduction and unsupported border handling. Existing release gates remain unchanged.

## Runtime consistency and upload validation
- Strict ASTC capability queries now use physical-device ownership regardless of ETC probe status and reject unsupported usage instead of falling through to native BC. Do not advertise a native BC format in the strict path when no qualified ASTC mapping exists. Pre-device queries remain provisional until the hardware probe.
- Validate BC source pitches before multiplication and enforce explicit compressed row/height alignment; check x offset addition, and preserve implicit tight row pitch in split stripes. Unit tests cover odd extents, undersized pitches and arithmetic overflow. These are runtime correctness changes, not new format activation; actual Android/game tests remain required.

## Consolidated Vulkan query and subresource correctness
- Intercept core/KHR Properties2 queries for the strict ASTC bridge and apply the same qualified format and device-probe checks as legacy queries. Preserve native dispatch for other formats and hosts. Map only the supported format-list query chain; no external/sparse/video feature claim. This fixes a query/creation inconsistency, not BC quality.
- Validate entire compressed upload batches against actual image metadata before recording GPU work. Check mip extent, partial edge blocks, layers, depth, usage and aspect; keep one metadata lookup per batch. Extend unit tests with array and 3D cases. The prior pitch test passed in CI 49204927005; full runtime and game verification remain pending.

## Constrained LDR fitting candidate
- The recovered 1967c570 backup confirms the prior independent tests, not a completed driver. Existing Arm thorough reference also fails exact black/peak gates. Candidate 3 now uses bounded penalties inside the fitter for nonzero black BC1 texels and BC7 channel errors above 96, tries a legal zero-anchored RGB endpoint for BC1, searches partitions even with source line hints, and measures a full fit rather than an unchecked direct BC7 transcode. Baseline candidates 0/1 and all acceptance gates remain unchanged. The constrained candidate must pass independent ASTC decoding and Mali performance/probe checks; no format is automatically enabled. Signed/HDR host integration and real-game illumination/FPS validation are still unresolved.

## CI 49205710875 / constrained weight search
- Independent candidate 3 BC1 RGB: PSNR 31.94 dB, black error 0 (previous nonzero), maximum channel error 163; BC7: PSNR 27.39 dB, maximum channel error 99 (previous best 114). Both still fail the unchanged max-error 96 gate. BC6 exact decode passes, HDR encoding still fails and signed reconstruction is not integrated.
- Extend bounded tail-error scoring to BC1 and BC7 and search all legal weights for difficult texels rather than assuming the original squared-error projection minimizes the new constrained score. Baseline candidates remain unchanged. Candidate quality, Mali GPU cost, all-format runtime integration and game fixes remain unverified. No release artifact is authorized by a successful candidate CI run.

## HDR encoded-endpoint refinement
- Bounded coordinate search of actual CEM11 endpoint bytes, preserving mode/major bits and comparing decoded log/linear/signed metric. Easy blocks bypass the extra search, and the previous candidate is retained when no trial improves the metric. Independent quality and GPU throughput are pending; this is not an HDR runtime activation or game fix.

## Independent HDR reference
- Measure Arm astcenc thorough on the identical exact BC6 corpus and the same unsigned and signed magnitude-plane representations. Apply the existing independent error/sign gates to the resulting blocks, without selecting them for the runtime. This separates our single-mode GPU encoder limitations from those of the representation under a more capable encoder. The reference is not a proof of a mathematical quality ceiling and is not shipped. No release gate changed.

## LDR quality milestone — CI 49206191370 (82abab3)
- Constrained candidate 3 passed both unchanged independent quality gates: BC1 RGB 1074 blocks, 31.88 dB, max error 95, black/opaque/alpha errors 0; BC7 1025 blocks, 27.36 dB, max error 92, opaque error 0, alpha error 81. LDR mask 0x101; generated headers and ARM64 syntax check passed. No native Mali test has run.
- Enforce that mask in subsequent candidate CI and the Android packaging workflow, so a regression cannot produce a green candidate result or proceed with an incomplete LDR selection. Existing selected shaders, vectors, runtime device probes and final release block remain in place. HDR compression and signed runtime are still incomplete.

## Device recreation and native ASTC probe coverage
- Replace the process-lifetime probe latch with live-device ownership, released only after device destruction and mode-mask cleanup. A replacement logical device must run its own probe; concurrent multi-device use remains conservative (single owner).
- Separate native ASTC probe input, output and in-place regions with sentinel gaps; compare the full guard areas. Select 1024 aligned reference pairs across the entire independent corpus, including the final regression vectors, without increasing the dispatch size. Real Mali execution is still required. No release gate relaxed.

## HDR representation decision — CI 49206432562
- BC1/BC7 mask remains 0x101. The refined GPU HDR encoder reached log RMSE 0.378143 unsigned and 0.390932 signed, with 191 signed reversals. Arm thorough reference reached 0.160234 unsigned and 0.202687 signed with 6 signed reversals; neither passes the unchanged 0.10 / zero-sign-error requirements. These results do not prove a mathematical impossibility, but further minor tuning of one shared RGB weight plane alone is unlikely to close the gap.
- Add an independent scalar-channel HDR reference with separate ASTC blocks per channel (three unsigned, six signed magnitude blocks), scored by identical metrics. Cost rises to 48/96 bytes per 4x4 logical block from 16/32. This is a feasibility experiment only, not a selected runtime layout; memory, descriptor/sampling and actual Mali performance must be evaluated before adoption. No fallback to ETC or expanded RGB storage, no release gate relaxation.

## GPU scalar HDR candidate
- Add diagnostic scalar ASTC HDR CEM2/3 luminance encoder, with 32 independently selected weights, four legal endpoint layouts, bounded endpoint neighborhood search and signed leakage scoring. The existing three-channel runtime shader is unchanged unless the scalar diagnostic macro is compiled. Endpoint interpretation follows the Khronos DataFormat ASTC specification; independent Arm decoding and unchanged quality metrics are required. Run 3 unsigned and 6 signed planes on the existing corpus. No scalar runtime allocation, descriptor integration or device-performance validation is claimed.

## Scalar HDR sign preservation
- Checked the CEM2/CEM3 endpoint packing against Arm astcenc's luminance unpack functions and format enum. The signed scalar candidate now requires an exact zero endpoint when the opposing magnitude is present and strongly penalizes nonzero leakage or loss of a meaningful magnitude. This is valid for separate scalar channels, not the existing coupled RGB encoder. Independent reconstruction quality and runtime integration remain unverified; the same quality gates apply.

## Strict alias copy preflight
- Validate 2D versus 3D image type/layer/depth contracts and signed offset bounds before allocating scratch or recording native image copies. Unsupported mixed-dimensional aliases are rejected instead of partially recorded. Tests cover depth slices, array layers and overflow. This is a conservative Vulkan safety fix, not a demonstrated fix for a particular game's lighting or FPS.

## Scalar HDR validation and external research (14 Dec 2026)
- CI 49206936951: Arm scalar reference passes both unchanged HDR gates: unsigned log RMSE .0193378 / relative RMSE .0277978, signed .0203218 / .0281481 and zero sign reversals. GPU scalar encoder still being measured. This establishes a feasible representation, not an approved runtime.
- Arm ASTC Encoding.md confirms unsigned-only storage: https://github.com/ARM-software/astc-encoder/blob/main/Docs/Encoding.md. Basis Universal UASTC HDR supports shared partition patterns but its transcode direction is ASTC to unsigned BC6H, not a drop-in reverse signed converter: https://github.com/BinomialLLC/basis_universal/wiki/UASTC-HDR-4x4-Texture-Specification.
- Khronos sampling rules distinguish component swizzle and gather lanes: https://docs.vulkan.org/spec/latest/chapters/textures.html. Khronos RGTC explicitly leaves -127/-128 endpoint ordering implementation-defined; retain our bcdec-compatible clamped comparison. B4S-Android's Dec 8 study uses ETC/EAC and excludes BC6H, so do not port its fallback: https://github.com/PotatoRecomp/B4S-Android/blob/static-recomp/docs/research/mali-bc-transcode-2026-12-08.md. Its sampled-only eligibility and memory sizing are useful architectural references.
- Reviewed public peanuts-native a5ff1590ba4fad0fc6ee1cd441515acfa7c36e8c, dm/gfx/vk_android/vka_tex.c and TexturePass.cs: update-after-bind descriptor arrays require per-view metadata and dynamic index provenance; the existing normalization pass is limited to buffer formats. No safe global affine rewrite of ordinary samples. Add scalar sample/swizzle/gather contract and overflow-safe full-mip payload accounting; actual Vulkan allocations, descriptors, shader patching, filtering/border handling and device tests are still required. No APK changes or non-ASTC backing enabled.

## Cherry Native release/source review — 14 Dec 2026
- Reviewed releases 321–349, in particular https://github.com/skoghostz/cherry-native/releases/tag/cherry-v1.1.3-349 and source at that tag: s1/dm/gfx/vk_android_mali/vka_tex.c (format mapping, sparse zero blocks, image cache policy, alias demotion), vka_bc_gpu.c (BC decode test corpus), vka_draw.c (ASTC demotion at render use). Cherry uses expanded RGBA16_SFLOAT for BC6H, and an RGBA8_SNORM fallback for BC4/5 signed. Its ASTC LDR path can demote alias destinations to uncompressed storage. These fallback paths violate our strict ASTC policy and were not imported.
- The release notes' 70% RAM cache budget, shader preparation stop under 2.5 GB free, preserved prepare shaders, and FC27 display-grid pacing are primarily host/launcher policies. Do not claim that changing the Vulkan HAL alone ports these mechanisms. Avoid reducing render resolution or applying Stretch to meet FPS goals.
- The host's explicit legal ASTC void-extent zero blocks are a useful sparse-image initialization reference. Do not blindly replace arbitrary ASTC block payloads on the bridge: native guest uploads and unmapped guest page semantics are distinct.
- CI 49207122004 (182e238): GPU scalar BC6 unsigned log RMSE .0289718, signed .0324797; both zero sign reversals and pass existing independent gates on 1036 blocks. Raw payload remains 48/96 bytes per logical block. Enforce these quality gates in subsequent candidate validation, separately from runtime eligibility. Current branch changes, signed descriptor/host integration, actual Mali HDR support, memory and game tests still need verification; no definitive package.

## First native integration of qualified signed and scalar HDR encoders
- Both Android packaging and candidate CI now compile and independently gate the scalar HDR shaders; BC4 signed and split BC5 measurements are retained. Header generation embeds only qualified shader/reference pairs for 12 diagnostic probes (BC4, both BC5 split channels, 9 HDR scalar planes). The native bridge runs these separately from the advertised runtime mode mask, with disjoint scratch guard checks and per-encoder elapsed time. This establishes the next real-device compute validation step, not descriptor/sampling integration. Extra startup compile cost needs measurement; no new formats are advertised. Native probes cannot run in this GitHub CI without Mali hardware. Existing final ZIP release block remains until the host-aware runtime and game validation are complete.

## Full-resolution compressed upload packing
- For a single heavily padded compressed upload, compact source rows in command-private scratch before transcoding. Keep the existing source dependency, destination shape, mip/layer selection, and compute restore. Only choose this path for at most 256 row copies, at least 256 KiB removed and at least a 2:1 input-span reduction. Ordinary tight and multi-region uploads keep the previous path. Preflight and batch sizing share the same bounded plan; original guest offsets remain checked before compaction. Added arithmetic tests. Performance effect is workload-dependent and still requires measurement on Mali; no FPS or lighting fix is inferred.

## Full ARM64 link preflight and MaliPeanutGPT title policy
- Enable the existing full Android build workflow on CV2P12 pushes for native link, ELF/HAL symbol and dependency validation. The branch publishes only link reports and checksum, never an installable driver or release. Packaging and its driver artifact are explicitly disabled until runtime integration is completed and reviewed. Candidate CI remains separate.
- Correct the Stray title ID and the MaliPeanutGPT-derived default for Hogwarts texel-buffer GPU writeback: ON with dynamic rendering, matching Community Preview 1's documented validation (G925, not MC7). FC and Stray remain OFF. Explicit bridge override still wins. The unrelated bridge atomic rewrite remains disabled for Hogwarts. This is a source-derived compatibility adjustment, not proof of fixed lighting or FPS on MC7.
