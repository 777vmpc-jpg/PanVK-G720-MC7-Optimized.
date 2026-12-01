# FC 27 — incremental dual-source shader patch

Target source tree: `igawa6/peanuts-native`, revision `21d8242068b9` (the Peanuts Native source revision used in this project).

## What this patch changes

1. Adds the eight FC 27 pixel-shader keys from the upstream NXNative FC profile update to `dm/games/0100C49025D3E000/dual_want.tsv`. The eight keys were checked against this Peanuts revision's `shader_map.tsv`; all eight exist there and are pixel-stage records.
2. Ports the per-shader cache-key correction from NXNative commit `e52afc48dfb715ff3073788cd59c03d2b7e278e2`: `dmsh_build.py` now includes whether a shader is in `DUAL_WANT` in its cache key. Without this, a desktop/Mac shader build can restore a cached non-dual variant after the profile changes.
3. Adds a regression assertion that changing dual-source membership changes the affected pixel shader's cache identity.

Upstream provenance:
- Profile update (six to fourteen keys): https://github.com/seedds/nxnative/commit/ab3b3ad13ad6b01f3d7bf827976d1054a7c0eff6
- Cache-key correction: https://github.com/seedds/nxnative/commit/e52afc48dfb715ff3073788cd59c03d2b7e278e2

## Incremental behavior on Android

The pinned Peanuts source already has `dm/peanuts/reuse/shader_reuse.py`. Its dependency digest already includes per-shader `dual_want` membership, and the Android Vulkan builder reads that table in `vk_android_build.py` to emit `MOD_DUAL` when the translated SPIR-V supports it.

When the updated profile is included in the Peanuts app and its incremental reuse record/older library are available, an in-app Build can retain unchanged shader-library entries and translate changed entries plus a verification sample. The reuse implementation samples approximately 2% of reusable entries, with a minimum of 16 and maximum of 1,000, then checks them against the previous library. Related vertex shaders may also be rebuilt when their recorded paired-pixel dependencies change.

The `dmsh_build.py` cache-key hunk is for the desktop/Mac builder; it does not replace the Android `shader_reuse.py` path.

## Apply to a local Peanuts source checkout

From the Peanuts Native repository root:

```sh
git switch -c fc27-dual-source-incremental 21d8242068b9
git apply --check /path/to/peanuts-native-fc27-dual-source-incremental.patch
git apply /path/to/peanuts-native-fc27-dual-source-incremental.patch
python3 -m unittest dm/gfx/tests/test_dmsh_pairs.py
```

Do not delete the existing shader cache or previous FC shader library before the incremental Build.

## Important limitations

- This is a source patch, not a rebuilt APK, game pack, or shader binary. No game files are included.
- The Peanuts app must contain the updated profile for its Android Build to see the fourteen keys. Changing the Vulkan driver alone cannot add the missing `MOD_DUAL` modules.
- If the installed app has no previous reuse record/older library, its first Build may translate the full shader set; the reuse documentation says a library created before reuse records existed cannot be kept on the first run.
- The eight keys are upstream profile candidates. Their addition does not prove the stadium flicker is fixed on the Mali-G720 MC7. Validate the resulting library and the FC stadium visually on-device.
