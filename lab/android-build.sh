#!/usr/bin/env bash
# Cross-compile native probes against Android's public Vulkan loader.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
src="$(realpath "$1")/PORTING/vendor-wrapper"
headers="$(realpath "$2")"
ndk="$(realpath "$3")"
out="$(realpath "$4")"
cc="$ndk/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android31-clang"
test -x "$cc"
mkdir -p "$out/android"
"$cc" -std=c11 -O2 -Wall -Wextra -Werror -I"$headers" "$here/vk_identity.c" -o "$out/android/vk-identity" -lvulkan
"$cc" -std=c11 -O2 -Wall -Wextra -Werror -I"$headers" -I"$src" "$here/exposure.c" -o "$out/android/test-exposure" -lvulkan
"$cc" -std=gnu11 -O2 -Wall -Wextra -Werror -I"$headers" -I"$src" "$src/test_witcher_fb.c" -o "$out/android/test-witcher-fb" -lvulkan
cp "$out/exposure-vs.spv" "$out/exposure-fs.spv" "$out/w2-vs.spv" "$out/android/"
for f in vk-identity test-exposure test-witcher-fb; do
  file "$out/android/$f" | grep -E 'ARM aarch64|ARM64'
done
echo 'Android ARM64 compiled; execution on Mali not performed'
