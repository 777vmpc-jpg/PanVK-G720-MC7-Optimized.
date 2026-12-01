#!/usr/bin/env python3
"""Experimental NXNative host-only patch, pinned 21d8242068b9.
Not used by the Vulkan wrapper build. Preserve fences, swap locks, guest
mapping flags/name, protections and full-copy fallback on bitmap OOM.
Test on a spare host build before deployment."""
from pathlib import Path
import sys
if len(sys.argv) != 2:
    raise SystemExit("usage: apply-mc7-r109-host-sparse-giveback.py <NXNative source root>")
p = Path(sys.argv[1]) / "dm/gfx/vk_android/vka_mem.c"
s = p.read_text()
start = s.index("static void unplace(const seg_t *sp) {")
end = s.index("\n// PEANUTS: the holes", start)
body = s[start:end]
def replace(old, new):
    global body
    if body.count(old) != 1:
        raise SystemExit("unexpected host source, no changes made: " + old[:80])
    body = body.replace(old, new)
replace("    if (t != MAP_FAILED)\n        for (int k = 0; k < npr; k++) {",
        """    /* Record exactly the pages copied into the zero-initialized temporary
     * map. The fixed guest map is also zero-initialized: copying untouched
     * zero pages a second time needlessly commits them and burns bandwidth.
     * Bitmap OOM or a non-page-multiple length retains the original path. */
    size_t pages = n / 4096;
    uint8_t *copied = (t != MAP_FAILED && !(n % 4096) && pages)
        ? calloc(pages / 8 + !!(pages % 8), 1) : NULL;
    if (t != MAP_FAILED)
        for (int k = 0; k < npr; k++) {""")
replace("                if (o) memcpy(t + (a - s.lo), (const void *)a, 4096);",
        """                if (o) {
                    memcpy(t + (a - s.lo), (const void *)a, 4096);
                    if (copied) {
                        size_t page = (a - s.lo) / 4096;
                        copied[page / 8] |= (uint8_t)(1u << (page % 8));
                    }
                }""")
replace("            memcpy(dst, t, n);",
        """            if (!copied) memcpy(dst, t, n);
            else {
                /* Copy contiguous runs of nonzero pages; no second scan of
                 * source bytes and no mremap-induced VMA fragmentation. */
                for (size_t i = 0; i < pages;) {
                    if (!(copied[i / 8] & (1u << (i % 8)))) { ++i; continue; }
                    size_t first = i++;
                    while (i < pages && (copied[i / 8] & (1u << (i % 8)))) ++i;
                    memcpy((uint8_t *)dst + first * 4096, t + first * 4096,
                           (i - first) * 4096);
                }
            }""")
replace("    if (s.fd_alias) seg_free(&s, waited, fence);",
        "    free(copied);\n    if (s.fd_alias) seg_free(&s, waited, fence);")
# Refuse a repeat application through the exact anchors above.
p.write_text(s[:start] + body + s[end:])
print("Applied experimental host sparse give-back; rebuild and test NXNative separately.")
