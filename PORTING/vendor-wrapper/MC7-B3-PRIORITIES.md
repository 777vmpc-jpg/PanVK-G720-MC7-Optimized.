# MC7 b3 priorities and acceptance gates
Base: ec9091b5275fe5ef8fc3a53712e3be8a7bd5c88b (b2 physical test).
- Balanced ADPF: normal CPU/GPU reports on, span/floor off, thermal guard on for exact FC/W3 host. Compare same scene, cache, cap and thermal headroom; no temperature in Celsius available from b2.
- P47: exact consecutive replay duplicates only; preserve barriers, range order and source confirmation. New skip counter; old byte counter remains planned bytes. Compare crowd appearance and copy counts. No measured saving yet.
- P68: b2 logged 53 candidate pipelines, hold=0, all RGBA16F; historical b8e5d704c13cb6e0 not observed. Need identify actual 256x1 target and producer, then validate NaN handling; no blanket brightness or HDR rewrite.
- Witcher missing vertex pool feedback: host vka_tex.c requires vertexPipelineStoresAndAtomics; b2 already uses eager textures plus pool feedback. Need bounded host-side texture preparation or proven bridge equivalent. Do not advertise false features or disable existing texture correctness safeguards.
- Subgroups: stock vka_shader.c rewrites 64-lane library to one invocation on this fixed 16-lane device. Need correct 16-lane shader library/translator; cannot reverse already-lowered SPIR-V generally. No spoofing.
- LSFG: stock vka_framegen.c checks nullDescriptor; need real implementation or host fallback, not false feature exposure.
- Memory: retain b2 reserve, prewarm and fence-aware lifetime protections. Need same-scene data before reducing residency, since prior dead-image pruning crashed Witcher.
- Preserve existing ASTC gates, ID9, camera, resolution, quality, no APK or external environment.
A CI pass is not a game rendering pass; require physical FC/W3 comparison for final release.
