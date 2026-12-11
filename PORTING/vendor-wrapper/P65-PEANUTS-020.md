# 118.40.116-PN020-test: Peanuts Native 0.2.0 policy

Base driver: `3745994fa17279a0756fdaf28047be3cc857de27`, Actions run
48650221171 (118.40.115). Target: POCO X7 Pro, Mali-G720 MC7, 8 GB RAM;
Dragon Ball Sparking! ZERO, EA SPORTS FC 27 and Hogwarts Legacy.

The exact [Peanuts v0.2.0-1 release](https://github.com/igawa6/peanuts-native/releases/tag/v0.2.0-1)
points to `24f42e1b109dde7fd6c86c4fa5b66fec12379739`. Accept that full
revision or its 12-character build ID. Do not treat it as 0.1.11 or enable
the old version-sensitive shader, descriptor, compression or memory rewrites.

Previously, `mc7_performance_defaults()` first installed old host settings,
then treated 0.2.0 as unknown and forced `DM_VK_GPU_FLOOR=0`,
`DM_VK_GPU_FLOOR_ADPF=0` and `DM_VK_ADPF_SPAN=0`. This disables the host's
GPU frame-work reporting policy even when the launcher requested it.
The dedicated 0.2.0 branch keeps native defaults and explicit settings.
It also avoids the old forced classic-pass, synchronous-PSO and file-backed
texture defaults. Upload concurrency, resolution, thermal limits and memory
budgets remain owned by the new host. Explicit MC7 aliases still apply.

The old P47 FC27 mirror searches guest memory and inserts additional GPU
row copies. On 0.2.0 it defaults off: the release's `vka_tbuf.c` already
refreshes row images at first use and after tracked GPU writes. Set
`MC7_TBUF_MIRROR=1` to compare if the crowd regresses. Older versions retain
their existing mirror default.

Source review: `dm/gfx/vk_android/vka_dev.c` (`vka_floor_adpf`, `floor_via`),
`vka_perf.c` (`span_pct`), `vka_tex.c` (upload helpers), and `vka_tbuf.c`, all
at the release commit above. This is a compatibility/performance candidate,
not proof that the reported slowdown is caused solely by these settings.

Validation: host policy tests cover all three title IDs, both commit forms,
unknown/fork rejection, preservation of absent and explicit settings, aliases,
and separation from older feature gates. Mirror tests cover default-off on
0.2.0, forced-on and unchanged 0.1.11 behavior. Existing driver CI still builds
ARM64 and runs shader/CPU tests. No Mali hardware is available in CI.

Device comparison: use the same game build, save, scene, resolution and FPS
cap on 115 and this candidate. Warm shaders first; compare several minutes
of FPS/frame time, RAM, GPU clock/load and temperature, including crowd and
texture correctness. Check the driver log for `P65 Peanuts 0.2.0`; absence
means the installed host build does not match this gate. Record `DM_BUILD_COMMIT`
before extending it to another revision. No measured FPS gain is claimed.
