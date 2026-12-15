# MC7 b6 FC — acceptance and scope

Frozen reference: stable/mc7-b5-fc114, commit 751b3c79c2d2336877958a8c3b501c46b34b9afd. CI run 49516737722, artifact 16866218993. Do not modify the reference. User physical test on 2026-12-15: crowd, general lighting and shadows correct; only goal/goalkeeper area dark, startup scene stutters remain.

## Physical b5 trace
Session 20261215-111108, exact host 8d8214e74b60, native ID9, P47 from 114, 3 upload helpers / 262144-byte threshold. 32 pace windows: median 46.5 FPS, range 11.6–60.0; median GPU busy p50 14.7 ms, replay recording 15.1 ms, texture prepare 9.3 ms. These are mixed scenes, not a controlled comparison. Frame 2448 at 59.86 s: 2741.3 ms whole-frame duration, GPU 14.7 ms; cause not isolated. Frame 71 at 7.38 s: 927 ms whole frame, 47 new images with first content 407.7 ms, replay 432 ms, guest condition wait 417.2 ms (overlap possible, do not sum). Frame 240: 533.8 ms whole frame with replay recording 536.3 ms (different accounting intervals). 403681 process major faults cumulative, last available RAM 570 MiB. Prewarm 428 pipelines made, 441 dropped, zero frame-path wait. P47 final four images mapped of nine followed, 4175 refreshes. ASTC seven modes each 1024 blocks zero mismatches. Thermal status 0; no Celsius or GPU clock data.

## Scope
- Preserve byte-identical P47 mirror and tests from b5 (blobs 88fdcd6e2720425260d2c7a638c251551fa1697e and cf535386b019229cc67d4156653d37314b7b8906), camera, texture quality, ADPF, ID9 and existing shadow/lighting behavior. No broad shader rewrite or exposure multiplier.
- Goal-area darkness: confirm actual producer, format, attachment usage and invalid numeric values before any P68 change. All 53 logged float pipelines have hold=0; historical hash not present. The 256x1 host log's shared-page skip messages do not prove a bug. No pixel capture or exact scene-to-pipeline association in supplied logs.
- Startup/cutscenes: prioritize first-content creation, replay CPU and memory pressure, distinguish guest stalls and fence waits; do not attribute every long frame to GPU or shader compilation. Optimize without dropping textures, reducing resolution, changing crowd discovery or weakening synchronization.
- Compare identical stadium, team selection and camera, same cache state and thermal conditions. Verify goalkeeper area, midfield, crowd, player shadows, entry, replay and no regression. Report median and long-frame tail, not just peak FPS.
- No APK, no external env, no PanVK. One candidate ZIP only once a meaningful change is integrated and passes CI.
