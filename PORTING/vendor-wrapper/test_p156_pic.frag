#version 450
// SPDX-License-Identifier: GPL-3.0-or-later
// A stand-in for the passes that turn light into FC 27's picture, for the test of P156 (mc7_p156_eye.h), written for it: the scene by a factor of the game's, clamped, through a
// table by the bits of its half floats. The same shape and bindings, not the game's code.
layout(set=0,binding=257) uniform sampler2D scene;layout(set=0,binding=258) uniform sampler3D lut;
layout(set=0,binding=259,std140) uniform C3{vec4 v[4096];} c3;
layout(location=0) in vec4 i;layout(location=0) out vec4 o;
#define at(c) (float(packHalf2x16(vec2(c,0.0))&65535u)*(1.0/31744.0))
void main(){
    vec3 q=textureLod(scene,i.xy,0).xyz;
    float x=max(0.0,q.x*c3.v[4].x),y=max(0.0,q.y*c3.v[4].x),z=max(0.0,q.z*c3.v[4].x);
    vec3 t=textureLod(lut,vec3(at(min(x,65504.0)),at(min(y,65504.0)),at(min(z,65504.0)))*0.96875+0.015625,0).xyz;
    if(c3.v[11].z==1.0)t=t.zyx;
    o=vec4(t,1);
}
