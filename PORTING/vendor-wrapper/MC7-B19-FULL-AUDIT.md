# Consolidated FC 27 review — 2026-12-15

## Measured evidence
Eleven FC sessions (pace windows, median FPS/GPU busy p50/replay ms/descriptor-write us):
| Session | Windows | FPS | GPU | Replay | Writes |
|---|---:|---:|---:|---:|---:|
|052140|44|50.3|14.75|14.2|2.175|
|055539|34|52.2|14.2|13.05|2.155|
|064402|46|42.25|17.1|16.3|1.875|
|071055|30|50.0|15.3|14.1|1.945|
|111108 B5|32|46.5|14.7|15.1|1.99|
|125319|42|42.55|15.45|15.45|2.21|
|180254 B11|90|39.3|15.95|24.7|14.985|
|182906 B12|56|29.05|15.7|30.45|20.095|
|185012 B13|55|37.2|16.5|26.1|19.46|
|200358 B17|58|31.4|16.8|30.0|19.06|
|203402 B18|39|46.3|14.2|20.0|10.96|

Core 1.4 FC: 21 windows, 9.6 FPS / 19.7 GPU / 82.4 replay / 3.76 sampled writes, cold cache; two missing fragment library keys 6959fc410c799407 and 57d7c32f2dfe2cde. Core 1.4 Sonic on Adreno: 63 windows, 31.0 FPS / 10.5 GPU / 6.6 replay / 0.74 writes, different GPU and game, not a performance target. The comparisons are not scene-controlled. B18 final 47.7 FPS. B18 warmed 5,866,614-byte cache, 461 pipelines; host 0.2.2.1. Last display sample includes substantial P47 copying, which is a cumulative transfer counter, not allocated RAM. CPU replay still dominant. No proven FPS or lighting fix.

## Graphics
Official FC native camera plan five words, ratio 2.2222; dev Core lacked P67 pack discovery and kept 16:9. User reports normal goal lighting on dev Core with mild flicker and uncertain replay issues. Different engine, shader library chain, feature policy and cache make this a hypothesis rather than controlled A/B. B19 removes P62 global vertex mutation for FC hotfix, retains existing P69 8-bit format gate (not guaranteed UI-only); native 20:9 maintained. Never force squeeze or clamp scene lighting. The B18 trace reports three recurring 256x1 fragment passes, keys 0411433a1c925d63, 219a8eb8b61c973b and b8e5d704c13cb6e0, with vertex b41b28a60db798cd, viewport 256x-1; final attachment format 97 RGBA16F, full triangle, no blend. These are host keys, not HAL FNV hashes. No pixels or shader bytes available, so no proof of NaN or cause. New HDR16 test uses synthetic SPIR-V and actual P68 transformer to check four channels, negative and >1 finite values, and invalid outputs with a flipped viewport. It cannot validate actual FC shader correctness, temporal exposure or camera consistency.

## Conformance and compatibility
Both Core reports are on MaliStock, not the MC7 bridge. Summary passed=9 (seven fallback), failed=0; nine entries: HAL probe/adaptive plus seven fallback tests. Forced shadow/BC/no-null micro-soak 112.95 FPS, ordinary fallback 148.46 FPS, 1000 synthetic draws per frame. No Vulkan CTS certification. No native BC, nullDescriptor, placed mapping, fd alias or GPL support reported; push descriptor and dynamic vertex input advertised, not proof safe in game. Never spoof capabilities or replace P47. Actual Core code revision not reviewed here; no automatic admission. B18 physical ASTC seven probes with 1024 blocks each passed, not universal visual accuracy. Retain thermal policy, original resolution, ID9 and other titles. 
## Lab gate
Pinned upstream nine algorithm tests, BC5 equivalence, host policy, shader validation, P47/descriptor tests, existing R32 exposure fixture, added RGBA16F fixture before Android ZIP packaging, ARM64 link and software execution. Do not upload raw user logs to repository; only derived aggregate results and shader identifiers necessary to review. No actual Mali GPU execution in GitHub runner. Remaining tests: same-host 16:9 vs 20:9 vs P62/P69 isolated comparison on device; actual exposure source bytes and temporal history; replay/cutscene/crowd checks; real frame time and memory. No claim of 60 FPS or complete game repair.
