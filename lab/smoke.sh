#!/usr/bin/env bash
# Run the same assertions on each source tree, not a timing benchmark.
set -euo pipefail
script_dir="$(cd "$(dirname "$0")" && pwd)"
src="$(realpath "$1")/PORTING/vendor-wrapper"
out="$(realpath -m "$2")"
headers="$(realpath "${3:?pinned Vulkan headers required}")"
test -f "$headers/vulkan/vulkan_core.h"
grep -Fx "#define VK_HEADER_VERSION 363" "$headers/vulkan/vulkan_core.h"
export C_INCLUDE_PATH="$headers"
mkdir -p "$out"
cd "$out"
for t in p1_host p38_budget p33_budget copy_coalesce pool_bind w15 w16 cv2_light; do
  cc -std=c11 -O2 -Wall -Wextra -Werror "$src/test_$t.c" -o "test-$t"
  "./test-$t"
done
cc -std=c11 -O2 -Wall -Wextra -Werror -Wno-misleading-indentation -pthread "$src/test_alt021_defer.c" -o test-defer
./test-defer
# Same correctness fixtures as the full packaging workflow, now on both
# candidate and reference; includes the prior P47 regression path.
for t in cv12_copy cv12_signed_view; do
  cc -std=c11 -O2 -Wall -Wextra -Werror "$src/test_$t.c" -o "test-$t"
  "./test-$t"
done
cc -std=c11 -O2 -Wall -Wextra -Werror -DVK_NO_PROTOTYPES "$src/test_push_journal.c" -o test-push-journal
./test-push-journal
cc -std=c11 -O2 -Wall -Wextra -Werror -pthread -DVK_NO_PROTOTYPES "$src/test_desc_batch.c" -o test-desc-batch
./test-desc-batch
cc -std=gnu11 -O2 -Wall -Wextra -Werror -pthread -I"$src" "$src/test_tbuf_mirror.c" -o test-tbuf-mirror
env -u DM_TEMP MC7_TBUF_MIRROR=0 ./test-tbuf-mirror 0
env -u DM_TEMP MC7_TBUF_MIRROR=1 ./test-tbuf-mirror 1
env -u MC7_TBUF_MIRROR DM_TEMP=/t/0100C49025D3E000 ./test-tbuf-mirror 1
env -u MC7_TBUF_MIRROR DM_TEMP=/t/0100F7E00C70E000 ./test-tbuf-mirror 0
env -u DM_TEMP MC7_TBUF_MIRROR=1 MC7_TM_POOL_UPLOAD=0 ./test-tbuf-mirror 1
# B8 keeps the exact 114 P47 implementation; later search-budget tests do not apply.
if [[ -f "$src/test_b8_dual_membership.c" ]]; then
  cc -std=c11 -O2 -Wall -Wextra -Werror -pthread "$src/test_b8_dual_membership.c" -o test-b8-dual
  ./test-b8-dual
fi
cc -std=c11 -O2 -Wall -Wextra -Werror "$src/test_b8_shader_retry.c" -o test-b8-retry
./test-b8-retry
cc -std=c11 -O2 -Wall -Wextra -Werror "$src/test_b9_visual.c" -o test-b9-visual
./test-b9-visual
for t in w17 w18; do
  spirv-as --target-env vulkan1.1 --preserve-numeric-ids "$src/test_$t.spvasm" -o "$t-in.spv"
  spirv-val --target-env vulkan1.1 "$t-in.spv"
  cc -std=c11 -O2 -Wall -Wextra -Werror "$src/test_$t.c" -o "test-$t"
  "./test-$t" "$t-in.spv" "$t-out.spv"
  spirv-val --target-env vulkan1.1 "$t-out.spv"
done
glslangValidator -V --target-env vulkan1.1 -S frag "$src/test_nan_hold.frag" -o nh-in.spv
cc -std=c11 -O2 -Wall -Wextra -Werror "$src/test_nan_hold.c" -o test-nh
./test-nh nh-in.spv nh-out.spv 2 3
spirv-val --target-env vulkan1.1 nh-out.spv
test "$(spirv-dis nh-out.spv | grep -c OpKill)" = 3
glslangValidator -V --target-env vulkan1.1 -S vert "$src/test_uw_full.vert" -o w2-vs.spv
cc -std=gnu11 -O2 -Wall -Wextra -Werror "$src/test_witcher_fb.c" -o test-witcher-fb -l:libvulkan.so.1
icd="$(find /usr/share/vulkan/icd.d -maxdepth 1 -name 'lvp_icd*.json' -print -quit)"
test -n "$icd"
# Explicit identity gate: software execution must never be called Mali.
cc -std=c11 -O2 -Wall -Wextra -Werror "$script_dir/vk_identity.c" -o vk-identity -l:libvulkan.so.1
VK_ICD_FILENAMES="$icd" ./vk-identity software > vk-identity.txt
VK_ICD_FILENAMES="$icd" ./test-witcher-fb w2-vs.spv
# Draw and read a synthetic exposure data image through Vulkan, rather
# than merely validating the patched SPIR-V structure.
glslangValidator -V --target-env vulkan1.1 "$script_dir/exposure.vert" -o exposure-vs.spv
glslangValidator -V --target-env vulkan1.1 "$script_dir/exposure.frag" -o exposure-fs.spv
cc -std=c11 -O2 -Wall -Wextra -Werror -I"$src" "$script_dir/exposure.c" -o test-exposure -l:libvulkan.so.1
VK_ICD_FILENAMES="$icd" ./test-exposure exposure-vs.spv exposure-fs.spv exposure-patched.spv
spirv-val --target-env vulkan1.1 exposure-patched.spv
printf '%s\n' 'MC7 functional software smoke PASS (not Mali hardware)' > result.txt
