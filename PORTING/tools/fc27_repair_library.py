#!/usr/bin/env python3
"""Local experimental FC27 library repair. Never overwrites or installs a library."""
import argparse, os, struct, subprocess, sys, tempfile
from pathlib import Path
KEYS = set("0d34c6ac020eb776 1029fc461a009a04 2f8cf470efdd0618 488191a1b35d5c20 49246b24de92903d 7fea71b3931b3a64 8c3a58176b62918e ae1e490686acc612 b5aae7280a615617 bb5a9abd45b6e603 c2f500667f0b764c eb182b85889234f4 f6f6e6e385786cb7 fd130033fe7e7065".split())
TITLE = "0100C49025D3E000"
CHAIN = "67daf7a35f16"
ABI = "288a138fa7d1"

def validate(data, validator):
    with tempfile.TemporaryDirectory() as td:
        p = Path(td)/"module.spv"; p.write_bytes(data)
        subprocess.run([validator, "--target-env", "vulkan1.3", str(p)], check=True)

def repair(d, s, src, dst, decoder, validator, keys=KEYS):
    if dst.exists() or src.resolve() == dst.resolve():
        raise ValueError("Output must be a new file")
    L = d.Library(src)
    tmp = None
    try:
        if (L.game, L.version, L.abi) != (TITLE, CHAIN, ABI):
            raise ValueError("Wrong game, Vulkan chain or ABI")
        if not keys <= L.index.keys():
            raise ValueError("Missing shader keys: " + " ".join(sorted(keys-L.index.keys())))
        additions = {}
        for key in sorted(keys):
            _, e, _, _, mods = L.entry(L.index[key])
            if d.ENTRY.unpack(e)[12] != 3:
                raise ValueError(key + ": reflection does not have exactly colours 0 and 1")
            variants = {v:(size, st, codec) for v,size,st,codec in mods}
            if len(variants) != len(mods):
                raise ValueError(key + ": duplicate variants")
            def decoded(v):
                size, st, codec = variants[v]
                data = d.spirv(st, codec, decoder)
                if len(data) != size: raise ValueError(key + ": invalid module size")
                return data
            if d.VK["MOD_DUAL"] in variants:
                data = decoded(d.VK["MOD_DUAL"])
            else:
                m = s.Module(decoded(d.VK["MOD_BASE"]))
                if not m.entry or m.entry[1] != 4 or sorted(m.io(s.SC_OUTPUT)) != [0,1]:
                    raise ValueError(key + ": base is not an eligible two-output fragment")
                if not s.dual_source(m):
                    raise ValueError(key + ": upstream transformation declined")
                data = m.data()
                additions[key] = data
            m = s.Module(data)
            loc0 = {i:deco.get(32,[0])[0] for i,deco in m.decos.items()
                    if deco.get(30)==[0] and m.vars.get(i,(0,-1))[1]==s.SC_OUTPUT}
            if sorted(loc0.values()) != [0,1]:
                raise ValueError(key + ": missing Location 0 / Index 1 output")
            validate(data, validator)
            print(key, "added" if key in additions else "already valid", flush=True)
        if not additions:
            print("No changes needed"); return 0
        entries, modtab, tail = bytearray(), bytearray(), bytearray()
        pos = L.blob_size
        for i in range(L.ne):
            key, e, _, _, _ = L.entry(i)
            e = bytearray(e)
            m0 = struct.unpack_from("<I", e, 20)[0]
            count = e[17]
            struct.pack_into("<I", e, 20, len(modtab)//d.MOD.size)
            modtab += L.m[L.mo+m0*d.MOD.size:L.mo+(m0+count)*d.MOD.size]
            if key in additions:
                data = additions[key]
                pad = -pos % 16; tail += b"\0"*pad; pos += pad
                if pos >= 1<<48 or count == 255: raise ValueError("ABI bounds")
                modtab += d.MOD.pack(pos&0xffffffff,len(data),len(data),d.VK["MOD_DUAL"],d.VK["CODEC_RAW"],pos>>32)
                tail += data; pos += len(data); e[17] = count+1
            entries += e
        binds = L.m[L.bo:L.bo+L.nb*d.VK["BIND_SIZE"]]
        head = list(d.HEAD.unpack_from(L.m))
        eo=d.HEAD.size; bo=eo+len(entries); mo=bo+len(binds); blob=(mo+len(modtab)+15)//16*16
        head[7],head[9],head[10],head[11],head[12],head[13] = eo,bo,len(modtab)//d.MOD.size,mo,blob,pos
        dst.parent.mkdir(parents=True, exist_ok=True)
        with tempfile.NamedTemporaryFile(dir=dst.parent,delete=False) as f:
            tmp=Path(f.name)
            f.write(d.HEAD.pack(*head)); f.write(entries); f.write(binds); f.write(modtab)
            f.write(b"\0"*(blob-f.tell()))
            for off in range(0,L.blob_size,8*1024*1024):
                f.write(L.m[L.blob_off+off:L.blob_off+min(off+8*1024*1024,L.blob_size)])
            f.write(tail); f.flush(); os.fsync(f.fileno())
        N=d.Library(tmp)
        try:
            if N.index != L.index: raise ValueError("Changed key table")
            for key,i in L.index.items():
                _, e,b,c,mods=L.entry(i); _, ne,nb,nc,nmods=N.entry(i)
                a=bytearray(e); z=bytearray(ne)
                a[17]=z[17]=0
                a[20:24]=z[20:24]=b"\0"*4
                if a!=z or b!=nb or c!=nc or mods!=nmods[:len(mods)]:
                    raise ValueError(key+": changed original entry")
                if len(nmods)!=len(mods)+(key in additions): raise ValueError("Unexpected variant count")
                if key in additions:
                    v,size,st,codec=nmods[-1]
                    if (v,size,st,codec)!=(d.VK["MOD_DUAL"],len(additions[key]),additions[key],d.VK["CODEC_RAW"]):
                        raise ValueError("Variant mismatch")
        finally: N.close()
        # Publish a new file without replacing an existing one, even in a race.
        os.link(tmp,dst)
        print("EXPERIMENTAL local library:",dst,"added",len(additions))
        return len(additions)
    finally:
        L.close()
        if tmp is not None: tmp.unlink(missing_ok=True)

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--peanuts",required=True,type=Path)
    p.add_argument("--input",required=True,type=Path)
    p.add_argument("--output",required=True,type=Path)
    p.add_argument("--spirv-val",default="spirv-val")
    a=p.parse_args()
    sys.path.insert(0,str(a.peanuts/"dm/gfx/tools"))
    import vk_android_delta as d
    import vk_android_spv as s
    try:
        from compression import zstd
    except ImportError:
        from backports import zstd
    repair(d,s,a.input,a.output,zstd,a.spirv_val)

if __name__=="__main__": main()
