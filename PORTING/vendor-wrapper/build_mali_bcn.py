#!/usr/bin/env python3
"""Adapt pinned MaliPeanutGPT BCn GLSL to MC7's single-SSBO 56-byte ABI.
Original MIT notices and helper files retained. No guest-address dereferences.
RGTC writes complete packed output words to retain MC7's R8/RG8 formats.
"""
import pathlib, re, struct, subprocess, sys
source, out = map(pathlib.Path, sys.argv[1:3])
out.mkdir(parents=True, exist_ok=True)
abi = """layout(set=0,binding=0,std430) buffer Scratch { uint data[]; } scratch;
layout(push_constant) uniform Registers {
    uvec2 src; uvec2 dst;
    uint src_row_B; uint src_slice_B; uint dst_row_B; uint dst_slice_B;
    int width; int height; int depth; int format; int x0; int y0;
} registers;"""
def exactly(s, pattern, replacement, count=1):
    s, n = re.subn(pattern, lambda m: replacement, s)
    assert n == count, (pattern, n)
    return s
for name in ("s3tc", "rgtc", "bc6", "bc7"):
    s = (source / (name + ".comp")).read_text()
    s = exactly(s, r"layout\(set = 0, binding = 0\) writeonly buffer uOutputBlock\s*\{[^}]*\}\s*uOutput;\s*layout\(set = 0, binding = 1\) readonly buffer uInputBlock\s*\{[^}]*\}\s*uInput;\s*", "")
    s = exactly(s, r"layout\(push_constant\) uniform Registers\s*\{[^}]*\}\s*registers;", abi)
    # Expand the exact upstream helper sources before compilation; preserve notices.
    s = re.sub(r'^#include "([^"]+)"\s*$', lambda m: (source / m[1]).read_text()+"\n", s, flags=re.M)
    if name == "rgtc":
        s = s[:s.index("void main()")] + """
void main() {
    bool bc5=registers.format==141||registers.format==142;
    bool sn=registers.format==140||registers.format==142;
    uint count=bc5?2u:4u;
    uint x=gl_GlobalInvocationID.x*count;
    uint y=gl_GlobalInvocationID.y,z=gl_GlobalInvocationID.z;
    if(x>=uint(registers.width)||y>=uint(registers.height)||z>=uint(registers.depth))return;
    uint in_word=(registers.src.x+z*registers.src_slice_B+(y/4u)*registers.src_row_B)/4u;
    uint out_word=(registers.dst.x+z*registers.dst_slice_B+y*registers.dst_row_B)/4u;
    vec4 values=vec4(0.0);
    for(uint i=0u;i<count;i++){
        uint px=x+i;
        if(px>=uint(registers.width))break;
        uint w=in_word+(px/4u)*(bc5?4u:2u);
        int pixel=int((y%4u)*4u+px%4u);
        uvec2 a=uvec2(scratch.data[w],scratch.data[w+1u]);
        values[bc5?i*2u:i]=sn?decode_alpha_rgtc_snorm(a,pixel):decode_alpha_rgtc(a,pixel);
        if(bc5){
            uvec2 b=uvec2(scratch.data[w+2u],scratch.data[w+3u]);
            values[i*2u+1u]=sn?decode_alpha_rgtc_snorm(b,pixel):decode_alpha_rgtc(b,pixel);
        }
    }
    scratch.data[out_word+x/count]=sn?packSnorm4x8(values):packUnorm4x8(values);
}
"""
    else:
        # Original shaders use tightly packed source/destination descriptors.
        # Use MC7 byte pitches instead, including padded rows, array slices and
        # nonzero scratch offsets. BC6H outputs two uint words per texel.
        for field in ("offset", "bufferRowLength", "bufferImageHeight"):
            s = exactly(s, rf"    int {field} = registers\.{field};\n", "")
        s = exactly(s, r"    int rowExtent = max\(bufferRowLength, width\);[\s\S]*?    int block_index = [^;]+;", 
            "    int block_index = tile_coord.x;\n"
            "    int row_base = int((registers.src.x + uint(z)*registers.src_slice_B + uint(tile_coord.y)*registers.src_row_B)/4u);")
        s, n = re.subn(r"int block_offset = (2|4) \* block_index;", r"int block_offset = row_base + \1 * block_index;", s)
        assert n == (3 if name == "s3tc" else 1), (name,n)
        texel = 8 if name == "bc6" else 4
        s = exactly(s, r"int pixel_index = \(z \* width \* height\) \+ \(y \* width\) \+ x;",
            f"int pixel_index = int((registers.dst.x + uint(z)*registers.dst_slice_B + uint(y)*registers.dst_row_B)/{texel}u) + x;")
        s = s.replace("uInput.data", "scratch.data").replace("uOutput.data", "scratch.data")
    assert "uInput." not in s and "uOutput." not in s and "buffer_reference" not in s
    assert not re.search(r'^\s*#include ', s, re.M), name
    glsl=out/f"mc7_mali_{name}.comp"
    spv=out/f"mc7_mali_{name}.spv"
    glsl.write_text(s)
    subprocess.run(["glslangValidator","-V","--target-env","vulkan1.1","-S","comp","-o",str(spv),str(glsl)],check=True)
    subprocess.run(["spirv-val","--target-env","vulkan1.1",str(spv)],check=True)
    raw=spv.read_bytes()
    words=struct.unpack("<"+"I"*(len(raw)//4),raw)
    (out/f"mc7_mali_{name}_spv.h").write_text("#pragma once\nstatic const uint32_t mc7_mali_"+name+"_spv[] = {\n"+",\n".join(",".join(f"0x{x:08x}" for x in words[i:i+8]) for i in range(0,len(words),8))+"\n};\n")
    print(f"Mali {name}: {len(raw)} bytes validated")
