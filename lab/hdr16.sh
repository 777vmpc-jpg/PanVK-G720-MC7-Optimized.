#!/usr/bin/env bash
set -euo pipefail
root="$(realpath "$1")"
out="$(realpath -m "$2")"
headers="$(realpath "$3")"
mkdir -p "$out"
cd "$out"
icd="$(find /usr/share/vulkan/icd.d -maxdepth 1 -name 'lvp_icd*.json' -print -quit)"
test -n "$icd"
export VK_ICD_FILENAMES="$icd"
cc -std=c11 -O2 -Wall -Wextra -Werror -I"$headers" "$root/lab/vk_identity.c" -o vk-identity -l:libvulkan.so.1
./vk-identity software
glslangValidator -V --target-env vulkan1.1 "$root/lab/exposure.vert" -o hdr-vs.spv
glslangValidator -V --target-env vulkan1.1 "$root/lab/exposure16.frag" -o hdr-fs.spv
cc -std=c11 -O2 -Wall -Wextra -Werror -I"$headers" -I"$root/PORTING/vendor-wrapper" "$root/lab/exposure16.c" -o test-hdr -l:libvulkan.so.1
./test-hdr hdr-vs.spv hdr-fs.spv hdr-patched.spv
spirv-val --target-env vulkan1.1 hdr-patched.spv
echo "PASS: synthetic HDR16 numerical test only; game exposure/camera causality remains unverified"
