#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# P163 (118.40.222) from the root of the workspace: test_p163.sh <new directory> <directories to include...>. Needs a software Vulkan driver and Khronos's SPIRV-Tools for this machine
set -euxo pipefail
p=PORTING/vendor-wrapper; d=$1; shift; mkdir -p $d/kept
glslangValidator -V $p/test_p140.vert -o $d/v.spv
glslangValidator -V $p/test_p163.frag -o $d/0.spv; glslangValidator -V -DOTHER $p/test_p163.frag -o $d/other.spv
spirv-opt --inline-entry-points-exhaustive --eliminate-local-single-store --eliminate-local-multi-store --eliminate-dead-code-aggressive --redundancy-elimination $d/0.spv -o $d/1.spv
c++ -std=c++17 -O1 -c $p/mc7_shader_opt.cpp -o $d/opt.o
cc -std=gnu11 -O1 -g -Wall -Wextra -Werror -Wno-missing-field-initializers -Wno-unused-function -fsanitize=address,undefined "$@" -I$p -c $p/test_p163.c -o $d/test.o
c++ -fsanitize=address,undefined $d/test.o $d/opt.o -o $d/test -lSPIRV-Tools-opt -lSPIRV-Tools -l:libvulkan.so.1 -lm
ASAN_OPTIONS=detect_leaks=0 $d/test $d/v.spv $d/kept $d/out- $d/other.spv $d/0.spv $d/1.spv
for f in $d/out-*.spv; do spirv-val --target-env vulkan1.0 $f; done
