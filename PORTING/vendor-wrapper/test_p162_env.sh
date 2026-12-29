#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# test_p162_env.sh <work dir>
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd); mkdir -p "$1"
sed -n '/^static void p59_gpu_prof(const char \*build){/,/^    p78_host_pool(build);/p' "$here/mc7_vendor_hal.c" | sed '$d' > "$1/p162_env.inc"; echo "}" >> "$1/p162_env.inc"
cc -std=gnu11 -D_GNU_SOURCE -O1 -Wall -Wextra -Werror -I"$1" -I"$here" "$here/test_p162_env.c" -o "$1/p162"
for i in fc other off pw_off coop_on own; do
  env -u DM_VK_DEFER_FREE -u DM_VK_PRESENT_PREWAIT -u MC7_POOL_ROOM -u MC7_PRESENT_PREWAIT -u MC7_TM_FOUR \
      -u DM_COOP -u DM_COOP_DISCOVERY -u DM_COOP_INTERNET -u DM_COOP_JOIN -u DM_COOP_ROOM -u MC7_COOP \
      -u DM_VK_PSO_ASYNC -u DM_VK_PSO_SLOTS -u DM_VK_CHUNK -u DM_VK_REUP_SAME -u DM_VK_UB_INC -u DM_VK_IMG_GPU_ONCE \
      -u MC7_FC_PSO_ASYNC -u MC7_FC_CHUNK -u MC7_REUP_SAME -u MC7_UB_INC "$1/p162" $i
done
