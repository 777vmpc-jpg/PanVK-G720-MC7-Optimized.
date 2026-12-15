#!/usr/bin/env bash
# TC2 lab only. Never installs anything on a physical phone.
set -euo pipefail
mode=${1:-check}
workspace=${TC2_WORKSPACE:?Set TC2_WORKSPACE to the official TC2 workspace}
workspace=$(realpath "$workspace")
script_dir=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
deploy="$workspace/output/android-fvp/deploy/tc2"
case "$mode" in
  check|boot)
    missing=0
    for f in bl1-tc.bin fip-tc.bin scp_ramfw.bin scp_romfw.bin android.img ramdisk_uboot.img; do
      if [[ -s "$deploy/$f" ]]; then printf 'OK %s\n' "$f"; else printf 'MISSING %s\n' "$f"; missing=1; fi
    done
    if [[ ! -x "${TC2_MODEL:-}" ]]; then echo 'MISSING executable TC2_MODEL'; missing=1; fi
    if [[ ! -f "$workspace/run-scripts/tc2/run_model.sh" ]]; then echo 'MISSING official run_model.sh'; missing=1; fi
    (( missing == 0 )) || exit 10
    if [[ "$mode" == boot ]]; then
      cd "$workspace"
      exec bash ./run-scripts/tc2/run_model.sh -m "$TC2_MODEL" -d android-fvp -n user
    fi
    ;;
  build)
    # Full Android compilation: fail before syncing if host is undersized.
    disk=$(df -B1 --output=avail "$workspace" | tail -1)
    mem=$(awk '/MemTotal:|SwapTotal:/{n+=$2} END{printf "%.0f", n*1024}' /proc/meminfo)
    (( disk >= 400000000000 && mem >= 32000000000 )) || { echo 'Need 400 GB free disk and 32 GB RAM+swap per ARM guide'; exit 11; }
    export PLATFORM=tc2 FILESYSTEM=android-fvp TC_GPU=hwr-prebuilt TC_TARGET_FLAVOR=fvp
    cd "$workspace/build-scripts"
    bash ./setup.sh
    bash ./run_docker.sh ./build-all.sh build
    ;;
  probe)
    # Connect only to a local FVP with the expected product name.
    serial=127.0.0.1:5555
    adb connect "$serial"
    [[ "$(adb -s "$serial" shell getprop ro.product.name | tr -d '\r')" == tc_fvp ]] || { echo 'Not a TC2 Android guest'; exit 12; }
    [[ "$(adb -s "$serial" shell getprop sys.boot_completed | tr -d '\r')" == 1 ]] || { echo 'Guest boot incomplete'; exit 13; }
    cc="${ANDROID_NDK_HOME:?Set ANDROID_NDK_HOME}/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android31-clang"
    temp=$(mktemp -d)
    trap 'rm -rf "$temp"' EXIT
    "$cc" -std=c11 -O2 -Wall -Wextra -Werror "$script_dir/vk_identity.c" -o "$temp/mc7_identity" -lvulkan
    adb -s "$serial" push "$temp/mc7_identity" /data/local/tmp/mc7_identity
    adb -s "$serial" shell chmod 700 /data/local/tmp/mc7_identity
    adb -s "$serial" shell /data/local/tmp/mc7_identity mali
    echo 'Mali identity passed; no bridge or game performance certified'
    ;;
  *) echo 'Usage: bash tc2_lab.sh check|build|boot|probe'; exit 2;;
esac
