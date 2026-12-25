#version 450
// P151: a pixel shader with the host's alpha test at the end, and with DROPS a drop of the material's own before it
layout(location=0) in vec2 uv;layout(location=0) out vec4 o;
void main(){
#ifdef DROPS
  if(uv.y<0.25)discard;
#endif
  o=vec4(uv,0.5,uv.x);if(!(o.w>=0.5))discard;
}
