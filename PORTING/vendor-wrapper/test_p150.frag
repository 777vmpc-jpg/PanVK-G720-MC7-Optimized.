#version 450
// P150: a shadow looked up on the grid of a size from the constants, as the game's materials do it, in both ways they have; o.z: that size, o.w: what the constants say of something else
layout(set=0,binding=0) uniform sampler2DArrayShadow map;layout(set=0,binding=1) uniform sampler2DShadow far;
layout(std140,set=0,binding=2) uniform C { vec4 m[8]; } c;   // rows 3 and 5: size, 7, 1/size
layout(location=0) in vec2 uv;layout(location=0) out vec4 o;
#define AT(X,Y) vec3((X)+(1.0/(float(textureSize(map,0).x)*512.0)),(Y)+(1.0/(float(textureSize(map,0).y)*512.0)),0.0)
#define AT2(X,Y) vec2((X)+(1.0/(float(textureSize(far,0).x)*512.0)),(Y)+(1.0/(float(textureSize(far,0).y)*512.0)))
void main(){
  vec2 p=vec2(0.44+uv.x*0.02,0.49+uv.y*0.02),u=vec2(fma(p.x,c.m[3].x,0.5),fma(p.y,c.m[3].x,0.5)),f=u-floor(u);
  vec4 a=textureGatherOffset(map,AT(floor(u.x)*c.m[3].z,floor(u.y)*c.m[3].z),0.5,ivec2(-1,-1)),b=textureGatherOffset(map,AT(floor(u.x)*c.m[3].z,c.m[3].z*floor(u.y)),0.5,ivec2(1,-1)),
       d=textureGatherOffset(map,AT(floor(u.x)*c.m[3].z,floor(u.y)*c.m[3].z),0.5,ivec2(-1,1)),e=textureGatherOffset(map,AT(floor(u.x)*c.m[3].z,floor(u.y)*c.m[3].z),0.5,ivec2(1,1));
  vec4 x=vec4(1.0-f.x,1.0,1.0,f.x);
  float s=(1.0-f.y)*dot(x,vec4(a.wz,b.wz))+dot(x,vec4(a.xy,b.xy))+dot(x,vec4(d.wz,e.wz))+f.y*dot(x,vec4(d.xy,e.xy));
  vec2 v=vec2(fma(p.x,c.m[5].x,0.5),fma(p.y,c.m[5].x,0.5));
  float t=0.0,gy=floor(v.y-1.0)*c.m[5].z;
  for(int j=0;j<2;j++){float gx=floor(v.x-1.0)*c.m[5].z;for(int i=0;i<2;i++){t+=dot(textureGather(far,AT2(gx,gy),0.5),vec4(1.0));gx=fma(c.m[5].z,2.0,gx);}gy=fma(c.m[5].z,2.0,gy);}
  o=vec4(s/9.0,t/16.0,c.m[3].x/4096.0,c.m[4].x+c.m[3].y);
}
