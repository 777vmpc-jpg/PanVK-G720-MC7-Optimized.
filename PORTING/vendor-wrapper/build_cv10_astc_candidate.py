# SPDX-License-Identifier: MIT
# Compile candidate shader without changing the established runtime paths.
from pathlib import Path
import sys
from cv11_astc_partitions import glsl
base=Path(sys.argv[1]).read_text()
decoder=Path(sys.argv[2]).read_text()
fit=glsl()+Path(sys.argv[3]).read_text()
# Reuse the same tested BC7 decode, not ETC2 encoding.
start=decoder.index("CARR(uint, BC7_P2, 64)")
end=decoder.index("/* Transcode one BC block",start)
part=decoder[start:end]
prefix="""#define I(x) int(x)
#define U(x) uint(x)
#define GLOBAL
#define CARR(type, name, n) const type name[n] = type[n](
#define CEND );
#define PX_GRP 0
int g_px[16],g_v[16];
"""
anchor="#if MC7_ASTC_MODE == 4"
assert base.count(anchor)==1
base=base.replace(anchor,"#if MC7_ASTC_MODE == 0 || MC7_ASTC_MODE == 8\n#if MC7_ASTC_MODE == 8\n"+prefix+part+"\n#endif\n"+fit+"\n#elif MC7_ASTC_MODE == 4")
base=base.replace("(MC7_ASTC_MODE==4||MC7_ASTC_MODE==5)?8u:16u","(MC7_ASTC_MODE==0||MC7_ASTC_MODE==4||MC7_ASTC_MODE==5)?8u:16u")
Path(sys.argv[4]).write_text(base)
