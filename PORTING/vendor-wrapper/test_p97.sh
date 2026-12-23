#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# P97, P98: the exposure and histogram modules on a software Vulkan device. test_p97.sh <Vulkan include dir> <work dir>
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd); mkdir -p "$2"
cc -std=gnu11 -O1 -Wall -Wextra -Werror -Wno-missing-field-initializers -I"$1" -I"$here" "$here/test_p97_run.c" -o "$2/p97" -lvulkan -lm
VK_ICD_FILENAMES=${MC7_LVP_ICD:-$(ls /usr/share/vulkan/icd.d/lvp_icd*.json | head -1)} timeout 120 "$2/p97" "$2"
for i in 0 1 dim; do spirv-val --target-env vulkan1.1 "$2/p97-$i.spv"; done
echo "P97 PASS"
cc -std=gnu11 -O1 -Wall -Wextra -Werror -Wno-missing-field-initializers -I"$1" -I"$here" "$here/test_p99_gpu_time.c" -o "$2/p99" && "$2/p99"
cc -std=gnu11 -O1 -Wall -Wextra -Werror -Wno-missing-field-initializers -Wno-unused-function -I"$1" -I"$here" "$here/test_p98_run.c" -o "$2/p98" -lvulkan -lm
VK_ICD_FILENAMES=${MC7_LVP_ICD:-$(ls /usr/share/vulkan/icd.d/lvp_icd*.json | head -1)} timeout 120 "$2/p98" "$2"
spirv-val --target-env vulkan1.1 "$2/p98.spv"
echo "P98 PASS"
