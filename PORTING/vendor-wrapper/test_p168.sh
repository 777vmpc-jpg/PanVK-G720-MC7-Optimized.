#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# P168 (118.40.228) from the root of the workspace: test_p168.sh <new directory> <directories to include...>
set -euxo pipefail
p=PORTING/vendor-wrapper; d=$1; shift; mkdir -p $d
glslangValidator -V $p/test_p168.frag -o $d/r.spv; glslangValidator -V $p/test_p140.vert -o $d/v.spv
spirv-opt --inline-entry-points-exhaustive --eliminate-local-single-store --eliminate-local-multi-store --eliminate-dead-code-aggressive $d/r.spv -o $d/s.spv
cc -std=gnu11 -O1 -g -Wall -Wextra -Werror -Wno-missing-field-initializers -Wno-unused-function -fsanitize=address,undefined "$@" -I$p $p/test_p168.c -o $d/test
$d/test $d/s.spv $d/v.spv $d/out-
spirv-val --target-env vulkan1.0 $d/out-0.b.spv
python3 $p/check_p168.py $d out-0
if python3 $p/check_p168.py $d out-bad; then echo "a row in the wrong place was not found"; exit 1; fi
