# SPDX-License-Identifier: MIT
# ASTC 4x4 two-partition assignment, integer algorithm from Khronos
# ASTC format specification (hash52; small-block coordinate doubling).
def mask(seed):
    s=seed+1024
    x=s
    x^=x>>15
    x=(x*0xEEDE0891)&0xffffffff
    x^=x>>5
    x=(x+(x<<16))&0xffffffff
    x^=x>>7
    x^=x>>3
    x=(x^(x<<6))&0xffffffff
    x^=x>>17
    a,b,c,d=[((x>>(4*i))&15)**2 for i in range(4)]
    if s&1: sh1,sh2=(4 if s&2 else 5),5
    else: sh1,sh2=5,(4 if s&2 else 5)
    a>>=sh1;b>>=sh2;c>>=sh1;d>>=sh2
    out=0
    for i in range(16):
        u,v=(i%4)*2,(i//4)*2
        f=(a*u+b*v+(x>>14))&63
        g=(c*u+d*v+(x>>10))&63
        if g>f: out|=1<<i
    return out

def glsl():
    patterns={}
    for s in range(1024):
        m=mask(s)
        if m not in (0,65535):
            patterns.setdefault(min(m,m^65535),(s,m))
    pairs=list(patterns.values())
    n=len(pairs)
    return ("#define CV11_NPART %d\n"%n+
      "const uint cv11_seeds[%d]=uint[%d](%s);\n"%(n,n,",".join(str(s)+"u" for s,m in pairs))+
      "const uint cv11_masks[%d]=uint[%d](%s);\n"%(n,n,",".join(str(m)+"u" for s,m in pairs)))
