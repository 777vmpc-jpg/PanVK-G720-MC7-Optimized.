#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# P97, P98: the exposure and histogram modules on a software Vulkan device. test_p97.sh <Vulkan include dir> <work dir>
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd); mkdir -p "$2"
cc -std=gnu11 -O1 -Wall -Wextra -Werror -Wno-missing-field-initializers -I"$1" -I"$here" "$here/test_p97_run.c" -o "$2/p97" -lvulkan -lm
VK_ICD_FILENAMES=${MC7_LVP_ICD:-$(ls /usr/share/vulkan/icd.d/lvp_icd*.json | head -1)} timeout 120 "$2/p97" "$2"
for i in 0 1 dim; do spirv-val --target-env vulkan1.1 "$2/p97-$i.spv"; done
echo "P97 PASS"
cc -std=gnu11 -O1 -Wall -Wextra -Werror -Wno-missing-field-initializers -I"$1" -I"$here" "$here/test_p99_scene_size.c" -o "$2/p99" && "$2/p99"
cc -std=gnu11 -O1 -Wall -Wextra -Werror -Wno-missing-field-initializers -Wno-unused-function -I"$1" -I"$here" "$here/test_p98_run.c" -o "$2/p98" -lvulkan -lm
VK_ICD_FILENAMES=${MC7_LVP_ICD:-$(ls /usr/share/vulkan/icd.d/lvp_icd*.json | head -1)} timeout 120 "$2/p98" "$2"
spirv-val --target-env vulkan1.1 "$2/p98.spv"
echo "P98 PASS"
# P101: the tone curve and the menu zoom drawn, the pass sequence and the pace; P102: the sharpened read against the same written in GLSL
glslangValidator -V --target-env vulkan1.1 "$here/test_p101.vert" -o "$2/p101-v.spv" >/dev/null
glslangValidator -V --target-env vulkan1.1 "$here/test_p101.frag" -o "$2/p101-f.spv" >/dev/null
printf '%s\n' '#version 450' 'layout(location=0) out vec4 a;layout(location=1) out vec4 b;' 'void main(){a=vec4(1.0);b=vec4(2.0);}' > "$2/p101-two.frag"
glslangValidator -V --target-env vulkan1.1 "$2/p101-two.frag" -o "$2/p101-two.spv" >/dev/null
glslangValidator -V --target-env vulkan1.1 "$here/test_p102.frag" -o "$2/p102-f.spv" >/dev/null
glslangValidator -V --target-env vulkan1.1 -DREF "$here/test_p102.frag" -o "$2/p102-ref.spv" >/dev/null
cc -std=gnu11 -O1 -Wall -Wextra -Werror -Wno-missing-field-initializers -I"$1" -I"$here" "$here/test_p101_lvp.c" -o "$2/p101" -lvulkan -lm
VK_ICD_FILENAMES=${MC7_LVP_ICD:-$(ls /usr/share/vulkan/icd.d/lvp_icd*.json | head -1)} timeout 120 "$2/p101" "$2/p101-v.spv" "$2/p101-f.spv" "$2/p101-two.spv" "$2/p101-tone.spv" "$2/p102-f.spv" "$2/p102-ref.spv" "$2/p102-both.spv"
spirv-val --target-env vulkan1.1 "$2/p101-tone.spv"
spirv-val --target-env vulkan1.1 "$2/p102-both.spv"
