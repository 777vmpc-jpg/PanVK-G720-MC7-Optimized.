#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# test_p162_env.sh <work dir>
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd); mkdir -p "$1"
sed -n '/^static void p59_gpu_prof(const char \*build){/,/^    p78_host_pool(build);/p' "$here/mc7_vendor_hal.c" | sed '$d' > "$1/p162_env.inc"; echo "}" >> "$1/p162_env.inc"
cc -std=gnu11 -D_GNU_SOURCE -O1 -Wall -Wextra -Werror -I"$1" -I"$here" "$here/test_p162_env.c" -o "$1/p162"
for i in fc other off pw_off own; do env -u DM_VK_DEFER_FREE -u DM_VK_PRESENT_PREWAIT -u MC7_POOL_ROOM -u MC7_PRESENT_PREWAIT -u MC7_TM_FOUR "$1/p162" $i; done
