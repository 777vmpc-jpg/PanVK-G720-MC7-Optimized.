#version 450
// One bilinear read of a small picture, enlarged: what mc7_p102_sharp.h patches. With REF, the same sharpening written out.
layout(location=0) in vec2 at;
layout(location=0) out vec4 color;
layout(set=0,binding=0) uniform sampler2D pic;
#ifdef REF
float y(vec4 c){ return sqrt(max(dot(c.rgb,vec3(0.2126,0.7152,0.0722)),0.0)); }
#endif
void main(){
  color=textureLod(pic,at,0.0);
#ifdef REF
  vec2 t=1.0/vec2(textureSize(pic,0));
  float c=y(color),e=y(textureLod(pic,at+vec2(t.x,0),0.0)),w=y(textureLod(pic,at-vec2(t.x,0),0.0)),s=y(textureLod(pic,at+vec2(0,t.y),0.0)),n=y(textureLod(pic,at-vec2(0,t.y),0.0));
  float v=clamp(c+0.8*(c-(e+w+s+n)/4.0),min(c,min(min(e,w),min(s,n))),max(c,max(max(e,w),max(s,n))));
  if(c>1e-4)color.rgb*=(v/c)*(v/c);
#endif
}
