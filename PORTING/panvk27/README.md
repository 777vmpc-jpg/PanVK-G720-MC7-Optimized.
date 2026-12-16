# MC7 PanVK27 G720 (b25)

PanVK (Mesa 27.0.0-devel) for the Mali-G720 MC7 of the Dimensity 8400 (POCO X7 Pro), on
the stock kbase kernel driver.

- Base: [JimVulkan/mali-panvk](https://github.com/JimVulkan/mali-panvk) v1.7.0, pinned at
  `f43437501d8cd8c0733327adaf87d818d86ce64b`. This is the Mesa 27 PanVK lineage that SyaVK
  is built from; SyaVK's own package targets the G925 (PAN_ARCH 13). v1.7.0 already has the
  placed-map fix for the MT6899 (JimVulkan/mali-panvk#40, black screen in DB on a G720 MC8);
  b24 passed Peanuts' placed-map check on the MC7.
- Build: `.github/workflows/mc7-panvk27-g720.yml`. Same two stages as upstream `build.sh`
  (host tools with LLVM 19, then the NDK r29 cross build), with `buildtype=release` and
  `-march=armv8.2-a+fp16+dotprod+rcpc -mtune=cortex-a725` (no SVE, no LTO).
- Changes to the tree: `apply.py` (every anchor checked to occur once):
  - adds `panvk_mc7_policy.c`, `panvk_mc7_devinfo.c`, `panvk_mc7_policy.h` and
    `mc7_panvk_policy.h` to `src/panfrost/vulkan` and lists the sources in its `meson.build`;
  - `panvk_instance.c`, `panvk_physical_device.c`: the profile at `vkCreateInstance` and
    `vkCreateDevice`, the GPU facts once the device is made;
  - `panvk_mempool.h`, `panvk_mempool.c`: the BO pool bound below.

## What the policy does

In a Peanuts Native title process (absolute `DM_TEMP`), the first `vkCreateInstance` or
`vkCreateDevice` sets the same host profile that MC7 b23 sets for Native 0.2.1, 0.2.2 and
0.2.2.1, per title (FC 27, DB Sparking! ZERO, Hogwarts Legacy, The Witcher 3, TOTK, DS2):
the FC 27 draw path (`DM_VK_SB_GW=0` and the 0.2.1 parity switches), upload threads, image
and upload budgets, ADPF and GPU floor, `DM_VK_PSO_ASYNC=0` for FC. Values the user set are
kept, except the ones b23 also forces. The pipeline cache gets its own file
(`vk_pipelines-MC7_panvk27-g720.bin`), so it never shares b23's cache.

b24 did this from a load-time constructor. Peanuts loads the driver once, for its readiness
check, before it sets the title's paths, so b24's profile was never applied (its FC log shows
two asynchronous pipeline threads, where b23 sets none). The host reads these switches after
it makes its instance, as it did with b23, which applied them from the same calls.

Left out: Arm-driver workarounds, the FC 20:9 camera and replay-thread affinity (they live
in the b23 vendor bridge).

`test_mc7_panvk_policy.c` checks the result against b23's own code and against the values
of a b23 FC log on Native 0.2.2.1.

## BO pool bound

v1.7.0 keeps at most 16 MiB of a command pool's BOs between resets and never a BO over
4 MiB. PanVK gives every compute dispatch that uses shared memory its own workgroup memory
BO (several MiB each on the G720: size x instances x core id range), so those BOs were freed
at every command buffer reset and made again by the kernel in the next frame; b24's FC log
has up to 10 ms of driver time per dispatch at the start of a match. b25 keeps what the
pool's command buffers handed back lately: the largest single return of the current and the
previous window of 128 returns plus an eighth, at least 16 MiB and at most 256 MiB per BO
pool, the oldest BOs freed first. Memory still follows the workload: after light frames the
pool is back under 16 MiB within two windows.

`test_bo_pool.py` builds the inserted text with Mesa's own list and macro headers and checks
reuse, decay and the cap against the v1.7.0 rule.

## Switches and logs

- `MC7_PANVK_POLICY=0`: no profile, plain PanVK (the BO pool bound stays).
- `MC7_CLASSIC_RP`, `MC7_TBUF_GW`, `MC7_IMG_LIMIT_MB`, `MC7_UPLOAD_MT`,
  `MC7_UPLOAD_MT_MIN`, `MC7_GPU_PROF`, `MC7_FC_FRAME=0`, `MC7_ALT021_PERF=0`: as in b23.
- PanVK's own switches (`PANVK_DEBUG`, `PANVK_NO_BC_EMU`, ...) work as upstream.
- Logs: `Download/mc7_panvk_<app>_<date>_<pid>.txt` (when and what was applied, then three
  `gpu` lines: shader cores and masks, thread and task limits, texture formats and the BC
  emulation path, tiler heap, placed maps) and `Download/mc7_panvk_mesa_<app>_<date>_<pid>.txt`
  (Mesa warnings and errors from the first load on), else in `Download/MC7-Logs` or `DM_TEMP`.

## License

The MC7 files are MIT. Mesa files keep their licenses; the package carries upstream's
`NOTICE.txt`.
