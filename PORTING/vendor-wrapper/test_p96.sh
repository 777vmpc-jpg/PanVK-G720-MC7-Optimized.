#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# P96: warps on another subgroup size. test_p96.sh <Vulkan include dir> <empty work dir>
# Good shaders must give the exact values on a software device whose subgroups are neither 32 nor 64;
# shaders where a barrier could be skipped by some threads must all be refused.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd); inc=$1; out=$2; mkdir -p "$out"
cc=(clang -std=gnu11 -Wall -Wextra -Werror -Wno-unused-function -I"$here")
"${cc[@]}" -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=all "$here/test_p96_warp32.c" -o "$out/warp32"
cc -std=gnu11 -O1 -w -I"$inc" "$here/test_p96_run.c" -o "$out/run" -lvulkan
good=0; bad=0; ran=0
for f in "$here"/test_p96/*.comp; do
  n=$(basename "$f" .comp)
  glslangValidator -V --target-env vulkan1.1 "$f" -o "$out/$n.O0.spv" >/dev/null
  spirv-opt -O "$out/$n.O0.spv" -o "$out/$n.O2.spv"
  spirv-opt --inline-entry-points-exhaustive --ssa-rewrite --eliminate-dead-code-aggressive "$out/$n.O0.spv" -o "$out/$n.O1.spv"
  for o in O0 O1 O2; do
    r=0; "$out/warp32" "$out/$n.$o.spv" "$out/$n.$o.out.spv" >"$out/$n.$o.txt" || r=$?
    case "$n.$o" in
      bad_*|reduce.O0) test "$r" = 1; bad=$((bad+1)); continue;;   # (reduce.O0: a ballot through a function, not provable)
    esac
    test "$r" = 0; good=$((good+1))
    spirv-val --target-env vulkan1.1 "$out/$n.$o.out.spv"
    case $n in viavar) k=reduce;; *) k=$n;; esac
    VK_ICD_FILENAMES=${MC7_LVP_ICD:-$(ls /usr/share/vulkan/icd.d/lvp_icd*.json | head -1)} timeout 120 "$out/run" "$out/$n.$o.out.spv" "$k"
    ran=$((ran+1))
  done
done
"$out/warp32" --fuzz "$out"/{reduce.O2,votes.O0,viavar.O0,after.O1,bad_loop.O2,bad_call.O0}.spv
echo "P96: $good rewritten and $ran executed exactly, $bad refused PASS"
