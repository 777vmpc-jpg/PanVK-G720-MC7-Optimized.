#!/usr/bin/env python3
"""Exact upstream overlay. Defaults apply only to ARM Vulkan devices, keep overrides."""
from pathlib import Path
import sys
root=Path(sys.argv[1])
def edit(name, pairs):
    p=root/"dm/gfx/vk_android"/name
    s=p.read_text()
    for old,new in pairs:
        if s.count(old)!=1:
            raise SystemExit(f"Unexpected {name}: {old!r}")
        s=s.replace(old,new)
    p.write_text(s)
edit("vka.h", [("extern vka_dev V;", """extern vka_dev V;
/* MLNative: device identity, never fake capabilities. */
static inline int ml_mali(void) { return V.props.vendorID == 0x13b5u; }""")])
edit("vka_exec.c", [('VKA_ENV("DM_VK_CHUNK_PASS", VKA_CHUNK_PASS_DEFAULT)',
                     'VKA_ENV("DM_VK_CHUNK_PASS", ml_mali() ? 0 : VKA_CHUNK_PASS_DEFAULT)')])
edit("vka_dev.c", [
    ('VKA_ENVF("DM_VK_UPLOAD_BATCH_MB", 64.0)', 'VKA_ENVF("DM_VK_UPLOAD_BATCH_MB", ml_mali() ? 32.0 : 64.0)'),
    ('VKA_ENVF("DM_VK_UPLOAD_INFLIGHT_MB", 256.0)', 'VKA_ENVF("DM_VK_UPLOAD_INFLIGHT_MB", ml_mali() ? 96.0 : 256.0)')])
edit("vka_enc.c", [
    ('VKA_ENV("DM_VK_ENC_BATCH", 4096)', 'VKA_ENV("DM_VK_ENC_BATCH", ml_mali() ? 8192 : 4096)'),
    ('VKA_ENV("DM_VK_ENC_SPIN", 200)', 'VKA_ENV("DM_VK_ENC_SPIN", ml_mali() ? 25 : 200)')])
# Apply identical defaults to both prewarm paths, retain memory admission and
# native pipeline ordering. No modification to shaders or shader cache ABI.
p=root/"dm/gfx/vk_android/vka_pso.c"
s=p.read_text()
for old,new,n in [
    ('VKA_ENV("DM_VK_PREWARM_MAX", 8192)', 'VKA_ENV("DM_VK_PREWARM_MAX", ml_mali() ? 3072 : 8192)',2),
    ('VKA_ENV("DM_VK_PREWARM", V.qcom_old ? 0 : 4)', 'VKA_ENV("DM_VK_PREWARM", V.qcom_old ? 0 : ml_mali() ? 2 : 4)',2),
    ('VKA_ENV("DM_VK_PREWARM_MEM_MB", 2048)', 'VKA_ENV("DM_VK_PREWARM_MEM_MB", ml_mali() ? 1024 : 2048)',2)]:
    if s.count(old)!=n:
        raise SystemExit(f"Unexpected prewarm sites: {old!r}")
    s=s.replace(old,new)
p.write_text(s)
print("MLNative ARM-specific pass, upload, encoder and prewarm defaults applied.")
