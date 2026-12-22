// SPDX-License-Identifier: GPL-3.0-or-later
#version 450
layout(location=0) out vec4 color;
void main(){
    int x=int(gl_FragCoord.x)&7;
    float bad=uintBitsToFloat(0x7fc00000u);
    float inf=uintBitsToFloat(0x7f800000u);
    color=vec4(x==1?bad:x==2?inf:0.5,x==3?-inf:0.25,x==4?bad:1.0,x==5?inf:0.5);
}
