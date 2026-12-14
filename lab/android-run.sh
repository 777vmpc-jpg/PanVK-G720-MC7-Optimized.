#!/usr/bin/env bash
# Run on a host with an already authorized ADB connection to a chosen
# Android FVP or physical test device. No root, no game or system changes.
set -euo pipefail
dir="$(cd "$(dirname "$0")" && pwd)"
serial="${1:?authorized adb serial required}"
out="${2:?output directory required}"
mkdir -p "$out"
(cd "$dir" && sha256sum -c SHA256SUMS)
a=(adb -s "$serial")
"${a[@]}" get-state | grep -Fx device
test "$("${a[@]}" shell getprop ro.product.cpu.abi | tr -d '\r')" = arm64-v8a
remote="$("${a[@]}" shell 'mktemp -d /data/local/tmp/mc7-lab.XXXXXXXX' | tr -d '\r')"
[[ "$remote" =~ ^/data/local/tmp/mc7-lab\.[A-Za-z0-9]+$ ]]
trap '"${a[@]}" shell rm -rf "$remote" >/dev/null 2>&1 || true' EXIT
for f in vk-identity test-exposure test-witcher-fb exposure-vs.spv exposure-fs.spv w2-vs.spv; do
    "${a[@]}" push "$dir/$f" "$remote/$f"
done
"${a[@]}" shell "chmod 700 '$remote/vk-identity' '$remote/test-exposure' '$remote/test-witcher-fb'"
"${a[@]}" shell "cd '$remote' && ./vk-identity mali" | tee "$out/identity.txt"
"${a[@]}" shell "cd '$remote' && ./test-exposure exposure-vs.spv exposure-fs.spv exposure-patched.spv" | tee "$out/exposure.txt"
"${a[@]}" shell "cd '$remote' && ./test-witcher-fb w2-vs.spv" | tee "$out/framebuffer.txt"
"${a[@]}" pull "$remote/exposure-patched.spv" "$out/exposure-patched.spv"
echo 'Stock Mali synthetic probes PASS; no MC7 bridge or game FPS test' | tee "$out/status.txt"
