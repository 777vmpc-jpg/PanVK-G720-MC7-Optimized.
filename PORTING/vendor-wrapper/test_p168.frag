#version 450
// SPDX-License-Identifier: GPL-3.0-or-later
// A pixel shader as the host writes FC's: a table's address in a constant buffer, its lights read number by number in a loop with ifs. Made up, not the game's.
layout(set=0,binding=0,std430) readonly buffer L{uint d[];}lights;
layout(set=0,binding=1,std430) readonly buffer S{uint d[];}shadows;
layout(set=0,binding=2,std140) uniform C{vec4 c[16];};
layout(location=0) in vec4 p;layout(location=0) out vec4 o;
int bias(){return floatBitsToInt(c[3].z)&-64;}
float at(int a){return uintBitsToFloat(lights.d[uint(a+floatBitsToInt(c[3].z)-bias())>>2]);}
float sh(int a){return uintBitsToFloat(shadows.d[uint(a+(floatBitsToInt(c[4].x)&60))>>2]);}
void main(){
    vec3 s=vec3(0);int n=floatBitsToInt(c[0].x);
    for(int i=0;i<n;i++){
        int e=floatBitsToInt(at(i<<2))*64;
        vec3 d=vec3(at(e+16),at(e+20),at(e+24))-p.xyz;float r=at(e+28);
        if(dot(d,d)<r*r){
            vec4 m=vec4(at(e+32),at(e+36),at(e+40),at(e+44));
            float k=max(dot(m,vec4(p.xyz,1)),0.);
            if(k>at(e+12)){vec4 q=vec4(sh(e),sh(e+4),sh(e+8),sh(e+12));k*=dot(q,p);}
            s+=vec3(at(e),at(e+4),at(e+8))*k;}
    }
    // the rest makes it as long as the ones it is for
#define A(x) s=s*c[x].xyz+sin(s.zxy*c[x].w);
#define B A(1)A(2)A(5)A(6)A(7)A(8)A(9)A(10)A(11)A(12)
    B B B B B B B B B B
    o=vec4(s,1);
}
