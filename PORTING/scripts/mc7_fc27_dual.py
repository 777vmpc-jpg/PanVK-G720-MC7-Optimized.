#!/usr/bin/env python3
"""Experimental FC27 MOD_DUAL library update; no translation or APK rebuild.
Uses the pinned Peanuts SPIR-V transform, validates each new module, preserves
all original blob bytes and never replaces the source library.
"""
import argparse
import hashlib
import importlib.util
import mmap
import os
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile
import urllib.request

TITLE = b"0100C49025D3E000"
CHAIN = b"f36b2a1bcf19"
VK_CHAIN = b"c1eff1d2d8c1"
ABI = b"288a138fa7d1"
KEYS = tuple(int(x, 16) for x in (
    "1029fc461a009a04", "49246b24de92903d", "7fea71b3931b3a64",
    "b5aae7280a615617", "bb5a9abd45b6e603", "c2f500667f0b764c",
    "f6f6e6e385786cb7", "fd130033fe7e7065"))
URL = "https://raw.githubusercontent.com/igawa6/peanuts-native/21d8242068b9/dm/gfx/tools/vk_android_spv.py"
SPV_BLOB = "f2ebd6fd8ef8edd3574f2bdada7dfce08236ffa6"
HEAD = struct.Struct("<II16s16s16s16sIIIIIIQQHH12s")
MOD = struct.Struct("<IIIBBH")
ES, BS = 64, 24

def require(ok, why):
    if not ok:
        raise ValueError(why)

def aligned(n):
    return (n+15)&~15

def load_transform(source, tmp):
    p = Path(source) if source else tmp / "vk_android_spv.py"
    if not source:
        with urllib.request.urlopen(URL, timeout=30) as r:
            p.write_bytes(r.read(1<<20))
    data = p.read_bytes()
    require(hashlib.sha1(b"blob "+str(len(data)).encode()+b"\0"+data).hexdigest() == SPV_BLOB,
            "Pinned Peanuts SPIR-V tool hash mismatch")
    spec = importlib.util.spec_from_file_location("mc7_pinned_spv", p)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module

def decode(data, codec, size):
    require(20 <= size <= 64*1024*1024 and size%4 == 0, "Invalid SPIR-V size")
    if codec == 0:
        out = data
    elif codec == 1:
        try:
            import zstandard
            out = zstandard.ZstdDecompressor().decompress(data, max_output_size=size)
        except ImportError:
            try:
                from compression import zstd
            except ImportError:
                raise ValueError("Install Python zstandard (or use Python 3.14)")
            out = zstd.decompress(data)
    else:
        raise ValueError("Unsupported module codec")
    require(len(out)==size and out[:4]==b"\x03\x02\x23\x07", "Corrupt SPIR-V")
    return out

def validate(data, validator, tmp, name):
    p = tmp / (name+".spv")
    p.write_bytes(data)
    subprocess.run([validator, "--target-env", "vulkan1.3", str(p)], check=True)

def patch(src, dst, transform, validator, tmp):
    require(src.resolve()!=dst.resolve() and not dst.exists(), "Output must be a new file")
    require(dst.parent.is_dir(), "Output directory does not exist")
    tempout = None
    try:
        with src.open("rb") as f, mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ) as mm:
            h = list(HEAD.unpack_from(mm))
            magic, version, chain, vk, game, inputs, ne, eo, nb, bo, nm, mo, blob, blen, sg, sa, abi = h
            require((magic,version,chain.rstrip(b"\0"),vk.rstrip(b"\0"),game,abi)==
                    (0x4b56534d,1,CHAIN,VK_CHAIN,TITLE,ABI), "Wrong game, chain or ABI; refusing")
            require(ne>0 and nm>0 and eo==HEAD.size and bo==eo+ne*ES and mo==bo+nb*BS
                    and blob==aligned(mo+nm*MOD.size) and blob+blen==len(mm), "Unexpected library layout")
            require(sg==64 and sa==64, "Unexpected subgroup or storage alignment")
            entries=bytearray(mm[eo:bo]); binds=mm[bo:mo]; modules=bytearray()
            additions=[]; end=blen; found=set(); prev=-1; consumed=0
            for i in range(ne):
                pos=i*ES
                key, = struct.unpack_from("<Q", entries,pos)
                stage, count = struct.unpack_from("<BB",entries,pos+16)
                m0,b0,bc = struct.unpack_from("<IIH",entries,pos+20)
                c1lo,c1len=struct.unpack_from("<II",entries,pos+44)
                c1hi,=struct.unpack_from("<I",entries,pos+56)
                require(key>prev and count>0 and m0==consumed and m0+count<=nm
                        and b0+bc<=nb and ((c1hi<<32)|c1lo)+c1len<=blen,"Invalid entry ranges/order")
                prev=key; consumed+=count
                old=mm[mo+m0*MOD.size:mo+(m0+count)*MOD.size]
                rows=list(MOD.iter_unpack(old))
                require(len({r[3] for r in rows})==count and all(
                    ((r[5]<<32)|r[0])+r[2]<=blen for r in rows),"Invalid module ranges")
                struct.pack_into("<I",entries,pos+20,len(modules)//MOD.size)
                modules.extend(old)
                if key not in KEYS: continue
                found.add(key); name=f"{key:016x}"
                require(stage==4,"Target is not a fragment shader")
                if any(r[3]==3 for r in rows):
                    print(name,"already MOD_DUAL")
                    continue
                bases=[r for r in rows if r[3]==0]
                require(len(bases)==1 and count<255,"No unique base module")
                lo,size,stored,_,codec,hi=bases[0]; off=(hi<<32)|lo
                base=decode(mm[blob+off:blob+off+stored],codec,size)
                validate(base,validator,tmp,name+"_base")
                m=transform.Module(base)
                require(transform.dual_source(m),"Unsupported dual-source output: "+name)
                dual=m.data()
                require(dual!=base,"No transformation: "+name)
                validate(dual,validator,tmp,name+"_dual")
                at=aligned(end)
                require(at+len(dual)<1<<48,"Blob exceeds format limit")
                modules.extend(MOD.pack(at&0xffffffff,len(dual),len(dual),3,0,at>>32))
                entries[pos+17]=count+1
                additions.append((at,dual)); end=at+len(dual)
                print(name,"validated MOD_DUAL",len(dual),"bytes")
            require(consumed==nm,"Unreferenced modules")
            require(found==set(KEYS),"Missing target keys: "+", ".join(f"{k:016x}" for k in sorted(set(KEYS)-found)))
            require(additions,"All target variants already present; nothing to change")
            new_blob=aligned(mo+len(modules))
            h[10]=len(modules)//MOD.size; h[12]=new_blob; h[13]=end
            # Keep original profile input stamp: this is an explicit A/B override,
            # not a claim of a full build from a different profile.
            fd,name=tempfile.mkstemp(prefix=".mc7-dual-",dir=dst.parent)
            tempout=Path(name)
            original_hash=hashlib.sha256()
            with os.fdopen(fd,"wb") as out:
                out.write(HEAD.pack(*h)); out.write(entries); out.write(binds); out.write(modules)
                out.write(bytes(new_blob-out.tell()))
                for p in range(0,blen,1<<20):
                    b=mm[blob+p:blob+min(p+(1<<20),blen)]
                    original_hash.update(b); out.write(b)
                pos=blen
                for at,dual in additions:
                    out.write(bytes(at-pos)); out.write(dual); pos=at+len(dual)
                require(out.tell()==new_blob+end,"Output length mismatch")
                out.flush(); os.fsync(out.fileno())
            # Verify all old payload bytes and table bytes, plus new variants.
            with tempout.open("rb") as check, mmap.mmap(check.fileno(),0,access=mmap.ACCESS_READ) as cm:
                require(HEAD.unpack_from(cm)==tuple(h),"Output header mismatch")
                require(cm[eo:bo]==entries and cm[bo:mo]==binds and cm[mo:mo+len(modules)]==modules,"Output tables differ")
                digest=hashlib.sha256()
                for p in range(0,blen,1<<20):
                    digest.update(cm[new_blob+p:new_blob+min(p+(1<<20),blen)])
                require(digest.digest()==original_hash.digest(),"Original blob changed")
                for at,dual in additions:
                    require(cm[new_blob+at:new_blob+at+len(dual)]==dual,"New module changed")
            require(not dst.exists(),"Output already exists")
            # Exclusive copy/rename is not portable to Android shared storage;
            # link when available, otherwise exclusive create and copy.
            try:
                os.link(tempout,dst)
            except FileExistsError:
                raise
            except OSError:
                created=False
                try:
                    with dst.open("xb") as out, tempout.open("rb") as inp:
                        created=True; shutil.copyfileobj(inp,out,1<<20)
                        out.flush(); os.fsync(out.fileno())
                except BaseException:
                    if created: dst.unlink(missing_ok=True)
                    raise
            print(f"SUCCESS: {len(additions)} variants added, {ne} entries preserved; original unchanged: {dst}")
    finally:
        if tempout: tempout.unlink(missing_ok=True)

def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument("source",type=Path)
    ap.add_argument("output",type=Path)
    ap.add_argument("--spv-source",help="Local pinned vk_android_spv.py; otherwise fetch verified source")
    ap.add_argument("--spirv-val",default="spirv-val")
    a=ap.parse_args()
    if not shutil.which(a.spirv_val):
        ap.error("spirv-val is required (SPIRV-Tools)")
    with tempfile.TemporaryDirectory() as d:
        tmp=Path(d)
        patch(a.source,a.output,load_transform(a.spv_source,tmp),a.spirv_val,tmp)

if __name__=="__main__":
    main()
