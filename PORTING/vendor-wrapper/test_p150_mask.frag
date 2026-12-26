#version 450
// P150: the same, as the shadow mask of the whole picture does it: the size a whole number, one texel 1/size; o.z: that size, o.w: what the constants say of something else
layout(set=0,binding=0) uniform sampler2DArrayShadow map;
layout(std140,set=0,binding=2) uniform C { vec4 m[8]; } c;   // row 6: size, the bits of a whole number
layout(location=0) in vec2 uv;layout(location=0) out vec4 o;
#define AT(X,Y) vec3((X)+(1.0/(float(textureSize(map,0).x)*512.0)),(Y)+(1.0/(float(textureSize(map,0).y)*512.0)),0.0)
void main(){
  float n=float(uint(max(trunc(float(floatBitsToUint(c.m[6].x))),0.0))),t=1.0/n;
  float u=fma(n,0.44+uv.x*0.02,0.5),v=fma(n,0.49+uv.y*0.02,0.5),X=floor(u)*t,Y=floor(v)*t;vec2 f=vec2(u-floor(u),v-floor(v));
  vec4 a=textureGatherOffset(map,AT(X,Y),0.5,ivec2(-1,-1)),b=textureGatherOffset(map,AT(X,Y),0.5,ivec2(1,-1)),d=textureGatherOffset(map,AT(X,Y),0.5,ivec2(-1,1)),e=textureGatherOffset(map,AT(X,Y),0.5,ivec2(1,1));
  vec4 x=vec4(1.0-f.x,1.0,1.0,f.x);
  float s=(1.0-f.y)*dot(x,vec4(a.wz,b.wz))+dot(x,vec4(a.xy,b.xy))+dot(x,vec4(d.wz,e.wz))+f.y*dot(x,vec4(d.xy,e.xy));
  o=vec4(s/9.0,s/9.0,n/4096.0,c.m[4].x+c.m[3].y);
}
