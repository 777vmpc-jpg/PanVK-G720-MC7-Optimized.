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
    if name=="s3tc":
        # A row of four texels belongs to the same BC block. Share its
        # payload and endpoints, but use the identical R16 interpolation
        # and alpha functions for every texel, including edge blocks.
        s=s[:s.index("void main()")]+"""
void main() {
    uint x=gl_GlobalInvocationID.x*4u;
    uint y=gl_GlobalInvocationID.y,z=gl_GlobalInvocationID.z;
    if(x>=uint(registers.width)||y>=uint(registers.height)||z>=uint(registers.depth))return;
    int format=registers.format;
    uint bw=format<=VK_FORMAT_BC1_RGBA_SRGB_BLOCK?2u:4u;
    uint w=(registers.src.x+z*registers.src_slice_B+(y/4u)*registers.src_row_B)/4u+(x/4u)*bw;
    uint out_word=(registers.dst.x+z*registers.dst_slice_B+y*registers.dst_row_B)/4u+x;
    uvec2 color_payload,alpha_payload=uvec2(0u);
    if(bw==2u){
        color_payload=uvec2(scratch.data[w],scratch.data[w+1u]);
    } else {
        alpha_payload=uvec2(scratch.data[w],scratch.data[w+1u]);
        color_payload=uvec2(scratch.data[w+2u],scratch.data[w+3u]);
    }
    vec3 ep0,ep1;
    bool opaque_mode=decode_endpoints_color(format,color_payload.x,ep0,ep1);
    int pixel_base=int((y%4u)*4u);
    for(uint i=0u;i<4u;i++){
        if(x+i>=uint(registers.width))break;
        int pixel=pixel_base+int(i);
        vec4 decoded=interpolate_endpoint_color(ep0,ep1,int((color_payload.y>>(2*pixel))&3u),opaque_mode);
        if(bw!=2u){
            if(format<=VK_FORMAT_BC2_SRGB_BLOCK)
                decoded.a=decode_alpha_4bit(alpha_payload,pixel);
            else
                decoded.a=decode_alpha_rgtc(alpha_payload,pixel);
        }
        scratch.data[out_word+i]=packUnorm4x8(decoded);
    }
}
"""
    elif name=="rgtc":
        # One invocation owns one whole output word. No overlapping byte stores.
        s=s[:s.index("void main()")]+"""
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
    uint w=in_word+(x/4u)*(bc5?4u:2u);
    uvec2 a=uvec2(scratch.data[w],scratch.data[w+1u]);
    uvec2 b=uvec2(0u);
    if(bc5)b=uvec2(scratch.data[w+2u],scratch.data[w+3u]);
    for(uint i=0u;i<count;i++){
        uint px=x+i;
        if(px>=uint(registers.width))break;
        int pixel=int((y%4u)*4u+px%4u);
        values[bc5?i*2u:i]=sn?decode_alpha_rgtc_snorm(a,pixel):decode_alpha_rgtc(a,pixel);
        if(bc5){
            values[i*2u+1u]=sn?decode_alpha_rgtc_snorm(b,pixel):decode_alpha_rgtc(b,pixel);
        }
    }
    scratch.data[out_word+x/count]=sn?packSnorm4x8(values):packUnorm4x8(values);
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
