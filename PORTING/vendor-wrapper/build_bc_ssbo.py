#!/usr/bin/env python3
"""Build bounded descriptor-backed BC compute shaders from pinned Blobferry source.
Original notices are retained in generated GLSL. No physical storage addresses."""
import pathlib, re, struct, subprocess, sys
source=pathlib.Path(sys.argv[1])
out=pathlib.Path(sys.argv[2])
out.mkdir(parents=True, exist_ok=True)
for name in ("s3tc","rgtc","bc6","bc7"):
    s=(source/f"panvk_bc_{name}.comp").read_text()
    s=re.sub(r"^#extension GL_EXT_buffer_reference(?:_uvec2)? : require\n","",s,flags=re.M)
    pattern=r"layout\(buffer_reference, std430, buffer_reference_align = 4\) readonly buffer InBuf \{\s*uint data\[\];\s*\};\s*layout\(buffer_reference, std430, buffer_reference_align = 4\) writeonly buffer OutBuf \{\s*uint data\[\];\s*\};"
    s,n=re.subn(pattern,"layout(set=0,binding=0,std430) buffer Scratch { uint data[]; } scratch;",s)
    assert n==1, name
    if name=="rgtc":
        # One invocation owns one whole output word. No overlapping byte stores.
        s=s[:s.index("void main()")]+"""
void main() {
    bool bc5=registers.format==141||registers.format==142;
    bool sn=registers.format==140||registers.format==142;
    uint x=gl_GlobalInvocationID.x*4u;
    uint y=gl_GlobalInvocationID.y*4u,z=gl_GlobalInvocationID.z;
    uint width=uint(registers.width),height=uint(registers.height);
    if(x>=width||y>=height||z>=uint(registers.depth))return;
    uint in_word=(registers.src.x+z*registers.src_slice_B+(y/4u)*registers.src_row_B)/4u+(x/4u)*(bc5?4u:2u);
    uvec2 a=uvec2(scratch.data[in_word],scratch.data[in_word+1u]);
    uvec2 b=uvec2(0u);
    if(bc5)b=uvec2(scratch.data[in_word+2u],scratch.data[in_word+3u]);
    // One invocation owns an entire 4x4 compressed block.
    // Preserve the previous per-pixel decode arithmetic and padding.
    for(uint dy=0u;dy<4u&&y+dy<height;dy++){
        uint out_word=(registers.dst.x+z*registers.dst_slice_B+(y+dy)*registers.dst_row_B)/4u;
        vec4 first=vec4(0.0),second=vec4(0.0);
        for(uint dx=0u;dx<4u&&x+dx<width;dx++){
            int pixel=int(dy*4u+dx);
            float va=sn?decode_alpha_rgtc_snorm(a,pixel):decode_alpha_rgtc(a,pixel);
            if(bc5){
                float vb=sn?decode_alpha_rgtc_snorm(b,pixel):decode_alpha_rgtc(b,pixel);
                if(dx<2u){first[dx*2u]=va;first[dx*2u+1u]=vb;}
                else{second[(dx-2u)*2u]=va;second[(dx-2u)*2u+1u]=vb;}
            }else first[dx]=va;
        }
        uint base=out_word+(bc5?x/2u:x/4u);
        scratch.data[base]=sn?packSnorm4x8(first):packUnorm4x8(first);
        if(bc5&&x+2u<width)scratch.data[base+1u]=sn?packSnorm4x8(second):packUnorm4x8(second);
    }
}
"""
    else:
        s=s.replace("    InBuf ibuf = InBuf(registers.src);","").replace("    OutBuf obuf = OutBuf(registers.dst);","")
        s=s.replace("uint in_word = (","uint in_word = (registers.src.x + ").replace("uint out_word = (","uint out_word = (registers.dst.x + ")
        s=s.replace("ibuf.data","scratch.data").replace("obuf.data","scratch.data")
    assert "buffer_reference" not in s and "ibuf.data" not in s and "obuf.data" not in s
    glsl=out/f"mc7_{name}.comp"
    spv=out/f"mc7_{name}.spv"
    glsl.write_text(s)
    subprocess.run(["glslangValidator","-V","--target-env","vulkan1.1","-S","comp","-o",str(spv),str(glsl)],check=True)
    subprocess.run(["spirv-val","--target-env","vulkan1.1",str(spv)],check=True)
    dis=subprocess.check_output(["spirv-dis",str(spv)],text=True)
    assert "PhysicalStorageBuffer" not in dis and "DescriptorSet 0" in dis
    raw=spv.read_bytes()
    words=struct.unpack("<"+"I"*(len(raw)//4),raw)
    (out/f"panvk_bc_{name}_spv.h").write_text("#pragma once\nstatic const uint32_t panvk_bc_"+name+"_spv[] = {\n"+",\n".join(",".join(f"0x{x:08x}" for x in words[i:i+8]) for i in range(0,len(words),8))+"\n};\n")
