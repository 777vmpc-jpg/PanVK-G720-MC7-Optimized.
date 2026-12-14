# SPDX-License-Identifier: MIT
# Reference checks for the representation contract. This does not test the
# graphics host's descriptor provenance or claim signed texture support.
import math
from fractions import Fraction

def biased(v):
    return (v+1)/2

def restore(v):
    return 2*v-1

def q8(v):
    v=biased(v)*255
    return int(v+Fraction(1,2))

def signed(b):
    return max(-127,b if b<128 else b-256)

for a in range(256):
    for b in range(256):
        x,y=signed(a),signed(b)
        if x>y:
            den=7
            vals=[Fraction(x,127),Fraction(y,127)]
            vals += [Fraction((6-k)*x+(k+1)*y,127*den) for k in range(6)]
        else:
            den=5
            vals=[Fraction(x,127),Fraction(y,127)]
            vals += [Fraction((4-k)*x+(k+1)*y,127*den) for k in range(4)]
            vals += [Fraction(-1),Fraction(1)]
        for v in vals:
            assert -1<=v<=1
            assert restore(biased(v))==v
            assert abs(restore(Fraction(q8(v),255))-v)<=Fraction(1,255)
# Signed affine mapping commutes with linear interpolation, provided the
# logical signed channel is known and only that channel is reconstructed.
for a,b in [(-1,1),(-1,0),(0,1),(-.3,.6)]:
    for k in range(65):
        w=k/64
        assert abs(restore(biased(a)*(1-w)+biased(b)*w)-(a*(1-w)+b*w))<1e-12

def lns(h):
    e,m=h>>10,h&1023
    u=(8*m+1)//3 if m<192 else 2*m+128 if m<704 else (8*m+2050)//5
    return min(63487,e*2048+u)
def half(p):
    e,m=p>>11,p&2047
    t=3*m if m<512 else 4*m-512 if m<1536 else 5*m-2048
    return min(0x7bff,(e<<10)|(t>>3))
# Positive finite half domain. Validate inverse transform independently
# of endpoint quantization and the much more lossy block fitting.
last=-1
for h in range(0x7c00):
    p=lns(h)
    assert p>=last
    assert abs(half(p)-h)<=1,(h,p,half(p))
    last=p
print("SNORM representation and positive FP16/LNS inverse checks PASS")

# SFLOAT positive/negative planes preserve sign without a huge offset.
# Linear sampling commutes with subtraction, but min/max reduction and
# descriptor swizzles need explicit host handling.
def split(v):
    return max(v,0),max(-v,0)
for a,b in [(-65504.,65504.),(-3.,.001),(-.00001,8.),(-4.,-9.),(0.,0.)]:
    ap,an=split(a);bp,bn=split(b)
    for i in range(65):
        w=i/64
        reconstructed=(ap*(1-w)+bp*w)-(an*(1-w)+bn*w)
        assert math.isclose(reconstructed,a*(1-w)+b*w,rel_tol=1e-10,abs_tol=1e-10)
print("SFLOAT dual positive/negative ASTC HDR plane representation PASS")
