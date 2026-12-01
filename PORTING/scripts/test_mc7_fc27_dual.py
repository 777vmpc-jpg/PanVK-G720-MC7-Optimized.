"""Synthetic library test; no game data required."""
import hashlib
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import zstandard
import mc7_fc27_dual as p

ASM = """OpCapability Shader
OpMemoryModel Logical GLSL450
OpEntryPoint Fragment %main "main" %out0 %out1
OpExecutionMode %main OriginUpperLeft
OpDecorate %out0 Location 0
OpDecorate %out1 Location 1
%void = OpTypeVoid
%fn = OpTypeFunction %void
%float = OpTypeFloat 32
%vec = OpTypeVector %float 4
%ptr = OpTypePointer Output %vec
%out0 = OpVariable %ptr Output
%out1 = OpVariable %ptr Output
%one = OpConstant %float 1
%zero = OpConstant %float 0
%v0 = OpConstantComposite %vec %one %zero %zero %one
%v1 = OpConstantComposite %vec %zero %one %zero %one
%main = OpFunction %void None %fn
%label = OpLabel
OpStore %out0 %v0
OpStore %out1 %v1
OpReturn
OpFunctionEnd
"""

def make(path, keys, base):
    comp=zstandard.ZstdCompressor().compress(base)
    entries=bytearray(); modules=bytearray(); blob=bytearray()
    for i,k in enumerate(sorted(keys)):
        e=bytearray(p.ES)
        struct.pack_into("<Q",e,0,k)
        struct.pack_into("<BB",e,16,4,1)
        struct.pack_into("<I",e,20,i)
        entries.extend(e)
        data=comp if i%2 else base
        at=p.aligned(len(blob)); blob.extend(bytes(at-len(blob))); blob.extend(data)
        modules.extend(p.MOD.pack(at,len(base),len(data),0,int(i%2),0))
    eo=p.HEAD.size; bo=eo+len(entries); mo=bo; start=p.aligned(mo+len(modules))
    head=p.HEAD.pack(0x4b56534d,1,p.CHAIN,p.VK_CHAIN,p.TITLE,b"123456789abc",
                     len(keys),eo,0,bo,len(keys),mo,start,len(blob),64,64,p.ABI)
    path.write_bytes(head+entries+modules+bytes(start-mo-len(modules))+blob)

def run():
    with tempfile.TemporaryDirectory() as d:
        root=Path(d); asm=root/"base.spvasm"; asm.write_text(ASM)
        binary=root/"base.spv"
        subprocess.run(["spirv-as","--target-env","vulkan1.3",str(asm),"-o",str(binary)],check=True)
        base=binary.read_bytes()
        src=root/"old.lib"; dst=root/"new.lib"
        keys=set(p.KEYS)|{1}
        make(src,keys,base); old=src.read_bytes()
        tool=p.load_transform(sys.argv[1],root)
        p.patch(src,dst,tool,"spirv-val",root)
        assert src.read_bytes()==old
        new=dst.read_bytes(); h=p.HEAD.unpack_from(new); oldh=p.HEAD.unpack_from(old)
        assert h[6]==len(keys) and h[10]==len(keys)+8
        assert new[h[12]:h[12]+oldh[13]]==old[oldh[12]:]
        for i,k in enumerate(sorted(keys)):
            at=h[7]+i*p.ES; count=new[at+17]
            assert count==(2 if k in p.KEYS else 1)
            m0=struct.unpack_from("<I",new,at+20)[0]
            rows=[p.MOD.unpack_from(new,h[11]+(m0+j)*p.MOD.size) for j in range(count)]
            if k in p.KEYS:
                assert rows[-1][3]==3 and rows[-1][4]==0
                off,size,stored,_,_,hi=rows[-1]; start=h[12]+(hi<<32)+off
                p.validate(new[start:start+stored],"spirv-val",root,"verify")
        for bad,source in [("overwrite",src),("already patched",dst)]:
            out=dst if bad=="overwrite" else root/"again.lib"
            try: p.patch(source,out,tool,"spirv-val",root)
            except ValueError: pass
            else: raise AssertionError(bad)
        missing=root/"missing.lib"; make(missing,set(p.KEYS[:-1]),base)
        try: p.patch(missing,root/"bad.lib",tool,"spirv-val",root)
        except ValueError: pass
        else: raise AssertionError("missing key accepted")
        assert not (root/"bad.lib").exists()
        print("Synthetic test passed: 8 new variants, raw/zstd, untouched original, refusals")
if __name__=="__main__": run()
