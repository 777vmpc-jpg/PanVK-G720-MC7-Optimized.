# MC7 PanVK27 G720 (b26)

Base: SyaVK `v0.0.2-ahb-plain-20261204` (commit 187d67e, adesyaefull/panvk-kbase-android-g925-release),
Mesa 27.0.0-devel PanVK for the kbase kernel driver. SyaVK already lists the G720 in its model table;
the base is kept as published. CI builds it with KRAID off (`-Dpanfrost-rust=false`).

`apply.py` adds only:

- `panvk_mc7_policy.c` / `mc7_panvk_policy.h`: the Peanuts Native per-title profile, applied at the
  game's vkCreateInstance (or vkCreateDevice). The host's draw-path switches (SB_GW, TBUF_GW,
  CLASSIC_RP, GAR_MEMO, UBM_HASH, GMEM_BYPASS, TEX/IMG_RETYPE, CHUNK_PASS, DRV_MEMO/STAMP,
  TEX_MEMO) are left at the host's defaults: b23 set them for its Arm vendor bridge.
  `MC7_PANVK_POLICY=0` turns the profile off.
- `panvk_mc7_devinfo.c`: GPU facts in the MC7 log (`Download/mc7_panvk_*.txt`).
- `panvk_device_memory.c`: host-visible memory of devices with memoryMapPlaced is a dma-buf from
  the system heap, so placed maps (Peanuts guest memory) work; MT6899 kbase refuses MAP_FIXED.

b25's BO pool change is not carried. Not tested on a device.
