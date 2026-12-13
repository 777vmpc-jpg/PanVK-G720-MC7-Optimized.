// SPDX-License-Identifier: GPL-3.0-or-later
#version 450
#ifdef HALF_OUTPUT
#extension GL_EXT_shader_explicit_arithmetic_types_float16 : require
#extension GL_EXT_shader_16bit_storage : require
#define COLOR f16vec4
#else
#define COLOR vec4
#endif
layout(location=0) out COLOR result;
void main(){
    int x=int(gl_FragCoord.x);
    vec4 v=vec4(4.0,2.0,0.5,8.0);
    if(x==1) v.r=uintBitsToFloat(0x7fc00000u);
    if(x==2) v.g=uintBitsToFloat(0x7f800000u);
    if(x==3) v.a=uintBitsToFloat(0xff800000u);
    result=COLOR(v);
}
