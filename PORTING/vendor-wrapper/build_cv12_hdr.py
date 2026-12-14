# SPDX-License-Identifier: MIT
"""Compose ASTC HDR shader with the pinned existing BC6H decoder."""
from pathlib import Path
import sys
base=Path(sys.argv[1]).read_text()
src=Path(sys.argv[2]).read_text()
fit_path=Path(sys.argv[3])
fit=fit_path.read_text()
# PanVK csf-v11/202 MIT encoder, pinned source retained next to adapter.
encoder=(fit_path.parent/"mc7_cv12_panvk_hdr_enc.h").read_text()
marker="/* MC7_PANVK_HDR_ENCODER */"
assert fit.count(marker)==1
fit=fit.replace(marker,encoder)
# Keep all original decoder notices, tables and helper definitions.
start=src.index("/* Copyright")
end=src.index("void main()",start)
decoder=src[start:end]
main=src[end:]
start=main.index("    DecodedInterpolation interp;")
end=main.index("    uint packed_rg",start)
body=main[start:end]
assert body.count("is_signed = (format == VK_FORMAT_BC6H_SFLOAT_BLOCK);")==1
body=body.replace("is_signed = (format == VK_FORMAT_BC6H_SFLOAT_BLOCK);","is_signed = signed_mode;")
decode_fn="uvec3 cv12_bc6_half(uvec4 payload,int linear_pixel,bool signed_mode){\n"+body+"\n return uvec3(rgba_result)&uvec3(65535u);\n}\n"
# Avoid macro / function collisions with the LDR encoder.
anchor="#if MC7_ASTC_MODE == 4"
assert base.count(anchor)==1
base=base.replace(anchor,"#if MC7_ASTC_MODE == 9 || MC7_ASTC_MODE == 10 || MC7_ASTC_MODE == 11\n"+decoder+"\n"+decode_fn+"\n"+fit+"\n#elif MC7_ASTC_MODE == 4")
Path(sys.argv[4]).write_text(base)
