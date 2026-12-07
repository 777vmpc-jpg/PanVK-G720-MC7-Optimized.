import sys,tempfile,struct,subprocess
from pathlib import Path
sys.path.insert(0,"peanuts-source/dm/gfx/tools")
sys.path.insert(0,"PORTING/tools")
import vk_android_delta as d
import vk_android_spv as s
import fc27_repair_library as r
with tempfile.TemporaryDirectory() as td:
    p=Path(td); f=p/"test.frag"; f.write_text("#version 450\nlayout(location=0) out vec4 a; layout(location=1) out vec4 b; void main(){a=vec4(0.2); b=vec4(0.8);}\n")
    sp=p/"base.spv"; subprocess.run(["glslangValidator","-V","--target-env","vulkan1.3","-o",str(sp),str(f)],check=True)
    raw=sp.read_bytes()
    key=sorted(r.KEYS)[0]
    e=d.ENTRY.pack(int(key,16),0,4,1,0,0,0,0,0,1,1,1,3,0,0,0,0,0)
    mo=d.HEAD.size+len(e); blob=(mo+d.MOD.size+15)//16*16
    pad=lambda v:v.encode().ljust(16,b"\0")
    h=d.HEAD.pack(d.VK["LIB_MAGIC"],d.VK["LIB_VERSION"],pad("test"),pad(r.CHAIN),pad(r.TITLE),pad("test"),1,d.HEAD.size,0,mo,1,mo,blob,len(raw),64,16,r.ABI.encode())
    m=d.MOD.pack(0,len(raw),len(raw),d.VK["MOD_BASE"],d.VK["CODEC_RAW"],0)
    src=p/"in.lib"; dst=p/"out.lib"; src.write_bytes(h+e+m+b"\0"*(blob-len(h+e+m))+raw)
    assert r.repair(d,s,src,dst,None,"spirv-val",{key})==1
    L=d.Library(dst)
    try: assert [m[0] for m in L.entry(0)[-1]]==[d.VK["MOD_BASE"],d.VK["MOD_DUAL"]]
    finally: L.close()
    assert r.repair(d,s,dst,p/"new.lib",None,"spirv-val",{key})==0
    assert not (p/"new.lib").exists()
    try:r.repair(d,s,src,dst,None,"spirv-val",{key})
    except ValueError:pass
    else:raise AssertionError("overwrites output")
