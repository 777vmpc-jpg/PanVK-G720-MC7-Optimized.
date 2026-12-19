# MC7 118.40.149 — FC/DB follow-up on exact Native 0.2.2.1

Base: 118.40.148, native ID9 vendor wrapper, commit 4e5f443767aec742e8982e00818f7149dc1611b8.
This is independent of the experimental PanVK ID20 port. No app APK or extra
environment is required. Output is still native 1x, default docked; explicit
handheld selection stays with the launcher. No resolution, mip, camera or
crowd mirror downgrade. The game itself owns internal render-target sizes.

## Evidence (148, anonymized host/bridge captures)

- FC startup: first interval ~16 FPS with only 14 draws and median GPU
  7.7 ms, replay recording ~45 ms. Prewarm processed 1007 keys with two
  workers, 441 discarded and ~22 s of memory pressure waits. Later
  loading frame 2188 took 2.816 s. Wide texture copies and page faults
  appeared in the slow paths; regular gameplay reached ~57–60 FPS.
- DB: first major loading frame ~12.76 s, 2369 new images, ~243 MB
  file reads. 148 P94 trunc variants were rejected by SPIR-V validation;
  the original shader was kept. Zero skipped draws in the longframe
  records for both titles. These logs do not prove the cause of the
  visual symptoms or identify each cinematic camera event.

## P95 changes

- FC exposure: preserve the original and exposure pipeline handles for each
  command buffer. A draw after a scope transition selects the correct
  256x1 variant or restores the original only if the actual binding
  differs. Handle direct/indexed/indirect/count draws and aliases on the
  exact host. Reset/free and secondary command-buffer execution invalidate
  the tracked state. Repeated draws fast-path via scope epoch; no extra
  draw, barrier or change to the 114/B5 crowd data.
- FC on the reviewed host gets one startup prewarm worker below 3584 MiB
  available; keep native async graphics, cache, prewarm off choice and
  existing memory protections. DB caps background prewarm at two.
  The new P94 trunc pass is opt-in on FC/DB rather than recompiling
  speculative variants. FC P93 remains in place.
- DB: restore 114 BC texture decoder by default; return P93/P94
  module rewrites to opt-in. Native P92 GPU texel/storage visibility
  remains to preserve cel-shading effects. Use bounded parallel uploads
  (3 workers, 256 KiB) and retain host texture file backing under pressure
  with expanded textures. No forced NaN rewrite, no mip dropping.
- Fix the mislabeled DB P23 diagnostic. Existing optional A/B switches
  retained. Original 114 texture decode costs more bandwidth than ASTC;
  the tradeoff is deliberately in favor of the user's visual baseline.

## Validation

Local deterministic host/DB/shader policy and command-buffer scope fixtures
run with warnings as errors. CI must also pass policy (crowd blob hashes),
functional/software and ARM64 package workflows. Device confirmation is
required for replay lighting, texture correctness, FPS and load times.
