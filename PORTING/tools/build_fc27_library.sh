#!/usr/bin/env bash
set -euo pipefail
if [ "$#" -ne 3 ]; then echo "usage: $0 <Peanuts checkout> <local shader_split package> <new cache dir>" >&2; exit 2; fi
here="$(cd "$(dirname "$0")" && pwd)"
src="$(realpath "$1")"; pack="$(realpath "$2")"; out="$(realpath -m "$3")"
[ "$(git -C "$src" rev-parse HEAD)" = 663e598b3c9381410eae6ba66be1afe7dbf587ce ] || { echo "wrong Peanuts revision"; exit 2; }
patch="$here/../patches/peanuts-0111-fc27-upstream-dual-list.patch"
if git -C "$src" apply --check "$patch"; then git -C "$src" apply "$patch"; else git -C "$src" apply --reverse --check "$patch"; fi
python3 "$here/check_fc27_profile.py" "$src"
mkdir -p "$out"
cd "$src"
export DM_GAME=0100C49025D3E000 DMSH_VK_REQUIRE_ALL=1
python3 dm/gfx/tools/vk_android_build.py --target vulkan "$pack" "$out"
python3 dm/gfx/tools/vk_android_build.py --check "$out/v-67daf7a35f16/dmsh_vk.lib"
python3 "$here/verify_fc27_dual.py" "$src" "$out/v-67daf7a35f16/dmsh_vk.lib"
