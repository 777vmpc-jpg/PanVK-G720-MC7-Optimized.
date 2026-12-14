# SPDX-License-Identifier: MIT
# Derive the BC2 CPU reference from the pinned PR112 BC3 encoder.
# BC2 has independent 4-bit alpha values, not interpolated BC3 alpha.
# Keep the upstream endpoint/weight packing implementation independent
# of the GPU shader. Fail if the pinned reference changes.
import sys
from pathlib import Path

src = Path(sys.argv[1]).read_text()
start = src.index("static void bc3_one(")
end = src.index("\nvoid bc3_to_astc(", start)
bc2 = src[start:end].replace("bc3_one(", "bc2_one(", 1)
def replace_once(a, b):
    global bc2
    assert bc2.count(a) == 1, a
    bc2 = bc2.replace(a, b)
replace_once("""    uint8_t pa[8], a[16], a_min, a_max;
    uint64_t aidx = decode_bc4_pal(in, false, pa, a, &a_min, &a_max);""",
"""    uint8_t a[16], a_min = 255, a_max = 0;
    for (int i = 0; i < 16; i++) {
        a[i] = 17 * ((in[i / 2] >> (4 * (i % 2))) & 15);
        if (a[i] < a_min) a_min = a[i];
        if (a[i] > a_max) a_max = a[i];
    }""")
replace_once("""    uint8_t wa_map[8];
    for (int k = 0; k < 8; k++) wa_map[k] = best_w_for(pa[k], ua0, ua1, WQ_4);
""", "")
replace_once("uint32_t wa = wa_map[aidx >> (3 * i) & 7];", "uint32_t wa = best_w_for(a[i], ua0, ua1, WQ_4);")
Path(sys.argv[2]).write_text(src + "\n" + bc2 + """
void bc2_to_astc(const uint8_t *bc2, uint8_t *astc, uint64_t n) {
    pthread_once(&g_trits_once, trits_init);
    for (uint64_t i = 0; i < n; i++) bc2_one(bc2 + 16 * i, astc + 16 * i);
}
""")
