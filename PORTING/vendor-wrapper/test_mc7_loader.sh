#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
src="$(cd "$(dirname "$0")" && pwd)"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
flags=(-std=gnu11 -D_GNU_SOURCE -O2 -Wall -Wextra -Werror -I"$1" -I"$src" -pthread)
make_entry(){
    local lib="$1"
    shift
    printf '#include "mc7_android_entry.h"\n' |
        cc "${flags[@]}" -x c -shared -fPIC -fvisibility=hidden -Wl,-z,defs "$@" - -ldl -o "$lib"
}
make_entry "$work/public.so"
make_entry "$work/self.so" "-DMC7_PUBLIC_VK=\"$work/self.so\""
make_entry "$work/absent.so" "-DMC7_PUBLIC_VK=\"$work/no-loader.so\""
cc "${flags[@]}" "$src/test_mc7_loader.c" -ldl -o "$work/client"
timeout 45 "$work/client" "$work/self.so" reject
timeout 45 "$work/client" "$work/absent.so" reject
timeout 45 "$work/client" "$work/public.so" "${2:-bootstrap}"
