#version 460
// SPDX-License-Identifier: GPL-3.0-or-later
// A stand-in for the pass P112 shortens (mc7_p112_picture.h), written for its test: a colour through a table, the interface over it, brightness, sRGB encode, contrast,
// decode, a colour filter mixed in, clamp, alpha test. The same bindings, not the game's code. Then
// spirv-opt --convert-local-access-chains --eliminate-local-single-store --eliminate-dead-code-aggressive: values that are written once are used as they are, which is how P127 has to find them.
layout(constant_id=1) const uint alpha=0u;
layout(set=0,binding=256,std140) uniform S{uint ref;};
layout(set=0,binding=257) uniform sampler2D scene;layout(set=0,binding=258) uniform sampler3D lut;layout(set=0,binding=259) uniform sampler2D ui;
layout(set=0,binding=260,std140) uniform C3{vec4 v[4096];} c3;
layout(set=0,binding=262,std140) uniform C1{vec4 v[4096];} c1;
layout(location=0) in vec4 i;layout(location=0) out vec4 o;
#define DEC(c) {float e=c;c=e/12.92;if(!(e<=.04045))c=pow(abs((e+.055)/1.055),2.4);}
void main(){
    vec3 q=textureLod(scene,i.xy*c3.v[15].xz+c3.v[15].yw,0).xyz;float x=q.x*c3.v[4].x,y=q.y*c3.v[4].x,z=q.z*c3.v[4].x;
    vec3 t=textureLod(lut,vec3(x,y,z)*.9+.05,0).xyz;float tx=t.x,ty=t.y,tz=t.z;vec4 u=textureLod(ui,i.xy,0);
    float r=(tx*(1-u.w)+u.x)*exp2(c3.v[12].x);
    float g=(ty*(1-u.w)+u.y)*exp2(c3.v[12].x);
    float b=(tz*(1-u.w)+u.z)*exp2(c3.v[12].x);
    float er=1.055*exp2(log2(abs(r))*.41666666)-.055;if(r<=c1.v[0].y)er=r*12.92;
    float eg=1.055*exp2(log2(abs(g))*.41666666)-.055;if(g<=c1.v[0].y)eg=g*12.92;
    float eb=1.055*exp2(log2(abs(b))*.41666666)-.055;if(b<=c1.v[0].y)eb=b*12.92;
    r=(er-.5)*(1+c3.v[12].y)+.5;g=(eg-.5)*(1+c3.v[12].y)+.5;b=(eb-.5)*(1+c3.v[12].y)+.5;DEC(r)DEC(g)DEC(b)
    vec3 f=clamp(vec3(r*.6+g*.4,r*.5+g*.5,b),0,1),m=vec3(r,g,b);if(c3.v[11].z==0)f=f.yxz;
    o=vec4(clamp((f-m)*c3.v[11].w+m,0,1),1);
    if(!(alpha==7u?o.w>=uintBitsToFloat(ref):alpha!=1u))discard;
}
