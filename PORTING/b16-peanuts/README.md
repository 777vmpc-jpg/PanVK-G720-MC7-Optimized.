# MC7 PanVK B16.4 Peanuts ID20

Based on fc134480a6318b21e4983f5ec75c402c8698d870 (B16.3 Peanuts, Mesa 26.3
RC4 reconstruction). This is an experimental native Android ICD, independent
of the vendor wrapper. Keep the existing app scale, frame cap, graphics PSO
preference, resolution mode, texel visibility and texture formats.

## Changes

- Reuse Build 23's private Android Mesa cache fallback, depth-bounds internal
  shader setup and bounded heap retirement. Import patches 192, 220 and 221
  from zenithblue-oss/panvk-kbase-android at cf70e02b918e1864cbcd746a7fefa57b96c673ce.
  Preserve completion checks before moving destruction to the worker, cap
  its pending list to four, honour trim/reset and clean the used part of
  transient pools. Sample successful import logs, retain warnings and failures.
- On Peanuts b208b0cc8ca4, FC and Sparking ZERO default to no in-pass
  splitting. Keep mandatory guest synchronization and GPU-written texel reads.
  Restore first-use compute dispatches by waiting for a missing compute PSO.
  Limit shader prep to two threads, keep asynchronous pool give-back for DB only.
  These defaults allow explicit overrides. Background graphics compilation
  can still skip graphics draws while the cache is cold.
- DB goes from 150 to 512 draws at an eligible pass boundary, 8/32 KiB
  encoder batching. FC uses a 1280 MiB cache reserve, 2 ms prune budget
  and 40 us encoder spin. Preserve the host cache namespace for learned keys.
- FC on G720 MC7 only: request robust buffer access on the observed Features2
  path using a local copy, preserving the remainder of the feature chain.
  MC7_FC_BUFFER_GUARD=0 disables that trial. This may cost shader time.
  It is not a proven fix for the CSF 0x88 fault. No faults are suppressed.
- Run test_policy.c with mc7_peanuts_policy.c and -pthread. CI checks the
  pinned source tree and patches, AArch64 ELF, guard markers and ZIP entries.

## On-device comparison

FC lost the device at frame 2643 on B16 and frame 725 on B16.1. Check the opening scene, a match
and a goal replay. Compare frame pacing, major faults, memory pressure
and GPU errors. In DB compare the same battle twice. Watch queue submissions,
encoder drain, GPU time and skipped draws. First-use waits and memory
reclamation may cost time. No FPS gain or stability claim before device tests.

## B16.2 stability trial

Both FC captures ended with CSF exception 0x88 and zero skipped draws in
the affected submission. Neither identifies the offending resource.
On b208b0cc8ca4 and FC, default to synchronous host pool give-back. On
the observed G720 MC7 also use the Kbase fallback flush ID (zero) before
application streams, leaving the initialization path intact. Record pre-
and post-CALL markers per ring entry without per-draw debug stores or
changing fence completion. Look for the conservative Kbase flush message
and compare subqueue marks with the last completed sequence if it fails.
MC7_FC_VISIBILITY=0 disables the latter trial. Explicit app defaults win.
Both cache maintenance and synchronous returns may cost time.

## B16.4 Sparking ZERO

The B16.3 capture on Peanuts b208b0cc8ca4 ended in device loss at
frame 4656. All three groups reported 0xc1. No specific resource has been
identified. The last pace window, ending at frame 4648, recorded 11.1 fps,
GPU busy p50/p90 94.7/113.6 ms, recording 64.3 ms including 35.7 ms in
driver submits. Timings overlap. Prewarm completed 311 of 311 keys.
There were 250 skipped draws waiting for asynchronous graphics through
frame 4500, with no failed pipeline creations. This may affect first use.

In the last 20 reported batches of 256 submissions the heap path took
21.480478 s, with 1,178 renewals and 513 pressure events. Sync and emission
took 5.071 and 51.953 ms respectively across those batches. The heap time
includes GPU waits. Pressure counts alone cannot isolate their cost.

- Use eight descriptor slots on this exact title, host and GPU. Keep four
  on other queues. Freeze capacity before the first renewal. Both subqueues
  must still progress strictly past retirement before descriptor reuse.
- Batch work until 131072 estimated units for the default 65536 budget.
  Retain the existing job trigger and hard pressure threshold of 262144.
  Restore the original worker chunk count and remove B16.3 spare deferral.
  This may increase peak memory. Worker retirement remains bounded at four
  pending contexts and overflow uses the normal synchronous path.
- Request robust buffer access on the same Features2 path as FC. This can
  cost shader time and cannot prevent all invalid GPU addresses. Device
  loss is still propagated. MC7_DB_QUEUE=0 disables the DB trial.
- Compare the same arena menu and battle with warm caches. In the
  B16.4 DB queue log, wait/spare values are subsets of heap microseconds
  per 256 submissions. Track GPU p50/p90, skipped draws, available RAM
  and stability past the previous failure. No device result yet.
