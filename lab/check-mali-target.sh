#!/usr/bin/env bash
# Run on an authorized Linux Vulkan target, not on the hosted CI runner.
# The identity gate is necessary, not sufficient to establish hardware fidelity.
set -euo pipefail
src="$(cd "$(dirname "$0")" && pwd)"
out="$(realpath "$1")"
mkdir -p "$out"
cc -std=c11 -O2 -Wall -Wextra -Werror "$src/vk_identity.c" -o "$out/vk-identity" -lvulkan
"$out/vk-identity" mali | tee "$out/mali-identity.txt"
echo 'Mali G720 proprietary Vulkan identity observed; bridge and game not tested' | tee "$out/mali-status.txt"
