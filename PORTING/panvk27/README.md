# MC7 PanVK27 G720 (b24)

PanVK (Mesa 27.0.0-devel) for the Mali-G720 MC7 of the Dimensity 8400 (POCO X7 Pro), on
the stock kbase kernel driver.

- Base: [JimVulkan/mali-panvk](https://github.com/JimVulkan/mali-panvk) v1.7.0, pinned at
  `f43437501d8cd8c0733327adaf87d818d86ce64b`. This is the Mesa 27 PanVK lineage that SyaVK
  is built from; SyaVK's own package targets the G925 (PAN_ARCH 13).
- Build: `.github/workflows/mc7-panvk27-g720.yml`. Same two stages as upstream `build.sh`
  (host tools with LLVM 19, then the NDK r29 cross build), with `buildtype=release` and
  `-march=armv8.2-a+fp16+dotprod+rcpc -mtune=cortex-a725` (no SVE, no LTO).
- Change to the tree: `apply.py` adds `panvk_mc7_policy.c` and `mc7_panvk_policy.h` to
  `src/panfrost/vulkan` and lists the source in its `meson.build`. Nothing else changes.

## What the policy does

When the driver is loaded by Peanuts Native (absolute `DM_TEMP`), a constructor sets the
same host profile that MC7 b23 sets for Native 0.2.1, 0.2.2 and 0.2.2.1, per title
(FC 27, DB Sparking! ZERO, Hogwarts Legacy, The Witcher 3, TOTK, DS2): the FC 27 draw path
(`DM_VK_SB_GW=0` and the 0.2.1 parity switches), upload threads, image and upload budgets,
ADPF and GPU floor, `DM_VK_PSO_ASYNC=0` for FC. Values the user set are kept, except the
ones b23 also forces. The pipeline cache gets its own file
(`vk_pipelines-MC7_panvk27-g720.bin`), so it never shares b23's cache.

Left out: Arm-driver workarounds, the FC 20:9 camera and replay-thread affinity (they live
in the b23 vendor bridge).

`test_mc7_panvk_policy.c` checks the result against b23's own code and against the values
of a b23 FC log on Native 0.2.2.1.

## Switches and logs

- `MC7_PANVK_POLICY=0`: no profile, plain PanVK.
- `MC7_CLASSIC_RP`, `MC7_TBUF_GW`, `MC7_IMG_LIMIT_MB`, `MC7_UPLOAD_MT`,
  `MC7_UPLOAD_MT_MIN`, `MC7_GPU_PROF`, `MC7_FC_FRAME=0`, `MC7_ALT021_PERF=0`: as in b23.
- PanVK's own switches (`PANVK_DEBUG`, `PANVK_NO_BC_EMU`, ...) work as upstream.
- Logs: `Download/mc7_panvk_<app>_<date>_<pid>.txt` (profile) and
  `Download/mc7_panvk_mesa_<app>_<date>_<pid>.txt` (Mesa warnings and errors), else in
  `Download/MC7-Logs` or `DM_TEMP`.

## License

The MC7 files are MIT. Mesa files keep their licenses; the package carries upstream's
`NOTICE.txt`.
