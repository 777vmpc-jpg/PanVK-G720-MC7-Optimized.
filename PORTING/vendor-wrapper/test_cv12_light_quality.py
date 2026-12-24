#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""118.40.200: the BC1/BC7 to ASTC search that fits the four likeliest partitions looks like the one that fits all 64.
argv: runner (test_cv10_astc_lvp) mode all.spv light.spv [blocks a kind]. The kinds: any bits; and blocks as pictures have them, whose
colours lie near one another (one line, and for BC7 two and three subsets and alpha apart). Both results are decoded by astcenc and held
against the source as Pillow decodes it: for each kind at most 0.15 dB less, and no texel further off than 96, the gate of
test_cv12_scarlet_quality.py, unless the search over all is as far off there."""
import io,math,pathlib,random,struct,subprocess,sys,tempfile
from PIL import Image
runner,mode,old,new=sys.argv[1:5];mode=int(mode);each=int(sys.argv[5]) if len(sys.argv)>5 else 4096
r=random.Random(212+mode)
def bits(fields):
    v=at=0
    for x,n in fields:v|=x<<at;at+=n
    assert at==128;return v.to_bytes(16,'little')
def near(ends,n):
    """A channel's ends of n bits: near one another, and each line's near the other's."""
    top=(1<<n)-1;c=r.randrange(top+1);w=max(1,r.choice((1,2,5,12,30))*top//127)
    return [min(top,max(0,c+r.randrange(-w,w+1))) for _ in range(ends)]
def subsets(m):
    ns,cb,pb,part,ib={0:(3,4,6,4,45),1:(2,6,2,6,46),2:(3,5,0,6,29),3:(2,7,4,6,30)}[m]
    f=[(1<<m,m+1),(r.randrange(1<<part),part)]
    for c in range(3):f+=[(x,cb) for x in near(2*ns,cb)]
    return bits(f+[(r.getrandbits(pb) if pb else 0,pb),(r.getrandbits(ib),ib)])
def line(alpha):
    f=[(1<<6,7)]
    for c in range(4):f+=[(x,7) for x in (near(2,7) if c<3 or alpha else (127,127))]
    return bits(f+[(r.getrandbits(2) if alpha else 3,2),(r.getrandbits(63),63)])
def apart():
    f=[(1<<5,6),(r.randrange(4),2)]
    for c in range(3):f+=[(x,7) for x in near(2,7)]
    return bits(f+[(x,8) for x in near(2,8)]+[(r.getrandbits(62),62)])
def any7():
    m=r.randrange(8);return (r.getrandbits(128)&~((2<<m)-1)|1<<m).to_bytes(16,'little')
def bc1(soft):
    a,b=r.randrange(65536),r.randrange(65536)
    if soft:
        g,h,k=near(2,5),near(2,6),near(2,5);a,b=(g[i]<<11|h[i]<<5|k[i] for i in (0,1))
        if a<b and r.random()<.8:a,b=b,a
    return a.to_bytes(2,'little')+b.to_bytes(2,'little')+r.getrandbits(32).to_bytes(4,'little')
kinds={'any':lambda:bc1(False),'near':lambda:bc1(True)} if mode==0 else \
    {'any':any7,'one line':lambda:line(False),'line with alpha':lambda:line(True),'alpha apart':apart,'two subsets':lambda:subsets(r.choice((1,3))),'three subsets':lambda:subsets(r.choice((0,2)))}
size=8 if mode==0 else 16;bad=0
def source(blocks):
    n=len(blocks)//size
    if mode==0:                                                        # opaque black for index 3 of three colours, as BC1 RGB has it
        out=bytearray(64*n)
        for k in range(n):
            a,z,ix=struct.unpack_from("<HHI",blocks,8*k)
            f=lambda v:(((v>>11)*527+23)>>6,(((v>>5)&63)*259+33)>>6,((v&31)*527+23)>>6)
            p,q=f(a),f(z);pal=[p,q]+([tuple((2*x+y)//3 for x,y in zip(p,q)),tuple((x+2*y)//3 for x,y in zip(p,q))] if a>z else [tuple((x+y)//2 for x,y in zip(p,q)),(0,0,0)])
            for i in range(16):out[64*k+4*i:64*k+4*i+4]=bytes(pal[(ix>>(2*i))&3]+(255,))
        return bytes(out)
    h=struct.pack("<4s7I44x",b"DDS ",124,0x81007,4,4*n,16*n,0,0)+struct.pack("<2I4s5I",32,4,b"DX10",0,0,0,0,0)+struct.pack("<5I",0x1000,0,0,0,0)+struct.pack("<5I",98,3,0,1,0)
    return texels(Image.open(io.BytesIO(h+blocks)).convert("RGBA"),n)
def texels(im,n):
    d=im.tobytes();w=16*n;return b"".join(d[w*y+16*k:w*y+16*k+16] for k in range(n) for y in range(4))
with tempfile.TemporaryDirectory() as d:
    d=pathlib.Path(d);allsrc={k:b"".join(f() for _ in range(each)) for k,f in kinds.items()};data=b"".join(allsrc.values());n=len(data)//size
    def run(s,to):
        (d/"in").write_bytes(data);subprocess.run([runner,s,str(mode),str(d/"in"),str(d/"out")],check=True);out=b""
        c=(d/"out").read_bytes()
        for k in range(0,n,each):                                      # a picture a kind: astcenc's width has 24 bits, Pillow's less
            (d/"a.astc").write_bytes(b"\x13\xab\xa1\x5c"+bytes([4,4,1])+(4*each).to_bytes(3,"little")+(4).to_bytes(3,"little")+(1).to_bytes(3,"little")+c[16*k:16*(k+each)])
            subprocess.run(["astcenc","-dl",str(d/"a.astc"),str(d/"a.png")],check=True,stdout=subprocess.DEVNULL);out+=texels(Image.open(d/"a.png").convert("RGBA"),each)
        return c,out
    (ca,a),(cb,b)=run(old,"a"),run(new,"b")
    for i,(name,src) in enumerate(allsrc.items()):
        t=source(src);o=64*each*i;res=[]
        for x in (a,b):
            e=[abs(p-q) for p,q in zip(t,x[o:o+64*each])];res.append((10*math.log10(65025*len(e)/max(1,sum(v*v for v in e))),max(e),sum(v>96 for v in e)))
        same=sum(ca[16*k:16*k+16]==cb[16*k:16*k+16] for k in range(i*each,i*each+each))
        ok=res[1][0]>=res[0][0]-.15 and res[1][2]<=res[0][2];bad+=not ok
        print(f"mode {mode}, {name}: {each} blocks, {same} the same; all {res[0][0]:.2f} dB, worst {res[0][1]}; light {res[1][0]:.2f} dB, worst {res[1][1]}{'' if ok else '  <- too far off'}")
sys.exit(bool(bad))
