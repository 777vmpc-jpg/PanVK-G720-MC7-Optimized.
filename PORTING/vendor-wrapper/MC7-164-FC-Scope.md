# MC7 164 — FC scope and exact crowd search

Base 163: c7ebce43c8c0a27a031d4edce67ffd4868bf6475.
Android ARM64 vendor ID9. Original resolution, camera and texture formats.

## 163 physical logs

FC b208 104123:
* ASTC mode0 pipeline creation 0.43 ms, isolated cache seeded & saved.
* During regular match 50–55 FPS; dense intro/replays 16–24.5 FPS;
  GPU p50 reached 48.1ms, replay recording 44.3ms in critical windows.
* P47 image upload hooks (16384-wide) reached 275.7ms. Preserving the
  proven crowd mapping and its GPU order is critical.
* Legacy P68 hold used actual variant binds thousands of times. At end of a
  pass the bridge cleared a boolean but did not restore the original bound
  graphics pipeline. Vulkan state persists across classic render passes;
  the host may deduplicate binds. This is a concrete scope bug, not yet
  proven to be the sole cause of game exposure shifts.

DB 104442: 163 passed the earlier fatal transition; user reported match
excellent. Initial frame 3 12.896s (2372 new images, 3.491s first content,
5.668s fence waits). Frames 1015/16 first image work >2s each. Frame 2422
fence wait 5.573s. All ASTC cache creates <1ms. Do not modify the validated
DB match policy: enable only bounded resource timings for initial 120s
to distinguish bridge allocation/binding from runtime work. No watchdog,
texture format, memory or queue policy change for DB.

## Changes

FC official exact title/build: track actual requested and bound pipeline
on primary command buffer; enter and exit the existing 158 exposure area;
restore original on exit even if host skips the bind. Clear on reset and
secondary execution. No forced ultrawide; no new shader arithmetic. Cache,
BC7 RGBA8 and all other title profiles continue unchanged.
P47 candidate search skips re-reading addresses whose 32-bit prefixes
already failed and stops after the original exact 64B vote threshold.
Preserves range mapping, ambiguity rejection, refresh and two confirmations.
Reference 114 blob is proven from reversible patch; other pinned crowd
files remain byte-identical. Tested 50,000 synthetic candidate comparisons
and the full historical mirror unit suite; CPU timing not proof of FPS.

The Termux physical scope experiment deliberately uses red twin, green
original and compatible render passes. It isolates pipeline persistence;
it does not replay FC exposure shader or the game. Game visual validation
with 164 still needed.

## Termux physical Mali G720 MC7 results, driver c401000 (22 Dec)

Compatible pass sequence: without original restore all 512 pixels were red
(twin persisted); with original restore all 512 were green (correct).
All 50,000 candidate checks passed. Search timings, ms: sparse round 0
114=25.164 / 164=24.564; round 1 114=24.662 / 164=24.325. Dense round 0
114=66.730 / 164=63.478; round 1 114=66.090 / 164=62.487. Same 16 matches
each; approximately 5.2% reduction of elapsed time in dense synthetic
fixture. No claim of 5% game FPS or that exposure is already correct in FC.

## Startup / loading continuation (FC and DB)

Physical 163 host logs: FC frame 63: 1.77s total; 417 first images
1.443s. Frame 1815: 2 first images 744.2ms. Frame 3703: 1.443s.
DB frame 3: 12.896s with 2,372 first images, 3.491s first image work
and 5.668s fence wait; game match remains user-confirmed good.

In the Termux synthetic stock Vulkan test, 2,352 images per run,
batch=1 accumulated fence 1868.03 / 1962.04ms; batch=64 74.51 / 79.28ms.
Resource creation 383.81 / 456.87ms versus 193.66 / 210.79ms;
submit 113.37 / 134.11ms versus 2.67 / 2.60ms. Representative RGBA
51,76,102,255 correct in every run. This demonstrates amortization
on physical Mali, not the host's actual GPU timeline or game FPS.

Exact host tag v0.2.2.1-1, b208b0cc8ca47ddb38acfe956aa6e7a6a07847d2,
vka_dev.c: first-content batches already flush at fixed 64 MiB;
DM_VK_UPLOAD_INFLIGHT_MB is a live cap for pending staging, not a batch
size. FC log cap=32, available at setup=2783 MiB. A single full batch
can exceed that cap. Local bounded trial: 64 MiB only if exact official
FC, no pre-existing user value, baseline 32, at least 2560 MiB available,
and the already-loaded exact host exposes nxhost_env_changed. Restore
32 on crowd refresh, below 1536 MiB available, unavailable reading, or
70 seconds; preserve other explicit settings. Does not remove or shorten
any wait/fence or change game simulation. DB host already uses upload
batches and its default cap; no blind cap/encoder changes to its good match.
Collect native timeline duration in both games for first 120 seconds
and DB resource-only timing, including memory requirement calls.

Low-risk CPU reductions: one TLS image metadata slot per hash bucket
(256 -> 1024, still generation-validated, +18 KiB/thread), bypass empty
optional 3D diagnostic registries, avoid legacy ETC prepass whose result
strict ASTC creation discards. Native caps, image formats, image
ownership, quality, original resolution and synchronization are unchanged.
Local unit tests for cache collisions/invalidation, optional registry
occupancy (50,000 changes), capped startup policy, texture selection and
ASTC chains passed. The actual Android driver build and game FPS are
not yet validated. Build requested after completion of the local patch.
