#!/usr/bin/env python3
"""Validate FC27 source profile, not a runtime or GPU test."""
from pathlib import Path
import csv, sys
root = Path(sys.argv[1])
p = root / "dm/games/0100C49025D3E000"
keys = [s.split()[0] for s in (p/"dual_want.tsv").read_text().splitlines() if s.strip() and not s.startswith("#")]
expected = set("0d34c6ac020eb776 1029fc461a009a04 2f8cf470efdd0618 488191a1b35d5c20 49246b24de92903d 7fea71b3931b3a64 8c3a58176b62918e ae1e490686acc612 b5aae7280a615617 bb5a9abd45b6e603 c2f500667f0b764c eb182b85889234f4 f6f6e6e385786cb7 fd130033fe7e7065".split())
assert len(keys) == len(expected) and set(keys) == expected, "wrong dual-source list"
rows = csv.DictReader((s for s in (p/"shader_map.tsv").open() if not s.startswith("#")), delimiter="\t")
available = {r["dm_ctl_sha16"] for r in rows if r["stage"] == "pixel"}
missing = sorted(expected - available)
print("14 upstream dual-source keys; absent in committed pixel map:", missing)
assert not missing, "missing keys require rebuilding the game shader map from matching game data"
game = (p/"game.tsv").read_text()
assert "464512b32a94dd3b6517a5b5d711d0d0" in game
assert not any(s.startswith("aspect_plan\t464512b32a94dd3b6517a5b5d711d0d0") for s in game.splitlines()), "unverified f570 aspect row"
gts = (root/"dm/third_party/ryujinx/src/Ryujinx.Graphics.Shader/Translation/Optimizations/GlobalToStorage.cs").read_text()
assert "gtsContext.Ampere &&" in gts and "GetBaseAddressCbWithOffset(base1, src2" in gts
print("PASS source profile; actual shader regeneration and aspect verification remain required")
