#!/usr/bin/env bash
# Optional licensed ARM tool; never silently substitute CPU timing.
set -euo pipefail
out="$(realpath "$1")"
bin="$(command -v malioc || true)"
if [[ -z "$bin" ]]; then
  echo "BLOCKED: install Arm Performance Studio Mali Offline Compiler (Mali-G720 support)"
  exit 77
fi
cd "$out"
for spec in nh-in:fragment nh-out:fragment w17-in:compute w17-out:compute w18-in:compute w18-out:compute; do
  name="${spec%:*}"
  stage="${spec#*:}"
  test -s "$name.spv"
  "$bin" --vulkan --core Mali-G720 --spirv "--$stage" --format json "$name.spv" > "$name.mali.json"
  python3 -m json.tool "$name.mali.json" >/dev/null
done
echo 'Mali offline reports produced; estimates only, not measured FPS'
