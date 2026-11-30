#!/usr/bin/env python3
"""Build the command-local single-buffer version of the tested encoder."""
import pathlib, sys, subprocess, struct
src, out = map(pathlib.Path, sys.argv[1:3])
s=src.read_text()
a="layout(set=0,binding=0,std430) readonly buffer InBuf { uint data[]; } ibuf;"
b="layout(set=0,binding=1,std430) writeonly buffer OutBuf { uint data[]; } obuf;"
assert s.count(a)==1 and s.count(b)==1
s=s.replace(a,"layout(set=0,binding=0,std430) buffer Scratch { uint data[]; } scratch;").replace(b,"")
s=s.replace("ibuf.data","scratch.data").replace("obuf.data","scratch.data")
glsl=out/"mc7_etc_runtime.comp"
spv=out/"mc7_etc_runtime.spv"
glsl.write_text(s)
subprocess.run(["glslangValidator","-V","--target-env","vulkan1.1","-S","comp","-o",str(spv),str(glsl)],check=True)
subprocess.run(["spirv-val","--target-env","vulkan1.1",str(spv)],check=True)
# Optimize at build time, never on the game's replay thread. Preserve the
# descriptor interface and specialization constants; runtime GPU probe
# still validates the resulting same-buffer conversion on the actual Mali.
original=spv.with_suffix(".raw.spv")
spv.rename(original)
subprocess.run(["spirv-opt","--target-env=vulkan1.1","-O","--preserve-bindings","--preserve-spec-constants",str(original),"-o",str(spv)],check=True)
subprocess.run(["spirv-val","--target-env","vulkan1.1",str(spv)],check=True)
print(f"ETC runtime: raw={original.stat().st_size} optimized={spv.stat().st_size} bytes")
dis=subprocess.check_output(["spirv-dis",str(spv)],text=True)
assert "PhysicalStorageBuffer" not in dis and "Binding 0" in dis and "Binding 1" not in dis
raw=spv.read_bytes()
words=struct.unpack("<"+"I"*(len(raw)//4),raw)
(out/"mc7_etc_runtime_spv.h").write_text("#pragma once\nstatic const uint32_t mc7_etc_runtime_spv[]={\n"+",\n".join(",".join("0x%08xu"%w for w in words[i:i+8]) for i in range(0,len(words),8))+"\n};\n")
