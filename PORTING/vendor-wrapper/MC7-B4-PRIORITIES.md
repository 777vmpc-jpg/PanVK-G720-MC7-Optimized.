# MC7 b4
Base b2 (ec9091b5), revert b3 ADPF regression, restore span and floor hints with thermal safety. Keep b2 RAM reserve, ASTC and existing 20:9 behavior.
P47: merge consecutive overlapping/touching intervals only when identical buffer/image/layout and byte mapping; test gaps, offset mismatches, reverse order, exact duplicates. Existing synchronization unchanged. Measure actual saved bytes in game.
FC exposure: automatically log producer fragment hash of 256x1 render area and RGBA16F pipeline, no shader mutation without confirmed target. Historical P68 hash not observed in b3. Cannot claim lighting corrected.
Witcher vertex texture pool and LSFG: stock host checks vertexPipelineStoresAndAtomics/nullDescriptor before shader/descriptor work; real host support needed. No fabricated feature. Keep eager texture and feedback policy, no unsafe dead-image sweep.
64->16 subgroup: stock host rewrites before driver; correct 16-lane translator/library required, no fake subgroup sizes. No new APK.
Acceptance: CI gates plus matched physical scenes, compare FPS/thermal and actual rendering.