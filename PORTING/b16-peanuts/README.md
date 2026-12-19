# MC7 PanVK B16 — Peanuts FC/DB ID20

Exact base: port commit cdc72b256929d8c0c53ad23065687441ff5f4dc8,
Mesa 5a07217f034b3e50d8c7c7794f97a2df1742613b plus the pinned RC4 reconstruction.
The CI checks the exact B16 Mesa tree before applying anything new.

Changes:
- Build 17 CSF fragment bounds clamp (only rasterization outside the actual
  framebuffer is prevented, not a resolution change).
- Build 21 public 64-bit provoking-vertex helper address correction;
  accept the equivalent already-present expression, not a failed patch.
- Conservative native host defaults for recognized Peanuts revisions
  8d8214e74b60, 7ee9f0c957e9, b208b0cc8ca4 and exact FC27,
  Dragon Ball Sparking! ZERO and Kakarot title IDs. The latest user FC/DB
  logs identify b208b0cc8ca4 on Android API 37. Keep host GPU texel-buffer
  write tracking, retain live GPU images, bound startup work and use an
  isolated pipeline cache. Apply after readiness if paths are not set at
  first library load. Explicit application values always win.
- No vendor HAL, binary import, driver ID change, texture-format override,
  shader precision change, aspect override, forced 1080p or downscaling.
  Use the launcher at 1x; only it and the game own render resolution.
- No proprietary ID9 texel mirror or NaN pass is copied into this RC4 tree:
  those require a separate verified native port. FC replay lighting and
  crowd, DB's internal 768x432 render target and visual texture defects are
  not established fixed here.

Validation: 5 isolated host-policy unit cases; exact upstream Mesa entrypoint
anchor integration; CI checks patch application and ARM64 ICD/ZIP. On-device
readiness and actual FC/DB gameplay remain mandatory. Test both in the
same Peanuts 0.2.2.1, title at 1080p/1x in launcher, and capture game log,
driver display log, and video of match/replay or arena/battle. Identify ID20
from runtime Vulkan properties, not package name. Compare with unmodified B16.
