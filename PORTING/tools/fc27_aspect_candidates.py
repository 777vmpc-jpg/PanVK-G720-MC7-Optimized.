#!/usr/bin/env python3
"""Read-only FC27 aspect candidate discovery, never emits an active patch."""
import argparse, json, struct, sys
from pathlib import Path
OLD = "570dc9f1750fa7ea9df20b95b482d039"
NEW = "464512b32a94dd3b6517a5b5d711d0d0"
SITE = 0xbf36794
WORD = bytes.fromhex("398ee33f")

def candidates(image, segments):
    for name, (start, size) in zip(("text", "ro", "data"), segments):
        pos = start
        while True:
            pos = image.find(WORD, pos, start + size)
            if pos < 0:
                break
            if pos % 4 == 0:
                yield {"offset": hex(pos), "segment": name}
            pos += 4

def compare(old, new, hits):
    if old[SITE:SITE+4] != WORD:
        raise ValueError("Reference word at original site does not match")
    for hit in hits:
        off = int(hit["offset"], 16)
        hit["matching_context_bytes"] = sum(
            old[SITE+i] == new[off+i] for i in range(-32, 36)
            if not 0 <= i < 4 and 0 <= SITE+i < len(old) and 0 <= off+i < len(new))
    return sorted(hits, key=lambda h: -h["matching_context_bytes"])

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--peanuts", required=True, type=Path)
    p.add_argument("--main", required=True, type=Path)
    p.add_argument("--reference-main", type=Path)
    args = p.parse_args()
    sys.path.insert(0, str(args.peanuts / "dm/tools"))
    import nso
    m = nso.read(args.main)
    if m.build_id[:16].hex() != NEW:
        p.error("Not FC27 1.8d.f570 main; refusing to use offsets")
    hits = list(candidates(m.image, m.segments))
    if args.reference_main:
        old = nso.read(args.reference_main)
        if old.build_id[:16].hex() != OLD:
            p.error("Reference is not 1.8d.6523")
        hits = compare(old.image, m.image, hits)
    print(json.dumps({"main_build": NEW, "candidate_count": len(hits), "candidates": hits,
                      "status": "UNVERIFIED: inspect camera/culling cross-references before enabling"}, indent=2))

if __name__ == "__main__":
    main()
