#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# P97, P98: the exposure and histogram modules on a software Vulkan device. test_p97.sh <Vulkan include dir> <work dir>
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd); mkdir -p "$2"
cc -std=gnu11 -O1 -Wall -Wextra -Werror -Wno-missing-field-initializers -I"$1" -I"$here" "$here/test_p97_run.c" -o "$2/p97" -lvulkan -lm
VK_ICD_FILENAMES=${MC7_LVP_ICD:-$(ls /usr/share/vulkan/icd.d/lvp_icd*.json | head -1)} timeout 120 "$2/p97" "$2"
for i in 0 1 grass; do spirv-val --target-env vulkan1.1 "$2/p97-$i.spv"; done
echo "P97 PASS"
cc -std=gnu11 -O1 -Wall -Wextra -Werror -Wno-missing-field-initializers -I"$1" -I"$here" "$here/test_p99_scene_size.c" -o "$2/p99" && "$2/p99"
cc -std=gnu11 -O1 -Wall -Wextra -Werror -Wno-missing-field-initializers -Wno-unused-function -I"$1" -I"$here" "$here/test_p98_run.c" -o "$2/p98" -lvulkan -lm
VK_ICD_FILENAMES=${MC7_LVP_ICD:-$(ls /usr/share/vulkan/icd.d/lvp_icd*.json | head -1)} timeout 120 "$2/p98" "$2"
spirv-val --target-env vulkan1.1 "$2/p98.spv"
echo "P98 PASS"
# P103: the curve of the host's last step and the menu zoom drawn, the pass sequence. MC7_HOST_SPV=<dir>: also with the host's own present shaders (vka_*.spv)
glslangValidator -V --target-env vulkan1.1 "$here/test_p101.vert" -o "$2/p101-v.spv" >/dev/null
glslangValidator -V --target-env vulkan1.1 "$here/test_p101.frag" -o "$2/p101-f.spv" >/dev/null
printf '%s\n' '#version 450' 'layout(location=0) out vec4 a;layout(location=1) out vec4 b;' 'void main(){a=vec4(1.0);b=vec4(2.0);}' > "$2/p101-two.frag"
glslangValidator -V --target-env vulkan1.1 "$2/p101-two.frag" -o "$2/p101-two.spv" >/dev/null
cc -std=gnu11 -O1 -Wall -Wextra -Werror -Wno-missing-field-initializers -I"$1" -I"$here" "$here/test_p103_lvp.c" -o "$2/p103" -lvulkan -lm
host=()
if [ -n "${MC7_HOST_SPV:-}" ]; then
  for i in sgsr_present fsr_rcas fsr_easu crt rot; do host+=("$MC7_HOST_SPV/vka_${i}_frag.spv"); done
  host+=("$2")
fi
VK_ICD_FILENAMES=${MC7_LVP_ICD:-$(ls /usr/share/vulkan/icd.d/lvp_icd*.json | head -1)} timeout 120 "$2/p103" "$2/p101-v.spv" "$2/p101-f.spv" "$2/p101-two.spv" "$2/p103-curve.spv" "${host[@]}"
spirv-val --target-env vulkan1.1 "$2/p103-curve.spv"
if [ -n "${MC7_HOST_SPV:-}" ]; then for i in 0 1 2 3 4; do spirv-val --target-env vulkan1.1 "$2/p103-host-$i.spv"; done; fi
