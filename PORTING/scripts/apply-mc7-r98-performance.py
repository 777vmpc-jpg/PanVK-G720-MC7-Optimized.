#!/usr/bin/env python3
"""R98: bounded NXNative performance profile, after all R97 fixes."""
from pathlib import Path
import sys
p = Path(sys.argv[1]) / "src/panfrost/vulkan/panvk_physical_device.c"
s = p.read_text()
changes = {
    'setenv("DM_VK_WORKER", "0", 1);': 'setenv("DM_VK_WORKER", "1", 1);',
    'setenv("DM_VK_PREWARM", "0", 1);': 'setenv("DM_VK_PREWARM", "1", 1);',
    'setenv("DM_VK_PREWARM_MAX", "768", 0);': 'setenv("DM_VK_PREWARM_MAX", "768", 1);',
    'setenv("DM_VK_PREWARM_OVERLAP", "0", 0);': 'setenv("DM_VK_PREWARM_OVERLAP", "0", 1);',
    'setenv("DM_VK_PSO_SLOTS", "1", 0);': 'setenv("DM_VK_PSO_SLOTS", "1", 1);',
    'setenv("DM_VK_UPLOAD_BATCH_MB", "24", 0);': 'setenv("DM_VK_UPLOAD_BATCH_MB", "16", 1);',
    'setenv("DM_VK_UPLOAD_INFLIGHT_MB", "128", 0);': 'setenv("DM_VK_UPLOAD_INFLIGHT_MB", "64", 1);',
    'setenv("DM_VK_UPLOAD_BATCH", "0", 1);': 'setenv("DM_VK_UPLOAD_BATCH", "1", 1);',
    'setenv("DM_VK_UPLOAD_MT", "0", 1);': 'setenv("DM_VK_UPLOAD_MT", "2", 1);',
    'MC7 R93 CSF recovery profile:': 'MC7 R98 bounded performance profile:',
}
for old, new in changes.items():
    if s.count(old) != 1:
        raise SystemExit(f"R98 missing or ambiguous anchor: {old}")
    s = s.replace(old, new, 1)
needle = '      setenv("DM_VK_PREWARM", "1", 1);'
s = s.replace(needle, needle + '''
      setenv("DM_VK_WORKER_FRAMES", "1", 1);
      setenv("DM_VK_PREWARM_HEAVY_MS", "500", 0);
      setenv("DM_VK_PREWARM_MEM_MB", "2048", 0);
      /* Preserve exact raw-block readback; do not use lazy raw mode. */
      setenv("PANVK_BC_RAW", "store", 0);''', 1)
# Do not let R98's speed profile remove the R97 correctness safeguards.
for required in [
    'setenv("DM_VK_ENC", "0", 1);',
    'setenv("DM_VK_GPL", "0", 1);',
    'setenv("DM_VK_PSO_ASYNC", "0", 1);',
    'setenv("DM_VK_CS_ASYNC", "0", 1);',
    'setenv("DM_VK_ZSHARE", "0", 1);',
    'minStorageBufferOffsetAlignment = 64;',
]:
    if required not in s:
        raise SystemExit(f"R98 correctness guard missing: {required}")
p.write_text(s)
print("R98: one prewarm worker, one replay frame, two upload helpers, 16 MiB upload batches / 64 MiB in flight; encoder and async draw skipping remain off")
