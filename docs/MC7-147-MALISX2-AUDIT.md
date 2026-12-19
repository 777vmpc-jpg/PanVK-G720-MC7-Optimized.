# MC7 P93 (118.40.147) — malisx2 v0.7.2 compatibility audit

Source: https://github.com/bmdhacks/malisx2/releases/tag/v0.7.2
Release revision: 1a8e3cbe73abcca49870cfa892a3669cb294f291.
Mesa revision: 2b7d7b56958ec5d5eecf30ca49df443085645fd1.
Reviewed text source/configuration inventory (166 files). This is an independent
vendor HAL adaptation, not a replacement GPU driver.

## Integration
- Native ASTC decode-mode support is discovered separately from MapMemory2.
  Match malisx2's wide FP16 default for LDR UNORM; keep caller-requested
  decode precision and sRGB/HDR types. Old forced narrow is opt-in only.
  Wide decoding could cost performance, but avoids silently reducing precision.
- Pipeline cache namespace by validated title ID, preserving native GPU, driver
  version, UUID, private directory ownership, 16 MiB bound, pressure checks
  and caller-owned caches. Early checkpoint (4 pipelines/5s) then 16/20s;
  identical payload hash skips disk rewrite. Legacy cache retained.
- Independently implement direct NonUniform dataflow repair inspired by Mesa
  commit 6c96fd1ce45f: add the missing result decoration to OpImage sourced
  from a directly decorated sampled image or operand. Require existing
  capability, exact supported FC/DB Native host, validate before use, retain
  original if rejected. Native compiler defect and visual impact not proven.
- Explicit ELF 16 KiB alignment, verified at packaging.
- Test ASTC precision, namespace, malformed/valid SPIR-V, idempotence and
  persistent cache safety. Synthetic shader validated by spirv-val.

## Not portable to native ID9
The upstream compiler, kernel submission, AFBC, Kraid/Bifrost/IDVS, Linux WSI,
and PGO trained for a different emulator/GPU are not vendor-bridge settings.
No binary modifications to libGLES_mali, no Mesa driver substitution. 
MALISX2_MEASURE/debug.malisx2.measure is a profiling switch, not a general
optimization; do not enable costly global measurement by default.

## Regression policy
Base a9f162a6ad3489cd3dbb6fbe90dab6e48a0ba9bd (146): FC rollback to 142,
P91 opt-in; DB 144/145 retained. No changes to crowd mirror or game resolution
selection, 1x docked default with app handheld choice; internal game render
resolution is not forcibly rewritten. No APK, no extra environment required.
Physical device validation pending. First run may populate the new cache;
neither FPS improvements nor correction of the reported crowd/lighting
regressions can be guaranteed by CI alone.
