#!/usr/bin/env python3
"""Add the MC7 policy source to a pinned mali-panvk tree.

usage: apply.py <mali-panvk checkout>

Checks the pinned commit, copies panvk_mc7_policy.c and mc7_panvk_policy.h into
src/panfrost/vulkan and lists the source in its meson.build. Nothing else in the
tree changes.
"""
import pathlib
import shutil
import subprocess
import sys

PIN = "f43437501d8cd8c0733327adaf87d818d86ce64b"  # JimVulkan/mali-panvk v1.7.0
HERE = pathlib.Path(__file__).resolve().parent
ANCHOR = "  'panvk_bc_emu.c',\n"
ADDED = "  'panvk_mc7_policy.c',\n"


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    tree = pathlib.Path(sys.argv[1]).resolve()
    head = subprocess.run(["git", "-C", str(tree), "rev-parse", "HEAD"], check=True,
                          capture_output=True, text=True).stdout.strip()
    if head != PIN:
        sys.exit("error: mali-panvk is at %s, expected the pinned %s" % (head, PIN))
    vk = tree / "src" / "panfrost" / "vulkan"
    meson = vk / "meson.build"
    text = meson.read_text()
    if ADDED in text:
        sys.exit("error: the MC7 policy is already listed in %s" % meson)
    if text.count(ANCHOR) != 1:
        sys.exit("error: the source list anchor is not unique in %s" % meson)
    for name in ("panvk_mc7_policy.c", "mc7_panvk_policy.h"):
        if (vk / name).exists():
            sys.exit("error: %s already exists in the tree" % name)
        shutil.copyfile(HERE / name, vk / name)
    meson.write_text(text.replace(ANCHOR, ANCHOR + ADDED))
    print("MC7 policy added to mali-panvk %s" % PIN[:12])


if __name__ == "__main__":
    main()
