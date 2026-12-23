#version 450
// Colours of the P101 test: a grey ramp, the same in one hue, not a number at one end; two ways out of main.
layout(location=0) in vec2 at;
layout(location=0) out vec4 color;
layout(push_constant) uniform P { int what; } pc;
void main(){
  if(pc.what==1){ color=vec4(at,0.0,0.25); return; }
  color=vec4(vec3(at.x),0.5);
  if(at.y>0.5)color.rgb*=vec3(1.0,0.6,0.2);
  if(gl_FragCoord.x<1.0)color.r=uintBitsToFloat(0x7fc00000u);
}
