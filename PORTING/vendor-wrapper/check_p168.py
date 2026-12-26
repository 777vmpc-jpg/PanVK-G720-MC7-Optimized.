#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""check_p168.py <directory> <name>...: <name>.b.spv against <name>.a.spv. Every instruction must be the same but the index of some OpAccessChain and what is new to work it out;
and every such index the same number, whatever the values it is made of (reads of one place of a constant buffer or an input are one value). Ends with 1 if not."""
import struct,sys,random
def rd(p):
    b=open(p,'rb').read();w=struct.unpack('<%dI'%(len(b)//4),b);i=5;L=[]
    while i<len(w):n=w[i]>>16;L.append(w[i:i+n]);i+=n
    return w[3],L
OPS={128,130,132,194,196,199}
def table(L):
    D={}
    for t in L:
        o=t[0]&65535
        if o in OPS or o in(124,83,43):D[t[2]]=t
    return D
def ev(D,i,leaf,memo,deep=0):
    if i in memo:return memo[i]
    t=D.get(i)
    if t is None:v=leaf(i)
    else:
        o=t[0]&65535
        if o==43:v=t[3]
        elif o in(124,83):v=ev(D,t[3],leaf,memo)
        else:
            a,b=ev(D,t[3],leaf,memo),ev(D,t[4],leaf,memo)
            v={128:lambda:a+b,130:lambda:a-b,132:lambda:a*b,194:lambda:a>>(b&31),196:lambda:a<<(b&31),199:lambda:a&b}[o]()&0xffffffff
    memo[i]=v;return v
bad=tot=wrap=0;mods=0
for h in sys.argv[2:]:
    ba,A=rd(sys.argv[1]+'/'+h+'.a.spv');bb,B=rd(sys.argv[1]+'/'+h+'.b.spv');mods+=1
    DA,DB=table(A),table(B);ch=[]
    C={t[2]:t[3] for t in A if t[0]&65535==43};V={t[2]:t[3] for t in A if t[0]&65535==59};G={t[2]:t for t in A if (t[0]&65535)in(65,66)};key={}
    blk={t[1] for t in A if t[0]&65535==71 and t[2]==3}                         # BufferBlock: storage, not fixed
    pt={t[1]:t[3] for t in A if t[0]&65535==32};vt={t[2]:t[1] for t in A if t[0]&65535==59}
    for t in A:
        if t[0]&65535!=61:continue
        q=t[3];ix=()
        while q in G:ix=G[q][4:]+ix;q=G[q][3]
        if V.get(q)in(1,2) and pt.get(vt[q]) not in blk and all(x in C for x in ix):key[t[2]]=(q,)+tuple(C[x] for x in ix)
    Bk=[t for t in B if not((t[0]&65535)in(43,124,128,130) and t[2]>=ba)]
    if len(Bk)!=len(A):print(h,'has another length');bad+=1;continue
    for x,y in zip(A,Bk):
        if x==y:continue
        if (x[0]&65535)in(65,66) and x[0]==y[0] and x[1:-1]==y[1:-1]:ch.append((x[-1],y[-1]))
        else:print(h,'differs elsewhere',x[:6],y[:6]);bad+=1
    rnd=random.Random(h)
    for r in range(48):
        vals={}
        def leaf(i):
            i=key.get(i,i)
            if i not in vals:vals[i]=rnd.getrandbits(32) if r<16 else rnd.randrange(0,1<<20)*(4 if r%2 else 1) if r<40 else rnd.choice([0,1,4,64,60,0xffffffc0,0x7fffffff,0x80000000])
            return vals[i]
        ma,mb={},{}
        for a,b in ch:
            p,q=ev(DA,a,leaf,ma),ev(DB,b,leaf,mb);tot+=1
            if p!=q:
                if (p-q)&0x3fffffff==0:wrap+=1
                else:bad+=1
print(mods,'shaders,',tot,'places looked at,',bad,'wrong,',wrap,'the same but for 2^30, past any buffer')
sys.exit(1 if bad or not tot else 0)
