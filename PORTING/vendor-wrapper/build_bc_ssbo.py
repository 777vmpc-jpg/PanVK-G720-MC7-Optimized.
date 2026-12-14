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
    # Retain original RGTC one-invocation-per-RGBA8-texel output,
    # including B=0 and A=1 (UNORM/SNORM). Descriptor-backed addressing
    # is identical to the other BC decoders.
    s=s.replace("    InBuf ibuf = InBuf(registers.src);","").replace("    OutBuf obuf = OutBuf(registers.dst);","")
    s=s.replace("uint in_word = (","uint in_word = (registers.src.x + ").replace("uint out_word = (","uint out_word = (registers.dst.x + ")
    s=s.replace("ibuf.data","scratch.data").replace("obuf.data","scratch.data")
    assert "buffer_reference" not in s and "ibuf.data" not in s and "obuf.data" not in s
    glsl=out/f"mc7_{name}.comp"
    spv=out/f"mc7_{name}.spv"
    glsl.write_text(s)
    subprocess.run(["glslangValidator","-V","--target-env","vulkan1.1","-S","comp","-o",str(spv),str(glsl)],check=True)
    subprocess.run(["spirv-val","--target-env","vulkan1.1",str(spv)],check=True)
    # Optimize the descriptor-backed shader, preserving its public interface.
    # Keep unoptimized binaries for diagnostic comparisons in the CI workspace.
    original=spv.with_suffix(".raw.spv")
    spv.rename(original)
    subprocess.run(["spirv-opt","--target-env=vulkan1.1","-O","--preserve-bindings","--preserve-spec-constants",str(original),"-o",str(spv)],check=True)
    subprocess.run(["spirv-val","--target-env","vulkan1.1",str(spv)],check=True)
    print(f"{name}: raw={original.stat().st_size} optimized={spv.stat().st_size} bytes")
    dis=subprocess.check_output(["spirv-dis",str(spv)],text=True)
    assert "PhysicalStorageBuffer" not in dis and "DescriptorSet 0" in dis
    raw=spv.read_bytes()
    words=struct.unpack("<"+"I"*(len(raw)//4),raw)
    (out/f"panvk_bc_{name}_spv.h").write_text("#pragma once\nstatic const uint32_t panvk_bc_"+name+"_spv[] = {\n"+",\n".join(",".join(f"0x{x:08x}" for x in words[i:i+8]) for i in range(0,len(words),8))+"\n};\n")
