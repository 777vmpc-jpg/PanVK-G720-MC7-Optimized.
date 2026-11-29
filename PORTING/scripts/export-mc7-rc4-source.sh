#!/usr/bin/env bash
set -euo pipefail

patch_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../patches" && pwd)"
output="$PWD/MC7-PanVK-Faux123-1.1.9-RC4-fonte-reconstruido.zip"
work="$(mktemp -d)"
trap 'rm -rf -- "$work"' EXIT

git init -q "$work/mesa"
git -C "$work/mesa" fetch --depth 1 https://github.com/mesa/mesa.git 5a07217f034b3e50d8c7c7794f97a2df1742613b
git -C "$work/mesa" checkout --detach FETCH_HEAD

gzip -dc "$patch_dir/mc7-rc4-reconstruction.mbox.gz" > "$work/reconstruction.mbox"
git -C "$work/mesa" -c user.name='PanVK reconstruction' -c user.email='panvk-reconstruction@localhost' am "$work/reconstruction.mbox"
test "$(git -C "$work/mesa" rev-parse 'HEAD^{tree}')" = 46c1678956a23ba0ed6b5db36bf6e29fbc260849
git -C "$work/mesa" apply --check "$patch_dir/mc7-rc4-meta-descriptors.patch"
git -C "$work/mesa" apply "$patch_dir/mc7-rc4-meta-descriptors.patch"
git -C "$work/mesa" diff --check
git -C "$work/mesa" add src/panfrost/vulkan/panvk_cmd_meta.h
tree="$(git -C "$work/mesa" write-tree)"
test "$tree" = 6c191c27d5b62761c97d375d30ecb8804d3c6f65

cp "$patch_dir/mc7-rc4-meta-descriptors.patch" "$work/MC7-PanVK-Faux123-1.1.9-Build-05-meta-descriptors.patch"
git -C "$work/mesa" archive --format=zip --prefix=mesa-panvk-rc4/ \
    --add-file="$work/MC7-PanVK-Faux123-1.1.9-Build-05-meta-descriptors.patch" \
    --output="$work/source.zip" "$tree"
mv -- "$work/source.zip" "$output"
printf '%s\n' "$output"
