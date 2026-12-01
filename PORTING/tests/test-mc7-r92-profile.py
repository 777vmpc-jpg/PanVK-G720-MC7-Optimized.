#!/usr/bin/env python3
"""Guard the R92 first-frame safety profile against accidental omissions."""
from pathlib import Path
import sys

if len(sys.argv) != 2:
    raise SystemExit("usage: test-mc7-r92-profile.py PATCH")

patch = Path(sys.argv[1]).read_text()
required = {
    "inline replay worker": '+         setenv("DM_VK_WORKER", "0", 1);',
    "inline command encoder": '+         setenv("DM_VK_ENC", "0", 1);',
    "GPL disabled": '+         setenv("DM_VK_GPL", "0", 1);',
    "zero-shared image aliasing disabled": '+      setenv("DM_VK_ZSHARE", "0", 1);',
    "upload batches disabled": '+      setenv("DM_VK_UPLOAD_BATCH", "0", 1);',
    "upload helpers disabled": '+      setenv("DM_VK_UPLOAD_MT", "0", 1);',
    "profile audit log": '+      mesa_logi("MC7 R92 stability profile: worker=%s encoder=%s GPL=%s PSO_ASYNC=%s upload_batch=%s upload_mt=%s zshare=%s",',
}
for label, anchor in required.items():
    if patch.count(anchor) != 1:
        raise SystemExit(f"missing or duplicated R92 requirement: {label}")
if "device->vk.properties.minStorageBufferOffsetAlignment = 64;" not in patch:
    raise SystemExit("native 64-byte storage alignment baseline missing")
print("MC7 R92 profile guard: all serialization, upload isolation, and 64-byte baseline anchors passed")
