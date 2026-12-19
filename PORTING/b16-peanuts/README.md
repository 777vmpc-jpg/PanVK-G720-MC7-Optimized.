# MC7 PanVK B16.2 Peanuts ID20

Based on 3db80f136ba2c387d28b0246a3822eb14c861cd8 (B16.1 Peanuts, Mesa 26.3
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
