#!/usr/bin/env bash
# TOTK 1.4.3 offline baseline retranslation. Never installs a library or writes the game pack.
set -euo pipefail
[[ $# == 3 ]] || { echo "usage: $0 <peanuts checkout> <original shader split pkg> <new output dir>" >&2; exit 2; }
src=$(realpath "$1"); pkg=$(realpath "$2"); out=$(realpath -m "$3")
[[ -d "$pkg" && ! -e "$out" ]] || { echo "Input split must exist and output must be new" >&2; exit 2; }
case "$(git -C "$src" rev-parse HEAD)" in 21d8242068b9*) ;; *) echo 'Wrong host checkout' >&2; exit 2;; esac
[[ -z "$(git -C "$src" status --porcelain --untracked-files=no)" ]] || { echo 'Modified host sources; refusing baseline' >&2; exit 2; }
tool="$src/dm/gfx/tools/vk_android_build.py"
command -v spirv-val >/dev/null
export DM_GAME=0100F2C0115B6000 DMSH_VK_REQUIRE_ALL=1
export J=${J:-2}
version=$(python3 "$tool" --version)
[[ "$version" == c1eff1d2d8c1 ]] || { echo "Unexpected shader chain $version" >&2; exit 2; }
mkdir -p "$out"
python3 "$tool" --target vulkan "$pkg" "$out" 2>&1 | tee "$out/build.log"
lib="$out/v-$version/dmsh_vk.lib"
[[ -s "$lib" ]]
python3 "$tool" --check "$lib" 2>&1 | tee "$out/validation.log"
sha256sum "$lib" | tee "$out/sha256.txt"
echo 'Baseline produced; no installation or Mali-specific optimization performed.'
